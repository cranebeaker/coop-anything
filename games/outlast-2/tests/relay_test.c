// End-to-end relay test for the co-op layer (no game needed).
// Runs a real host relay and real client relays over UDP loopback:
//   1. join + player-state relay, late-join snapshot of earlier state
//   2. host assigns slots (the sender's own slot byte is not trusted)
//   3. packets from an address that never joined are ignored
//   4. malformed packets (magic / version / type / length) are rejected
//   5. silent players expire from the session
//   6. join ack, automatic rejoin, dead host, full session
//   7. host-only packet types and strangers' packets are dropped
//   8. a late joiner's puppets keep moving after the snapshot
//   9. a long host hitch and a stop/start
//
// Freestanding (no CRT): built with /NODEFAULTLIB like the proxy DLL.
// Build + run: games/outlast-2/tests/run.bat

#include "test_util.h"
#include "coop_protocol.h"
#include "coop_net.h"
#include "coop_session.h"
#include "coop_relay.h"
#include "coop_interp.h"

#define LOOPBACK_IP 0x0100007Fu


// ================= packet recorder (client sink) =================

#define REC_MAX 16

typedef struct Recorder {
    int count;
    int len[REC_MAX];
    unsigned char data[REC_MAX][128];
    int slot[REC_MAX];
    CoopNetAddress from[REC_MAX];
} Recorder;

static void recorder_sink(void* user, const void* packet, int packet_len,
                          const CoopNetAddress* from, int slot)
{
    Recorder* rec = (Recorder*)user;
    if (rec->count >= REC_MAX) return;
    int i = rec->count++;
    rec->len[i] = packet_len;
    rec->slot[i] = slot;
    rec->from[i] = *from;
    if (packet_len > (int)sizeof(rec->data[i]))
        packet_len = (int)sizeof(rec->data[i]);
    memcpy(rec->data[i], packet, (unsigned long long)packet_len);
}

static void recorder_init(Recorder* rec)
{
    memset(rec, 0, sizeof(*rec));
}

static const CoopPlayerState* rec_state(const Recorder* rec, int i)
{
    return (const CoopPlayerState*)rec->data[i];
}

// ================= helpers =================

static void fill_state(CoopPlayerState* st, unsigned char flags, float x)
{
    memset(st, 0, sizeof(*st));
    st->hdr.magic = COOP_MAGIC;
    st->hdr.version = COOP_PROTO_VERSION;
    st->hdr.type = COOP_PKT_PLAYER_STATE;
    st->slot = 0;
    st->flags = flags;
    st->stamina = 60;
    st->pos[0] = x;
    st->pos[1] = 2.0f;
    st->pos[2] = 3.0f;
    st->yaw = 45.0f;
}

typedef struct TestNet {
    CoopRelay host;
    CoopRelay a;
    CoopRelay b;
    Recorder ra;
    Recorder rb;
    unsigned short host_port;
} TestNet;

// Starts a host and two clients with recorders attached. Returns 0 on success.
static int net_start(TestNet* t)
{
    memset(t, 0, sizeof(*t));
    coop_relay_init(&t->host, 1);
    coop_relay_init(&t->a, 0);
    coop_relay_init(&t->b, 0);
    recorder_init(&t->ra);
    recorder_init(&t->rb);

    if (coop_relay_host_start(&t->host, LOOPBACK_IP, 0) != 0) return -1;
    if (coop_net_local_port(t->host.sock, &t->host_port) != 0) return -1;
    if (coop_relay_client_start(&t->a, LOOPBACK_IP, t->host_port) != 0) return -1;
    if (coop_relay_client_start(&t->b, LOOPBACK_IP, t->host_port) != 0) return -1;

    coop_relay_set_sink(&t->a, recorder_sink, &t->ra);
    coop_relay_set_sink(&t->b, recorder_sink, &t->rb);
    return 0;
}

static void net_stop(TestNet* t)
{
    coop_relay_stop(&t->a);
    coop_relay_stop(&t->b);
    coop_relay_stop(&t->host);
}

// Pumps `count` times, giving loopback a moment to deliver.
static void pump(CoopRelay* r, int count, unsigned int now_ms)
{
    for (int i = 0; i < count; i++) {
        Sleep(2);
        coop_relay_pump(r, now_ms + (unsigned int)i);
    }
}

static void pump_host(TestNet* t, int count, unsigned int now_ms)
{
    pump(&t->host, count, now_ms);
}

static void pump_client(CoopRelay* c, int count, unsigned int now_ms)
{
    pump(c, count, now_ms);
}

// ================= 1. join + relay + late-join snapshot =================

static void test_join_relay_snapshot(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    if (t.host.started != 1 || t.a.started != 1 || t.b.started != 1) {
        net_stop(&t);
        return;
    }

    // A joins, then sends its state.
    CHECK(coop_relay_join(&t.a) == 0);
    pump_host(&t, 3, 1000);
    CHECK(coop_relay_player_count(&t.host) == 1);

    CoopPlayerState a_state;
    fill_state(&a_state, COOP_FLAG_CROUCH, 11.5f);
    CHECK(coop_relay_send_state(&t.a, &a_state) == 0);
    pump_host(&t, 3, 1010);
    CHECK(t.host.session.players[1].has_state == 1);
    CHECK(t.host.session.players[1].state.pos[0] == 11.5f);

    // B joins later: the host must send A's last state as a snapshot.
    CHECK(coop_relay_join(&t.b) == 0);
    pump_host(&t, 3, 1020);
    CHECK(coop_relay_player_count(&t.host) == 2);
    CHECK(t.host.stats.tx_snapshot == 1);

    pump_client(&t.b, 3, 1030);
    CHECK(t.rb.count == 1);
    if (t.rb.count == 1) {
        const CoopPlayerState* snap = rec_state(&t.rb, 0);
        CHECK(t.rb.len[0] == (int)sizeof(CoopPlayerState));
        CHECK(snap->hdr.type == COOP_PKT_PLAYER_STATE);
        CHECK(snap->slot == 1);
        CHECK(snap->flags == COOP_FLAG_CROUCH);
        CHECK(snap->pos[0] == 11.5f);
    }

    // B broadcasts its state: the host relays it to A.
    CoopPlayerState b_state;
    fill_state(&b_state, COOP_FLAG_SPRINT, -4.25f);
    CHECK(coop_relay_send_state(&t.b, &b_state) == 0);
    pump_host(&t, 3, 1040);
    CHECK(t.host.stats.tx_relay >= 1);

    pump_client(&t.a, 3, 1050);
    CHECK(t.ra.count == 1);
    if (t.ra.count == 1) {
        const CoopPlayerState* got = rec_state(&t.ra, 0);
        CHECK(t.ra.len[0] == (int)sizeof(CoopPlayerState));
        CHECK(got->slot == 2); // B's host-assigned slot
        CHECK(got->flags == COOP_FLAG_SPRINT);
        CHECK(got->pos[0] == -4.25f);
    }

    net_stop(&t);
}

// ================= 2. host owns slot assignment =================

static void test_host_assigns_slots(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    if (t.host.started != 1 || t.a.started != 1 || t.b.started != 1) {
        net_stop(&t);
        return;
    }

    CHECK(coop_relay_join(&t.a) == 0);
    CHECK(coop_relay_join(&t.b) == 0);
    pump_host(&t, 3, 2000);

    // A lies about its slot; the host must rewrite it to A's real slot (1).
    CoopPlayerState st;
    fill_state(&st, COOP_FLAG_SWIM, 7.75f);
    st.slot = 7;
    CHECK(coop_relay_send_state(&t.a, &st) == 0);
    pump_host(&t, 3, 2010);

    CHECK(t.host.session.players[1].state.slot == 1);
    CHECK(t.host.session.players[1].state.pos[0] == 7.75f);

    pump_client(&t.b, 3, 2020);
    CHECK(t.rb.count == 1);
    if (t.rb.count == 1) {
        CHECK(rec_state(&t.rb, 0)->slot == 1);
        CHECK(rec_state(&t.rb, 0)->pos[0] == 7.75f);
    }

    net_stop(&t);
}

// ================= 3. unknown sender ignored =================

static void test_unknown_sender_ignored(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    if (t.host.started != 1 || t.a.started != 1 || t.b.started != 1) {
        net_stop(&t);
        return;
    }

    // A sends state without ever joining.
    CoopPlayerState st;
    fill_state(&st, COOP_FLAG_CROUCH, 1.0f);
    CHECK(coop_relay_send_state(&t.a, &st) == 0);
    pump_host(&t, 3, 3000);

    CHECK(coop_relay_player_count(&t.host) == 0);
    CHECK(t.host.stats.rx_unknown == 1);
    CHECK(t.host.stats.rx_packets == 1);

    net_stop(&t);
}

// ================= 4. malformed packets rejected =================

static void test_malformed_packets(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    if (t.host.started != 1) {
        net_stop(&t);
        return;
    }

    unsigned long long raw = coop_net_open(LOOPBACK_IP, 0);
    CHECK(raw != COOP_NET_INVALID_SOCKET);
    if (raw == COOP_NET_INVALID_SOCKET) {
        net_stop(&t);
        return;
    }

    CoopNetAddress to;
    to.ip = LOOPBACK_IP;
    to.port = t.host_port;

    CoopPlayerState st;

    // Wrong magic.
    fill_state(&st, 0, 0.0f);
    st.hdr.magic = 0xBEEF;
    coop_net_send(raw, &st, (int)sizeof(st), &to);

    // Wrong protocol version.
    fill_state(&st, 0, 0.0f);
    st.hdr.version = COOP_PROTO_VERSION + 1;
    coop_net_send(raw, &st, (int)sizeof(st), &to);

    // Unknown packet type.
    fill_state(&st, 0, 0.0f);
    st.hdr.type = 0x7F;
    coop_net_send(raw, &st, (int)sizeof(st), &to);

    // Truncated: header only, but declares PLAYER_STATE.
    fill_state(&st, 0, 0.0f);
    coop_net_send(raw, &st, (int)sizeof(CoopPacketHeader), &to);

    pump_host(&t, 6, 4000);

    CHECK(t.host.stats.rx_invalid == 4);
    CHECK(t.host.stats.rx_packets == 4);
    CHECK(coop_relay_player_count(&t.host) == 0);

    coop_net_close(raw);
    net_stop(&t);
}

// ================= 5. silent players expire =================

static void test_expiry(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    if (t.host.started != 1 || t.a.started != 1) {
        net_stop(&t);
        return;
    }

    CHECK(coop_relay_join(&t.a) == 0);
    pump_host(&t, 3, 5000);
    CHECK(coop_relay_player_count(&t.host) == 1);

    // Still inside the timeout window (one pump, so the clock does not advance
    // past the boundary).
    coop_relay_pump(&t.host, 5000 + COOP_RELAY_TIMEOUT_MS - 1);
    CHECK(coop_relay_player_count(&t.host) == 1);

    // Past the window: the silent player is dropped.
    coop_relay_pump(&t.host, 5000 + COOP_RELAY_TIMEOUT_MS);
    CHECK(coop_relay_player_count(&t.host) == 0);
    CHECK(t.host.stats.expired == 1);

    net_stop(&t);
}

// ================= 6. joining repairs itself =================

static void test_join_ack_and_recovery(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    CHECK(t.a.slot == -1);
    CHECK(coop_relay_join(&t.a) == 0);
    pump_host(&t, 3, 1000);
    pump_client(&t.a, 3, 1000);
    CHECK(t.a.slot == 1);
    CHECK(t.ra.count == 0); // the ack is not a game packet

    // The host drops A for silence; A's own pump gets it back in.
    coop_relay_pump(&t.host, 9000);
    pump_host(&t, 2, 9000 + COOP_RELAY_TIMEOUT_MS);
    CHECK(coop_relay_player_count(&t.host) == 0);
    pump_client(&t.a, 1, 15000);
    pump_host(&t, 3, 15000);
    CHECK(coop_relay_player_count(&t.host) == 1);

    // The host disappears: A notices.
    pump_client(&t.a, 3, 15010);
    CHECK(t.a.slot == 1);
    coop_relay_stop(&t.host);
    pump_client(&t.a, 3, 15020 + COOP_RELAY_TIMEOUT_MS);
    CHECK(t.a.slot == -1);
    net_stop(&t);
}

static void test_only_acks_lost(void)
{
    static TestNet t;
    CoopPlayerState st;
    CHECK(net_start(&t) == 0);
    coop_relay_join(&t.a);
    pump_host(&t, 3, 1000);
    pump_client(&t.a, 3, 1000);
    CHECK(t.a.slot == 1);
    // The host never sees another JOIN, so it answers none, but its states keep coming.
    fill_state(&st, 0, 1.0f);
    for (unsigned int now = 1100; now < 1100 + 2 * COOP_RELAY_TIMEOUT_MS; now += 200) {
        coop_relay_send_state(&t.host, &st);
        pump_client(&t.a, 1, now);
        CHECK(t.a.slot == 1);
    }
    net_stop(&t);
}

static void test_old_join_answer(void)
{
    static TestNet t;
    CoopJoinAck ack;
    CoopNetAddress to = { LOOPBACK_IP, 0 };
    CHECK(net_start(&t) == 0);
    coop_relay_join(&t.a);
    pump_host(&t, 3, 1000);
    pump_client(&t.a, 3, 1000);
    unsigned int stream = t.a.peers[COOP_HOST_SLOT].stream;
    CHECK(t.a.slot == 1 && stream != 0);

    // An answer to an older JOIN, held up on the way, must not switch the connection back.
    memset(&ack, 0, sizeof(ack));
    ack.hdr.magic = COOP_MAGIC;
    ack.hdr.version = COOP_PROTO_VERSION;
    ack.hdr.type = COOP_PKT_JOIN_ACK;
    ack.join_seq = t.a.acked_join_seq - 1;
    ack.stream = stream + 1;
    ack.slot = 3;
    CHECK(coop_net_local_port(t.a.sock, &to.port) == 0);
    coop_net_send(t.host.sock, &ack, (int)sizeof(ack), &to);
    pump_client(&t.a, 3, 1010);
    CHECK(t.a.slot == 1 && t.a.peers[COOP_HOST_SLOT].stream == stream);
    net_stop(&t);
}

static int g_applied;
static int count_apply(void* user, const CoopWorldEvent* ev, int catch_up)
{
    (void)user; (void)ev; (void)catch_up;
    g_applied++;
    return 1;
}

// A client stopped and started again numbers its events from 1 again; the first must arrive.
static void test_events_after_restart(void)
{
    static TestNet t;
    CoopWorldEvent ev = { 1, 0.5f, COOP_EVENT_DOOR, 0, 0 };
    CHECK(net_start(&t) == 0);
    coop_relay_set_apply(&t.host, count_apply);
    unsigned int ip = t.a.host_addr.ip;
    unsigned short port = t.a.host_addr.port;
    unsigned int now = 1000;
    for (int round = 1; round <= 2; round++) {
        g_applied = 0;
        coop_relay_join(&t.a);
        for (int i = 0; i < 5; i++, now += 10) { pump_host(&t, 1, now); pump_client(&t.a, 1, now); }
        CHECK(t.a.slot > 0);
        for (int n = 0; n < round; n++) { ev.id = 1 + n; CHECK(coop_relay_send_event(&t.a, &ev) == 0); }
        for (int i = 0; i < 5; i++, now += 10) { pump_client(&t.a, 1, now); pump_host(&t, 1, now); }
        CHECK(g_applied == round);
        coop_relay_stop(&t.a);
        CHECK(coop_relay_client_start(&t.a, ip, port) == 0);
    }
    net_stop(&t);
}

static void test_leave_is_passed_on(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    coop_relay_join(&t.a);
    pump_host(&t, 3, 1000);
    coop_relay_join(&t.b);
    pump_host(&t, 3, 1010);
    pump_client(&t.a, 3, 1010);
    pump_client(&t.b, 3, 1010);
    const int left = t.a.slot;
    CHECK(left > 0 && t.b.slot > 0);
    recorder_init(&t.rb);
    coop_relay_stop(&t.a);
    pump_host(&t, 3, 1020);
    pump_client(&t.b, 3, 1020);
    CHECK(t.rb.count == 1 && ((const CoopPacketHeader*)t.rb.data[0])->type == COOP_PKT_LEAVE);
    CHECK(((const CoopLeave*)t.rb.data[0])->slot == left);
    CHECK(coop_relay_player_count(&t.host) == 1);
    net_stop(&t);
}

// Acks that are not for this connection, or for more than was sent, must not make the host skip events.
static void test_wrong_acks(void)
{
    static TestNet t;
    CHECK(net_start(&t) == 0);
    coop_relay_set_apply(&t.a, count_apply);
    coop_relay_join(&t.a);
    pump_host(&t, 3, 1000);
    pump_client(&t.a, 3, 1000);
    CHECK(t.a.slot == 1);
    CoopEventAck ack;
    memset(&ack, 0, sizeof(ack));
    ack.hdr.magic = COOP_MAGIC;
    ack.hdr.version = COOP_PROTO_VERSION;
    ack.hdr.type = COOP_PKT_EVENT_ACK;
    ack.stream = t.a.peers[COOP_HOST_SLOT].stream;
    ack.order = 1000;
    coop_net_send(t.a.sock, &ack, (int)sizeof(ack), &t.a.host_addr); // nothing has been sent yet
    pump_host(&t, 3, 1010);

    g_applied = 0;
    CoopWorldEvent ev = { 1, 0.5f, COOP_EVENT_DOOR, 0, 0 };
    CHECK(coop_relay_send_event(&t.host, &ev) == 0);
    pump_host(&t, 1, 1020);
    unsigned char lost[COOP_PACKET_MAX];
    CoopNetAddress from;
    Sleep(2);
    int n = 0;
    while (coop_net_recv(t.a.sock, lost, sizeof(lost), &from) != COOP_NET_EMPTY) n++; // lost on the way
    CHECK(n > 0);
    ack.stream--; // the connection before this one
    ack.order = 1;
    coop_net_send(t.a.sock, &ack, (int)sizeof(ack), &t.a.host_addr);
    pump_host(&t, 3, 1030);
    pump_host(&t, 3, 1200);
    pump_client(&t.a, 3, 1200);
    CHECK(g_applied == 1);
    net_stop(&t);
}

// The client's own game stood still for longer than the timeout; the host was there all along.
static void test_client_hitch(void)
{
    static TestNet t;
    CoopPlayerState st;
    CHECK(net_start(&t) == 0);
    coop_relay_join(&t.a);
    pump_host(&t, 3, 1000);
    pump_client(&t.a, 3, 1000);
    CHECK(t.a.slot == 1);
    fill_state(&st, 0, 1.0f);
    // The queue starts with a pump's worth of something that is not from the host.
    unsigned long long raw = coop_net_open(LOOPBACK_IP, 0);
    CoopNetAddress to = { LOOPBACK_IP, 0 };
    CHECK(coop_net_local_port(t.a.sock, &to.port) == 0);
    for (int i = 0; i < COOP_RELAY_MAX_PACKETS_PER_PUMP; i++) coop_net_send(raw, "x", 1, &to);
    coop_relay_send_state(&t.host, &st);
    Sleep(5);
    coop_relay_pump(&t.a, 1000 + COOP_RELAY_TIMEOUT_MS + 1000);
    CHECK(t.a.slot == 1);
    coop_relay_pump(&t.a, 1000 + COOP_RELAY_TIMEOUT_MS + 1000);
    CHECK(t.a.slot == 1);
    coop_net_close(raw);
    net_stop(&t);
}

static void test_session_full(void)
{
    static TestNet t;
    static CoopRelay extra[COOP_MAX_PLAYERS];
    CHECK(net_start(&t) == 0);
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        coop_relay_init(&extra[i], 0);
        CHECK(coop_relay_client_start(&extra[i], LOOPBACK_IP, t.host_port) == 0);
        CHECK(coop_relay_join(&extra[i]) == 0);
        pump_host(&t, 2, 1000);
        pump_client(&extra[i], 2, 1000);
        CHECK(extra[i].slot == (i < COOP_MAX_PLAYERS - 1 ? i + 1 : -1));
        CHECK(extra[i].answer == (i == COOP_MAX_PLAYERS - 1 ? COOP_JOIN_FULL : COOP_JOIN_OK));
    }
    CHECK(coop_relay_player_count(&t.host) == COOP_MAX_PLAYERS - 1);
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) coop_relay_stop(&extra[i]);
    net_stop(&t);
}

// ================= 7. who may send what =================

static void test_authority(void)
{
    static TestNet t;
    static Recorder rh;
    CHECK(net_start(&t) == 0);
    recorder_init(&rh);
    coop_relay_join(&t.a);
    coop_relay_join(&t.b);
    pump_host(&t, 3, 1000);
    pump_client(&t.b, 3, 1000);
    coop_relay_set_sink(&t.host, recorder_sink, &rh);

    // A forges enemy state: dropped. (World events: coop_events_test.c.)
    CoopEnemyPacket en;
    memset(&en, 0, sizeof(en));
    en.hdr.magic = COOP_MAGIC;
    en.hdr.version = COOP_PROTO_VERSION;
    en.hdr.type = COOP_PKT_ENEMY_STATE;
    en.parts = 1;
    const int en_len = coop_enemy_packet_size(0);
    CHECK(coop_packet_validate(&en, en_len));
    CHECK(coop_net_send(t.a.sock, &en, en_len, &t.a.host_addr) == en_len);
    pump_host(&t, 3, 1010);
    pump_client(&t.b, 3, 1010);
    CHECK(t.host.stats.rx_invalid == 1);
    CHECK(rh.count == 0 && t.rb.count == 0);

    // A stranger writes straight to B: ignored.
    unsigned long long raw = coop_net_open(LOOPBACK_IP, 0);
    CoopNetAddress to = { LOOPBACK_IP, 0 };
    CHECK(coop_net_local_port(t.b.sock, &to.port) == 0);
    CoopPlayerState st;
    fill_state(&st, 0, 1.0f);
    coop_net_send(raw, &st, (int)sizeof(st), &to);
    pump_client(&t.b, 3, 1030);
    CHECK(t.rb.count == 0);
    CHECK(t.b.stats.rx_unknown == 1);
    coop_net_close(raw);
    net_stop(&t);
}

// ================= 8. relay feeding interpolation =================

static void interp_sink(void* user, const void* packet, int packet_len,
                        const CoopNetAddress* from, int slot)
{
    (void)packet_len; (void)from; (void)slot;
    if (((const CoopPacketHeader*)packet)->type == COOP_PKT_PLAYER_STATE)
        coop_interp_push((CoopInterp*)user, (const CoopPlayerState*)packet, 2000);
}

static void test_late_joiner_sees_motion(void)
{
    static TestNet t;
    static CoopInterp it;
    CoopPlayerState st;
    CHECK(net_start(&t) == 0);
    coop_interp_init(&it, 0);

    // The host has sent far more packets than A, so its own counter is ahead.
    fill_state(&st, 0, 500.0f);
    for (int i = 0; i < 100; i++) CHECK(coop_relay_send_state(&t.host, &st) == 0); // nobody yet: fine
    coop_relay_join(&t.a);
    st.pos[0] = 10.0f;
    coop_relay_send_state(&t.a, &st);
    pump_host(&t, 3, 1000);

    coop_relay_set_sink(&t.b, interp_sink, &it);
    coop_relay_join(&t.b);
    pump_host(&t, 3, 1010);
    st.pos[0] = 20.0f;
    coop_relay_send_state(&t.a, &st); // live state after the snapshot
    pump_host(&t, 3, 1020);
    pump_client(&t.b, 3, 1030);

    CoopPlayerState out;
    CHECK(coop_interp_sample(&it, 1, 2000, &out) == 1 && out.pos[0] == 20.0f);
    // The host is a player too, in its own slot.
    CHECK(coop_interp_sample(&it, COOP_HOST_SLOT, 2000, &out) == 1 && out.pos[0] == 500.0f);
    net_stop(&t);
}

// ================= 9. a host hitch does not drop live players =================

static void test_hitch_and_restart(void)
{
    static TestNet t;
    CoopPlayerState st;
    CHECK(net_start(&t) == 0);
    coop_relay_join(&t.a);
    coop_relay_join(&t.b);
    pump_host(&t, 3, 1000);

    // Six seconds without a pump; B's packet waits behind more than one pump's worth of A's.
    fill_state(&st, 0, 1.0f);
    for (int i = 0; i < COOP_RELAY_MAX_PACKETS_PER_PUMP + 5; i++) coop_relay_send_state(&t.a, &st);
    coop_relay_send_state(&t.b, &st);
    pump_host(&t, 3, 7000);
    CHECK(coop_relay_player_count(&t.host) == 2);
    CHECK(t.host.stats.expired == 0);

    CHECK(coop_relay_host_start(&t.host, LOOPBACK_IP, 0) == -1); // already running
    coop_relay_stop(&t.host);
    CHECK(coop_relay_host_start(&t.host, LOOPBACK_IP, 0) == 0);
    CHECK(coop_relay_player_count(&t.host) == 0);
    net_stop(&t);
}

// The host's game loads for 3 s with seven friends playing on: a third of a second later (30 frames
// a second) it must see where they are now, not where they were.
static void test_full_backlog(void)
{
    static TestNet t;
    static CoopRelay friends[COOP_MAX_PLAYERS];
    CoopPlayerState st;
    CHECK(net_start(&t) == 0);
    for (int i = 1; i < COOP_MAX_PLAYERS; i++) {
        coop_relay_init(&friends[i], 0);
        CHECK(coop_relay_client_start(&friends[i], LOOPBACK_IP, t.host_port) == 0);
        CHECK(coop_relay_join(&friends[i]) == 0);
        pump_host(&t, 2, 1000);
    }
    CHECK(coop_relay_player_count(&t.host) == COOP_MAX_PLAYERS - 1);
    for (int n = 1; n <= 3 * COOP_TICK_RATE; n++) {
        fill_state(&st, 0, (float)n);
        for (int i = 1; i < COOP_MAX_PLAYERS; i++) coop_relay_send_state(&friends[i], &st);
    }
    pump_host(&t, 10, 4000);
    for (int i = 1; i < COOP_MAX_PLAYERS; i++) {
        CHECK(t.host.session.players[i].state.pos[0] == (float)(3 * COOP_TICK_RATE));
        coop_relay_stop(&friends[i]);
    }
    net_stop(&t);
}

void test_entry(void)
{
    CHECK(coop_net_init() == 0);
    RUN(test_join_relay_snapshot);
    RUN(test_host_assigns_slots);
    RUN(test_unknown_sender_ignored);
    RUN(test_malformed_packets);
    RUN(test_expiry);
    RUN(test_join_ack_and_recovery);
    RUN(test_only_acks_lost);
    RUN(test_old_join_answer);
    RUN(test_events_after_restart);
    RUN(test_leave_is_passed_on);
    RUN(test_wrong_acks);
    RUN(test_client_hitch);
    RUN(test_session_full);
    RUN(test_authority);
    RUN(test_late_joiner_sees_motion);
    RUN(test_hitch_and_restart);
    RUN(test_full_backlog);
    coop_net_shutdown();
    finish("outlast-2 coop relay tests");
}

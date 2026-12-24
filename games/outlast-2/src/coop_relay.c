#include "coop_relay.h"

static void default_header(CoopRelay* r, CoopPacketHeader* hdr, unsigned char type)
{
    hdr->magic = COOP_MAGIC;
    hdr->version = COOP_PROTO_VERSION;
    hdr->type = type;
    hdr->seq = r->seq++;
}

void coop_relay_init(CoopRelay* r, int is_host)
{
    r->is_host = is_host;
    r->started = 0;
    r->sock = COOP_NET_INVALID_SOCKET;
    r->host_addr.ip = 0;
    r->host_addr.port = 0;
    r->seq = 1;
    r->now_ms = 0;
    r->joining = 0;
    r->slot = -1;
    r->full = 0;
    r->last_join_ms = 0;
    r->last_ack_ms = 0;
    r->stats.rx_packets = 0;
    r->stats.rx_errors = 0;
    r->stats.rx_invalid = 0;
    r->stats.rx_unknown = 0;
    r->stats.rx_full = 0;
    r->stats.tx_relay = 0;
    r->stats.tx_snapshot = 0;
    r->stats.expired = 0;
    r->sink = 0;
    r->sink_user = 0;
    coop_session_init(&r->session);
}

int coop_relay_host_start(CoopRelay* r, unsigned int bind_ip, unsigned short bind_port)
{
    if (!r->is_host || r->started) return -1;
    r->sock = coop_net_open(bind_ip, bind_port);
    if (r->sock == COOP_NET_INVALID_SOCKET)
        return -1;
    r->started = 1;
    return 0;
}

int coop_relay_client_start(CoopRelay* r, unsigned int host_ip, unsigned short host_port)
{
    if (r->is_host || r->started) return -1;
    // A host on this PC is reached without opening a port to the network.
    r->sock = coop_net_open((host_ip & 0xFF) == 127 ? host_ip : 0, 0);
    if (r->sock == COOP_NET_INVALID_SOCKET)
        return -1;
    r->host_addr.ip = host_ip;
    r->host_addr.port = host_port;
    r->started = 1;
    return 0;
}

void coop_relay_stop(CoopRelay* r)
{
    if (r->started) {
        coop_net_close(r->sock);
        r->sock = COOP_NET_INVALID_SOCKET;
        r->started = 0;
        r->joining = 0;
        r->slot = -1;
        r->full = 0;
        coop_session_init(&r->session);
    }
}

void coop_relay_set_sink(CoopRelay* r, CoopRelaySink sink, void* user)
{
    r->sink = sink;
    r->sink_user = user;
}

static int send_to(CoopRelay* r, const void* data, int len, const CoopNetAddress* to)
{
    return coop_net_send(r->sock, data, len, to) == len ? 0 : -1;
}

static int send_join(CoopRelay* r)
{
    CoopPacketHeader hdr;
    default_header(r, &hdr, COOP_PKT_JOIN);
    r->last_join_ms = r->now_ms;
    return send_to(r, &hdr, (int)sizeof(hdr), &r->host_addr);
}

int coop_relay_join(CoopRelay* r)
{
    if (r->is_host || !r->started) return -1;
    r->joining = 1;
    return send_join(r);
}

// Host: send one packet to every client except the sender. Returns 0, or -1 if any failed.
static int relay_to_others(CoopRelay* r, int sender_slot, const void* data, int len)
{
    CoopNetAddress targets[COOP_MAX_PLAYERS];
    int n = coop_session_relay_targets(&r->session, sender_slot, targets, COOP_MAX_PLAYERS);
    int result = 0;
    for (int i = 0; i < n; i++) {
        if (send_to(r, data, len, &targets[i]) == 0)
            r->stats.tx_relay++;
        else
            result = -1;
    }
    return result;
}

// Host: send the last known state of every other player to a joining address. The original
// seq is kept: a fresh one would make the live states that follow look old.
static void send_snapshot(CoopRelay* r, int joiner_slot, const CoopNetAddress* to)
{
    CoopPlayerState states[COOP_MAX_PLAYERS];
    int n = coop_session_snapshot(&r->session, joiner_slot, states, COOP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) {
        if (send_to(r, &states[i], (int)sizeof(states[i]), to) == 0)
            r->stats.tx_snapshot++;
    }
}

static void handle_join(CoopRelay* r, const void* data, int len, const CoopNetAddress* from, int slot)
{
    int is_new = slot < 0;
    CoopJoinAck ack;
    if (is_new) slot = coop_session_add(&r->session, from);

    default_header(r, &ack.hdr, COOP_PKT_JOIN_ACK);
    ack.slot = slot < 0 ? COOP_SLOT_NONE : (unsigned char)slot;
    ack.reserved[0] = ack.reserved[1] = ack.reserved[2] = 0;
    send_to(r, &ack, (int)sizeof(ack), from);

    if (slot < 0) {
        r->stats.rx_full++;
        return;
    }
    coop_session_touch(&r->session, slot, r->now_ms);
    if (is_new) {
        send_snapshot(r, slot, from);
        if (r->sink)
            r->sink(r->sink_user, data, len, from, slot);
    }
}

static void handle_host_packet(CoopRelay* r, const void* data, int len,
                               const CoopNetAddress* from)
{
    const CoopPacketHeader* hdr = (const CoopPacketHeader*)data;
    int slot = coop_session_find(&r->session, from);

    if (hdr->type == COOP_PKT_JOIN) {
        handle_join(r, data, len, from, slot);
        return;
    }

    // Everything else must come from a player that has joined.
    if (slot < 0) {
        r->stats.rx_unknown++;
        return;
    }
    coop_session_touch(&r->session, slot, r->now_ms);

    switch (hdr->type) {
    case COOP_PKT_PLAYER_STATE: {
        // The host owns slot assignment: never trust the sender's own slot byte.
        CoopPlayerState fixed = *(const CoopPlayerState*)data;
        fixed.slot = (unsigned char)slot;
        if (coop_session_update_state(&r->session, slot, &fixed) != 0)
            return; // reordered: a newer state was already relayed
        relay_to_others(r, slot, &fixed, (int)sizeof(fixed));
        if (r->sink)
            r->sink(r->sink_user, &fixed, (int)sizeof(fixed), from, slot);
        return;
    }
    case COOP_PKT_WORLD_EVENT:
    case COOP_PKT_LEVEL_BARRIER:
        if (r->sink)
            r->sink(r->sink_user, data, len, from, slot);
        return;
    default:
        r->stats.rx_invalid++; // host-only type
    }
}

static void handle_client_packet(CoopRelay* r, const void* data, int len,
                                 const CoopNetAddress* from)
{
    if (!coop_net_same_addr(from, &r->host_addr)) {
        r->stats.rx_unknown++;
        return;
    }
    if (((const CoopPacketHeader*)data)->type == COOP_PKT_JOIN_ACK) {
        unsigned char slot = ((const CoopJoinAck*)data)->slot;
        r->full = slot == COOP_SLOT_NONE;
        r->slot = slot > COOP_HOST_SLOT && slot < COOP_MAX_PLAYERS ? slot : -1;
        r->last_ack_ms = r->now_ms;
        return;
    }
    if (r->sink)
        r->sink(r->sink_user, data, len, from, -1);
}

int coop_relay_pump(CoopRelay* r, unsigned int now_ms)
{
    if (!r->started) return 0;

    r->now_ms = now_ms;
    int processed = 0;
    int drained = 0;

    while (processed < COOP_RELAY_MAX_PACKETS_PER_PUMP) {
        unsigned char buf[128];
        CoopNetAddress from;
        int n = coop_net_recv(r->sock, buf, (int)sizeof(buf), &from);
        if (n == COOP_NET_EMPTY) {
            drained = 1;
            break;
        }
        processed++;
        if (n == COOP_NET_SKIPPED) {
            r->stats.rx_errors++;
            continue;
        }
        r->stats.rx_packets++;

        if (!coop_packet_validate(buf, n))
            r->stats.rx_invalid++;
        else if (r->is_host)
            handle_host_packet(r, buf, n, &from);
        else
            handle_client_packet(r, buf, n, &from);
    }

    // Only judge silence once the queue is empty: after a long level load the packets that
    // prove a player is alive may still be waiting.
    if (r->is_host) {
        if (drained)
            r->stats.expired += (unsigned int)coop_session_expire(&r->session, now_ms, COOP_RELAY_TIMEOUT_MS);
    } else {
        if (drained && r->slot >= 0 && now_ms - r->last_ack_ms >= COOP_RELAY_TIMEOUT_MS)
            r->slot = -1; // host gone
        if (r->joining && now_ms - r->last_join_ms >= COOP_RELAY_JOIN_INTERVAL_MS)
            send_join(r);
    }

    return processed;
}

int coop_relay_send_state(CoopRelay* r, const CoopPlayerState* state)
{
    if (!r->started || !state) return -1;

    CoopPlayerState pkt = *state;
    default_header(r, &pkt.hdr, COOP_PKT_PLAYER_STATE);
    if (!r->is_host)
        return send_to(r, &pkt, (int)sizeof(pkt), &r->host_addr);

    pkt.slot = COOP_HOST_SLOT;
    coop_session_update_state(&r->session, COOP_HOST_SLOT, &pkt); // for late joiners
    return relay_to_others(r, COOP_HOST_SLOT, &pkt, (int)sizeof(pkt));
}

int coop_relay_send_event(CoopRelay* r, const CoopWorldEvent* ev)
{
    if (!r->started || !ev) return -1;

    CoopWorldEvent pkt = *ev;
    default_header(r, &pkt.hdr, COOP_PKT_WORLD_EVENT);
    if (!r->is_host)
        return send_to(r, &pkt, (int)sizeof(pkt), &r->host_addr);
    return relay_to_others(r, COOP_HOST_SLOT, &pkt, (int)sizeof(pkt));
}

int coop_relay_player_count(const CoopRelay* r)
{
    if (!r->is_host) return 0;
    return coop_session_count(&r->session);
}

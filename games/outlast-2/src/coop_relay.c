#include "coop_relay.h"

static const CoopFeedPeer kNoPeer;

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
    r->answer = COOP_JOIN_OK;
    r->last_join_ms = 0;
    r->last_heard_ms = 0;
    r->has_password = 0;
    memset(r->key, 0, sizeof(r->key));
    memset(r->challenge, 0, sizeof(r->challenge));
    r->nonce = 0;
    r->acked_join_seq = r->sent_join_seq = 0;
    r->host_clock = 0;
    r->clock_rtt = 0;
    r->peers[COOP_HOST_SLOT] = r->msg_peers[COOP_HOST_SLOT] = kNoPeer;
    coop_feed_init(&r->feed);
    coop_feed_init(&r->msg_feed);
    r->stats.rx_packets = 0;
    r->stats.rx_errors = 0;
    r->stats.rx_invalid = 0;
    r->stats.rx_unknown = 0;
    r->stats.rx_full = 0;
    r->stats.rx_version = 0;
    r->stats.tx_relay = 0;
    r->stats.tx_snapshot = 0;
    r->stats.expired = 0;
    r->apply = 0;
    r->message = 0;
    r->sink = 0;
    r->sink_user = 0;
    coop_session_init(&r->session);
}

int coop_relay_set_password(CoopRelay* r, const char* password)
{
    r->has_password = password[0] != '\0';
    return coop_auth_key(password, r->key);
}

int coop_relay_host_start(CoopRelay* r, unsigned int bind_ip, unsigned short bind_port)
{
    if (!r->is_host || r->started || coop_auth_random(r->secret, sizeof(r->secret)) != 0 ||
        coop_auth_random(&r->next_stream, sizeof(r->next_stream)) != 0) return -1; // not the last session's ids
    r->sock = coop_net_open(bind_ip, bind_port);
    if (r->sock == COOP_NET_INVALID_SOCKET)
        return -1;
    r->started = 1;
    return 0;
}

int coop_relay_client_start(CoopRelay* r, unsigned int host_ip, unsigned short host_port)
{
    if (r->is_host || r->started || coop_auth_random(&r->nonce, sizeof(r->nonce)) != 0) return -1;
    // A host on this PC is reached without opening a port to the network.
    r->sock = coop_net_open((host_ip & 0xFF) == 127 ? host_ip : 0, 0);
    if (r->sock == COOP_NET_INVALID_SOCKET)
        return -1;
    r->host_addr.ip = host_ip;
    r->host_addr.port = host_port;
    r->started = 1;
    return 0;
}

void coop_relay_set_sink(CoopRelay* r, CoopRelaySink sink, void* user)
{
    r->sink = sink;
    r->sink_user = user;
}

void coop_relay_set_apply(CoopRelay* r, CoopRelayApply apply)
{
    r->apply = apply;
}

void coop_relay_set_message(CoopRelay* r, CoopRelayMessage message)
{
    r->message = message;
}

static int send_to(CoopRelay* r, const void* data, int len, const CoopNetAddress* to)
{
    return coop_net_send(r->sock, data, len, to) == len ? 0 : -1;
}

static int make_proof(const CoopRelay* r, const unsigned char challenge[COOP_PROOF_SIZE], unsigned int nonce,
                      unsigned char proof[COOP_PROOF_SIZE])
{
    unsigned char text[COOP_PROOF_SIZE + 4];
    memcpy(text, challenge, COOP_PROOF_SIZE);
    memcpy(text + COOP_PROOF_SIZE, &nonce, 4);
    return coop_auth_mac(r->key, text, sizeof(text), proof);
}

// Without an early exit, so the time taken says nothing about how much was right.
static int same_proof(const unsigned char* a, const unsigned char* b)
{
    unsigned char diff = 0;
    for (int i = 0; i < COOP_PROOF_SIZE; i++) diff |= a[i] ^ b[i];
    return diff == 0;
}

static int send_join(CoopRelay* r)
{
    CoopJoin join;
    default_header(r, &join.hdr, COOP_PKT_JOIN);
    r->sent_join_seq = join.hdr.seq;
    join.nonce = r->nonce;
    memcpy(join.challenge, r->challenge, sizeof(join.challenge));
    if (make_proof(r, r->challenge, r->nonce, join.proof) != 0) return -1;
    r->last_join_ms = r->now_ms;
    return send_to(r, &join, (int)sizeof(join), &r->host_addr);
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

static void make_leave(CoopRelay* r, CoopLeave* leave, int slot)
{
    default_header(r, &leave->hdr, COOP_PKT_LEAVE);
    leave->slot = (unsigned char)slot;
    leave->reserved[0] = leave->reserved[1] = leave->reserved[2] = 0;
}

// One LEAVE is enough: if it is lost, silence does the same a little later.
void coop_relay_stop(CoopRelay* r)
{
    if (r->started) {
        CoopLeave leave;
        make_leave(r, &leave, r->is_host ? COOP_HOST_SLOT : 0); // the host knows a client's slot
        if (r->is_host) relay_to_others(r, COOP_HOST_SLOT, &leave, (int)sizeof(leave));
        else if (r->slot >= 0) send_to(r, &leave, (int)sizeof(leave), &r->host_addr);
        coop_net_close(r->sock);
        r->sock = COOP_NET_INVALID_SOCKET;
        r->started = 0;
        r->joining = 0;
        r->slot = -1;
        r->answer = COOP_JOIN_OK;
        memset(r->challenge, 0, sizeof(r->challenge));
        r->peers[COOP_HOST_SLOT] = r->msg_peers[COOP_HOST_SLOT] = kNoPeer;
        r->acked_join_seq = 0;
        coop_session_init(&r->session);
        coop_feed_init(&r->feed);
        coop_feed_init(&r->msg_feed);
    }
}

// Host: send the last known state of every other player to a joining address. The original
// seq is kept: a fresh one would make the live states that follow look old.
static void send_snapshot(CoopRelay* r, int joiner_slot, const CoopNetAddress* to)
{
    CoopPlayerState states[COOP_MAX_PLAYERS];
    int n = coop_session_snapshot(&r->session, joiner_slot, r->now_ms, states, COOP_MAX_PLAYERS);
    for (int i = 0; i < n; i++) {
        if (send_to(r, &states[i], (int)sizeof(states[i]), to) == 0)
            r->stats.tx_snapshot++;
    }
}

// Host: is this JOIN allowed? If not, what the client should do. The challenge depends only on
// the address and this session, so unanswered JOINs cost the host no memory.
static int check_password(CoopRelay* r, const CoopJoin* join, const CoopNetAddress* from,
                          unsigned char challenge[COOP_PROOF_SIZE])
{
    unsigned char want[COOP_PROOF_SIZE];
    unsigned int address[2] = { from->ip, from->port };
    if (!r->has_password) return COOP_JOIN_OK;
    if (coop_auth_mac(r->secret, address, sizeof(address), challenge) != 0 ||
        !same_proof(join->challenge, challenge)) return COOP_JOIN_PROVE;
    return make_proof(r, challenge, join->nonce, want) == 0 && same_proof(join->proof, want)
           ? COOP_JOIN_OK : COOP_JOIN_WRONG_PASSWORD;
}

static void handle_join(CoopRelay* r, const CoopJoin* join, const CoopNetAddress* from, int slot)
{
    CoopJoinAck ack;
    int is_new = 0;
    memset(&ack, 0, sizeof(ack));
    ack.join_seq = join->hdr.seq;
    ack.now_ms = r->now_ms;
    ack.slot = COOP_SLOT_NONE;
    ack.answer = (unsigned char)check_password(r, join, from, ack.challenge);
    if (ack.answer == COOP_JOIN_OK) {
        if (slot >= 0 && r->peer_nonce[slot] != join->nonce) {
            coop_session_remove(&r->session, slot); // restarted on the same port
            slot = -1;
        }
        is_new = slot < 0;
        if (is_new) slot = coop_session_add(&r->session, from);
        if (slot < 0) {
            ack.answer = COOP_JOIN_FULL;
            r->stats.rx_full++;
        } else {
            CoopFeedPeer* p = &r->peers[slot];
            if (is_new) {
                *p = r->msg_peers[slot] = kNoPeer;
                r->next_stream++;
                p->stream = r->next_stream ? r->next_stream : ++r->next_stream;
                p->catch_up_to = r->feed.head;
                r->msg_peers[slot].stream = p->stream;
                r->msg_peers[slot].pos = r->msg_feed.head; // no old messages
                r->peer_nonce[slot] = join->nonce;
                coop_feed_new_player(&r->feed, slot);
            }
            ack.slot = (unsigned char)slot;
            ack.stream = p->stream;
            coop_session_touch(&r->session, slot, r->now_ms);
        }
    }
    default_header(r, &ack.hdr, COOP_PKT_JOIN_ACK);
    send_to(r, &ack, (int)sizeof(ack), from);
    if (ack.answer != COOP_JOIN_OK || !is_new) return;
    send_snapshot(r, slot, from);
    if (r->sink)
        r->sink(r->sink_user, join, (int)sizeof(*join), from, slot);
}

// ================= world events and messages =================

static void handle_event(CoopRelay* r, CoopFeedPeer* p, int slot, const CoopEventPacket* pkt)
{
    if (pkt->stream != p->stream) return;
    p->ack_due = 1; // also for a repeat: our last ack may be lost
    for (unsigned int i = 0; i < pkt->count; i++) {
        const CoopEventEntry* e = &pkt->entry[i];
        if (e->order <= p->applied) continue;
        if (r->is_host) { // its own game gets it from the feed, see apply_own
            p->applied = e->order;
            if (e->ev.kind == COOP_EVENT_REVIVE && e->ev.id != (unsigned int)slot) continue; // players speak only for themselves
            if (coop_feed_accepts(&r->feed, &e->ev, e->seen)) coop_feed_add(&r->feed, &e->ev, (unsigned char)slot, e->seen);
            continue;
        }
        if (r->apply && !r->apply(r->sink_user, &e->ev, e->catch_up)) return; // it will be resent
        p->applied = e->order;
    }
}

// Host: gives its own game the clients' changes.
static void apply_own(CoopRelay* r)
{
    CoopFeedPeer* p = &r->peers[COOP_HOST_SLOT];
    const CoopFeedEntry* e;
    int catch_up;
    if (p->pos < p->catch_up_to && r->now_ms - p->last_send_ms < COOP_RELAY_RESEND_MS) return; // refused just now
    coop_feed_update_peer(&r->feed, p);
    for (unsigned int at = p->pos; (e = coop_feed_next(&r->feed, p, COOP_HOST_SLOT, &at, &catch_up)) != 0; p->pos = at) {
        if (!r->apply || r->apply(r->sink_user, &e->ev, catch_up)) continue;
        p->catch_up_to = r->feed.head; // later the current state is enough
        p->last_send_ms = r->now_ms;
        return;
    }
    p->pos = r->feed.head;
}

static void handle_message(CoopRelay* r, CoopFeedPeer* p, const CoopEventPacket* pkt)
{
    if (pkt->stream != p->stream) return;
    p->ack_due = 1;
    for (unsigned int i = 0; i < pkt->count; i++) {
        if (pkt->entry[i].order <= p->applied) continue;
        p->applied = pkt->entry[i].order;
        if (r->message) r->message(r->sink_user, &pkt->entry[i].msg);
    }
}

static void handle_event_ack(CoopFeedPeer* p, const CoopEventAck* ack)
{
    if (ack->stream != p->stream || ack->order <= p->acked || ack->order > p->sent) return;
    p->acked = ack->order;
    if (p->pos < p->acked) p->pos = p->acked;
}

// Acknowledges what arrived, sends what is new, and repeats what stays unacknowledged.
static void exchange_feed(CoopRelay* r, const CoopFeed* feed, CoopFeedPeer* p, unsigned char type,
                          int slot, const CoopNetAddress* to)
{
    if (p->ack_due) {
        CoopEventAck ack;
        default_header(r, &ack.hdr, type == COOP_PKT_MESSAGE ? COOP_PKT_MESSAGE_ACK : COOP_PKT_EVENT_ACK);
        ack.stream = p->stream;
        ack.order = p->applied;
        send_to(r, &ack, (int)sizeof(ack), to);
        p->ack_due = 0;
    }

    coop_feed_update_peer(feed, p);
    CoopEventPacket pkt;
    unsigned int at = p->pos;
    int catch_up;
    pkt.count = 0;
    while (pkt.count < COOP_EVENTS_PER_PACKET) {
        const CoopFeedEntry* e = coop_feed_next(feed, p, slot, &at, &catch_up);
        if (pkt.count == 0) p->pos = e ? e->order - 1 : at;
        if (!e) break;
        CoopEventEntry* out = &pkt.entry[pkt.count++];
        out->order = e->order;
        out->seen = e->seen;
        out->ev = e->ev;
        out->catch_up = (unsigned char)catch_up;
        out->reserved[0] = out->reserved[1] = out->reserved[2] = 0;
    }
    if (pkt.count == 0) return;
    unsigned int newest = pkt.entry[pkt.count - 1].order;
    if (newest <= p->sent && r->now_ms - p->last_send_ms < COOP_RELAY_RESEND_MS) return;
    default_header(r, &pkt.hdr, type);
    pkt.stream = p->stream;
    send_to(r, &pkt, coop_event_packet_size(pkt.count), to);
    p->last_send_ms = r->now_ms;
    if (p->sent < newest) p->sent = newest;
}

static void exchange_events(CoopRelay* r, int peer, int slot, const CoopNetAddress* to)
{
    exchange_feed(r, &r->feed, &r->peers[peer], COOP_PKT_WORLD_EVENT, slot, to);
    exchange_feed(r, &r->msg_feed, &r->msg_peers[peer], COOP_PKT_MESSAGE, slot, to);
}

static void handle_host_packet(CoopRelay* r, const void* data, int len,
                               const CoopNetAddress* from)
{
    const CoopPacketHeader* hdr = (const CoopPacketHeader*)data;
    int slot = coop_session_find(&r->session, from);

    if (hdr->type == COOP_PKT_JOIN) {
        handle_join(r, (const CoopJoin*)data, from, slot);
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
        if (coop_session_update_state(&r->session, slot, &fixed, r->now_ms) != 0)
            return; // reordered: a newer state was already relayed
        relay_to_others(r, slot, &fixed, (int)sizeof(fixed));
        if (r->sink)
            r->sink(r->sink_user, &fixed, (int)sizeof(fixed), from, slot);
        return;
    }
    case COOP_PKT_WORLD_EVENT:
        handle_event(r, &r->peers[slot], slot, (const CoopEventPacket*)data);
        return;
    case COOP_PKT_EVENT_ACK:
        handle_event_ack(&r->peers[slot], (const CoopEventAck*)data);
        return;
    case COOP_PKT_MESSAGE_ACK:
        handle_event_ack(&r->msg_peers[slot], (const CoopEventAck*)data);
        return;
    case COOP_PKT_LEAVE: {
        CoopLeave leave;
        make_leave(r, &leave, slot);
        coop_session_remove(&r->session, slot);
        relay_to_others(r, slot, &leave, (int)sizeof(leave));
        if (r->sink)
            r->sink(r->sink_user, &leave, (int)sizeof(leave), from, slot);
        return;
    }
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
    if (r->slot >= 0) r->last_heard_ms = r->now_ms; // it only writes to players it knows
    CoopFeedPeer* host = &r->peers[COOP_HOST_SLOT];
    switch (((const CoopPacketHeader*)data)->type) {
    case COOP_PKT_JOIN_ACK: {
        const CoopJoinAck* ack = (const CoopJoinAck*)data;
        if ((int)(ack->join_seq - r->acked_join_seq) <= 0) return; // an older answer, late
        r->acked_join_seq = ack->join_seq;
        r->slot = ack->slot > COOP_HOST_SLOT && ack->slot < COOP_MAX_PLAYERS ? ack->slot : -1;
        r->last_heard_ms = r->now_ms;
        if (ack->answer == COOP_JOIN_PROVE) { // not an outcome yet: r->answer stays
            memcpy(r->challenge, ack->challenge, sizeof(r->challenge));
            send_join(r);
            return;
        }
        r->answer = ack->answer;
        const int is_new = ack->stream != host->stream;
        const unsigned int rtt = r->now_ms - r->last_join_ms;
        r->clock_rtt++; // clocks drift: an old measurement counts less and less
        if (ack->join_seq == r->sent_join_seq && (is_new || rtt <= r->clock_rtt)) {
            r->clock_rtt = rtt;
            r->host_clock = ack->now_ms + rtt / 2 - r->now_ms;
        }
        if (r->slot >= 0 && is_new) {
            // First connection, or the host had forgotten us. Our undelivered events go out
            // again in the new stream; one whose ack was lost can then arrive twice.
            host->stream = ack->stream;
            host->acked = host->sent = host->applied = 0;
            host->ack_due = 0;
            r->msg_peers[COOP_HOST_SLOT] = kNoPeer;
            r->msg_peers[COOP_HOST_SLOT].stream = ack->stream;
            for (int i = 0; i < COOP_FEED_LOG; i++) r->feed.log[i].seen = 0;
            for (int i = 0; i < r->feed.table_count; i++) r->feed.table[i].seen = 0;
        }
        return;
    }
    case COOP_PKT_WORLD_EVENT:
        handle_event(r, host, COOP_HOST_SLOT, (const CoopEventPacket*)data);
        return;
    case COOP_PKT_EVENT_ACK:
        handle_event_ack(host, (const CoopEventAck*)data);
        return;
    case COOP_PKT_MESSAGE:
        handle_message(r, &r->msg_peers[COOP_HOST_SLOT], (const CoopEventPacket*)data);
        return;
    case COOP_PKT_MESSAGE_ACK:
    case COOP_PKT_JOIN:
        r->stats.rx_invalid++;
        return;
    case COOP_PKT_LEAVE:
        if (((const CoopLeave*)data)->slot == COOP_HOST_SLOT) r->slot = -1; // keep asking: it may restart
        break;
    default: // states: late ones from a host that is gone would make the next host's look old
        if (r->slot < 0) return;
    }
    if (r->sink)
        r->sink(r->sink_user, data, len, from, -1);
}

// The host answers a JOIN from another version with a bare header, and a client that gets one
// from its host knows why it cannot join. Every version must keep to this. 1 = that is what it was.
static int handle_other_version(CoopRelay* r, const void* data, int len, const CoopNetAddress* from)
{
    const CoopPacketHeader* hdr = (const CoopPacketHeader*)data;
    if (len < (int)sizeof(*hdr) || hdr->magic != COOP_MAGIC || hdr->version == COOP_PROTO_VERSION) return 0;
    if (r->is_host && hdr->type == COOP_PKT_JOIN) {
        CoopPacketHeader answer;
        default_header(r, &answer, COOP_PKT_JOIN_ACK);
        send_to(r, &answer, (int)sizeof(answer), from);
        r->stats.rx_version++;
        return 1;
    }
    if (!r->is_host && hdr->type == COOP_PKT_JOIN_ACK && r->slot < 0 && coop_net_same_addr(from, &r->host_addr)) {
        r->answer = COOP_JOIN_VERSION;
        return 1;
    }
    return 0;
}

int coop_relay_pump(CoopRelay* r, unsigned int now_ms)
{
    if (!r->started) return 0;

    r->now_ms = now_ms;
    int processed = 0;
    int drained = 0;

    while (processed < COOP_RELAY_MAX_PACKETS_PER_PUMP) {
        unsigned char buf[COOP_PACKET_MAX];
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

        if (handle_other_version(r, buf, n, &from)) continue;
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
        if (drained && r->slot >= 0 && now_ms - r->last_heard_ms >= COOP_RELAY_TIMEOUT_MS)
            r->slot = -1; // host gone
        if (r->joining && now_ms - r->last_join_ms >= COOP_RELAY_JOIN_INTERVAL_MS)
            send_join(r);
    }

    if (r->is_host) {
        apply_own(r);
        for (int i = 0; i < COOP_MAX_PLAYERS; i++)
            if (r->session.players[i].active && i != COOP_HOST_SLOT)
                exchange_events(r, i, i, &r->session.players[i].addr);
    } else if (r->slot >= 0) {
        exchange_events(r, COOP_HOST_SLOT, -1, &r->host_addr);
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
    coop_session_update_state(&r->session, COOP_HOST_SLOT, &pkt, r->now_ms); // for late joiners
    return relay_to_others(r, COOP_HOST_SLOT, &pkt, (int)sizeof(pkt));
}

int coop_relay_send_event(CoopRelay* r, const CoopWorldEvent* ev)
{
    const CoopFeedPeer* host = &r->peers[COOP_HOST_SLOT];
    if (!r->started || !ev || !coop_event_ok(ev)) return -1;
    if (!r->is_host && host->stream == 0) return -1;
    coop_feed_add(&r->feed, ev, COOP_HOST_SLOT, r->is_host ? host->pos : host->applied);
    return 0;
}

int coop_relay_send_message(CoopRelay* r, const CoopMessage* msg)
{
    if (!r->started || !r->is_host || !msg || !coop_message_ok(msg)) return -1;
    if (msg->to != COOP_SLOT_ALL && !r->session.players[msg->to].active) return -1;
    coop_feed_add_message(&r->msg_feed, msg);
    return 0;
}

int coop_relay_send_enemies(CoopRelay* r, unsigned int level, const CoopEnemy* list, int count)
{
    if (!r->started || !r->is_host || count < 0 || count > COOP_ENEMY_MAX) return -1;
    CoopEnemyPacket pkt;
    int result = 0;
    pkt.level = level;
    pkt.reserved = 0;
    pkt.parts = (unsigned char)(count > COOP_ENEMIES_PER_PACKET ? 2 : 1); // 1 for an empty list: it removes the last enemy
    for (pkt.part = 0; pkt.part < pkt.parts; pkt.part++) {
        int first = pkt.part * COOP_ENEMIES_PER_PACKET, left = count - first;
        pkt.count = (unsigned char)(left < COOP_ENEMIES_PER_PACKET ? left : COOP_ENEMIES_PER_PACKET);
        for (int i = 0; i < pkt.count; i++) pkt.enemy[i] = list[first + i];
        default_header(r, &pkt.hdr, COOP_PKT_ENEMY_STATE);
        if (relay_to_others(r, COOP_HOST_SLOT, &pkt, coop_enemy_packet_size(pkt.count)) != 0) result = -1;
    }
    return result;
}

unsigned int coop_relay_host_ms(const CoopRelay* r)
{
    return r->now_ms + r->host_clock;
}

int coop_relay_player_count(const CoopRelay* r)
{
    if (!r->is_host) return 0;
    return coop_session_count(&r->session);
}

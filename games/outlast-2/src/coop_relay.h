#ifndef COOP_RELAY_H
#define COOP_RELAY_H

// Host relay / client pump for the Outlast 2 co-op layer (Phase 3 prep).
// Ties the UDP transport (coop_net) to the session table (coop_session):
//
//   host   : receives packets, validates them, tracks players, relays player state and
//            world events to the other clients, answers JOIN with an ack, brings late joiners
//            up to date, and expires silent players.
//   client : repeats JOIN every second, sends its own state and events, and takes the
//            others' from the host. A lost JOIN, a dropped session or a restarted host
//            therefore repair themselves.
//
// No game code and no CRT. Time is injected into `pump` so behaviour is
// deterministic in tests.

#include "coop_protocol.h"
#include "coop_net.h"
#include "coop_session.h"
#include "coop_events.h"

#define COOP_RELAY_MAX_PACKETS_PER_PUMP 128  // seven clients send about 250 a second: a backlog must go quickly
#define COOP_RELAY_JOIN_INTERVAL_MS     1000
#define COOP_RELAY_RESEND_MS            100  // unacknowledged world events
#define COOP_RELAY_TIMEOUT_MS           5000 // 5 s of silence = gone, in both directions

typedef struct CoopRelayStats {
    unsigned int rx_packets;
    unsigned int rx_errors;     // oversized datagrams and "port closed" notices
    unsigned int rx_invalid;    // malformed, or a type the sender may not send
    unsigned int rx_unknown;    // valid packet from an address that is not in the session
    unsigned int rx_full;       // JOIN rejected, session full
    unsigned int rx_version;    // host: JOINs from another version of the mod
    unsigned int tx_relay;      // packets forwarded to other players
    unsigned int tx_snapshot;   // snapshot packets sent to a joining player
    unsigned int expired;       // players dropped for silence
} CoopRelayStats;

// Called for every accepted PLAYER_STATE, ENEMY_STATE and LEAVE, and for a new player's JOIN, with `slot` being the sender's slot
// (-1 on the client side, where the host owns slot assignment).
typedef void (*CoopRelaySink)(void* user, const void* packet, int packet_len,
                              const CoopNetAddress* from, int slot);

// Called once for every world event from another player, in order. `catch_up` = the current
// state of something that changed while we were away. Return 0 to be asked again later with
// the same event (the game is loading); nothing after it arrives until then.
typedef int (*CoopRelayApply)(void* user, const CoopWorldEvent* ev, int catch_up);

// Client: called once for every message to this player, in order.
typedef void (*CoopRelayMessage)(void* user, const CoopMessage* msg);

typedef struct CoopRelay {
    int              is_host;
    int              started;
    unsigned long long sock;
    CoopNetAddress   host_addr; // client only
    CoopSession      session;   // host only
    unsigned int     seq;       // outgoing sequence counter
    unsigned int     now_ms;    // last pumped time
    int              joining;       // client only: keep sending JOIN
    int              slot;          // client only: slot from the host, -1 = not connected
    int              answer;        // client only: the host's last answer, COOP_JOIN_*
    unsigned int     last_join_ms;  // client only
    unsigned int     last_heard_ms; // client only: any packet from the host
    int              has_password;  // host only: joining needs a proof
    unsigned char    key[COOP_KEY_SIZE];          // from the password
    unsigned char    secret[COOP_KEY_SIZE];       // host only: makes the challenges
    unsigned char    challenge[COOP_PROOF_SIZE];  // client only
    unsigned int     nonce;          // client only
    unsigned int     acked_join_seq; // client only: newest JOIN the host has answered
    unsigned int     sent_join_seq;  // client only: newest JOIN sent
    unsigned int     host_clock;     // client only: add to now_ms for the host's, see coop_relay_host_ms
    unsigned int     clock_rtt;      // client only: round trip of the JOIN that told, a little more every second
    CoopFeed         feed;
    CoopFeedPeer     peers[COOP_MAX_PLAYERS]; // host: by client slot, [COOP_HOST_SLOT] = its own game; client: [COOP_HOST_SLOT] only
    CoopFeed         msg_feed;                     // the same two for messages; the host's feed only
    CoopFeedPeer     msg_peers[COOP_MAX_PLAYERS];
    unsigned int     next_stream;                  // host only
    unsigned int     peer_nonce[COOP_MAX_PLAYERS]; // host only
    CoopRelayStats   stats;
    CoopRelayApply   apply;     // NULL = events are taken and ignored
    CoopRelayMessage message;   // NULL = messages are taken and ignored
    CoopRelaySink    sink;
    void*            sink_user;
} CoopRelay;

void coop_relay_init(CoopRelay* r, int is_host);

// Call before starting. Host: what a client needs to join, "" = anyone. Client: what to
// answer with. Takes a few hundredths of a second. Returns 0, or -1 if Windows' cryptography failed.
int coop_relay_set_password(CoopRelay* r, const char* password);

// Host: bind a UDP socket (ip 0 = every adapter, port 0 = ephemeral). Returns 0 on success.
int coop_relay_host_start(CoopRelay* r, unsigned int bind_ip, unsigned short bind_port);

// Client: bind an ephemeral socket and record where the host is.
// Returns 0 on success.
int coop_relay_client_start(CoopRelay* r, unsigned int host_ip, unsigned short host_port);

// Says goodbye, closes the socket and forgets every player and world event. Can be started
// again afterwards. World events not yet delivered are lost.
void coop_relay_stop(CoopRelay* r);

void coop_relay_set_sink(CoopRelay* r, CoopRelaySink sink, void* user);
void coop_relay_set_apply(CoopRelay* r, CoopRelayApply apply); // gets the sink's user pointer

void coop_relay_set_message(CoopRelay* r, CoopRelayMessage message); // same

// Client: start joining. `pump` repeats the JOIN; r->slot is set once the host answers.
int coop_relay_join(CoopRelay* r);

// Send a player state. Client -> host; host -> all clients. The host ignores states from
// a client it does not know, so check r->slot. Returns 0, or -1 if any send failed.
int coop_relay_send_state(CoopRelay* r, const CoopPlayerState* state);

// Queue a world event for everyone else; `pump` delivers it. Returns 0, or -1 if the event is
// invalid or, on a client, there has been no connection yet. Events made while a lost
// connection is being repaired are kept.
int coop_relay_send_event(CoopRelay* r, const CoopWorldEvent* ev);

// Host: queue a message for one client or all; `pump` delivers it. Returns 0, or -1 if it is
// invalid or that client is not connected.
int coop_relay_send_message(CoopRelay* r, const CoopMessage* msg);

// Host: send the list of all enemies (up to COOP_ENEMY_MAX, each coop_enemy_ok) to every client.
int coop_relay_send_enemies(CoopRelay* r, unsigned int level, const CoopEnemy* list, int count);

// Processes up to COOP_RELAY_MAX_PACKETS_PER_PUMP received packets.
// `now_ms` drives JOIN repeats and expiry.
// Returns the number of packets processed.
int coop_relay_pump(CoopRelay* r, unsigned int now_ms);

// The host's clock now. On a client an estimate, off by half of what the way there and back differ.
unsigned int coop_relay_host_ms(const CoopRelay* r);

// Host: number of connected clients.
int coop_relay_player_count(const CoopRelay* r);

#endif // COOP_RELAY_H

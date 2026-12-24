#ifndef COOP_RELAY_H
#define COOP_RELAY_H

// Host relay / client pump for the Outlast 2 co-op layer (Phase 3 prep).
// Ties the UDP transport (coop_net) to the session table (coop_session):
//
//   host   : receives packets, validates them, tracks players, relays player state to
//            the other clients, answers JOIN with an ack (and a late-join snapshot),
//            and expires silent players. World events from clients go to the host's sink
//            only: the host decides, then sends its own event.
//   client : repeats JOIN every second, sends its own state, and hands every packet from
//            the host to the sink callback. A lost JOIN, a dropped session or a
//            restarted host therefore repair themselves.
//
// No game code and no CRT. Time is injected into `pump` so behaviour is
// deterministic in tests.

#include "coop_protocol.h"
#include "coop_net.h"
#include "coop_session.h"

#define COOP_RELAY_MAX_PACKETS_PER_PUMP 32
#define COOP_RELAY_JOIN_INTERVAL_MS     1000
#define COOP_RELAY_TIMEOUT_MS           5000 // 5 s of silence = gone, in both directions

typedef struct CoopRelayStats {
    unsigned int rx_packets;
    unsigned int rx_errors;     // oversized datagrams and "port closed" notices
    unsigned int rx_invalid;    // malformed, or a type the sender may not send
    unsigned int rx_unknown;    // valid packet from an address that is not in the session
    unsigned int rx_full;       // JOIN rejected, session full
    unsigned int tx_relay;      // packets forwarded to other players
    unsigned int tx_snapshot;   // snapshot packets sent to a joining player
    unsigned int expired;       // players dropped for silence
} CoopRelayStats;

// Called for every accepted packet, with `slot` being the sender's slot
// (-1 on the client side, where the host owns slot assignment).
typedef void (*CoopRelaySink)(void* user, const void* packet, int packet_len,
                              const CoopNetAddress* from, int slot);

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
    int              full;          // client only: the host's last answer was "full"
    unsigned int     last_join_ms;  // client only
    unsigned int     last_ack_ms;   // client only
    CoopRelayStats   stats;
    CoopRelaySink    sink;
    void*            sink_user;
} CoopRelay;

void coop_relay_init(CoopRelay* r, int is_host);

// Host: bind a UDP socket (ip 0 = every adapter, port 0 = ephemeral). Returns 0 on success.
int coop_relay_host_start(CoopRelay* r, unsigned int bind_ip, unsigned short bind_port);

// Client: bind an ephemeral socket and record where the host is.
// Returns 0 on success.
int coop_relay_client_start(CoopRelay* r, unsigned int host_ip, unsigned short host_port);

// Closes the socket and forgets every player. Can be started again afterwards.
void coop_relay_stop(CoopRelay* r);

void coop_relay_set_sink(CoopRelay* r, CoopRelaySink sink, void* user);

// Client: start joining. `pump` repeats the JOIN; r->slot is set once the host answers.
int coop_relay_join(CoopRelay* r);

// Send a player state. Client -> host; host -> all clients. The host ignores states from
// a client it does not know, so check r->slot. Returns 0, or -1 if any send failed.
int coop_relay_send_state(CoopRelay* r, const CoopPlayerState* state);

// Send a world event. Client -> host; host -> all clients. Not resent if lost.
int coop_relay_send_event(CoopRelay* r, const CoopWorldEvent* ev);

// Processes up to COOP_RELAY_MAX_PACKETS_PER_PUMP received packets.
// `now_ms` drives JOIN repeats and expiry.
// Returns the number of packets processed.
int coop_relay_pump(CoopRelay* r, unsigned int now_ms);

// Host: number of connected clients.
int coop_relay_player_count(const CoopRelay* r);

#endif // COOP_RELAY_H

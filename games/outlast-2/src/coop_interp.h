#ifndef COOP_INTERP_H
#define COOP_INTERP_H

// Remote-puppet interpolation for the Outlast 2 co-op layer.
//
// Each remote player's `CoopPlayerState` packets land in a small jitter buffer
// and are played back a fixed delay behind real time, so a late or missing
// packet is hidden by the buffer instead of stuttering the puppet.
//
//   push(state, recv_ms)   -> buffer one snapshot (stale/duplicate seq dropped)
//   sample(slot, now_ms)   -> position/rotation to draw this frame
//
// Behaviour:
//   - playback time = now - delay; snapshots are lerped between the two that
//     bracket it (positions linear, yaw/pitch along the shortest arc);
//   - before the oldest snapshot the oldest is held;
//   - after the newest snapshot the last velocity is extrapolated for at most
//     COOP_INTERP_MAX_EXTRAP_MS, then the puppet stands still (velocity 0, so it does not
//     walk on the spot); it is never carried out of the world;
//   - a player silent for COOP_INTERP_SILENCE_MS is forgotten: its puppet disappears and
//     the next state is accepted whatever its seq (new player in the slot, host restart);
//   - states arriving faster than COOP_INTERP_MIN_GAP_MS replace the newest snapshot, so
//     a fast sender cannot push the playback point out of the buffer;
//   - a jump larger than COOP_INTERP_TELEPORT_DIST between two snapshots snaps
//     to the newer one (streaming load, ladder, scripted move) instead of
//     sliding the puppet across the level.
//
// No game code and no CRT. Time is injected, so behaviour is deterministic.

#include "coop_protocol.h"

#define COOP_INTERP_BUFFER        8     // snapshots kept per remote player
#define COOP_INTERP_DELAY_MS      100   // jitter-buffer playback delay
#define COOP_INTERP_MAX_EXTRAP_MS 150   // stop extrapolating after this
#define COOP_INTERP_MIN_GAP_MS    15    // 8 snapshots must span more than the delay
#define COOP_INTERP_SILENCE_MS    COOP_STATE_STALE_MS // must stay below COOP_RELAY_TIMEOUT_MS
#define COOP_INTERP_TELEPORT_DIST 800.0f // UE3 units (~8 m); larger = teleport

typedef struct CoopInterpSnapshot {
    unsigned int    recv_ms;
    CoopPlayerState state;
    CoopEnemy       enemy; // enemies only: the fields that are not blended
} CoopInterpSnapshot;

typedef struct CoopInterpPlayer {
    int               active;
    int               count;
    unsigned int      last_seq;
    CoopInterpSnapshot buf[COOP_INTERP_BUFFER];
} CoopInterpPlayer;

typedef struct CoopInterp {
    CoopInterpPlayer players[COOP_MAX_PLAYERS];
    unsigned int     delay_ms;
} CoopInterp;

// The host's enemies, by id, played back with the rules above.
typedef struct CoopEnemies {
    CoopInterpPlayer track[COOP_ENEMY_MAX]; // id = buf[0].enemy.id
    int              active;      // a list came
    unsigned int     recv_ms;     // the newest
    unsigned int     level;
    unsigned int     list, parts; // newest list, and which of its parts came (bits)
} CoopEnemies;

void coop_enemies_reset(CoopEnemies* es);

// Buffers one part of a list. Enemies missing from a list whose parts have all come are
// forgotten. Returns 0 when the part belongs to an older list.
int coop_enemies_push(CoopEnemies* es, const CoopEnemyPacket* pkt, unsigned int recv_ms);

// Writes every enemy to draw now into out[COOP_ENEMY_MAX]. Returns how many, or -1 when the host
// has sent no list for this level lately.
int coop_enemies_sample(const CoopEnemies* es, unsigned int level, unsigned int now_ms, CoopEnemy* out);

void coop_interp_init(CoopInterp* it, unsigned int delay_ms);

// Drops every buffered player (level change, session restart).
void coop_interp_reset(CoopInterp* it);

// Buffers one received state for its host-assigned slot.
// Returns 1 when accepted, 0 when rejected (unknown slot, stale seq).
int coop_interp_push(CoopInterp* it, const CoopPlayerState* state, unsigned int recv_ms);

// Writes the state to draw for `slot` at `now_ms` into *out.
// Returns 1 when a state was produced, 0 when the player has no data.
int coop_interp_sample(const CoopInterp* it, int slot, unsigned int now_ms, CoopPlayerState* out);

// Forgets a player (disconnect / slot reuse).
void coop_interp_remove(CoopInterp* it, int slot);

#endif // COOP_INTERP_H

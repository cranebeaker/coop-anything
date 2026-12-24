#ifndef COOP_GAME_H
#define COOP_GAME_H

// Connects the sync stack to the game: sends the local hero, and keeps one puppet per
// remote player at its interpolated position. The game side is a table of callbacks, so
// the tests can run two of these against fake games.
//
// A player who leaves disappears at once. One who crashes or loads a level goes silent; that
// puppet is removed after COOP_INTERP_SILENCE_MS and comes back with the next state. Players
// in different levels do not see each other. While the local hero is dead or missing there are
// no puppets at all, so none stands in the way of the respawn.
//
// World events (doors, story flags, checkpoints): the game reports a change with
// coop_game_send_event, and every other player's game gets it once, in order, through `apply`.

#include "coop_protocol.h"
#include "coop_relay.h"
#include "coop_interp.h"

#define COOP_GAME_SPAWN_RETRY_MS 1000

// All are called from inside coop_game_tick (or _start, _stop), on its thread.
typedef struct CoopGameCalls {
    void*        user;
    unsigned int (*now_ms)(void* user);
    void         (*log)(void* user, const char* line);
    // Fills pos, vel, yaw, pitch, level and flags; the rest is already zero. 0 = no hero right now.
    int          (*read_hero)(void* user, CoopPlayerState* out);
    void*        (*spawn)(void* user, int slot, const CoopPlayerState* at);          // NULL = failed
    int          (*move)(void* user, void* puppet, const CoopPlayerState* to);       // 0 = the game already destroyed it
    void         (*remove)(void* user, void* puppet);
    // Makes the change in the local game. catch_up = 1 for the current state of something that
    // changed while this player was away: set it at once, no animation. Checkpoints normally
    // come one by one, but compare the index first: catching up skips some. Return 1 when done or not wanted (a door that is not loaded: remember it, it is
    // not sent again), or 0 to be asked again in about 100 ms with the same event. Until then
    // nothing after it arrives. NULL = world events are ignored.
    int          (*apply)(void* user, const CoopWorldEvent* ev, int catch_up);
} CoopGameCalls;

typedef struct CoopGame {
    CoopGameCalls calls;
    CoopRelay     relay;
    CoopInterp    interp;
    void*         puppets[COOP_MAX_PLAYERS];
    unsigned int  spawn_failed_ms[COOP_MAX_PLAYERS];
    int           spawn_failed[COOP_MAX_PLAYERS];
    unsigned int  last_send_ms;
    unsigned int  level;       // where the local hero is alive, 0 = nowhere
    int           applying;
    int           logged_slot; // client: last connection state logged
    int           logged_answer;
} CoopGame;

// Host: listens on ip:port (ip 0 = every network adapter, port 0 = any free port).
// Client: joins the host at ip:port. ip is in network byte order. Returns 0 on success.
// password: the client's must match the host's; a host with "" lets anyone in.
int coop_game_start(CoopGame* g, const CoopGameCalls* calls, int is_host,
                    unsigned int ip, unsigned short port, const char* password);

// Same, from the environment. The first three are needed:
//   COOP_ROLE     "host" or "client"; unset = co-op off
//   COOP_ADDRESS  host: its own address to listen on, or 0.0.0.0 for every adapter
//                 client: the host's address (IPv4, no names)
//   COOP_PORT     UDP port, 1 to 65535
//   COOP_PASSWORD up to 63 characters, the same on every PC; unset = none (see coop_auth.h)
// Returns 0 when started, -1 when off or invalid (logged).
int coop_game_start_from_env(CoopGame* g, const CoopGameCalls* calls);

// Call every frame from the game thread. Never blocks; does nothing when not started.
void coop_game_tick(CoopGame* g);

// Tells everyone else about a change this player's game made. Clear the unused fields of `ev`.
// Returns 1 when queued, 0 when invalid, not started, or a client that never got through.
// Ignored (0) while `apply` runs, so a change being applied is not sent back.
int coop_game_send_event(CoopGame* g, const CoopWorldEvent* ev);

// Removes every puppet, tells the others and closes the socket. Call it when the game quits. Can be started again afterwards.
void coop_game_stop(CoopGame* g);

#endif // COOP_GAME_H

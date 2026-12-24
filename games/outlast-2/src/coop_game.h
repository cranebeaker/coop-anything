#ifndef COOP_GAME_H
#define COOP_GAME_H

// Connects the sync stack to the game: sends the local hero, and keeps one puppet per
// remote player at its interpolated position. The game side is a table of callbacks, so
// the tests can run two of these against fake games.
//
// A player who leaves, crashes or loads a level goes silent; its puppet is removed after
// COOP_INTERP_SILENCE_MS and comes back with the next state.
// A puppet is also removed while its player is on another map, and while the local hero is
// dead or missing, so it never stands in the way of the respawn.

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
    int           logged_slot; // client: last connection state logged
    int           logged_full;
} CoopGame;

// Host: listens on ip:port (ip 0 = every network adapter, port 0 = any free port).
// Client: joins the host at ip:port. ip is in network byte order. Returns 0 on success.
int coop_game_start(CoopGame* g, const CoopGameCalls* calls, int is_host,
                    unsigned int ip, unsigned short port);

// Same, from the environment. All three are needed:
//   COOP_ROLE     "host" or "client"; unset = co-op off
//   COOP_ADDRESS  host: its own address to listen on, or 0.0.0.0 for every adapter
//                 client: the host's address (IPv4, no names)
//   COOP_PORT     UDP port, 1 to 65535
// Returns 0 when started, -1 when off or invalid (logged).
int coop_game_start_from_env(CoopGame* g, const CoopGameCalls* calls);

// Call every frame from the game thread. Never blocks; does nothing when not started.
void coop_game_tick(CoopGame* g);

// Removes every puppet and closes the socket. Can be started again afterwards.
void coop_game_stop(CoopGame* g);

#endif // COOP_GAME_H

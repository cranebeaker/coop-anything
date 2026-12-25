#ifndef COOP_SCENE_H
#define COOP_SCENE_H

// Cutscenes together: everybody waits until all are there, then it starts for all at once. The
// rules, without game calls or sockets. One CoopScene per copy, in CoopGame; coop_game feeds it.
//
// Each player's state packet says what that player has to do with up to COOP_SCENES_PER_PLAYER
// scenes (COOP_SCENE_*). It is sent all the time, so loss, repeats and reordering repair
// themselves. Every copy sees who waits where; only the host decides, and sends one reliable
// message: this scene, for these players, at this moment of the host's clock.
//
// Who is waited for, once one standing player holds a scene:
//   standing, same chapter    until ready, however long that takes
//   played it since loading   not at all; somebody who gets there later sees it alone
//   holding another scene     COOP_SCENE_GRACE_MS from when the scene was first held
//   in another chapter        the same: may still be on the way
//   dead, loading, silent, at the main menu   COOP_SCENE_GRACE_MS after last seen standing, or after bleeding out
//   down                      COOP_SCENE_DOWN_MS after last seen standing: can be helped up, or dies by then
//   just connected            COOP_SCENE_GRACE_MS, until its first state says more
//   left                      not at all
// Held by somebody who is in a cutscene already (a second meeting point inside it): only players
// in that same cutscene are waited for, and for COOP_SCENE_AGAIN_MS others who may be about to be,
// or were until then.
//
// Some cannot wait (a chase, a fall): COOP_SCENE_PULL starts them at once for everyone standing in
// that chapter, ready or not, and the game side brings them there. Only for those who triggered it
// if another player is in it or, since loading, has had it. If somebody holds the same scene the
// normal way, it waits.
//
// The host can start a waiting scene at once (coop_scene_start_now), for everyone a PULL would take.
//
// Whoever is not counted at the start, or joins later, is never sent it.
// Nobody holds it any more (died, checkpoint loaded, left) = forgotten, and nothing starts.
// Host silent for COOP_SCENE_GRACE_MS, or gone = a held scene starts here, alone.

#include "coop_protocol.h"

#define COOP_SCENE_GRACE_MS  15000  // a respawn or a level load fits in
#define COOP_SCENE_DOWN_MS   35000  // longer than COOP_REVIVE_BLEED_MS
#define COOP_SCENE_LEAD_MS   300    // from the host's decision to the start: the message is there by then
#define COOP_SCENE_AGAIN_MS  2000   // until the players started have surely said so
#define COOP_SCENE_MAX_MS    600000 // playing longer than this: its end was missed
#define COOP_SCENE_SEEN      32
#define COOP_SCENE_WAITS     (COOP_MAX_PLAYERS * COOP_SCENES_PER_PLAYER)

// The local player
#define COOP_HERO_NONE     0        // dead, loading, main menu
#define COOP_HERO_DOWN     1
#define COOP_HERO_STANDING 2

// coop_scene_hold, kind
#define COOP_SCENE_MEET    0        // wait for everybody
#define COOP_SCENE_PULL    1        // start for all at once

// coop_scene_hold, result
#define COOP_SCENE_PLAY    0        // do not hold it: not connected, or no room
#define COOP_SCENE_WAIT    1        // hold it; coop_scene_next_start will name it
#define COOP_SCENE_RUNNING 2        // it plays here already: do not start it a second time

typedef struct CoopSceneOwn { unsigned int scene; int state, pull; unsigned int ms; } CoopSceneOwn;

typedef struct CoopScenePlayer {
    int            known, hero;
    unsigned int   level, seq, ms;  // ms: when last heard
    unsigned int   up_ms;           // when last seen standing
    unsigned int   playing_ms;      // when last seen in a cutscene
    CoopSceneEntry entry[COOP_SCENES_PER_PLAYER];
} CoopScenePlayer;

typedef struct CoopSceneWait {
    unsigned int  scene, level, since_ms, started_ms;
    int           started, ready;   // ready: the local player's answer
    int           held, here, of;
    int           pull;             // all who hold it want it at once
    unsigned int  inside;           // the cutscene a holder is in already, 0 = none
    unsigned char mask, announce;   // announce = still to be sent
    unsigned int  at_ms;
} CoopSceneWait;

typedef struct CoopScene {
    int             slot;           // own; only valid while connected
    int             connected, grace; // grace = lost the host a moment ago, it may come back
    int             hero;
    unsigned int    level, online_ms, clock_ms;
    CoopSceneOwn    own[COOP_SCENES_PER_PLAYER];
    CoopScenePlayer player[COOP_MAX_PLAYERS];
    CoopSceneWait   wait[COOP_SCENE_WAITS];
    int             waits;
    unsigned int    seen[COOP_SCENE_SEEN]; // played here since the hero was loaded
    int             seen_next;
    unsigned int    wanted;                // set by the game side: started here, but its level is not there yet; the others must not come here for it
    unsigned int    now_scene, now_level; // host: to be started at the next tick, 0 = none
} CoopScene;

// ================= For the game side: use &g_game.scene =================
// A scene id is a hash of the cutscene's object path, never 0. All on the game thread, after
// coop_game_tick. When the hero dies, is gone or changes chapter, everything here is forgotten.

// This copy has reached the scene and holds it. Call it every frame while it is held, with the
// same kind: COOP_SCENE_MEET or COOP_SCENE_PULL. Also for a meeting point inside a scene that plays
// here: give it its own id and its own coop_scene_end, and end the outer one only when all is over.
int coop_scene_hold(CoopScene* s, unsigned int scene, int kind);

// It ended here, was skipped or could not be played, or what was held is gone. Safe for any id.
void coop_scene_end(CoopScene* s, unsigned int scene);

// A checkpoint was loaded with no moment without a hero: what was held, plays or has played here no
// longer counts. (Dead, gone or in another chapter is seen by itself.)
void coop_scene_forget(CoopScene* s);

// The next scene to start here now, 0 = none. Each start is returned once, also to a player who
// was ready but did not hold it, or is pulled in from anywhere in the chapter. Call it until it returns 0, every frame, connected or not.
unsigned int coop_scene_next_start(CoopScene* s);

// Goes through the scenes someone waits at in this chapter: start with *at = 0, returns 0 at the
// end. *here of *of players are there. Not listed: what plays or has played here,
// and what does not wait.
unsigned int coop_scene_waiting(const CoopScene* s, int* at, int* here, int* of);

// The local player is (not) ready for one of those: close enough, level loaded. Being alive is
// checked here. Holding it counts as ready.
void coop_scene_set_ready(CoopScene* s, unsigned int scene, int ready);

// Host: the scene coop_scene_start_now would start: the one this copy holds, else the one with the most
// players there, in any chapter. 0 = nobody waits, or not the host.
unsigned int coop_scene_to_start(const CoopScene* s);

// Host: do not wait any longer. It starts within the next tick for everyone standing in that chapter,
// near or not; if somebody has had it already, only for those who are there. Pressing it twice starts it once.
void coop_scene_start_now(CoopScene* s);

// The players who are in a cutscene right now, one bit per slot, the local one included.
unsigned int coop_scene_players(const CoopScene* s);

// ================= For coop_game =================
void coop_scene_init(CoopScene* s);

// Every frame. slot = own, -1 = not connected. hero = COOP_HERO_*.
void coop_scene_tick(CoopScene* s, int slot, int hero, unsigned int level, unsigned int now);

// What to put into this player's next state packet.
void coop_scene_fill(const CoopScene* s, CoopSceneEntry out[COOP_SCENES_PER_PLAYER]);

// A valid state from another player arrived, repeated or late ones included.
void coop_scene_receive(CoopScene* s, int slot, const CoopPlayerState* state, unsigned int now);

// Host: someone new has this slot, or the same player is back.
void coop_scene_join(CoopScene* s, int slot, unsigned int now);

// That player left.
void coop_scene_leave(CoopScene* s, int slot);

// The session is over: whatever is held starts now.
void coop_scene_alone(CoopScene* s);

// Host: 1 = send *out to all clients. Call it until it returns 0.
int coop_scene_outgoing(CoopScene* s, CoopMessage* out);

// Client: that message. host_ms = the host's clock now, as well as it is known.
void coop_scene_start(CoopScene* s, const CoopMessage* msg, unsigned int host_ms, unsigned int now);

#endif // COOP_SCENE_H

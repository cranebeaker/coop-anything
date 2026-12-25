#ifndef COOP_REVIVE_H
#define COOP_REVIVE_H

// Down and revive: the rules, without game calls or sockets. One CoopRevive per copy.
//
// Damage that would kill a player puts them DOWN if another player is up to help. They die
// after 30 s, or at once when nobody is left standing. A player who stays close and holds the
// button for 4 s gets them up again.
//
// Each player tells the others only about themselves (CoopReviveStatus), and the player who is
// down decides alone whether they are up, dead or still down. A helper only says "I am helping
// you", with the number of that down, so a late message cannot act on the next one.

#include "coop_protocol.h"

#define COOP_REVIVE_BLEED_MS     30000
#define COOP_REVIVE_HOLD_MS      4000
#define COOP_REVIVE_PROTECT_MS   2000   // no damage after getting up
#define COOP_REVIVE_HEALTH       40     // of 100, after getting up
#define COOP_REVIVE_DISTANCE     150.0f
#define COOP_REVIVE_SLACK        50.0f  // the down player sees the helper a little late
#define COOP_REVIVE_REPEAT_MS    1000
#define COOP_REVIVE_GRACE_MS    5000    // lag or a loading hitch: a friend out of sight this long still counts

// CoopReviveStatus.state
#define COOP_REVIVE_UP    0
#define COOP_REVIVE_DOWN  1
#define COOP_REVIVE_DEAD  2             // or no hero: loading

// coop_revive_lethal
#define COOP_LETHAL_DIE   0             // let the game kill the player
#define COOP_LETHAL_DOWN  1             // just went down
#define COOP_LETHAL_KEEP  2             // already down, or just got up: stay alive

// coop_revive_tick
#define COOP_REVIVE_NOTHING 0
#define COOP_REVIVE_GOT_UP  1           // give health and control back
#define COOP_REVIVE_DIE     2           // give control back and let the game kill the player

typedef struct CoopReviveStatus {
    unsigned char state;
    unsigned char target;               // slot being helped, COOP_SLOT_NONE = nobody
    unsigned char down_no;              // DOWN: number of this down. Helping: the target's.
    unsigned char seq;                  // goes up with every change
} CoopReviveStatus;

typedef struct CoopReviveInput {
    const void* hero;                   // identity of the living local hero, NULL = none or dead
    int         dead;                   // hero = NULL because it died, not because a level loads
    float       pos[3];
    int         hold;                   // the button is held
    // present = seen in this level right now; left = said goodbye, will not be back in a moment
    struct { int present, left; float pos[3]; } peer[COOP_MAX_PLAYERS];
} CoopReviveInput;

typedef struct CoopRevive {
    int              slot;              // own, -1 = not connected yet
    unsigned int     bleed_ms;
    CoopReviveStatus me;
    CoopReviveInput  in;                // latest
    unsigned int     down_ms, help_ms, protect_ms, dead_ms, changed_ms, sent_ms, hero_ms;
    int              being_helped, is_protected, unsent;
    // here = present, or was within the grace time: its last status and place still count
    struct { int known, here; CoopReviveStatus status; unsigned int ms, seen_ms; } peer[COOP_MAX_PLAYERS];
} CoopRevive;

void coop_revive_init(CoopRevive* r);

// Call every frame with the current state of the game. Returns what to do to the local hero.
int  coop_revive_tick(CoopRevive* r, int slot, const CoopReviveInput* in, unsigned int now);

// The host's order. 1 = was down and is up now: do what COOP_REVIVE_GOT_UP says. 0 = was not down.
int  coop_revive_get_up(CoopRevive* r, unsigned int now);

// The local hero is about to die of damage. Returns COOP_LETHAL_*.
int  coop_revive_lethal(CoopRevive* r, unsigned int now);

// 1 = that would keep the local hero alive now (DOWN or KEEP).
int  coop_revive_would_save(const CoopRevive* r);

// 1 while damage must not touch the local hero.
int  coop_revive_shielded(const CoopRevive* r);

// A player's status arrived. Safe with any content, repeated or late.
// stored = 1: replayed by the host for someone who just joined. Ignored, as it can be from an
// earlier player in that slot; whoever is there now repeats their own.
void coop_revive_receive(CoopRevive* r, int slot, const CoopReviveStatus* s, int stored, unsigned int now);

// 1 = *out has to be sent to everyone. Call coop_revive_sent once that worked.
int  coop_revive_outgoing(const CoopRevive* r, unsigned int now, CoopReviveStatus* out);
void coop_revive_sent(CoopRevive* r, unsigned int now);

int  coop_revive_seconds_left(const CoopRevive* r, unsigned int now);   // before a down player dies
int  coop_revive_peer_down(const CoopRevive* r, int slot);

void coop_revive_to_event(int slot, const CoopReviveStatus* s, CoopWorldEvent* ev);
int  coop_revive_from_event(const CoopWorldEvent* ev, CoopReviveStatus* s);   // returns the slot

#endif // COOP_REVIVE_H

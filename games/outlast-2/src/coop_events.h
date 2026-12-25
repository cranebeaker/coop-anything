#ifndef COOP_EVENTS_H
#define COOP_EVENTS_H

// What has changed in the shared world, and what each peer still has to be told. Pure logic,
// no sockets: coop_relay sends and receives.
//
// Every event gets the next `order` number and is stored twice: in a log of the latest
// COOP_FEED_LOG events, and in a table with the newest event per door, flag or checkpoint.
//   - A connected peer is sent the log: every event, in order.
//   - A new peer, or one that fell behind the log, is sent the table first ("catch-up"):
//     the current state only, oldest change first, without its own changes. Then the log.
//   - The host's own game reads the feed too, as peer COOP_HOST_SLOT. While it refuses events,
//     they still go out to the others, and it catches up from the table afterwards.
// A packet always starts with the oldest event the receiver has not acknowledged, so the
// receiver never sees a gap: it applies what is newer than the last one it applied.
//
// Messages (CoopMessage) go through a second feed whose table stays empty: there is no state to
// catch up on, so a new peer, or one that falls behind the log, misses the old ones.
//
// The host's feed holds everyone's events. A client's feed holds only its own, for the host.

#include "coop_protocol.h"

#define COOP_FEED_LOG    256
#define COOP_FEED_TABLE  512  // the whole game has 204 doors, 82 story flags, 2 items, 8 players, 1 checkpoint
#define COOP_ORIGIN_NONE 0xFF

typedef struct CoopFeedEntry {
    unsigned int   order;
    unsigned int   seen;    // see CoopEventEntry
    unsigned char  origin;  // slot that made it and does not need it back
    unsigned char  to;      // slot, or COOP_SLOT_ALL
    union { CoopWorldEvent ev; CoopMessage msg; };
} CoopFeedEntry;

typedef struct CoopFeed {
    unsigned int  head;     // order of the newest event, 0 = none yet
    int           table_count;
    unsigned int  table_full; // events a late joiner will miss
    CoopFeedEntry log[COOP_FEED_LOG];
    CoopFeedEntry table[COOP_FEED_TABLE];
} CoopFeed;

typedef struct CoopFeedPeer {
    unsigned int stream;      // this connection's id; other streams' packets are ignored
    // sending
    unsigned int acked;       // last order the peer applied
    unsigned int pos;         // the peer needs nothing up to here (>= acked: skips its own events)
    unsigned int catch_up_to; // use the table up to here
    unsigned int sent;        // highest order sent
    unsigned int last_send_ms;
    // receiving
    unsigned int applied;     // last order applied here
    int          ack_due;
} CoopFeedPeer;

void coop_feed_init(CoopFeed* f);

// Records an event. If someone else changed the same thing and the sender had not seen that
// yet, the sender gets its own event back too, so that all copies end in the same state.
void coop_feed_add(CoopFeed* f, const CoopWorldEvent* ev, unsigned char origin, unsigned int seen);

void coop_feed_add_message(CoopFeed* f, const CoopMessage* msg);

// Host: may this change from a client be recorded? A checkpoint may not be lower than the current
// one, nor come from before the host went back to an earlier one. Admin orders are refused.
int coop_feed_accepts(const CoopFeed* f, const CoopWorldEvent* ev, unsigned int seen);

// Host: a new player has this slot. What was done from it before is news to them.
void coop_feed_new_player(CoopFeed* f, int slot);

// Call before coop_feed_next. A peer that is behind the log, or not finished catching up,
// catches up to the present: live events may only follow a complete state, or it would see
// a checkpoint without the ones before it.
void coop_feed_update_peer(const CoopFeed* f, CoopFeedPeer* p);

// Finds the next event after *at that `slot` needs and moves *at to it. NULL = none left.
const CoopFeedEntry* coop_feed_next(const CoopFeed* f, const CoopFeedPeer* p, int slot,
                                    unsigned int* at, int* catch_up);

#endif // COOP_EVENTS_H

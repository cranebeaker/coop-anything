#include "coop_events.h"

void coop_feed_init(CoopFeed* f)
{
    f->head = 0;
    f->table_count = 0;
    f->table_full = 0;
}

// There is one checkpoint, so its id is the value and not part of the key.
static int same_thing(const CoopWorldEvent* a, const CoopWorldEvent* b)
{
    return a->kind == b->kind && (a->kind == COOP_EVENT_CHECKPOINT || a->id == b->id);
}

void coop_feed_add(CoopFeed* f, const CoopWorldEvent* ev, unsigned char origin, unsigned int seen)
{
    int i = 0;
    while (i < f->table_count && !same_thing(&f->table[i].ev, ev)) i++;
    if (i < f->table_count && f->table[i].order > seen && f->table[i].origin != origin)
        origin = COOP_ORIGIN_NONE;

    CoopFeedEntry* e = &f->log[f->head % COOP_FEED_LOG];
    e->order = ++f->head;
    e->seen = seen;
    e->origin = origin;
    e->to = COOP_SLOT_ALL;
    e->ev = *ev;
    if (i == COOP_FEED_TABLE) {
        f->table_full++;
        return;
    }
    f->table[i] = *e;
    if (i == f->table_count) f->table_count++;
}

int coop_feed_accepts(const CoopFeed* f, const CoopWorldEvent* ev, unsigned int seen)
{
    if (ev->kind == COOP_EVENT_ADMIN) return 0; // only the host orders
    if (ev->kind != COOP_EVENT_CHECKPOINT) return 1;
    if (ev->flags || ev->value != 0.0f) return 0; // only the host may go back
    for (int i = 0; i < f->table_count; i++) {
        const CoopFeedEntry* e = &f->table[i];
        if (e->ev.kind == COOP_EVENT_CHECKPOINT)
            return ev->id >= e->ev.id && !(e->ev.flags && seen < e->order);
    }
    return 1;
}

void coop_feed_new_player(CoopFeed* f, int slot)
{
    for (int i = 0; i < f->table_count; i++)
        if (f->table[i].origin == slot) f->table[i].origin = COOP_ORIGIN_NONE;
}

void coop_feed_add_message(CoopFeed* f, const CoopMessage* msg)
{
    CoopFeedEntry* e = &f->log[f->head % COOP_FEED_LOG];
    e->order = ++f->head;
    e->seen = 0;
    e->origin = COOP_ORIGIN_NONE;
    e->to = msg->to;
    e->msg = *msg;
}

void coop_feed_update_peer(const CoopFeed* f, CoopFeedPeer* p)
{
    if (p->pos < p->catch_up_to || f->head - p->pos > COOP_FEED_LOG) p->catch_up_to = f->head;
}

const CoopFeedEntry* coop_feed_next(const CoopFeed* f, const CoopFeedPeer* p, int slot,
                                    unsigned int* at, int* catch_up)
{
    *catch_up = 1;
    if (*at < p->catch_up_to) {
        const CoopFeedEntry* next = 0;
        for (int i = 0; i < f->table_count; i++) {
            const CoopFeedEntry* e = &f->table[i];
            if (e->origin != slot && e->order > *at && e->order <= p->catch_up_to && (!next || e->order < next->order)) next = e;
        }
        *at = next ? next->order : p->catch_up_to;
        if (next) return next;
    }

    *catch_up = 0;
    while (*at < f->head) {
        const CoopFeedEntry* e = &f->log[(*at)++ % COOP_FEED_LOG];
        if (e->origin != slot && (e->to == COOP_SLOT_ALL || e->to == slot)) return e;
    }
    return 0;
}

#include "coop_session.h"

#define FIRST_CLIENT (COOP_HOST_SLOT + 1)

void coop_session_init(CoopSession* s)
{
    for (int i = 0; i < COOP_SESSION_MAX; i++) {
        CoopSessionPlayer* p = &s->players[i];
        p->active = i == COOP_HOST_SLOT;
        p->has_state = 0;
        p->addr.ip = 0;
        p->addr.port = 0;
        p->last_seen_ms = 0;
    }
}

int coop_session_find(const CoopSession* s, const CoopNetAddress* addr)
{
    if (!addr) return -1;
    for (int i = FIRST_CLIENT; i < COOP_SESSION_MAX; i++) {
        if (s->players[i].active && coop_net_same_addr(&s->players[i].addr, addr))
            return i;
    }
    return -1;
}

int coop_session_add(CoopSession* s, const CoopNetAddress* addr)
{
    if (!addr) return -1;

    int existing = coop_session_find(s, addr);
    if (existing >= 0)
        return existing;

    for (int i = FIRST_CLIENT; i < COOP_SESSION_MAX; i++) {
        if (!s->players[i].active) {
            CoopSessionPlayer* p = &s->players[i];
            p->active = 1;
            p->has_state = 0;
            p->addr = *addr;
            p->last_seen_ms = 0;
            return i;
        }
    }
    return -1; // full
}

int coop_session_remove(CoopSession* s, int slot)
{
    if (slot < FIRST_CLIENT || slot >= COOP_SESSION_MAX) return -1;
    if (!s->players[slot].active) return -1;
    s->players[slot].active = 0;
    s->players[slot].has_state = 0;
    return 0;
}

void coop_session_touch(CoopSession* s, int slot, unsigned int now_ms)
{
    if (slot < 0 || slot >= COOP_SESSION_MAX) return;
    if (!s->players[slot].active) return;
    s->players[slot].last_seen_ms = now_ms;
}

int coop_session_expire(CoopSession* s, unsigned int now_ms, unsigned int timeout_ms)
{
    int removed = 0;
    for (int i = FIRST_CLIENT; i < COOP_SESSION_MAX; i++) {
        CoopSessionPlayer* p = &s->players[i];
        if (!p->active) continue;
        if ((unsigned int)(now_ms - p->last_seen_ms) >= timeout_ms) {
            coop_session_remove(s, i);
            removed++;
        }
    }
    return removed;
}

int coop_session_relay_targets(const CoopSession* s, int sender_slot,
                               CoopNetAddress* out, int max)
{
    if (!out || max <= 0) return 0;
    int n = 0;
    for (int i = FIRST_CLIENT; i < COOP_SESSION_MAX && n < max; i++) {
        if (i == sender_slot) continue;
        if (!s->players[i].active) continue;
        out[n++] = s->players[i].addr;
    }
    return n;
}

int coop_session_update_state(CoopSession* s, int slot, const CoopPlayerState* state, unsigned int now_ms)
{
    if (slot < 0 || slot >= COOP_SESSION_MAX || !state) return -1;
    if (!s->players[slot].active) return -1;
    CoopSessionPlayer* p = &s->players[slot];
    if (p->has_state && (int)(state->hdr.seq - p->state.hdr.seq) <= 0 &&
        now_ms - p->state_ms < COOP_STATE_STALE_MS) return -1;
    p->state = *state;
    p->state_ms = now_ms;
    p->has_state = 1;
    return 0;
}

int coop_session_snapshot(const CoopSession* s, int exclude_slot,
                          unsigned int now_ms, CoopPlayerState* out, int max)
{
    if (!out || max <= 0) return 0;
    int n = 0;
    for (int i = 0; i < COOP_SESSION_MAX && n < max; i++) {
        if (i == exclude_slot) continue;
        if (!s->players[i].active || !s->players[i].has_state) continue;
        if (now_ms - s->players[i].state_ms >= COOP_STATE_STALE_MS) continue;
        out[n++] = s->players[i].state;
    }
    return n;
}

int coop_session_count(const CoopSession* s)
{
    int n = 0;
    for (int i = FIRST_CLIENT; i < COOP_SESSION_MAX; i++) {
        if (s->players[i].active) n++;
    }
    return n;
}

#include "coop_revive.h"

// Differences of unsigned times stay right when the clock wraps.

void coop_revive_init(CoopRevive* r)
{
    CoopRevive zero = {0};
    *r = zero;
    r->slot = -1;
    r->bleed_ms = COOP_REVIVE_BLEED_MS;
    r->me.state = COOP_REVIVE_DEAD;
    r->me.target = COOP_SLOT_NONE;
}

static void set_me(CoopRevive* r, int state, int target, int down_no, unsigned int now)
{
    if (r->me.state == state && r->me.target == target && r->me.down_no == down_no) return;
    r->me.state = (unsigned char)state;
    r->me.target = (unsigned char)target;
    r->me.down_no = (unsigned char)down_no;
    r->me.seq++;
    r->changed_ms = now;
    r->unsent = 1;
}

static void become(CoopRevive* r, int state, unsigned int now)
{
    r->being_helped = 0;
    r->is_protected = 0;
    set_me(r, state, COOP_SLOT_NONE, r->me.down_no, now);
}

int coop_revive_get_up(CoopRevive* r, unsigned int now)
{
    if (r->me.state != COOP_REVIVE_DOWN) return 0;
    become(r, COOP_REVIVE_UP, now);
    r->is_protected = 1;
    r->protect_ms = now;
    return 1;
}

static int near_peer(const CoopRevive* r, int slot, float limit, float* dist_sq)
{
    float d = 0.0f;
    for (int i = 0; i < 3; i++) {
        float k = r->in.pos[i] - r->in.peer[slot].pos[i];
        d += k * k;
    }
    *dist_sq = d;
    return d <= limit * limit;      // false for NaN
}

static int peer_is(const CoopRevive* r, int slot, int state)
{
    return slot != r->slot && r->peer[slot].here && r->peer[slot].known && r->peer[slot].status.state == state;
}

static int someone_standing(const CoopRevive* r)
{
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) if (peer_is(r, i, COOP_REVIVE_UP)) return 1;
    return 0;
}

static int someone_helps_me(const CoopRevive* r)
{
    float d;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++)
        if (peer_is(r, i, COOP_REVIVE_UP) && r->peer[i].status.target == r->slot &&
            r->peer[i].status.down_no == r->me.down_no &&
            near_peer(r, i, COOP_REVIVE_DISTANCE + COOP_REVIVE_SLACK, &d)) return 1;
    return 0;
}

static void choose_target(CoopRevive* r, unsigned int now)
{
    int best = COOP_SLOT_NONE;
    float d, best_d = 0.0f;
    for (int i = 0; r->in.hold && i < COOP_MAX_PLAYERS; i++) {
        if (!peer_is(r, i, COOP_REVIVE_DOWN) || !near_peer(r, i, COOP_REVIVE_DISTANCE, &d)) continue;
        if (i == r->me.target) { best = i; break; }     // do not swap halfway
        if (best == COOP_SLOT_NONE || d < best_d) { best = i; best_d = d; }
    }
    set_me(r, COOP_REVIVE_UP, best, best == COOP_SLOT_NONE ? r->me.down_no : r->peer[best].status.down_no, now);
}

int coop_revive_tick(CoopRevive* r, int slot, const CoopReviveInput* in, unsigned int now)
{
    const void* old_hero = r->in.hero;
    if (slot != r->slot) r->unsent = 1;
    r->slot = slot;
    CoopReviveInput last = r->in;
    r->in = *in;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        if (in->peer[i].present) {
            if (!last.peer[i].present) r->unsent = 1;
            r->peer[i].here = 1;
            r->peer[i].seen_ms = now;
            continue;
        }
        for (int k = 0; k < 3; k++) r->in.peer[i].pos[k] = last.peer[i].pos[k];
        // The next one in that slot may be someone else: forget the status as well.
        if (r->peer[i].here && in->peer[i].left) r->peer[i].here = r->peer[i].known = 0;
        if (now - r->peer[i].seen_ms >= COOP_REVIVE_GRACE_MS) r->peer[i].here = 0;
        if (!r->peer[i].here && now - r->peer[i].ms >= COOP_REVIVE_GRACE_MS) r->peer[i].known = 0;
    }

    if (in->hero) r->hero_ms = now;
    else {
        // Someone standing whose level loads is not dead: do not take the hope of a friend who is down.
        if (in->dead || r->me.state != COOP_REVIVE_UP || now - r->hero_ms >= COOP_REVIVE_GRACE_MS) become(r, COOP_REVIVE_DEAD, now);
        else become(r, COOP_REVIVE_UP, now);
        return COOP_REVIVE_NOTHING;
    }
    if (in->hero != old_hero) become(r, COOP_REVIVE_UP, now);   // respawned, or another level
    if (r->is_protected && now - r->protect_ms >= COOP_REVIVE_PROTECT_MS) r->is_protected = 0;

    if (r->me.state == COOP_REVIVE_UP) { choose_target(r, now); return COOP_REVIVE_NOTHING; }
    if (r->me.state == COOP_REVIVE_DEAD) {
        // told to die, but the game kept the hero alive
        if (now - r->dead_ms >= COOP_REVIVE_PROTECT_MS) become(r, COOP_REVIVE_UP, now);
        return COOP_REVIVE_NOTHING;
    }

    if (!someone_helps_me(r)) r->being_helped = 0;
    else if (!r->being_helped) { r->being_helped = 1; r->help_ms = now; }
    else if (now - r->help_ms >= COOP_REVIVE_HOLD_MS) {         // before the timer: a tie saves the player
        coop_revive_get_up(r, now);
        return COOP_REVIVE_GOT_UP;
    }
    if (now - r->down_ms >= r->bleed_ms || !someone_standing(r)) {
        become(r, COOP_REVIVE_DEAD, now);
        r->dead_ms = now;
        return COOP_REVIVE_DIE;
    }
    return COOP_REVIVE_NOTHING;
}

int coop_revive_would_save(const CoopRevive* r)
{
    return coop_revive_shielded(r) || (r->me.state == COOP_REVIVE_UP && r->in.hero && someone_standing(r));
}

int coop_revive_lethal(CoopRevive* r, unsigned int now)
{
    if (coop_revive_shielded(r)) return COOP_LETHAL_KEEP;
    if (!coop_revive_would_save(r)) return COOP_LETHAL_DIE;
    r->being_helped = 0;
    r->down_ms = now;
    set_me(r, COOP_REVIVE_DOWN, COOP_SLOT_NONE, (unsigned char)(r->me.down_no + 1), now);
    return COOP_LETHAL_DOWN;
}

int coop_revive_shielded(const CoopRevive* r)
{
    return r->me.state == COOP_REVIVE_DOWN || r->is_protected;
}

void coop_revive_receive(CoopRevive* r, int slot, const CoopReviveStatus* s, int stored, unsigned int now)
{
    if (stored || slot < 0 || slot >= COOP_MAX_PLAYERS || slot == r->slot || s->state > COOP_REVIVE_DEAD) return;
    // Older than what is known: late. After a silence it is a player who started again.
    if (r->peer[slot].known && (signed char)(s->seq - r->peer[slot].status.seq) < 0 &&
        now - r->peer[slot].ms < 3 * COOP_REVIVE_REPEAT_MS) return;
    r->peer[slot].known = 1;
    r->peer[slot].status = *s;
    r->peer[slot].ms = now;
}

int coop_revive_outgoing(const CoopRevive* r, unsigned int now, CoopReviveStatus* out)
{
    // Repeated, faster while it matters: others forget it whenever they lose sight of this player.
    int matters = r->me.state == COOP_REVIVE_DOWN || r->me.target != COOP_SLOT_NONE ||
                  now - r->changed_ms < 5 * COOP_REVIVE_REPEAT_MS;
    *out = r->me;
    return r->slot >= 0 && (r->unsent || now - r->sent_ms >= (matters ? 1u : 3u) * COOP_REVIVE_REPEAT_MS);
}

void coop_revive_sent(CoopRevive* r, unsigned int now)
{
    r->unsent = 0;
    r->sent_ms = now;
}

int coop_revive_seconds_left(const CoopRevive* r, unsigned int now)
{
    unsigned int gone = now - r->down_ms;
    return r->me.state == COOP_REVIVE_DOWN && gone < r->bleed_ms ? (int)((r->bleed_ms - gone + 999) / 1000) : 0;
}

int coop_revive_peer_down(const CoopRevive* r, int slot)
{
    return slot >= 0 && slot < COOP_MAX_PLAYERS && r->peer[slot].known && r->peer[slot].status.state == COOP_REVIVE_DOWN;
}

void coop_revive_to_event(int slot, const CoopReviveStatus* s, CoopWorldEvent* ev)
{
    CoopWorldEvent zero = {0};
    *ev = zero;
    ev->kind = COOP_EVENT_REVIVE;
    ev->id = (unsigned int)slot;
    ev->flags = (unsigned char)(s->state | (s->target & 0x0F) << 4);
    ev->reserved = (unsigned short)(s->down_no | s->seq << 8);
}

int coop_revive_from_event(const CoopWorldEvent* ev, CoopReviveStatus* s)
{
    s->state = ev->flags & 0x0F;
    s->target = ev->flags >> 4 < COOP_MAX_PLAYERS ? ev->flags >> 4 : COOP_SLOT_NONE;
    s->down_no = (unsigned char)ev->reserved;
    s->seq = (unsigned char)(ev->reserved >> 8);
    return (int)ev->id;
}

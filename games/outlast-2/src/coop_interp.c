#include "win_min.h"
#include "coop_interp.h"

// MSVC emits a reference to _fltused when floating point is used and the CRT
// normally provides it; this DLL is freestanding (/NODEFAULTLIB).
int _fltused = 0;

// ================= small float helpers (no libm in a freestanding build) =================

static float wrap180(float deg)
{
    deg -= 360.0f * (float)(int)(deg / 360.0f); // no loop: the input comes off the network
    if (deg > 180.0f) deg -= 360.0f;
    if (deg < -180.0f) deg += 360.0f;
    return deg;
}

static float lerp_f(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float dist_sq(const float a[3], const float b[3])
{
    float dx = b[0] - a[0];
    float dy = b[1] - a[1];
    float dz = b[2] - a[2];
    return dx * dx + dy * dy + dz * dz;
}

// ================= buffer =================

void coop_interp_init(CoopInterp* it, unsigned int delay_ms)
{
    it->delay_ms = delay_ms;
    coop_interp_reset(it);
}

void coop_interp_reset(CoopInterp* it)
{
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        it->players[i].active = 0;
        it->players[i].count = 0;
        it->players[i].last_seq = 0;
    }
}

static void forget(CoopInterpPlayer* p)
{
    p->active = 0;
    p->count = 0;
}

void coop_interp_remove(CoopInterp* it, int slot)
{
    if (slot >= 0 && slot < COOP_MAX_PLAYERS) forget(&it->players[slot]);
}

// enemy: NULL for a player.
static int push(CoopInterpPlayer* p, const CoopPlayerState* state, const CoopEnemy* enemy, unsigned int recv_ms)
{
    if (p->active && (int)(recv_ms - p->buf[p->count - 1].recv_ms) >= COOP_INTERP_SILENCE_MS)
        forget(p);
    if (p->active) {
        if ((int)(state->hdr.seq - p->last_seq) <= 0)
            return 0; // stale, duplicate or reordered older than what we already have
        if ((int)(recv_ms - p->buf[p->count - 1].recv_ms) < COOP_INTERP_MIN_GAP_MS) {
            p->buf[p->count - 1].state = *state;
            if (enemy) p->buf[p->count - 1].enemy = *enemy;
            p->last_seq = state->hdr.seq;
            return 1;
        }
    }

    if (p->count == COOP_INTERP_BUFFER) {
        for (int i = 1; i < p->count; i++)
            p->buf[i - 1] = p->buf[i];
        p->count--;
    }
    p->buf[p->count].recv_ms = recv_ms;
    p->buf[p->count].state = *state;
    if (enemy) p->buf[p->count].enemy = *enemy;
    p->count++;
    p->active = 1;
    p->last_seq = state->hdr.seq;
    return 1;
}

int coop_interp_push(CoopInterp* it, const CoopPlayerState* state, unsigned int recv_ms)
{
    if (!state || state->slot >= COOP_MAX_PLAYERS) return 0;
    return push(&it->players[state->slot], state, NULL, recv_ms);
}

// ================= sampling =================
// Times are compared as signed differences, so a wrapping millisecond clock is harmless.

// Blends two snapshots into *out at fraction t (0 = a, 1 = b). Returns the one that the
// unblended fields come from.
static const CoopInterpSnapshot* blend(const CoopInterpSnapshot* a, const CoopInterpSnapshot* b, float t,
                  CoopPlayerState* out)
{
    if (a->state.level != b->state.level || dist_sq(a->state.pos, b->state.pos) >
        COOP_INTERP_TELEPORT_DIST * COOP_INTERP_TELEPORT_DIST) {
        // Teleport / level stream: do not slide the puppet through the world.
        *out = b->state;
        return b;
    }

    *out = a->state;
    out->pos[0] = lerp_f(a->state.pos[0], b->state.pos[0], t);
    out->pos[1] = lerp_f(a->state.pos[1], b->state.pos[1], t);
    out->pos[2] = lerp_f(a->state.pos[2], b->state.pos[2], t);
    out->vel[0] = lerp_f(a->state.vel[0], b->state.vel[0], t);
    out->vel[1] = lerp_f(a->state.vel[1], b->state.vel[1], t);
    out->vel[2] = lerp_f(a->state.vel[2], b->state.vel[2], t);
    out->yaw = wrap180(a->state.yaw + wrap180(b->state.yaw - a->state.yaw) * t);
    out->pitch = wrap180(a->state.pitch + wrap180(b->state.pitch - a->state.pitch) * t);

    // Flags, misc and stamina stay those of the older snapshot: switching them mid-blend
    // would flicker (e.g. crouch toggling every frame).
    return a;
}

// NULL when there is nothing to draw, else as blend.
static const CoopInterpSnapshot* sample(const CoopInterpPlayer* p, unsigned int delay_ms, unsigned int now_ms,
                                        CoopPlayerState* out)
{
    if (!p->active || p->count <= 0) return NULL;

    unsigned int play = now_ms - delay_ms; // playback runs delay_ms behind real time

    const CoopInterpSnapshot* first = &p->buf[0];
    const CoopInterpSnapshot* last = &p->buf[p->count - 1];

    if ((int)(now_ms - last->recv_ms) >= COOP_INTERP_SILENCE_MS) return NULL;

    if ((int)(play - first->recv_ms) <= 0) {
        *out = first->state;
        return first;
    }

    if ((int)(play - last->recv_ms) >= 0) {
        // Nothing newer: extrapolate briefly on the last velocity, then hold.
        unsigned int dt_ms = play - last->recv_ms;
        *out = last->state;
        if (dt_ms > COOP_INTERP_MAX_EXTRAP_MS) {
            dt_ms = COOP_INTERP_MAX_EXTRAP_MS;
            out->vel[0] = out->vel[1] = out->vel[2] = 0.0f;
        }
        float dt = (float)dt_ms / 1000.0f;
        out->pos[0] = last->state.pos[0] + last->state.vel[0] * dt;
        out->pos[1] = last->state.pos[1] + last->state.vel[1] * dt;
        out->pos[2] = last->state.pos[2] + last->state.vel[2] * dt;
        for (int i = 0; i < 3; i++)
            if (!coop_float_ok(out->pos[i], COOP_WORLD_LIMIT)) out->pos[i] = last->state.pos[i];
        return last;
    }

    // play is now strictly between first and last: find the pair around it.
    const CoopInterpSnapshot* b = first + 1;
    while ((int)(play - b->recv_ms) > 0) b++;
    const CoopInterpSnapshot* a = b - 1;
    return blend(a, b, (float)(play - a->recv_ms) / (float)(b->recv_ms - a->recv_ms), out);
}

int coop_interp_sample(const CoopInterp* it, int slot, unsigned int now_ms, CoopPlayerState* out)
{
    if (slot < 0 || slot >= COOP_MAX_PLAYERS || !out) return 0;
    return sample(&it->players[slot], it->delay_ms, now_ms, out) != NULL;
}

// ================= enemies =================

#define YAW_UNIT (360.0f / 65536.0f)

void coop_enemies_reset(CoopEnemies* es)
{
    es->active = 0;
    for (int i = 0; i < COOP_ENEMY_MAX; i++) forget(&es->track[i]);
}

int coop_enemies_push(CoopEnemies* es, const CoopEnemyPacket* pkt, unsigned int recv_ms)
{
    const unsigned int list = pkt->hdr.seq - pkt->part;
    if (es->active && (int)(recv_ms - es->recv_ms) >= COOP_INTERP_SILENCE_MS) coop_enemies_reset(es);
    if (es->active && (int)(list - es->list) < 0) return 0;
    if (es->active && pkt->level != es->level) coop_enemies_reset(es);
    if (!es->active || list != es->list) es->parts = 0;
    es->active = 1;
    es->recv_ms = recv_ms;
    es->level = pkt->level;
    es->list = list;
    es->parts |= 1u << pkt->part;

    for (int i = 0; i < pkt->count; i++) {
        const CoopEnemy* e = &pkt->enemy[i];
        CoopInterpPlayer* track = NULL;
        for (int k = 0; k < COOP_ENEMY_MAX; k++) {
            CoopInterpPlayer* t = &es->track[k];
            if (t->active && t->buf[0].enemy.id == e->id) { track = t; break; }
            if (!t->active && !track) track = t;
        }
        if (!track) continue; // full until a complete list frees some; the next list tries again
        CoopPlayerState st;
        memset(&st, 0, sizeof(st));
        st.hdr.seq = list;
        for (int k = 0; k < 3; k++) st.pos[k] = e->pos[k];
        st.vel[0] = e->vel[0];
        st.vel[1] = e->vel[1];
        st.yaw = e->yaw * YAW_UNIT;
        push(track, &st, e, recv_ms);
    }
    if (es->parts == (1u << pkt->parts) - 1)
        for (int k = 0; k < COOP_ENEMY_MAX; k++)
            if (es->track[k].active && es->track[k].last_seq != list) forget(&es->track[k]);
    return 1;
}

int coop_enemies_sample(const CoopEnemies* es, unsigned int level, unsigned int now_ms, CoopEnemy* out)
{
    int n = 0;
    if (!es->active || es->level != level || (int)(now_ms - es->recv_ms) >= COOP_INTERP_SILENCE_MS) return -1;
    for (int k = 0; k < COOP_ENEMY_MAX; k++) {
        CoopPlayerState st;
        const CoopInterpSnapshot* from = sample(&es->track[k], COOP_INTERP_DELAY_MS, now_ms, &st);
        if (!from) continue;
        CoopEnemy* e = &out[n++];
        *e = from->enemy;
        for (int i = 0; i < 3; i++) e->pos[i] = st.pos[i];
        e->vel[0] = st.vel[0];
        e->vel[1] = st.vel[1];
        e->yaw = (unsigned short)(int)(st.yaw / YAW_UNIT);
    }
    return n;
}

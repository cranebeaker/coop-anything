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

void coop_interp_remove(CoopInterp* it, int slot)
{
    if (slot < 0 || slot >= COOP_MAX_PLAYERS) return;
    it->players[slot].active = 0;
    it->players[slot].count = 0;
}

int coop_interp_push(CoopInterp* it, const CoopPlayerState* state, unsigned int recv_ms)
{
    if (!state || state->slot >= COOP_MAX_PLAYERS) return 0;

    CoopInterpPlayer* p = &it->players[state->slot];
    if (p->active && (int)(recv_ms - p->buf[p->count - 1].recv_ms) >= COOP_INTERP_SILENCE_MS)
        coop_interp_remove(it, state->slot);
    if (p->active) {
        if ((int)(state->hdr.seq - p->last_seq) <= 0)
            return 0; // stale, duplicate or reordered older than what we already have
        if ((int)(recv_ms - p->buf[p->count - 1].recv_ms) < COOP_INTERP_MIN_GAP_MS) {
            p->buf[p->count - 1].state = *state;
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
    p->count++;
    p->active = 1;
    p->last_seq = state->hdr.seq;
    return 1;
}

// ================= sampling =================
// Times are compared as signed differences, so a wrapping millisecond clock is harmless.

// Blends two snapshots into *out at fraction t (0 = a, 1 = b).
static void blend(const CoopInterpSnapshot* a, const CoopInterpSnapshot* b, float t,
                  CoopPlayerState* out)
{
    if (a->state.level != b->state.level || dist_sq(a->state.pos, b->state.pos) >
        COOP_INTERP_TELEPORT_DIST * COOP_INTERP_TELEPORT_DIST) {
        // Teleport / level stream: do not slide the puppet through the world.
        *out = b->state;
        return;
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
}

int coop_interp_sample(const CoopInterp* it, int slot, unsigned int now_ms, CoopPlayerState* out)
{
    if (slot < 0 || slot >= COOP_MAX_PLAYERS || !out) return 0;

    const CoopInterpPlayer* p = &it->players[slot];
    if (!p->active || p->count <= 0) return 0;

    unsigned int play = now_ms - it->delay_ms; // playback runs delay_ms behind real time

    const CoopInterpSnapshot* first = &p->buf[0];
    const CoopInterpSnapshot* last = &p->buf[p->count - 1];

    if ((int)(now_ms - last->recv_ms) >= COOP_INTERP_SILENCE_MS) return 0;

    if ((int)(play - first->recv_ms) <= 0) {
        *out = first->state;
        return 1;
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
        return 1;
    }

    // play is now strictly between first and last: find the pair around it.
    const CoopInterpSnapshot* b = first + 1;
    while ((int)(play - b->recv_ms) > 0) b++;
    const CoopInterpSnapshot* a = b - 1;
    blend(a, b, (float)(play - a->recv_ms) / (float)(b->recv_ms - a->recv_ms), out);
    return 1;
}

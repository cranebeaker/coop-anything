#include "coop_scene.h"

// Differences of unsigned times stay right when the clock wraps.

// CoopSceneOwn.state
#define OWN_HELD    1
#define OWN_SOON    2   // starts at ms
#define OWN_DUE     3   // for coop_scene_next_start
#define OWN_PLAYING 4   // since ms

void coop_scene_init(CoopScene* s)
{
    CoopScene zero = {0};
    *s = zero;
    s->slot = -1;
}

static CoopSceneOwn* find_own(CoopScene* s, unsigned int scene) // 0 = a free place
{
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) if (s->own[i].scene == scene) return &s->own[i];
    return 0;
}

static int was_seen(const CoopScene* s, unsigned int scene)
{
    for (int i = 0; i < COOP_SCENE_SEEN; i++) if (s->seen[i] == scene) return 1;
    return 0;
}

static void set_own(CoopSceneOwn* o, unsigned int scene, int state, unsigned int ms)
{
    o->scene = scene;
    o->state = state;
    o->ms = ms;
}

// ================= the game side =================

int coop_scene_hold(CoopScene* s, unsigned int scene, int kind)
{
    CoopSceneOwn* o = scene ? find_own(s, scene) : 0;
    if (o) return o->state == OWN_PLAYING ? COOP_SCENE_RUNNING : COOP_SCENE_WAIT;
    if (!scene || !(s->connected || s->grace) || (o = find_own(s, 0)) == 0) return COOP_SCENE_PLAY;
    set_own(o, scene, OWN_HELD, s->clock_ms);
    o->pull = kind == COOP_SCENE_PULL;
    return COOP_SCENE_WAIT;
}

void coop_scene_end(CoopScene* s, unsigned int scene)
{
    CoopSceneOwn* o = scene ? find_own(s, scene) : 0;
    if (!o) return;
    if (o->state == OWN_PLAYING && !was_seen(s, scene)) s->seen[s->seen_next++ % COOP_SCENE_SEEN] = scene;
    set_own(o, 0, 0, 0);
}

unsigned int coop_scene_next_start(CoopScene* s)
{
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) {
        if (s->own[i].state != OWN_DUE) continue;
        s->own[i].state = OWN_PLAYING;
        s->own[i].ms = s->clock_ms;
        return s->own[i].scene;
    }
    return 0;
}

unsigned int coop_scene_waiting(const CoopScene* s, int* at, int* here, int* of)
{
    while (*at < s->waits) {
        const CoopSceneWait* w = &s->wait[(*at)++];
        const CoopSceneOwn* o = find_own((CoopScene*)s, w->scene);
        if (w->pull || w->level != s->level || (o ? o->state != OWN_HELD : was_seen(s, w->scene))) continue;
        *here = w->here;
        *of = w->of;
        return w->scene;
    }
    return 0;
}

void coop_scene_set_ready(CoopScene* s, unsigned int scene, int ready)
{
    for (int i = 0; i < s->waits; i++)
        if (s->wait[i].scene == scene && s->wait[i].level == s->level) s->wait[i].ready = ready;
}

static int is_fresh(const CoopScenePlayer* p, unsigned int now)
{
    return p->known && now - p->ms < COOP_STATE_STALE_MS;
}

static int state_of(const CoopScenePlayer* p, unsigned int scene)
{
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) if (p->entry[i].scene == scene) return p->entry[i].state;
    return 0;
}

static int has_state(const CoopScenePlayer* p, int state)
{
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) if (p->entry[i].state == state) return 1;
    return 0;
}

unsigned int coop_scene_players(const CoopScene* s)
{
    unsigned int mask = 0;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++)
        if (is_fresh(&s->player[i], s->clock_ms) && has_state(&s->player[i], COOP_SCENE_PLAYING)) mask |= 1u << i;
    return mask;
}

// ================= the other players =================

// After this copy stood still (a level load), nobody else has been silent: we did not listen.
static void set_clock(CoopScene* s, unsigned int now)
{
    unsigned int gap = now - s->clock_ms;
    s->clock_ms = now;
    if (gap < 1000) return;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) { s->player[i].ms += gap; s->player[i].up_ms += gap; s->player[i].playing_ms += gap; }
    for (int i = 0; i < s->waits; i++) { s->wait[i].since_ms += gap; s->wait[i].started_ms += gap; }
}

static void heard(CoopScenePlayer* p, int hero, unsigned int level, unsigned int now)
{
    if (!p->known) p->up_ms = now - COOP_SCENE_DOWN_MS; // never seen standing
    if (hero == COOP_HERO_NONE && p->hero == COOP_HERO_DOWN) p->up_ms = now; // bled out: the respawn gets its own time
    p->known = 1;
    p->hero = hero;
    p->level = level;
    p->ms = now;
    if (hero == COOP_HERO_STANDING) p->up_ms = now;
}

void coop_scene_receive(CoopScene* s, int slot, const CoopPlayerState* state, unsigned int now)
{
    if (slot < 0 || slot >= COOP_MAX_PLAYERS || slot == s->slot) return;
    set_clock(s, now);
    CoopScenePlayer* p = &s->player[slot];
    // After a silence it may be a player who started again and counts from 1.
    if (is_fresh(p, now) && (int)(state->hdr.seq - p->seq) <= 0) return;
    p->seq = state->hdr.seq;
    heard(p, state->flags & COOP_FLAG_DEAD || !state->level ? COOP_HERO_NONE :
             state->misc & COOP_MISC_DOWN ? COOP_HERO_DOWN : COOP_HERO_STANDING, state->level, now);
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) p->entry[i] = state->scene[i];
}

void coop_scene_join(CoopScene* s, int slot, unsigned int now)
{
    CoopScenePlayer zero = {0};
    if (slot < 0 || slot >= COOP_MAX_PLAYERS) return;
    set_clock(s, now);
    s->player[slot] = zero;
    s->player[slot].known = 1;
    s->player[slot].up_ms = now;
    s->player[slot].ms = now - COOP_STATE_STALE_MS; // nothing heard yet: its first state counts, whatever its number
}

void coop_scene_leave(CoopScene* s, int slot)
{
    if (slot >= 0 && slot < COOP_MAX_PLAYERS) s->player[slot].known = 0;
}

void coop_scene_alone(CoopScene* s)
{
    s->connected = s->grace = 0;
    s->waits = 0;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) s->player[i].known = 0;
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++)
        if (s->own[i].state == OWN_HELD || s->own[i].state == OWN_SOON) s->own[i].state = OWN_DUE;
}

// ================= every frame =================

void coop_scene_fill(const CoopScene* s, CoopSceneEntry out[COOP_SCENES_PER_PLAYER])
{
    int n = 0;
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) {
        if (!s->own[i].scene) continue;
        out[n].scene = s->own[i].scene;
        out[n++].state = s->own[i].scene == s->wanted ? COOP_SCENE_FAR : s->own[i].state != OWN_HELD ? COOP_SCENE_PLAYING : s->own[i].pull ? COOP_SCENE_PULLS : COOP_SCENE_HELD;
    }
    for (int i = 0; i < s->waits && n < COOP_SCENES_PER_PLAYER; i++) {
        const CoopSceneWait* w = &s->wait[i];
        if (w->level != s->level || find_own((CoopScene*)s, w->scene)) continue;
        out[n].scene = w->scene;
        out[n++].state = was_seen(s, w->scene) ? COOP_SCENE_PLAYED : w->ready ? COOP_SCENE_READY : COOP_SCENE_FAR;
    }
    for (; n < COOP_SCENES_PER_PLAYER; n++) { out[n].scene = 0; out[n].state = 0; }
}

static CoopSceneWait* find_wait(CoopScene* s, unsigned int scene, unsigned int level, unsigned int now)
{
    CoopSceneWait zero = {0};
    for (int i = 0; i < s->waits; i++) if (s->wait[i].scene == scene && s->wait[i].level == level) return &s->wait[i];
    if (s->waits == COOP_SCENE_WAITS) return 0;
    CoopSceneWait* w = &s->wait[s->waits++];
    *w = zero;
    w->scene = scene;
    w->level = level;
    w->since_ms = now;
    w->pull = 1;
    return w;
}

// Which scenes does anyone hold? Forgets the others.
static void collect_waits(CoopScene* s, unsigned int now)
{
    int n = 0;
    for (int i = 0; i < s->waits; i++) { s->wait[i].held = 0; s->wait[i].pull = 1; s->wait[i].inside = 0; }
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        const CoopScenePlayer* p = &s->player[i];
        if (!is_fresh(p, now) || p->hero == COOP_HERO_NONE) continue;
        if (has_state(p, COOP_SCENE_PLAYING)) s->player[i].playing_ms = now;
        for (int k = 0; k < COOP_SCENES_PER_PLAYER; k++) {
            int state = p->entry[k].state;
            CoopSceneWait* w = state == COOP_SCENE_HELD || state == COOP_SCENE_PULLS ? find_wait(s, p->entry[k].scene, p->level, now) : 0;
            if (!w) continue;
            if (w->held < p->hero) w->held = p->hero;
            if (state == COOP_SCENE_HELD) w->pull = 0;
            for (int j = 0; j < COOP_SCENES_PER_PLAYER; j++)
                if (p->entry[j].state == COOP_SCENE_PLAYING) w->inside = p->entry[j].scene;
        }
    }
    for (int i = 0; i < s->waits; i++) if (s->wait[i].held) s->wait[n++] = s->wait[i];
    s->waits = n;
}

// The rules at the top of coop_scene.h. 0 = do not wait for that player, 1 = wait, 2 = is there.
static int counts(const CoopScenePlayer* p, const CoopSceneWait* w, unsigned int now)
{
    int in_grace = now - w->since_ms < COOP_SCENE_GRACE_MS;
    int able = is_fresh(p, now) && p->hero == COOP_HERO_STANDING;
    int state = state_of(p, w->scene);
    if (!p->known) return 0;
    if (able && p->level == w->level && (state == COOP_SCENE_READY || state == COOP_SCENE_HELD || state == COOP_SCENE_PULLS)) return 2;
    if (w->inside && state_of(p, w->inside) != COOP_SCENE_PLAYING)
        return now - w->since_ms < COOP_SCENE_AGAIN_MS || now - p->playing_ms < COOP_SCENE_AGAIN_MS; // or it just ended, and the holder has not said so yet
    if (!able)
        return now - p->up_ms < (unsigned int)(p->hero == COOP_HERO_DOWN ? COOP_SCENE_DOWN_MS : COOP_SCENE_GRACE_MS);
    if (p->level != w->level) return in_grace;
    if (state == COOP_SCENE_PLAYING || state == COOP_SCENE_PLAYED) return 0;
    if (!state && !has_state(p, 0)) return 0; // no room to answer
    return has_state(p, COOP_SCENE_HELD) ? in_grace : 1;
}

static void begin(CoopScene* s, unsigned int scene, unsigned int at_ms)
{
    CoopSceneOwn* o = find_own(s, scene);
    if (s->hero != COOP_HERO_STANDING) return;
    if (o ? o->state != OWN_HELD : was_seen(s, scene) || (o = find_own(s, 0)) == 0) return; // had it already
    set_own(o, scene, OWN_SOON, at_ms);
}

// Everyone a scene that cannot wait, or shall not wait any longer, starts for, one bit per slot.
static unsigned int pulled(const CoopScene* s, const CoopSceneWait* w, unsigned int now)
{
    unsigned int all = 0, holders = 0;
    int old = was_seen(s, w->scene);
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        const CoopScenePlayer* p = &s->player[i];
        int state = state_of(p, w->scene);
        if (!is_fresh(p, now) || p->hero != COOP_HERO_STANDING || p->level != w->level) continue;
        if (state == COOP_SCENE_PLAYING || state == COOP_SCENE_PLAYED) { old = 1; continue; }
        if (state == COOP_SCENE_PULLS || state == COOP_SCENE_HELD || state == COOP_SCENE_READY) holders |= 1u << i;
        if (!w->inside || state_of(p, w->inside) == COOP_SCENE_PLAYING) all |= 1u << i;
    }
    return old ? holders : all | holders;
}

static void judge(CoopScene* s, CoopSceneWait* w, unsigned int now)
{
    unsigned int mask = 0;
    w->here = w->of = 0;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        int c = counts(&s->player[i], w, now);
        w->of += c != 0;
        w->here += c == 2;
        if (c == 2) mask |= 1u << i;
    }
    int at_once = w->pull || (s->now_scene == w->scene && s->now_level == w->level);
    if (s->slot != COOP_HOST_SLOT || w->held != COOP_HERO_STANDING || (!at_once && w->here < w->of)) return;
    if (w->started && now - w->started_ms < COOP_SCENE_AGAIN_MS) return;
    if (at_once) mask = pulled(s, w, now);
    if (!mask) return; // a state that names one scene twice
    w->started = 1;
    w->started_ms = now;
    w->mask = (unsigned char)mask;
    w->at_ms = now + (mask & (mask - 1) ? COOP_SCENE_LEAD_MS : 0); // alone: at once
    w->announce = mask != 1u << COOP_HOST_SLOT;
    if (mask & 1u << COOP_HOST_SLOT) begin(s, w->scene, w->at_ms);
}

static const CoopSceneWait* to_start(const CoopScene* s)
{
    const CoopSceneWait* best = 0;
    int best_here = 0;
    for (int i = 0; s->slot == COOP_HOST_SLOT && i < s->waits; i++) {
        const CoopSceneWait* w = &s->wait[i];
        const CoopSceneOwn* o = find_own((CoopScene*)s, w->scene);
        int here = w->here + (o && o->state == OWN_HELD ? COOP_MAX_PLAYERS : 0);
        if (w->pull || w->held != COOP_HERO_STANDING || (w->started && s->clock_ms - w->started_ms < COOP_SCENE_AGAIN_MS)) continue;
        if (!best || here > best_here) { best = w; best_here = here; }
    }
    return best;
}

unsigned int coop_scene_to_start(const CoopScene* s)
{
    const CoopSceneWait* w = to_start(s);
    return w ? w->scene : 0;
}

void coop_scene_start_now(CoopScene* s)
{
    const CoopSceneWait* w = to_start(s);
    if (!w) return;
    s->now_scene = w->scene;
    s->now_level = w->level;
}

void coop_scene_forget(CoopScene* s)
{
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) set_own(&s->own[i], 0, 0, 0);
    for (int i = 0; i < COOP_SCENE_SEEN; i++) s->seen[i] = 0;
}

void coop_scene_tick(CoopScene* s, int slot, int hero, unsigned int level, unsigned int now)
{
    set_clock(s, now);
    if (slot != s->slot) { // whoever had the new one, it is ours now
        coop_scene_leave(s, s->slot);
        coop_scene_leave(s, slot);
        s->slot = slot;
    }
    s->connected = slot >= 0;
    if (s->connected) { s->grace = 1; s->online_ms = now; }
    else if (s->grace && now - s->online_ms >= COOP_SCENE_GRACE_MS) coop_scene_alone(s);

    if (s->hero != COOP_HERO_NONE && (hero == COOP_HERO_NONE || level != s->level)) coop_scene_forget(s);
    s->hero = hero;
    s->level = level;
    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++) {
        CoopSceneOwn* o = &s->own[i];
        // Held without a hero: a scene may come before there is one. The others cannot see that.
        if (o->state == OWN_HELD && hero == COOP_HERO_NONE && now - o->ms >= COOP_SCENE_GRACE_MS) o->state = OWN_DUE;
        if (o->state == OWN_PLAYING && now - o->ms >= COOP_SCENE_MAX_MS) coop_scene_end(s, o->scene);
    }

    if (s->connected) {
        heard(&s->player[slot], hero, level, now);
        coop_scene_fill(s, s->player[slot].entry);
    }
    collect_waits(s, now);
    for (int i = 0; i < s->waits; i++) judge(s, &s->wait[i], now);
    s->now_scene = 0;

    for (int i = 0; i < COOP_SCENES_PER_PLAYER; i++)
        if (s->own[i].state == OWN_SOON && (int)(now - s->own[i].ms) >= 0) s->own[i].state = OWN_DUE;
}

// ================= the start message =================

int coop_scene_outgoing(CoopScene* s, CoopMessage* out)
{
    CoopMessage zero = {0};
    for (int i = 0; i < s->waits; i++) {
        CoopSceneWait* w = &s->wait[i];
        if (!w->announce) continue;
        w->announce = 0;
        *out = zero;
        out->kind = COOP_MSG_SCENE_START;
        out->to = COOP_SLOT_ALL;
        out->id = w->scene;
        out->type = w->mask;
        out->amount = (short)w->at_ms;
        return 1;
    }
    return 0;
}

void coop_scene_start(CoopScene* s, const CoopMessage* msg, unsigned int host_ms, unsigned int now)
{
    int in = (short)((unsigned short)msg->amount - (unsigned short)host_ms);
    if (in < 0) in = 0;                                       // the message was late
    if (in > COOP_SCENE_LEAD_MS) in = COOP_SCENE_LEAD_MS;     // the clocks are not known well yet
    if (s->slot >= 0 && msg->type >> s->slot & 1) begin(s, msg->id, now + (unsigned int)in);
}

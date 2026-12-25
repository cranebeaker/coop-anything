// The host's admin commands, the game side: what each does in this copy. The network part is in
// coop_game.c, the checkpoint list in ol_world.h, waiting scenes in coop_scene.c.
// Included by dinput8proxy.c, after ol_scene.h.
//
// No damage uses the game's own god mode, which also refuses killing animations, bleeding and falls.
// The hooks in ol_revive.h let the deaths through that the level itself orders: the player would be
// stuck where the story wants a death, or at the bottom of a pit.
//
// A player is moved with the engine's SetLocation, collision check included, to a place beside the
// other one that a body can walk to in a straight line and stand on.

#define HERO_FALL_START_OFF      0x7CBC     /* x, y, z where the fall began */
#define PC_BATTERIES_OFF         0x0C80     /* NumBatteries, MaxNumBatteries, NumBandages, MaxNumBandages */
#define LINE_CHECK_RVA           0x0056F030
#define CYLINDER_EXTENT_RVA      0x0039EAA0 /* (actor, FVec* out) */
#define TRACE_LEVEL              0x2086u    /* what the script's Trace uses without bTraceActors */
#define ADMIN_BESIDE             90.0f
#define ADMIN_APART              45.0f      /* less than that is inside somebody; two bodies side by side have 60, a shed may not */
#define ADMIN_TRY_MS             10000u
#define ADMIN_LOAD_MS            60000u
#define ADMIN_NO_GROUND_MS       3000u      /* then the other's surroundings are not loaded here */

typedef struct { BYTE* next; BYTE* actor; FVec at, normal; float time; int item; BYTE rest[0xD0]; } AdminHit;
typedef int (*fn_LineCheck)(BYTE* world, void* unused, AdminHit* hit, BYTE* source, const FVec* end, const FVec* start,
                            DWORD flags, const FVec* extent, BYTE* light, int unused2);
typedef FVec* (*fn_CylinderExtent)(const BYTE* actor, FVec* out);

static struct {
    int   moving, slot;                     /* to that player's side */
    int   loaded;                           /* has been sent to the host's checkpoint for it */
    DWORD from, until;
    int   supplies;                         /* to be given to the next living hero */
    BYTE* god;                              /* the controller that has our god bit */
    BYTE* ghost;                            /* the hero that has our ghost bit */
} g_admin;

static int AdminIsOn(int cmd) { return coop_game_admin_is_on(&g_game, cmd); }
// A cutscene can wait for an enemy or a friend to notice the player, and would wait for ever: not hidden in there.
static int AdminHidesUs(void) { return AdminIsOn(COOP_ADMIN_ENEMIES_OFF) && !SceneRuns() && !SceneCinematic(Hero()); }

// 1 = nothing of the level between the two points for a body of this size.
static int AdminClear(BYTE* hero, const FVec* from, const FVec* to, const FVec* extent, AdminHit* hit)
{
    memset(hit, 0, sizeof(*hit));
    hit->time = 1.0f;
    hit->item = -1;
    ((fn_LineCheck)(g_moduleBase + LINE_CHECK_RVA))(World(), NULL, hit, hero, to, from, TRACE_LEVEL, extent, NULL, 0);
    return !hit->actor;
}

static float AdminDistance(const FVec* a, const FVec* b)
{
    FVec d = { a->x - b->x, a->y - b->y, a->z - b->z };
    return Length(&d);
}

// A place in direction 0 to 7 and `far` from there, for the middle of this body. 0 = none.
static int AdminSpot(BYTE* hero, const FVec* there, int direction, float far, const FVec* extent, FVec* out)
{
    static const float kSide[8] = { 1.0f, 0.7f, 0.0f, -0.7f, -1.0f, -0.7f, 0.0f, 0.7f };   /* cosine; sine = two further back */
    AdminHit hit;
    CoopPlayerState other;
    int me = g_game.relay.is_host ? COOP_HOST_SLOT : g_game.relay.slot;
    FVec low = { extent->x * 0.5f, extent->y * 0.5f, extent->z * 0.5f };   /* the other one may be crouched, on a step, or against a wall; the engine checks the whole body in the end */
    FVec beside = *there, down, up;
    beside.x += kSide[direction] * far;
    beside.y += kSide[(direction + 6) & 7] * far;
    if (!AdminClear(hero, there, &beside, &low, &hit)) return 0;
    down = beside;
    down.z -= 150.0f;
    if (AdminClear(hero, &beside, &down, &low, &hit) || hit.normal.z < 0.7f) return 0;
    up = hit.at;
    up.z += 2.0f;
    down = up;
    up.z += low.z + 2.0f;                                    /* room to stand */
    if (!AdminClear(hero, &down, &up, &low, &hit)) return 0;
    *out = down;
    out->z += low.z;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++)
        if (i != me && coop_interp_sample(&g_game.interp, i, GetTickCount(), &other) && other.level == LevelId() &&
            AdminDistance((const FVec*)other.pos, out) < ADMIN_APART) return 0;
    return 1;
}

static int AdminIsFree(BYTE* hero)
{
    int mode = hero[OLPAWN_LOCOMOTION_OFF];
    return !SceneCinematic(hero) && !hero[OLPAWN_SPECIAL_OFF] && (mode == 0 || mode == 1 || mode == 30);   /* walking, falling, looking through the camcorder */
}

static void AdminFace(BYTE* hero, BYTE* pc, int yaw)
{
    FRot rot = { 0, yaw, 0 };
    *(FRot*)(hero + ACTOR_ROTATION_OFF) = *(FRot*)(pc + ACTOR_ROTATION_OFF) = *(FRot*)(hero + HERO_EYE_ROTATION_OFF) = rot;
}

// Puts the free hero beside that player, looking the same way. 0 = no room there.
static int AdminPlace(BYTE* hero, const CoopPlayerState* to, int first)
{
    static const float kFar[4] = { ADMIN_BESIDE, 130.0f, 65.0f, 50.0f };
    FVec extent, spot, was = *(const FVec*)(hero + ACTOR_LOCATION_OFF);
    BYTE* pc = HeroController(hero);
    ((fn_CylinderExtent)(g_moduleBase + CYLINDER_EXTENT_RVA))(hero, &extent);
    if (!pc || !(extent.x > 5.0f && extent.x < 100.0f && extent.z > 10.0f && extent.z < 200.0f)) return 0;
    for (int i = 0; i < 32; i++) {
        if (!AdminSpot(hero, (const FVec*)to->pos, (first + i) & 7, kFar[i / 8], &extent, &spot)) continue;
        if (!((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), hero, &spot, 0, 0, 0)) continue;
        const FVec* now = (const FVec*)(hero + ACTOR_LOCATION_OFF);
        if (AdminDistance(now, &spot) > 40.0f || AdminDistance(now, (const FVec*)to->pos) < ADMIN_APART) {   /* the engine pushed it out of something: who knows where to */
            ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), hero, &was, 0, 1, 0);
            continue;
        }
        AdminFace(hero, pc, (int)(to->yaw * (65536.0f / 360.0f)));
        memset(hero + ACTOR_VELOCITY_OFF, 0, sizeof(FVec));
        *(FVec*)(hero + HERO_FALL_START_OFF) = *now;         /* else a fall is measured from the old place */
        return 1;
    }
    return 0;
}

static void AdminMoveTo(int slot)
{
    g_admin.moving = 1;
    g_admin.slot = slot;
    g_admin.loaded = 0;
    g_admin.from = GetTickCount();
    g_admin.until = g_admin.from + ADMIN_TRY_MS;
}

// To the host's checkpoint, also from the main menu. ol_world.h does it, and tries again.
static void AdminLoad(DWORD now)
{
    g_admin.loaded = 1;
    g_admin.until = now + ADMIN_LOAD_MS;
    g_wld.load = g_wld.again = 1;
    g_wld.home = g_wld.menuWait = 0;
}

static void AdminMoveTick(BYTE* hero, DWORD now)
{
    CoopPlayerState to;
    int me = g_game.relay.is_host ? COOP_HOST_SLOT : g_game.relay.slot;
    if (!g_admin.moving) return;
    if (!g_game.relay.started || me < 0) { g_admin.moving = 0; return; }
    if ((int)(now - g_admin.until) >= 0) {
        log_write("[ADMIN] gave up: not free in time, or no room beside the other player");
        g_admin.moving = 0;
        return;
    }
    if (now - g_admin.from < 200u * (unsigned)me) return;    /* one after the other, so that each sees where the last one went */
    if (!coop_interp_sample(&g_game.interp, g_admin.slot, now, &to) || !to.level || to.flags & COOP_FLAG_DEAD) return;
    if (!hero && Hero()) { g_admin.until = now + (g_admin.loaded ? ADMIN_LOAD_MS : ADMIN_TRY_MS); return; }   /* dead: comes back by himself */
    int there = hero && to.level == LevelId();
    if (!there) {
        if (!me) g_admin.moving = 0;                         /* the host does not leave its chapter for a friend */
        else if (!g_admin.loaded && (!hero || !LevelId() || !SceneCinematic(hero))) AdminLoad(now);   /* the main menu has the camera as well */
        return;
    }
    const unsigned int kStands = 1u << 0 | 1u << 16 | 1u << 29 | 1u << 30;   /* walking, crawling freely, inventory, camcorder */
    if (to.pose.mode > 31 || !(kStands >> to.pose.mode & 1) || !AdminIsFree(hero) || (g_admin.loaded && !g_wld.resumed)) return;
    if (AdminPlace(hero, &to, me)) {
        log_write("[ADMIN] moved to the other player");
        g_admin.moving = 0;
        return;
    }
    if (me && !g_admin.loaded && now - g_admin.from > ADMIN_NO_GROUND_MS) AdminLoad(now);
}

static void AdminSupplies(BYTE* hero)
{
    BYTE* pc = HeroController(hero);
    if (!pc) return;
    int* n = (int*)(pc + PC_BATTERIES_OFF);
    for (int i = 0; i < 4; i += 2) if (n[i + 1] > 0 && n[i + 1] < 1000 && n[i] < n[i + 1]) n[i] = n[i + 1];
    ((fn_UpdatePockets)(g_moduleBase + UPDATE_POCKETS_RVA))(hero);
    g_admin.supplies = 0;
    log_write("[ADMIN] batteries and bandages filled up");
}

// Every frame: the game's own code may have changed these, and a level load brings a new hero.
static void AdminToggles(BYTE* hero)
{
    BYTE* pc = hero ? HeroController(hero) : NULL;
    if (AdminIsOn(COOP_ADMIN_NO_DAMAGE)) {
        if (pc && !(*(DWORD*)(pc + PC_GOD_OFF) & PC_GOD)) { *(DWORD*)(pc + PC_GOD_OFF) |= PC_GOD; g_admin.god = pc; }
    } else if (g_admin.god && pc) {
        if (g_admin.god == pc) *(DWORD*)(pc + PC_GOD_OFF) &= ~PC_GOD;
        g_admin.god = NULL;
    }
    if (!hero) return;
    DWORD* flags = g_held.hero == hero ? &g_held.flags : (DWORD*)(hero + HERO_FLAGS_OFF);   /* down: a ghost anyway, this is for afterwards */
    if (AdminHidesUs()) {
        if (!(*flags & HERO_GHOST)) { *flags |= HERO_GHOST; g_admin.ghost = hero; }
    } else if (g_admin.ghost) {
        if (g_admin.ghost == hero) *flags &= ~HERO_GHOST;
        g_admin.ghost = NULL;
    }
}

// Every frame, after ReviveTick and SceneTick and before WldTick.
static void AdminTick(void)
{
    BYTE* hero = Hero();
    if (hero && (IsDead(hero) || !HeroController(hero))) hero = NULL;
    AdminToggles(hero);
    AdminMoveTick(hero, GetTickCount());
    if (g_admin.supplies && hero && LevelId()) AdminSupplies(hero);
}

// The player here gets it, by the host's word or as the host.
static void AdminTake(int cmd)
{
    BYTE* hero = Hero();
    if (cmd == COOP_ADMIN_BRING) AdminMoveTo(COOP_HOST_SLOT);
    if (cmd == COOP_ADMIN_SUPPLIES) g_admin.supplies = 1;
    if (cmd == COOP_ADMIN_REVIVE && hero && !IsDead(hero) && !g_finalHit && coop_revive_get_up(&g_revive, GetTickCount())) {
        SetHealth(hero, COOP_REVIVE_HEALTH);                 /* ReviveTick lets the hero go */
        log_write("[ADMIN] up again, by the host");
    }
}

static void AdminReceive(const CoopMessage* m) { if (!g_game.relay.is_host) AdminTake(m->type); }

static int AdminSeesFriend(int slot)                         /* in the host's chapter, alive; slot COOP_SLOT_ALL = anyone */
{
    CoopPlayerState s;
    for (int i = 1; i < COOP_MAX_PLAYERS; i++)
        if ((slot == i || slot == COOP_SLOT_ALL) && coop_interp_sample(&g_game.interp, i, GetTickCount(), &s) &&
            s.level && s.level == LevelId() && !(s.flags & COOP_FLAG_DEAD)) return 1;
    return 0;
}

// 0 = makes no sense now: not the host, no game loaded, nobody waits, nobody is down...
static int AdminCan(int cmd)
{
    const BYTE* hero = Hero();
    if (!g_game.relay.started || !g_game.relay.is_host || !hero || !LevelId()) return 0;
    switch (cmd) {
    case COOP_ADMIN_BRING:       return !IsDead(hero) && coop_relay_player_count(&g_game.relay) > 0;
    case COOP_ADMIN_GOTO:        return !IsDead(hero) && AdminSeesFriend(COOP_SLOT_ALL);
    case COOP_ADMIN_CHECKPOINT:  return WldOrderCheckpoint(0, 0);
    case COOP_ADMIN_START_SCENE: return coop_scene_to_start(&g_game.scene) != 0;
    case COOP_ADMIN_REVIVE:
        if (g_revive.me.state == COOP_REVIVE_DOWN) return 1;
        for (int i = 1; i < COOP_MAX_PLAYERS; i++) if (coop_revive_peer_down(&g_revive, i)) return 1;
        return 0;
    case COOP_ADMIN_NO_DAMAGE:
    case COOP_ADMIN_ENEMIES_OFF:
    case COOP_ADMIN_SUPPLIES:    return 1;
    }
    return 0;
}

// Host, game thread, while WorldIsBusy is 0. slot = a friend's slot or COOP_SLOT_ALL.
// value: toggles 1 = on, 0 = off; COOP_ADMIN_CHECKPOINT 0 = the current one again, 1 = previous, 2 = next.
static void AdminDo(int cmd, int slot, unsigned value)
{
    Line l;
    int ok = AdminCan(cmd) && (slot == COOP_SLOT_ALL || (slot >= 0 && slot < COOP_MAX_PLAYERS));
    if (ok) switch (cmd) {
    case COOP_ADMIN_CHECKPOINT:  ok = value < 3 && WldOrderCheckpoint(value == 1 ? -1 : (int)value / 2, 1); break;
    case COOP_ADMIN_START_SCENE: coop_scene_start_now(&g_game.scene); break;
    case COOP_ADMIN_GOTO:        ok = slot != COOP_SLOT_ALL && AdminSeesFriend(slot); if (ok) AdminMoveTo(slot); break;
    default:
        if (cmd != COOP_ADMIN_BRING && (slot == COOP_HOST_SLOT || slot == COOP_SLOT_ALL)) AdminTake(cmd);
        if (slot != COOP_HOST_SLOT) ok = coop_game_admin(&g_game, cmd, slot, value != 0);
    }
    l.n = 0;
    put(&l, ok ? "[ADMIN] command " : "[ADMIN] not possible now: command "); put_int(&l, cmd);
    put(&l, " player "); put_int(&l, slot); put(&l, " value "); put_int(&l, (int)value);
    log_line(&l);
}

// ================= Test ("admin"), two copies ============================================
// The host gives every command once; each copy checks what it did to its own player and to the picture
// of the other. The guest is walked away before it is brought back, and quits to the main menu to be
// fetched from there. On a map with an enemy only the enemies are tested: one hunts the host, then the
// guest, must give up when they are switched off, and hunt again when they are switched on.
static float AdminApart(const BYTE* hero, const BYTE* friend_)
{
    return ActorListed(World(), friend_) ? AdminDistance((const FVec*)(hero + ACTOR_LOCATION_OFF), (const FVec*)(friend_ + ACTOR_LOCATION_OFF)) : -1.0f;
}

static int AdminIsGhost(const BYTE* hero) { return (*(const DWORD*)(hero + HERO_FLAGS_OFF) & HERO_GHOST) != 0; }

static int AdminFull(const BYTE* hero, int empty)            /* empty: takes everything away first */
{
    int* n = (int*)(HeroController(hero) + PC_BATTERIES_OFF);
    if (empty) n[0] = n[2] = 0;
    return n[1] > 0 && n[3] > 0 && n[0] == n[1] && n[2] == n[3];
}

// Walks until it is well away from the friend; a wall in the way: tries another direction.
static int AdminWalkAway(BYTE* hero, float apart)
{
    static DWORD turned = 0;
    static FVec from;
    DWORD now = GetTickCount();
    if (apart > 260.0f) { HoldForward(hero, 0); return 1; }
    HoldForward(hero, 1);
    if (now - turned < 1000) return 0;
    if (Moved(hero, &from) < 40) AdminFace(hero, HeroController(hero), ((FRot*)(hero + ACTOR_ROTATION_OFF))->yaw + 10000);
    turned = now;
    from = *(const FVec*)(hero + ACTOR_LOCATION_OFF);
    return 0;
}

static const SceneEntry* AdminSceneNear(const BYTE* hero, FVec* spot)
{
    const SceneEntry* what = NULL;
    float best = 0.0f;
    SceneFind(&kScenes[0]);                                  /* finds all */
    for (int i = 0; i < SCENE_COUNT; i++) {
        if (kScenes[i].kind == SCENE_PULL || !g_scene.found[i] || SceneOpKind(g_scene.found[i]) != 1) continue;
        const BYTE* trigger = *(BYTE**)(g_scene.found[i] + EVENT_ORIGINATOR_OFF);
        if (!trigger || !Readable(trigger, ACTOR_LOCATION_OFF + 12)) continue;
        float d = AdminDistance((const FVec*)(hero + ACTOR_LOCATION_OFF), (const FVec*)(trigger + ACTOR_LOCATION_OFF));
        if (!what || d < best) { what = &kScenes[i]; best = d; *spot = *(const FVec*)(trigger + ACTOR_LOCATION_OFF); }
    }
    return what;
}

static void AdminStepInFront(BYTE* hero, const BYTE* enemy)
{
    FVec to = *(const FVec*)(enemy + ACTOR_LOCATION_OFF);
    const FVec* fwd = (const FVec*)(enemy + OLPAWN_FORWARD_OFF);
    to.x += fwd->x * 250.0f; to.y += fwd->y * 250.0f;
    MovePuppet(hero, &to, (const FRot*)(hero + ACTOR_ROTATION_OFF));
}

// The host turns on NO_DAMAGE to tell the guest that it is its turn, and off when all is done.
static void AdminEnemyTest(BYTE* hero, BYTE* enemy, DWORD ms)
{
    static int step = 0, hurt = 0, before = 0, wasOff = 0, quiet = 0;
    static DWORD at = 0, logged = 0;
    static FVec home;
    DWORD t = ms - at;
    int host = g_game.relay.is_host, next = 0;
    BYTE* friend_ = (BYTE*)g_game.puppets[host ? 1 : 0];
    if (step < 0 || !ActorListed(World(), friend_) || IsDead(hero)) return;
    if (HealthOf(hero) < 95) { hurt++; log_write("[TEST] admin: hit"); }
    SetHealth(hero, 100);
    int off = AdminIsOn(COOP_ADMIN_ENEMIES_OFF);
    if (!host) {                                             /* its turn: in the enemy's way at the start and whenever they are switched on again */
        int turn = AdminIsOn(COOP_ADMIN_NO_DAMAGE);
        if (turn && (!step || (wasOff && !off))) { step = 1; AdminStepInFront(hero, enemy); log_write("[TEST] admin: guest steps in front of the enemy"); }
        wasOff = off;
        if (step == 1 && !turn) { step = -1; log_write("[TEST] admin passed"); }
        return;
    }
    BYTE* bot = EnemyBot(enemy);
    if (!bot) return;
    BYTE* sight = *(BYTE**)(bot + BOT_SIGHT_OFF);
    BYTE* prey = step < 4 ? hero : friend_;
    int sees = Readable(sight, 0x9C) && *(DWORD*)(sight + 0x98) & 1;
    int hunts = bot[BOT_ACTIVITY_OFF] == 5 && *(BYTE**)(bot + BOT_TARGET_OFF) == prey;
    int hits = hurt + (int)g_hitsIn;
    if (ms - logged > 1000) { logged = ms; LogEnemy(enemy, hero, friend_); }
    switch (step) {
    case 0: if (t < 4000) break;
        home = *(FVec*)(hero + ACTOR_LOCATION_OFF);
        *(DWORD*)(enemy + ENEMY_CONFIG_OFF) = (*(DWORD*)(enemy + ENEMY_CONFIG_OFF) & ~ENEMY_IGNORES_PLAYER) | ENEMY_ATTACKS_PLAYER;
        AdminStepInFront(hero, enemy); next = 1; break;
    case 1: case 4:
        if (!hunts || t < 1500) break;
        WldCheck(step == 1 ? "enemy: hunts the host" : "enemy: hunts the guest", 1);
        AdminDo(COOP_ADMIN_ENEMIES_OFF, COOP_SLOT_ALL, 1); quiet = 0; next = 1; break;
    case 2: case 5:
        if (t < 6000) { before = hits; break; }              /* a blow already begun may still land */
        if (!hunts && !sees) quiet++;
        if (t < 14000) break;
        WldCheck("enemy: has lost interest", !hunts && !sees && quiet > 100);
        WldCheck("enemy: hits nobody", hits == before);
        AdminDo(COOP_ADMIN_ENEMIES_OFF, COOP_SLOT_ALL, 0);
        if (step == 2) AdminStepInFront(hero, enemy);
        next = 1; break;
    case 3: case 6:
        if (!hunts || t < 1500) break;
        WldCheck("enemy: hunts again", 1);
        AdminDo(COOP_ADMIN_NO_DAMAGE, COOP_SLOT_ALL, step == 3);
        if (step == 3) MovePuppet(hero, &home, (const FRot*)(hero + ACTOR_ROTATION_OFF));
        else { step = -1; if (!g_wt.failed) log_write("[TEST] admin passed"); return; }
        next = 1; break;
    }
    if (next) { step++; at = ms; }
    else if (t > 60000) { WldCheck("the next step came in time", 0); step = -1; }
}

static void AdminTest(BYTE* hero, DWORD ms)
{
    static BYTE* enemy = NULL;                               /* the map has one */
    static int step = 0, base = -1, seen = -1;
    static DWORD at = 0;
    static BYTE* first;
    static FVec home;
    DWORD t = ms - at;
    int host = g_game.relay.is_host, next = 0;
    BYTE* friend_ = (BYTE*)g_game.puppets[host ? 1 : 0];
    BYTE* pc = HeroController(hero);
    if (step < 0 || !pc) return;
    if (!step && !enemy) enemy = FirstEnemy();
    if (enemy) { if (ActorListed(World(), enemy)) AdminEnemyTest(hero, enemy, ms); return; }
    float apart = AdminApart(hero, friend_);
    const WldName* cps = WldCheckpoints();
    int here = g_wld.resumed && cps && WldGame() ? WldCheckpointHere(WldGame(), cps) : -1;
    int walks = hero[ACTOR_PHYSICS_OFF] == PHYS_WALKING, beside = apart > 40.0f && apart < 200.0f, up = g_revive.me.state == COOP_REVIVE_UP;
    if (seen != step) { Line l; l.n = 0; put(&l, "[TEST] admin step "); put_int(&l, step); put(&l, " apart="); put_int(&l, (int)apart); log_line(&l); seen = step; }
    if (host) switch (step) {
    case 0: if (apart < 0.0f || t < 4000) break;
        base = here;
        WldCheck("what makes sense at the start", AdminCan(COOP_ADMIN_BRING) && AdminCan(COOP_ADMIN_GOTO) && AdminCan(COOP_ADMIN_CHECKPOINT) && !AdminCan(COOP_ADMIN_REVIVE) && !AdminCan(COOP_ADMIN_START_SCENE));
        next = 1; break;
    case 1: if (apart < 200.0f || t < 3500) break;
        AdminDo(COOP_ADMIN_BRING, COOP_SLOT_ALL, 0); next = 1; break;
    case 2: if (!beside) break;
        WldCheck("host: the friend is beside me", 1); next = 1; break;
    case 3: if (t < 2500) break;
        AdminFull(hero, 1); AdminDo(COOP_ADMIN_SUPPLIES, COOP_SLOT_ALL, 0); next = 1; break;
    case 4: if (apart < 200.0f || t < 3500) break;
        WldCheck("host: has full supplies", AdminFull(hero, 0));
        AdminDo(COOP_ADMIN_GOTO, 1, 0); next = 1; break;
    case 5: if (!beside) break;
        WldCheck("host: went to the friend", 1); next = 1; break;
    case 6: if (t < 1000 || !walks) break;
        AdminDo(COOP_ADMIN_NO_DAMAGE, COOP_SLOT_ALL, 1); next = 1; break;
    case 7: if (t < 500) break;
        Hurt(hero); WldCheck("host: no damage", AdminIsOn(COOP_ADMIN_NO_DAMAGE) && HealthOf(hero) == 100 && up); next = 1; break;
    case 8: if (t < 9000) break;
        AdminDo(COOP_ADMIN_NO_DAMAGE, COOP_SLOT_ALL, 0); next = 1; break;
    case 9: if (!coop_revive_peer_down(&g_revive, 1) || t < 2500) break;
        WldCheck("host: may revive", AdminCan(COOP_ADMIN_REVIVE)); AdminDo(COOP_ADMIN_REVIVE, 1, 0); next = 1; break;
    case 10: if (coop_revive_peer_down(&g_revive, 1) || t < 2500) break;
        WldCheck("host: the friend is up", 1); Hurt(hero); next = 1; break;
    case 11: if (t < 500) break;
        WldCheck("host: damage counts again, down", !up); AdminDo(COOP_ADMIN_REVIVE, COOP_SLOT_ALL, 0); next = 1; break;
    case 12: if (t < 500) break;
        WldCheck("host: up again and free", up && !g_held.hero && HealthOf(hero) > COOP_REVIVE_HEALTH - 8);
        AdminDo(COOP_ADMIN_ENEMIES_OFF, COOP_SLOT_ALL, 1); next = 1; break;
    case 13: if (t < 1000) break;
        WldCheck("host: nobody can be seen", AdminIsGhost(hero) && friend_ && AdminIsGhost(friend_));
        AdminDo(COOP_ADMIN_ENEMIES_OFF, COOP_SLOT_ALL, 0); next = 1; break;
    case 14: if (t < 1000) break;
        WldCheck("host: can be seen again", !AdminIsGhost(hero)); next = 1; break;
    case 15: if (t < 1000) break;
        first = hero; AdminDo(COOP_ADMIN_CHECKPOINT, COOP_SLOT_ALL, 0); next = 1; break;
    case 16: if (hero == first || here < 0 || apart < 0.0f || t < 20000) break;
        WldCheck("host: at the same checkpoint again", here == base); AdminDo(COOP_ADMIN_CHECKPOINT, COOP_SLOT_ALL, 1); next = 1; break;
    case 17: if (here != base - 1 || apart < 0.0f || t < 20000) break;
        WldCheck("host: one checkpoint back", 1); AdminDo(COOP_ADMIN_CHECKPOINT, COOP_SLOT_ALL, 2); next = 1; break;
    case 18: if (here != base || apart < 0.0f || t < 20000) break;
        WldCheck("host: one checkpoint further", 1); next = 1; break;
    case 19: { CoopPlayerState s;
        if (!coop_interp_sample(&g_game.interp, 1, GetTickCount(), &s) || s.level) { at = ms; break; }
        if (t < 4000) break;
        AdminDo(COOP_ADMIN_BRING, 1, 0); next = 1; break; }
    case 20: if (!beside) break;
        WldCheck("host: the friend came from the main menu", 1); next = 1; break;
    case 21: if (t < 3000) break; {
        const SceneEntry* what = AdminSceneNear(hero, &home);
        BYTE* event = what ? SceneFind(what) : NULL;
        if (!event) { log_write("[TEST] admin: no scene near"); step = -1; if (!g_wt.failed) log_write("[TEST] admin passed"); return; }
        *(DWORD*)(event + EVENT_ENABLED_OFF) |= 1u;
        MovePuppet(hero, &home, (const FRot*)(hero + ACTOR_ROTATION_OFF));
        next = 1; break; }
    case 22: if (t < 3000) break;
        WldCheck("host: waits at a scene", !g_scene.starts && AdminCan(COOP_ADMIN_START_SCENE)); AdminDo(COOP_ADMIN_START_SCENE, COOP_SLOT_ALL, 0); next = 1; break;
    case 23: if (g_scene.starts) next = 2;
        break;
    } else switch (step) {
    case 0: if (apart < 0.0f || t < 3000) break;
        WldCheck("guest: may not do anything", !AdminCan(COOP_ADMIN_BRING) && !AdminCan(COOP_ADMIN_SUPPLIES) && !AdminCan(COOP_ADMIN_CHECKPOINT));
        AdminDo(COOP_ADMIN_NO_DAMAGE, COOP_SLOT_ALL, 1); WldCheck("guest: nor does it work", !AdminIsOn(COOP_ADMIN_NO_DAMAGE));
        home = *(FVec*)(hero + ACTOR_LOCATION_OFF);
        next = 1; break;
    case 1: if (AdminWalkAway(hero, apart)) next = 1;
        break;
    case 2: if (!beside) break;
        AdminFull(hero, 1); next = 1; break;
    case 3: if (t < 1000) break;
        WldCheck("guest: beside the host, on the ground, unhurt", beside && walks && HealthOf(hero) == 100); next = 1; break;
    case 4: if (!AdminFull(hero, 0)) break;
        WldCheck("guest: has full supplies", 1); next = 1; break;
    case 5: if (AdminWalkAway(hero, apart)) next = 1;
        break;
    case 6: if (!AdminIsOn(COOP_ADMIN_NO_DAMAGE)) break; {
        FVec to = *(FVec*)(hero + ACTOR_LOCATION_OFF);       /* a short fall that counts as a long one: high above this yard something of the level kills on touch */
        to.z += 150.0f;
        MovePuppet(hero, &to, (const FRot*)(hero + ACTOR_ROTATION_OFF));
        hero[ACTOR_PHYSICS_OFF] = PHYS_FALLING;
        first = hero;
        next = 1; break; }
    case 7: if (!walks) ((FVec*)(hero + HERO_FALL_START_OFF))->z = home.z + 2500.0f;
        if (t < 1500 || !walks) break;
        Hurt(hero);
        WldCheck("guest: no damage from a deep fall or a hit", hero == first && HealthOf(hero) == 100 && up && !IsDead(hero)); next = 1; break;
    case 8: if (AdminIsOn(COOP_ADMIN_NO_DAMAGE)) { at = ms; break; }
        if (t < 500) break;
        Hurt(hero); next = 1; break;
    case 9: if (up && t < 2000) break;                       /* the hero notices at its next update */
        WldCheck("guest: damage counts again, down", !up); next = 1; break;
    case 10: if (!up) break;
        next = 1; break;
    case 11: if (t < 300) break;
        WldCheck("guest: up again, by the host", !g_held.hero && HealthOf(hero) > COOP_REVIVE_HEALTH - 8); next = 1; break;
    case 12: if (!AdminIsOn(COOP_ADMIN_ENEMIES_OFF)) { at = ms; break; }
        if (t < 300) break;
        WldCheck("guest: cannot be seen", AdminIsGhost(hero)); next = 1; break;
    case 13: if (AdminIsOn(COOP_ADMIN_ENEMIES_OFF)) { at = ms; break; }
        if (t < 300) break;
        WldCheck("guest: can be seen again", !AdminIsGhost(hero)); base = here; first = hero; next = 1; break;
    case 14: if (hero == first || here < 0) break;
        WldCheck("guest: at the same checkpoint again", here == base); next = 1; break;
    case 15: if (here != base - 1) break;
        WldCheck("guest: one checkpoint back", 1); next = 1; break;
    case 16: if (here != base) break;
        WldCheck("guest: one checkpoint further", 1); next = 1; break;
    case 17: if (t < 25000) break;                           /* the host looks for 20 s */
        WldQuitToMenu(hero); next = 1; break;
    case 18: if (!WldAtMainMenu()) break;
        next = 1; break;
    case 19: if (WldAtMainMenu() || !beside || !walks) break;
        WldCheck("guest: fetched from the main menu", here == base); first = hero;
        { FVec none; if (!AdminSceneNear(hero, &none)) { step = -1; if (!g_wt.failed) log_write("[TEST] admin passed"); return; } }
        next = 1; break;
    case 20: if (g_scene.starts) next = 2;
        break;
    }
    if (next == 2) {
        WldCheck("the waiting scene started, once", g_scene.starts == 1);
        if (!g_wt.failed) log_write("[TEST] admin passed");
        step = -1;
        return;
    }
    if (next) { step++; at = ms; }
    else if (t > 60000) { WldCheck("the next step came in time", 0); step = -1; }
}

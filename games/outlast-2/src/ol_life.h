// Life and death of the puppets: which level a player is in, what a dead player looks like,
// and the test that takes a client through death, a checkpoint, a map change and quitting.
// Included by dinput8proxy.c in two parts: this one before the co-op callbacks.
#ifndef OL_LIFE_H
#define OL_LIFE_H

#define UPDATE_COMPONENTS_RVA 0x003C3550   /* what Actor.SetHidden (0x4E0560) calls after changing the flag */
#define ACTOR_FLAGS1_OFF      0x00F0
#define ACTOR_HIDDEN          0x2u         /* bHidden */
#define ACTOR_FLAGS2_OFF      0x00F4
#define ACTOR_COLLIDES        0x80000000u  /* bCollideActors */
#define HERO_DEATH_TIME_OFF   0x7F68       /* world time of death; the game respawns the hero 7 s later. 0 = alive */
#define SET_COLLISION_VTBL    0x03D8       /* AActor: collide, block, ignore encroachers */
typedef void (*fn_SetCollision)(BYTE* actor, int collide, int block, int ignoreEncroachers);
typedef void (*fn_UpdateComponents)(BYTE* actor, int transformOnly);

#define VTBL_CALL(type, obj, off) (*(type*)(*(BYTE**)(obj) + (off)))
#define TAKE_DAMAGE_VTBL      0x0CB8       /* OLHero.NativeTakeDamage */
typedef void (*fn_TakeDamage)(BYTE* hero, int amount, void* instigator, BYTE type, const FVec* momentum, int unknown);

#define WORLDINFO_GAME_OFF    0x06C8
#define GAME_CHECKPOINT_OFF   0x04F0       /* OLGame.CurrentCheckpointName */
#define CHECKPOINT_NAME_OFF   0x0370       /* OLCheckpoint */
#define CHECKPOINT_LEVEL_OFF  0x0378       /* OLCheckpoint.PersistentLevelName */
#define START_AT_VTBL         0x0AD0       /* OLPlayerController.StartNewGameAtCheckpoint */
typedef void (*fn_StartAtCheckpoint)(BYTE* controller, const FStr* name, int save);

static BYTE* OlGame(void)
{
    CoopTArray actors;
    const BYTE* level = *(const BYTE* const*)(World() + 0x88);   /* PersistentLevel; its first actor is WorldInfo */
    if (!Readable(level, ULEVEL_ACTORS_OFF + 16) || !ReadArray(level + ULEVEL_ACTORS_OFF, 100000, &actors) || !actors.Num) return NULL;
    if (!Readable(actors.Data[0], WORLDINFO_GAME_OFF + 8)) return NULL;
    BYTE* game = *(BYTE**)((BYTE*)actors.Data[0] + WORLDINFO_GAME_OFF);
    return Readable(game, GAME_CHECKPOINT_OFF + 8) ? game : NULL;
}

// Really dying, with the respawn on its way. Health alone will not do: it may be 0 on a player
// who is down and can still be revived.
static int IsDead(const BYTE* hero)
{
    return Readable(hero, HERO_DEATH_TIME_OFF + 4) && *(const float*)(hero + HERO_DEATH_TIME_OFF) > 0.0f;
}

// The checkpoint actor with this name, or with name 0 the one that follows the current one.
// (The game keeps a list at 0x219F9E8, but loses it on every full map load after the first.)
typedef int (*fn_IsNextCheckpoint)(uintptr_t name);
#define IS_NEXT_RVA           0x00F8B000
static BYTE* FindCheckpoint(uintptr_t name)
{
    static BYTE* last = NULL;
    CoopTArray levels, actors;
    char cls[16];
    if (name && ActorListed(World(), last) && Readable(last, CHECKPOINT_LEVEL_OFF + 8) &&
        ObjName(*(void**)(last + UOBJECT_CLASS_OFF), cls, sizeof(cls)) && StrEq(cls, "OLCheckpoint") &&
        *(uintptr_t*)(last + CHECKPOINT_NAME_OFF) == name) return last;
    if (!ReadArray(World() + UWORLD_LEVELS_OFF, 4096, &levels)) return NULL;
    for (int li = 0; li < levels.Num; li++) {
        if (!Readable(levels.Data[li], ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) continue;
        if (!ReadArray((BYTE*)levels.Data[li] + ULEVEL_ACTORS_OFF, 100000, &actors)) continue;
        for (int ai = 0; ai < actors.Num; ai++) {
            BYTE* a = (BYTE*)actors.Data[ai];
            if (!Readable(a, CHECKPOINT_LEVEL_OFF + 8)) continue;
            uintptr_t is = *(uintptr_t*)(a + CHECKPOINT_NAME_OFF);
            if (name && is != name) continue;                /* cheap test first: names are compared last */
            if (!ObjName(*(void**)(a + UOBJECT_CLASS_OFF), cls, sizeof(cls)) || !StrEq(cls, "OLCheckpoint")) continue;
            if (name) return last = a;
            if (((fn_IsNextCheckpoint)(g_moduleBase + IS_NEXT_RVA))(is)) return a;
        }
    }
    return NULL;
}

// The chapter the player is in, e.g. "BurntForest_Persistent": the one of the last checkpoint.
// The world's own name will not do, because it stays "Crash_Persistent" when the next chapter is
// streamed in. Returns 0 at the main menu and for a moment during a load, so no puppet is shown.
// shortcut: two friends on either side of a chapter border lose sight of each other until both
// have reached the new chapter's first checkpoint.
static int LevelName(char* out, int cap)
{
    if (!Readable(World(), UWORLD_TICK_GROUP_OFF + 4)) return 0;
    const BYTE* game = OlGame();
    uintptr_t now = game ? *(const uintptr_t*)(game + GAME_CHECKPOINT_OFF) : 0;
    const BYTE* cp = now ? FindCheckpoint(now) : NULL;
    return cp && NameByIndex(*(const int*)(cp + CHECKPOINT_LEVEL_OFF), out, cap);
}

// The same number in every copy that is in this chapter. 0 = not in a chapter. In lower case,
// because the name table keeps the spelling it met first, which may differ between copies.
static unsigned int LevelId(void)
{
    char name[128];
    int n = 0;
    if (!LevelName(name, sizeof(name))) return 0;
    for (; name[n]; n++) if (name[n] >= 'A' && name[n] <= 'Z') name[n] += 32;
    unsigned int h = coop_hash(name, n);
    return h ? h : 1;
}

static void SetCollision(BYTE* actor, int collide)
{
    (*(fn_SetCollision*)(*(BYTE**)actor + SET_COLLISION_VTBL))(actor, collide, 0, 1);
}

// A new hero that touches nothing: not a checkpoint, not any other trigger. Its start-up code
// turns collision on whatever the class defaults say, and SpawnActor fires touches. So it is
// made high above the map, collision goes off, and only then does it move into place.
static BYTE* SpawnWithoutTouch(void* cls, void** table, const FVec* loc, const FRot* rot)
{
    FVec above = { loc->x, loc->y, loc->z + 50000.0f };
    BYTE* actor = ((fn_SpawnActor)(g_moduleBase + SPAWN_ACTOR_RVA))(World(), cls, 0, &above, rot, NULL, 1, 0, NULL, NULL, 0);
    if (!actor) return NULL;
    *(void***)actor = table;                                 /* before anything that needs a controller */
    SetCollision(actor, 0);
    ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), actor, loc, 0, 1, 0);
    return actor;
}

// A dead player's puppet stays where it died, unseen, until that player respawns.
// shortcut: no falling animation; play one before hiding when special moves are sent.
static void HidePuppet(BYTE* puppet, int hide)
{
    DWORD* flags = (DWORD*)(puppet + ACTOR_FLAGS1_OFF);
    if (!(*flags & ACTOR_HIDDEN) == !hide) return;
    *flags ^= ACTOR_HIDDEN;
    ((fn_UpdateComponents)(g_moduleBase + UPDATE_COMPONENTS_RVA))(puppet, 0);
}

static void DestroyPuppet(BYTE* puppet)
{
    if (!ActorListed(World(), puppet) || !IsPuppet(puppet)) return;
    int ok = ((fn_DestroyActor)(g_moduleBase + DESTROY_ACTOR_RVA))(World(), puppet, 0);
    log_write(ok && !ActorListed(World(), puppet) ? "[PUPPET] destroyed" : "[PUPPET ERROR] the engine refused to destroy it");
}

#else  // ================= second part: the test =================================================
// COOP_TEST=life with -Pair. The client goes through every event; the host watches its puppet, and so
// does every further client, which quits after that.

#define ACTOR_TOUCHING_OFF    0x0160       /* TArray<AActor*> */
#define UWORLD_FORCE_GC_OFF   0x0258
#define REACHED_VTBL          0x07B8       /* OLGame.CheckpointReached(name): writes the save */
typedef void (*fn_CheckpointReached)(BYTE* game, uintptr_t name);

static int g_lifeFailures = 0;
static void LifeCheck(const char* what, int ok)
{
    Line l;
    l.n = 0;
    put(&l, ok ? "[LIFE] ok: " : "[LIFE ERROR] failed: "); put(&l, what);
    log_line(&l);
    g_lifeFailures += !ok;
}

static FStr Wide(const char* s, WORD* buf, int cap)
{
    int n = 0;
    while (s[n] && n < cap - 1) { buf[n] = (WORD)s[n]; n++; }
    buf[n++] = 0;
    FStr r = { buf, n, n };
    return r;
}

static int TouchCount(const BYTE* actor) { return *(const int*)(actor + ACTOR_TOUCHING_OFF + 8); }

// Puts the puppet on every trigger: it must touch none. Then once with collision on, to show
// that this check can fail.
static void LifeTouch(BYTE* puppet)
{
    CoopTArray levels, actors;
    char name[64];
    FVec back = *(FVec*)(puppet + ACTOR_LOCATION_OFF);
    int triggers = 0, touched = 0, control = 0;
    Line l;
    if (!ReadArray(World() + UWORLD_LEVELS_OFF, 4096, &levels)) return;
    for (int li = 0; li < levels.Num && !control; li++) {
        if (!Readable(levels.Data[li], ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) continue;
        if (!ReadArray((BYTE*)levels.Data[li] + ULEVEL_ACTORS_OFF, 100000, &actors)) continue;
        for (int ai = 0; ai < actors.Num && !control; ai++) {
            BYTE* a = (BYTE*)actors.Data[ai];
            if (!Readable(a, ACTOR_TOUCHING_OFF + 16) || !(*(DWORD*)(a + ACTOR_FLAGS2_OFF) & ACTOR_COLLIDES)) continue;
            if (!ObjName(*(void**)(a + UOBJECT_CLASS_OFF), name, 8) || !StrEq(name, "Trigger")) continue; /* Trigger, TriggerVolume... */
            FVec at = *(FVec*)(a + ACTOR_LOCATION_OFF);
            triggers++;
            ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), puppet, &at, 0, 1, 0);
            touched += TouchCount(puppet);
            SetCollision(puppet, 1);
            ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), puppet, &at, 0, 1, 0);
            control = TouchCount(puppet);
            SetCollision(puppet, 0);
        }
    }
    ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), puppet, &back, 0, 1, 0);
    l.n = 0;
    put(&l, "[LIFE] triggers tried="); put_int(&l, triggers);
    put(&l, " touched=");              put_int(&l, touched);
    put(&l, " with collision on=");    put_int(&l, control);
    log_line(&l);
    LifeCheck("the puppet touches no trigger, and would with collision on", triggers && !touched && control);
}

static void LifeReachNextCheckpoint(void)
{
    BYTE* game = OlGame();
    char name[64];
    Line l;
    BYTE* next = game ? FindCheckpoint(0) : NULL;
    if (!next) { LifeCheck("next checkpoint", 0); return; }
    uintptr_t to = *(uintptr_t*)(next + CHECKPOINT_NAME_OFF);
    l.n = 0;
    put(&l, "[LIFE] reaching checkpoint "); put(&l, NameByIndex((int)to, name, sizeof(name)) ? name : "?");
    log_line(&l);
    VTBL_CALL(fn_CheckpointReached, game, REACHED_VTBL)(game, to);
    LifeCheck("the game took the checkpoint", *(uintptr_t*)(game + GAME_CHECKPOINT_OFF) == to);
}

// Logs the level and the puppet whenever something about them changes.
static void LifeReport(const BYTE* hero, const BYTE* puppet)
{
    static char last[LINE_MAX];
    char name[128];
    CoopTArray levels;
    const BYTE* controller = *(const BYTE* const*)(hero + PAWN_CONTROLLER_OFF);
    int listed = ActorListed(World(), puppet);
    Line l;
    l.n = 0;
    put(&l, "[LIFE] map=");     put(&l, LevelName(name, sizeof(name)) ? name : "?");
    put(&l, " id=0x");          put_hex(&l, LevelId(), 8);
    put(&l, " parts=");         put_int(&l, ReadArray(World() + UWORLD_LEVELS_OFF, 4096, &levels) ? levels.Num : -1);
    put(&l, " hero=0x");        put_hex(&l, (uintptr_t)hero, 16);
    put(&l, " linked=");        put_int(&l, Readable(controller, CONTROLLER_HERO_OFF + 8) && *(const BYTE* const*)(controller + CONTROLLER_HERO_OFF) == hero);
    put(&l, " alive=");         put_int(&l, !IsDead(hero));
    put(&l, " puppet=0x");      put_hex(&l, listed ? (uintptr_t)puppet : 0, 16);
    if (listed) {
        put(&l, " hidden=");    put_int(&l, (*(const DWORD*)(puppet + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN) != 0);
        put(&l, " collides=");  put_int(&l, (*(const DWORD*)(puppet + ACTOR_FLAGS2_OFF) & ACTOR_COLLIDES) != 0);
    }
    log_changed(&l, last);
}

// The others only watch: puppet seen, hidden while its player is dead, seen again, and gone
// while that player is on another map. 1 = seen it all.
static int LifeWatch(const BYTE* puppet)
{
    static const char* const kSeen[6] = { "puppet of a living player is visible", "puppet of a dead player is hidden",
                                          "puppet is visible again after the respawn", "no puppet of a player on another map",
                                          "puppet is back once that player returns",
                                          "the player quit and the puppet is gone at once" };
    static int step = 0;
    const CoopInterpPlayer* p = &g_game.interp.players[1];
    if (step == 5 && !p->active && !ActorListed(World(), puppet)) {   /* only a leave message clears `active` */
        LifeCheck(kSeen[step++], 1);
        if (g_testPlayers > 2) LifeCheck("everyone else is still here", TestPuppets() >= g_testPlayers - 2);
        log_write("[TEST] life passed");
    }
    if (step >= 5 || !p->active) return step > 5;
    const CoopPlayerState* s = &p->buf[p->count - 1].state;
    int listed = ActorListed(World(), puppet);
    int hidden = listed && (*(const DWORD*)(puppet + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN);
    int now = step == 1 ? hidden && (s->flags & COOP_FLAG_DEAD)
            : step == 3 ? !listed && s->level && s->level != LevelId()
            : listed && !hidden && !(s->flags & COOP_FLAG_DEAD);
    if (now) LifeCheck(kSeen[step++], 1);
    return 0;
}

static void LifeQuit(BYTE* controller)
{
    WORD wide[8];
    FStr cmd = Wide("exit", wide, 8), result = { NULL, 0, 0 };
    log_write("[LIFE] quitting");
    VTBL_CALL(fn_ConsoleCommand, controller, CONSOLE_COMMAND_VTBL)(controller, &result, &cmd, 0);
}

static void LifeTest(BYTE* hero, DWORD elapsed)
{
    static int step = 0;
    static DWORD at = 0;                                     /* when the current step began */
    static const BYTE *oldHero, *oldPuppet;
    static unsigned int oldLevel;
    BYTE* puppet = (BYTE*)g_game.puppets[g_testMe == 1 ? 0 : 1];
    BYTE* controller = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    int alive = !IsDead(hero);
    WORD wide[64];
    LifeReport(hero, puppet);
    if (g_testMe != 1) {
        if (!LifeWatch(puppet)) at = elapsed;
        else if (g_testMe && !step && elapsed - at > 6000 && Readable(controller, CONTROLLER_HERO_OFF + 8)) { step = 1; LifeQuit(controller); }
        return;
    }
    if (step == 10 || !Readable(controller, CONTROLLER_HERO_OFF + 8)) return;
    int here = ActorListed(World(), puppet) && IsPuppet(puppet);

    if (step == 0 && here) {
        LifeTouch(puppet);
        oldPuppet = puppet;
        DestroyPuppet(puppet);                               /* behind the co-op code's back, as the game might */
        LifeCheck("DestroyActor took it off the actor list", !ActorListed(World(), puppet));
        *(int*)(World() + UWORLD_FORCE_GC_OFF) = 1;
    } else if (step == 1 && here && elapsed - at > 1500) {
        LifeCheck("a new puppet after DestroyActor and garbage collection", 1);
        *(int*)(World() + UWORLD_FORCE_GC_OFF) = 1;          /* and this one must survive a collection */
        oldPuppet = puppet;
    } else if (step == 2 && elapsed - at > 1500) {
        LifeCheck("the puppet survived a collection", here && puppet == oldPuppet);
        LifeReachNextCheckpoint();
    } else if (step == 3 && elapsed - at > 2000) {
        static const FVec zero = { 0.0f, 0.0f, 0.0f };
        CoopPlayerState down = { 0 };
        int* health = (int*)(hero + PAWN_HEALTH_OFF), was = *health;
        *health = 0;
        LifeCheck("no health alone does not count as dead", GameReadHero(NULL, &down) && !(down.flags & COOP_FLAG_DEAD));
        *health = was;
        oldHero = hero;
        log_write("[LIFE] killing the hero");                /* the game's own "wrong checkpoint" kill, 0xFCA250 */
        VTBL_CALL(fn_TakeDamage, hero, TAKE_DAMAGE_VTBL)(hero, 105, NULL, 6, &zero, 0);
    } else if (step == 4 && !alive && elapsed - at > 1000 && oldPuppet) {
        LifeCheck("no puppet while the local hero is dead", !here);
        oldPuppet = NULL;
        return;
    } else if (step == 4 && alive && hero != oldHero && here) {
        LifeCheck("hero respawned and the puppet came back", 1);
        FStr cp = Wide("CP_Crash_EnterVillage", wide, 64);   /* far away: other parts of the map stream in */
        oldHero = hero;
        log_write("[LIFE] starting at CP_Crash_EnterVillage");
        VTBL_CALL(fn_StartAtCheckpoint, controller, START_AT_VTBL)(controller, &cp, 0);
    } else if (step == 5 && alive && hero != oldHero && here && elapsed - at > 4000) {
        LifeCheck("puppet present after a checkpoint load with streaming", 1);
        oldLevel = LevelId();
        FStr cp = Wide("CP_BF_BurntForestStart", wide, 64);  /* in BurntForest_Persistent */
        log_write("[LIFE] starting at CP_BF_BurntForestStart, on another map");
        VTBL_CALL(fn_StartAtCheckpoint, controller, START_AT_VTBL)(controller, &cp, 0);
    } else if (step == 6 && alive && LevelId() && LevelId() != oldLevel && g_game.relay.slot > 0) {
        LifeCheck("a different level id on the new map", 1);
    } else if (step == 7 && elapsed - at > 3000) {
        LifeCheck("no puppet of the host, who is on the old map", !here);
        FStr cmd = Wide("open Crash_Persistent#CP_Crash_CrashSiteToChopper", wide, 64), result = { NULL, 0, 0 };
        log_write("[LIFE] full map load, back to the host's map");
        VTBL_CALL(fn_ConsoleCommand, controller, CONSOLE_COMMAND_VTBL)(controller, &result, &cmd, 0);
    } else if (step == 8 && here && LevelId() == oldLevel && elapsed - at > 2000) {
        LifeCheck("the host's puppet is back after a full map load", 1);
        if (!g_lifeFailures) log_write("[TEST] life passed");
    } else if (step == 9 && elapsed - at > 6000) {           /* not during the loading movie: the game itself crashes then */
        LifeQuit(controller);
    } else return;
    step++;
    at = elapsed;
}
#endif

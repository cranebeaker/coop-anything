// Down and revive, the game side. The rules are in coop_revive.c.
// Included by dinput8proxy.c, after what it uses.
//
// Every death of the hero ends in one function (HERO_DEATH_RVA). Damage only takes health
// away; the hero's own update then sees 0 health and calls it from one place. That call can
// be refused, and the player goes down instead. All other callers are deaths that cannot be
// survived and are left alone: falling (0xE84839, 0xE848D0, 0xEF4D8A, 0xEF4DDF), kill volumes
// (0xECAF6F), the end of a killing animation (0xEE87C4), drowning and the caught-while-hidden
// moves (0xE72AB5, 0xE72DC5) and a mark in an animation (0xD80D73), such as the landing after a deep fall.
//
// An enemy whose next hit would kill normally plays a killing animation instead, after asking
// CanBeFatalitized. While a friend can help the answer is no, so it hits as usual and the
// player goes down. Death grips and multi-kills do not ask, and still kill.

#define HERO_DEATH_RVA            0x00EE87F0   /* (hero, killer, flag) */
#define HERO_DEATH_BY_DAMAGE_RVA  0x00EE7454   /* where the call for 0 health returns to */
#define HERO_DEATH_BY_MARK_RVA    0x003D6B7A   /* and the one of an animation's mark, a jump from the engine's own caller of those */
#define HERO_DAMAGE_RVA           0x00EE5220   /* all damage passes here: (hero, amount, attacker, params, direction) */
#define IS_DEATH_MOVE_RVA         0x00EE81F0   /* (hero, special move): being killed by an animation? */
#define CAN_BE_FATALITIZED_RVA    0x00EA47D0   /* (hero) -> 1 or 0 */
#define OLHERO_VTBL_RVA           0x01BCFCB0
#define CAN_BE_FATALITIZED_SLOT   468
#define PAWN_CROUCH_BITS          0x18u        /* bWantsToCrouch, bIsCrouched */
#define ADD_HUD_MESSAGE_RVA       0x00F0E920   /* (hud, type, priority, FString*, seconds); the same text again renews its time */

#define HERO_GHOST                0x100000u    /* bIsGhost: enemies neither see nor attack this hero */
#define HERO_PRECISE_HEALTH_OFF   0x7F58       /* float; Health is copied from it every frame */
#define HERO_NO_MOVES_UNTIL_OFF   0x8DF4       /* no vault, door, hiding place... before this time */
#define WORLDINFO_TIME_OFF        0x0610       /* TimeSeconds */
#define PC_GOD_OFF                0x026C
#define PC_GOD                    0x2u         /* bGodMode: no damage, no killing moves, and HeroDeath only heals */
#define PC_CINEMATIC_OFF          0x044C
#define PC_CINEMATIC              0x100000u
#define PC_IGNORE_MOVE_OFF        0x0465       /* bIgnoreMoveInput */
#define PC_HUD_OFF                0x0C40
#define PC_BUTTONS_OFF            0x0C78
#define PC_CROUCH_BUTTON          0x400u       /* bCrouchButtonDown */
#define PC_USE_BUTTON_OFF         0x0D16       /* bUseButtonDown */
#define PC_SIZE                   0x10EC
#define HUD_SIZE                  0x0918
#define DAMAGE_PARAMS_OFF         0x12D0       /* in the effects manager, one per EDamageType */
#define DAMAGE_PARAMS_SIZE        0x20

typedef uintptr_t (*fn_HeroDeath)(BYTE* hero, BYTE* killer, int flag);
typedef uintptr_t (*fn_HeroDamage)(BYTE* hero, int amount, BYTE* attacker, const void* params, const FVec* dir);
typedef int   (*fn_HeroAnswer)(BYTE* hero);
typedef int   (*fn_IsDeathMove)(BYTE* hero, int move);
typedef void  (*fn_AddHudMessage)(BYTE* hud, int type, int priority, const FStr* text, float seconds);
void* _ReturnAddress(void);
#pragma intrinsic(_ReturnAddress)

static fn_HeroDeath  g_originalHeroDeath = NULL;
static fn_HeroDamage g_originalHeroDamage = NULL;
static CoopRevive g_revive;
static BYTE* g_finalHit = NULL;                              /* the hero, once hit by damage nobody can undo */
static struct { BYTE* hero; BYTE* controller; DWORD flags, pawn_flags; } g_held;   /* hero = NULL: nobody is held */
static int g_reviveFriend = 0;                               /* tests: pretend player 1 stands beside the hero */

static BYTE* HeroController(const BYTE* hero)
{
    BYTE* pc = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    return (uintptr_t)pc > 0x10000 && ReadableSpan(pc, PC_SIZE) ? pc : NULL;
}

static float WorldTime(void)
{
    CoopTArray actors;
    const BYTE* level = *(const BYTE* const*)(World() + 0x88);   /* PersistentLevel; its first actor is the WorldInfo */
    if (!Readable(level, ULEVEL_ACTORS_OFF + 16) || !ReadArray(level + ULEVEL_ACTORS_OFF, 1 << 20, &actors)) return 0.0f;
    return Readable(actors.Data[0], WORLDINFO_TIME_OFF + 4) ? *(const float*)((const BYTE*)actors.Data[0] + WORLDINFO_TIME_OFF) : 0.0f;
}

static void SetHealth(BYTE* hero, int health)
{
    *(int*)(hero + PAWN_HEALTH_OFF) = health;
    *(float*)(hero + HERO_PRECISE_HEALTH_OFF) = (float)health;
}

// Every frame while down: the game's own scripts and regeneration may have changed these.
static void HoldHero(BYTE* hero)
{
    BYTE* pc = HeroController(hero);
    if (!pc) return;
    if (g_held.hero != hero) {
        g_held.hero = hero;
        g_held.controller = pc;
        g_held.pawn_flags = *(DWORD*)(hero + PAWN_FLAGS_OFF) & PAWN_CROUCH_BITS;
        g_held.flags = *(DWORD*)(hero + HERO_FLAGS_OFF) & (HERO_FORCED_CROUCH | HERO_GHOST);
    }
    SetHealth(hero, 1);
    pc[PC_IGNORE_MOVE_OFF] = 1;
    *(DWORD*)(hero + HERO_FLAGS_OFF) |= HERO_FORCED_CROUCH | HERO_GHOST;
    *(DWORD*)(hero + PAWN_FLAGS_OFF) |= PAWN_CROUCH_BITS;    /* the game forces a crouch like this too, 0xE95179 */
    *(float*)(hero + HERO_NO_MOVES_UNTIL_OFF) = WorldTime() + 1.0f;
}

// `hero` = the living hero or NULL. The held one may be gone, but its controller outlives it.
static void ReleaseHero(BYTE* hero)
{
    if (!g_held.hero) return;
    BYTE* pc = hero ? HeroController(hero) : NULL;
    if (hero == g_held.hero) {
        *(DWORD*)(hero + HERO_FLAGS_OFF) = (*(DWORD*)(hero + HERO_FLAGS_OFF) & ~(HERO_FORCED_CROUCH | HERO_GHOST)) | g_held.flags;
        /* did not move while down, so there is still room to stand for one who stood */
        *(DWORD*)(hero + PAWN_FLAGS_OFF) = (*(DWORD*)(hero + PAWN_FLAGS_OFF) & ~PAWN_CROUCH_BITS) | g_held.pawn_flags;
        *(float*)(hero + HERO_NO_MOVES_UNTIL_OFF) = 0.0f;
    }
    if (!hero) return;                                       /* try again with the next hero */
    if (pc == g_held.controller && !(*(DWORD*)(pc + PC_CINEMATIC_OFF) & PC_CINEMATIC)) pc[PC_IGNORE_MOVE_OFF] = 0;
    g_held.hero = NULL;
}

// Somewhere a friend can reach, and not held by an enemy or a scene.
static int CanGoDown(BYTE* hero)
{
    int mode = hero[OLPAWN_LOCOMOTION_OFF];
    const unsigned int kPlaces =                             /* ELocomotionMode */
        1u << 0 | 1u << 1 | 1u << 2 |                        /* walking, falling, in a move */
        1u << 7 | 1u << 11 | 1u << 14 | 1u << 15 |           /* at a door, looking back, pushing, leaning */
        1u << 16 | 1u << 17 | 1u << 19 | 1u << 27 |          /* crawling, on a slope, in shallow water */
        1u << 29 | 1u << 30 | 1u << 31;                      /* inventory, camcorder screen, looking at something */
    return mode < 32 && kPlaces >> mode & 1 && HeroController(hero) &&
           !((fn_IsDeathMove)(g_moduleBase + IS_DEATH_MOVE_RVA))(hero, hero[OLPAWN_SPECIAL_OFF]);
}

// Lethal damage that no friend can undo: the level's script (type 6, also "at the wrong
// checkpoint") and running out of air (type 8). NativeTakeDamage passes one entry of the
// effects manager's table per type. air = 0: the script only.
static int IsFinalHit(BYTE* hero, int amount, const void* params, int air)
{
    BYTE* pc = HeroController(hero);
    BYTE* effects = pc ? *(BYTE**)(pc + CONTROLLER_EFFECTS_OFF) : NULL;
    const BYTE* table = effects + DAMAGE_PARAMS_OFF;
    return effects && (params == table + 6 * DAMAGE_PARAMS_SIZE || (air && params == table + 8 * DAMAGE_PARAMS_SIZE)) &&
           (float)amount >= *(float*)(hero + HERO_PRECISE_HEALTH_OFF);
}

// No damage (admin): deaths a player can be spared. Every other one is the level's: its script, kill volumes,
// a fall into the void. Where each of these calls returns to; the numbers are explained above.
static int IsSparedDeath(const BYTE* from)
{
    static const DWORD kSpared[] = { 0xE8483E, 0xE848D5, 0xEF4DE4, 0xEE87C9, 0xE72ABA, 0xE72DCA, HERO_DEATH_BY_DAMAGE_RVA };
    for (int i = 0; i < (int)(sizeof(kSpared) / sizeof(kSpared[0])); i++) if (from == g_moduleBase + kSpared[i]) return 1;
    return 0;
}

static uintptr_t Hook_HeroDeath(BYTE* hero, BYTE* killer, int flag)
{
    if (hero == Hero() && AdminIsOn(COOP_ADMIN_NO_DAMAGE)) {
        BYTE* pc = HeroController(hero);
        /* a mark in an animation: the player's own fall or killing move, or a scene of the story */
        int marked = (BYTE*)_ReturnAddress() == g_moduleBase + HERO_DEATH_BY_MARK_RVA && pc && !(*(DWORD*)(pc + PC_CINEMATIC_OFF) & PC_CINEMATIC);
        int spared = hero != g_finalHit && (marked || IsSparedDeath((const BYTE*)_ReturnAddress()));
        Line l;
        l.n = 0;
        put(&l, spared ? "[ADMIN] a death refused, called from " : "[ADMIN] a death of the story or a pit, called from ");
        put_hex(&l, (uintptr_t)((const BYTE*)_ReturnAddress() - g_moduleBase), 8);
        log_line(&l);
        if (pc && spared) *(DWORD*)(pc + PC_GOD_OFF) |= PC_GOD;   /* then the game only heals */
        else if (pc) *(DWORD*)(pc + PC_GOD_OFF) &= ~PC_GOD;       /* AdminTick puts it back */
        return g_originalHeroDeath(hero, killer, flag);
    }
    if ((BYTE*)_ReturnAddress() == g_moduleBase + HERO_DEATH_BY_DAMAGE_RVA && hero == Hero() && hero != g_finalHit && CanGoDown(hero)) {
        int what = coop_revive_lethal(&g_revive, GetTickCount());
        if (what != COOP_LETHAL_DIE) {
            if (what == COOP_LETHAL_DOWN) { HoldHero(hero); log_write("[REVIVE] down"); }
            SetHealth(hero, 1);
            return 0;
        }
    }
    return g_originalHeroDeath(hero, killer, flag);
}

static uintptr_t Hook_HeroDamage(BYTE* hero, int amount, BYTE* attacker, const void* params, const FVec* dir)
{
    if (hero == Hero()) {
        if (AdminIsOn(COOP_ADMIN_NO_DAMAGE)) {
            BYTE* pc = HeroController(hero);
            if (g_finalHit != hero && !IsFinalHit(hero, amount, params, 0)) return 0;
            if (pc) *(DWORD*)(pc + PC_GOD_OFF) &= ~PC_GOD;
        }
        if (IsFinalHit(hero, amount, params, 1)) g_finalHit = hero;    /* stays so: the game may take a second to act on it */
        if (coop_revive_shielded(&g_revive) && g_finalHit != hero) return 0;
    }
    uintptr_t result = g_originalHeroDamage(hero, amount, attacker, params, dir);
    if (g_finalHit == hero && *(float*)(hero + HERO_PRECISE_HEALTH_OFF) > 0.0f) g_finalHit = NULL;   /* the game refused it, in a cutscene for one */
    return result;
}

static const BYTE kHeroDeathPrologue[14] = {
    0x48,0x8B,0xC4, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57   /* mov rax, rsp; push x7 */
};
static const BYTE kHeroDamagePrologue[18] = {
    0x4C,0x8B,0xDC, 0x55, 0x53, 0x56, 0x57, 0x41,0x54, 0x41,0x57,   /* mov r11, rsp; push x6 */
    0x49,0x8D,0xAB,0x48,0xFF,0xFF,0xFF                       /* lea rbp, [r11-0B8h] */
};

// Puppets have no controller, which the original reads unchecked.
static int CanBeFatalitized(BYTE* hero)
{
    if (IsPuppet(hero) || (hero == Hero() && CanGoDown(hero) && coop_revive_would_save(&g_revive))) return 0;
    return ((fn_HeroAnswer)(g_moduleBase + CAN_BE_FATALITIZED_RVA))(hero);
}

// All or nothing: without these nobody ever goes down and the game stays as it was.
static void InstallReviveHooks(void)
{
    coop_revive_init(&g_revive);
    g_originalHeroDeath = (fn_HeroDeath)PrepareHook(HERO_DEATH_RVA, kHeroDeathPrologue, sizeof(kHeroDeathPrologue));
    g_originalHeroDamage = (fn_HeroDamage)PrepareHook(HERO_DAMAGE_RVA, kHeroDamagePrologue, sizeof(kHeroDamagePrologue));
    void** slot = (void**)(g_moduleBase + OLHERO_VTBL_RVA) + CAN_BE_FATALITIZED_SLOT;
    DWORD oldProtect = 0;
    if (!g_originalHeroDeath || !g_originalHeroDamage || !Readable(slot, 8) ||
        *slot != g_moduleBase + CAN_BE_FATALITIZED_RVA || !VirtualProtect(slot, 8, PAGE_READWRITE, &oldProtect)) {
        log_write("[HOOK ERROR] reviving is off");
        return;
    }
    *slot = (void*)&CanBeFatalitized;
    VirtualProtect(slot, 8, oldProtect, &oldProtect);
    ActivateHook(HERO_DEATH_RVA, sizeof(kHeroDeathPrologue), (const void*)&Hook_HeroDeath);
    ActivateHook(HERO_DAMAGE_RVA, sizeof(kHeroDamagePrologue), (const void*)&Hook_HeroDamage);
    log_write("[HOOK] hero death, damage and killing moves hooked");
}

// One line where the game shows its own messages. Goes away by itself: call it every frame.
static void ShowText(BYTE* hero, const char* text)
{
    WORD wide[96];
    const BYTE* pc = HeroController(hero);
    BYTE* hud = pc ? *(BYTE* const*)(pc + PC_HUD_OFF) : NULL;   /* no controller: just spawned */
    int n = 0;
    if ((uintptr_t)hud < 0x10000 || !ReadableSpan(hud, HUD_SIZE)) return;
    for (; text[n] && n < 95; n++) wide[n] = (BYTE)text[n];
    wide[n++] = 0;
    FStr s = { wide, n, n };                                 /* the game copies it */
    ((fn_AddHudMessage)(g_moduleBase + ADD_HUD_MESSAGE_RVA))(hud, 3, 0, &s, 0.3f);   /* generic, highest priority */
}

static void TellPlayer(BYTE* hero, const CoopReviveInput* in, unsigned int now)
{
    Line l;
    l.n = 0;
    if (g_revive.me.state == COOP_REVIVE_DOWN) {
        if (g_revive.being_helped) put(&l, "You are being revived...");
        else { put(&l, "You are down. A friend can revive you. "); put_int(&l, coop_revive_seconds_left(&g_revive, now)); }
    } else if (g_revive.me.target != COOP_SLOT_NONE) put(&l, "Reviving... keep holding");
    else for (int i = 0; i < COOP_MAX_PLAYERS; i++)
        if (i != g_revive.slot && in->peer[i].present && coop_revive_peer_down(&g_revive, i)) {
            put(&l, "A friend is down. Go to them and hold use or crouch");
            break;
        }
    l.s[l.n] = 0;
    if (l.n) ShowText(hero, l.s);
}

// Every frame, after the network.
static void ReviveTick(void)
{
    CoopReviveInput in;
    CoopReviveStatus status;
    unsigned int now = GetTickCount();
    BYTE* hero = Hero();
    memset(&in, 0, sizeof(in));
    if (hero && IsDead(hero)) { hero = NULL; in.dead = 1; }
    BYTE* pc = hero ? HeroController(hero) : NULL;
    if (pc) {
        in.hero = hero;
        memcpy(in.pos, hero + ACTOR_LOCATION_OFF, sizeof(in.pos));
        in.hold = pc[PC_USE_BUTTON_OFF] || (*(DWORD*)(pc + PC_BUTTONS_OFF) & PC_CROUCH_BUTTON);
    }
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        BYTE* puppet = (BYTE*)g_game.puppets[i];
        in.peer[i].left = g_game.left[i];
        if (!puppet || !ActorListed(World(), puppet) || !IsPuppet(puppet)) continue;
        in.peer[i].present = 1;
        memcpy(in.peer[i].pos, puppet + ACTOR_LOCATION_OFF, sizeof(in.peer[i].pos));
        /* the host's enemies hunt puppets as well */
        if (coop_revive_peer_down(&g_revive, i) || AdminHidesUs()) *(DWORD*)(puppet + HERO_FLAGS_OFF) |= HERO_GHOST;
        else *(DWORD*)(puppet + HERO_FLAGS_OFF) &= ~HERO_GHOST;
    }
    if (g_reviveFriend) { in.peer[1].present = 1; memcpy(in.peer[1].pos, in.pos, sizeof(in.pos)); }

    int what = coop_revive_tick(&g_revive, g_game.relay.is_host ? COOP_HOST_SLOT : g_game.relay.slot, &in, now);
    if (!pc) g_finalHit = NULL;
    if (g_revive.me.state == COOP_REVIVE_DOWN && pc && !g_finalHit) HoldHero(hero);
    else ReleaseHero(pc ? hero : NULL);
    if (what == COOP_REVIVE_GOT_UP) { SetHealth(hero, COOP_REVIVE_HEALTH); log_write("[REVIVE] up again"); }
    if (what == COOP_REVIVE_DIE) {                           /* the hero's next update sees it and kills the player as usual */
        *(float*)(hero + HERO_PRECISE_HEALTH_OFF) = 0.0f;
        log_write("[REVIVE] nobody came in time, or nobody is left");
    }
    if (coop_revive_outgoing(&g_revive, now, &status)) {
        CoopWorldEvent ev;
        coop_revive_to_event(g_revive.slot, &status, &ev);
        if (coop_game_send_event(&g_game, &ev)) coop_revive_sent(&g_revive, now);
    }
    if (pc) TellPlayer(hero, &in, now);
}

static void ReviveReceive(const CoopWorldEvent* ev, int catch_up)
{
    CoopReviveStatus s;
    int slot = coop_revive_from_event(ev, &s);
    coop_revive_receive(&g_revive, slot, &s, catch_up, GetTickCount());
}

// How the others see a player who is down: lying on the ground.
static void ReviveReadPose(CoopPlayerState* out)
{
    CoopPose lying = {0};
    if (g_revive.me.state != COOP_REVIVE_DOWN) return;
    lying.mode = 16;
    out->pose = lying;
    out->flags |= COOP_FLAG_CROUCH | COOP_FLAG_PRONE;
    out->misc |= COOP_MISC_DOWN;
    memset(out->vel, 0, sizeof(out->vel));
}

// ================= Test ("revive") =======================================================
// Alone: with a pretended friend, the hero is hurt, helped, hurt again and left to die.
// Two copies: the host is hurt and the client revives it with the real messages; then both go down.
// Further clients look on. Then those two must stay down as long as someone stands, until the others are hurt as well.
#define PC_INPUT_OFF          0x0580
#define INPUT_PRESSED_OFF     0x00EC           /* TArray<FName> of keys that are held */
#define GMALLOC_RVA           0x02088C80
typedef void* (*fn_Malloc)(BYTE* self, size_t size, DWORD align);

static int g_reviveFailures = 0;
static void ReviveCheck(const char* what, int ok)
{
    Line l;
    l.n = 0;
    put(&l, ok ? "[TEST] revive ok: " : "[TEST] revive FAILED: "); put(&l, what);
    log_line(&l);
    if (!ok) g_reviveFailures++;
}

static void HitBy(BYTE* hero, BYTE type)
{
    static const FVec dir = { 1.0f, 0.0f, 0.0f };
    VTBL_CALL(fn_TakeDamage, hero, TAKE_DAMAGE_VTBL)(hero, 500, NULL, type, &dir, 0);
}
static void Hurt(BYTE* hero) { HitBy(hero, 1); }

// Holds W the way the game sees a held key, so walking goes through all of its input code.
static void HoldForward(const BYTE* hero, int down)
{
    static uintptr_t key = 0;
    BYTE* pc = HeroController(hero);
    BYTE* input = pc ? *(BYTE**)(pc + PC_INPUT_OFF) : NULL;
    if (!input || !ReadableSpan(input, 0x62C)) return;
    char name[8];
    CoopTArray names;
    if (!key && ReadArray(g_moduleBase + GNAMES_RVA, 1 << 20, &names))
        for (int i = 1; i < names.Num && !key; i++) if (NameByIndex(i, name, sizeof(name)) && StrEq(name, "W")) key = (uintptr_t)i;
    CoopTArray held = *(CoopTArray*)(input + INPUT_PRESSED_OFF);
    if (!held.Max && down) {
        BYTE* heap = *(BYTE**)(g_moduleBase + GMALLOC_RVA);
        held.Data = (void**)(*(fn_Malloc*)(*(BYTE**)heap + 0x10))(heap, 64, 16);   /* the game may free it */
        held.Max = 8;
    }
    if (down && held.Data) { held.Data[0] = (void*)key; held.Num = 1; }
    else held.Num = 0;
    memcpy(input + INPUT_PRESSED_OFF, &held, sizeof(held));
}

static int Moved(const BYTE* hero, const FVec* from)
{
    FVec d = *(const FVec*)(hero + ACTOR_LOCATION_OFF);
    d.x -= from->x; d.y -= from->y; d.z = 0.0f;
    return (int)Length(&d);
}

static int HealthOf(const BYTE* hero) { return *(const int*)(hero + PAWN_HEALTH_OFF); }

static void ReviveNote(const char* what, int v)
{
    Line l;
    l.n = 0;
    put(&l, "[TEST] revive "); put(&l, what); put(&l, "="); put_int(&l, v);
    log_line(&l);
}

static void ReviveDone(void) { ReviveNote("done, failures", g_reviveFailures); }

static void FriendSays(int target)
{
    static BYTE seq = 0;
    CoopReviveStatus s = { COOP_REVIVE_UP, (BYTE)target, g_revive.me.down_no, ++seq };
    coop_revive_receive(&g_revive, 1, &s, 0, GetTickCount());
}

static void ReviveAloneTest(BYTE* hero, BYTE* body, const FVec* home, DWORD ms)
{
    static int step = 0;
    static DWORD at = 0;                                     /* when this step began */
    static FVec from;
    static BYTE* first;
    DWORD t = ms - at;
    int next = 0;
    CoopPlayerState s;
    memset(&s, 0, sizeof(s));
    if (ActorListed(World(), body) && IsPuppet(body)) {      /* what a friend would see of us */
        memcpy(s.pos, home, sizeof(s.pos));
        s.yaw = 90.0f;
        ReviveReadPose(&s);
        GameMovePuppet(NULL, body, &s);
    }
    switch (step) {
    case 0: g_reviveFriend = 1; FriendSays(COOP_SLOT_NONE); from = *(FVec*)(hero + ACTOR_LOCATION_OFF); HoldForward(hero, 1); next = 1; break;
    case 1: if (t < 1200) break;
        ReviveNote("units walked before", Moved(hero, &from)); ReviveCheck("the test can walk", Moved(hero, &from) > 50);
        HoldForward(hero, 0); Hurt(hero); next = 1; break;
    case 2: if (t < 500) break;
        ReviveNote("health while down", HealthOf(hero));
        ReviveCheck("down instead of dead", g_revive.me.state == COOP_REVIVE_DOWN && HealthOf(hero) == 1 && !IsDead(hero));
        from = *(FVec*)(hero + ACTOR_LOCATION_OFF); HoldForward(hero, 1); Hurt(hero); next = 1; break;
    case 3: if (t < 1200) break;
        ReviveNote("units walked while down", Moved(hero, &from)); ReviveCheck("cannot walk", Moved(hero, &from) < 10);
        ReviveCheck("no more damage", HealthOf(hero) == 1 && !IsDead(hero));
        ReviveCheck("crouched", *(DWORD*)(hero + PAWN_FLAGS_OFF) & PAWN_CROUCHED);
        HoldForward(hero, 0); TakeScreenshot(hero); FriendSays(0); next = 1; break;
    case 4: if (t < 2500) break;
        ReviveCheck("being revived", g_revive.being_helped); FriendSays(COOP_SLOT_NONE); next = 1; break;
    case 5: if (t < 300) break;
        ReviveCheck("letting go starts over", !g_revive.being_helped); FriendSays(0); next = 1; break;
    case 6: if (g_revive.me.state == COOP_REVIVE_DOWN && t < 6000) break;
        ReviveNote("revived after ms", (int)t); ReviveNote("health", HealthOf(hero));
        ReviveCheck("up after 4 s", g_revive.me.state == COOP_REVIVE_UP && t >= 3900 && t < 4600 && HealthOf(hero) > COOP_REVIVE_HEALTH - 8);
        FriendSays(COOP_SLOT_NONE); Hurt(hero); from = *(FVec*)(hero + ACTOR_LOCATION_OFF); HoldForward(hero, 1); next = 1; break;
    case 7: if (t < 1500) break;
        ReviveNote("units walked after", Moved(hero, &from)); ReviveCheck("walks again", Moved(hero, &from) > 50);
        ReviveCheck("no damage right after", HealthOf(hero) > COOP_REVIVE_HEALTH - 8 && !IsDead(hero));
        ReviveCheck("stands and is visible to enemies", !(*(DWORD*)(hero + PAWN_FLAGS_OFF) & PAWN_CROUCHED) && !(*(DWORD*)(hero + HERO_FLAGS_OFF) & (HERO_FORCED_CROUCH | HERO_GHOST)));
        HoldForward(hero, 0); TakeScreenshot(hero); next = 1; break;
    case 8: if (t < 1000) break;
        g_revive.bleed_ms = 3000; first = hero; Hurt(hero); next = 1; break;
    case 9: if (!IsDead(hero) && t < 6000) break;
        ReviveNote("died after ms", (int)t); ReviveCheck("dies when the time is up", IsDead(hero) && t >= 2900 && t < 3700); next = 1; break;
    case 10: if (hero == first && t < 12000) break;
        if (hero != first && hero[ACTOR_PHYSICS_OFF] != 1 && t < 12000) break;
        ReviveNote("respawned after ms", (int)t); ReviveCheck("respawned", hero != first && HealthOf(hero) == 100); next = 1; break;
    case 11: if (t < 1000) break;
        ReviveCheck("up after the respawn", g_revive.me.state == COOP_REVIVE_UP && !g_held.hero && !HeroController(hero)[PC_IGNORE_MOVE_OFF]);
        /* a death from anywhere else, with the friend still there */
        ((fn_HeroDeath)(g_moduleBase + HERO_DEATH_RVA))(hero, NULL, 1);
        ReviveCheck("other deaths stay deaths", IsDead(hero) && g_revive.me.state != COOP_REVIVE_DOWN);
        first = hero; next = 1; break;
    case 12: if ((hero == first || t < 7500) && t < 12000) break;
        HitBy(hero, 6); next = 1; break;
    case 13: if (!IsDead(hero) && t < 1000) break;
        ReviveCheck("a scripted kill stays a death", hero != first && IsDead(hero)); first = hero; next = 1; break;
    case 14: if ((hero == first || t < 8700) && t < 12000) break;    /* a new hero notices damage only after 1.1 s */
        {
            BYTE mode = hero[OLPAWN_LOCOMOTION_OFF];
            hero[OLPAWN_LOCOMOTION_OFF] = 10;                /* in a bed: the game refuses all damage */
            HitBy(hero, 6);
            hero[OLPAWN_LOCOMOTION_OFF] = mode;
            ReviveCheck("a scripted hit the game refused is forgotten", !g_finalHit && HealthOf(hero) > 1);
        }
        Hurt(hero); next = 1; break;
    case 15: if (t < 500) break;
        ReviveCheck("down before the scripted kill", hero != first && g_revive.me.state == COOP_REVIVE_DOWN);
        HitBy(hero, 6); Hurt(hero); next = 1; break;
    case 16: if (!IsDead(hero) && t < 1000) break;
        ReviveCheck("a scripted kill also kills someone who is down", IsDead(hero));
        ReviveDone(); next = 1; break;
    }
    if (next) { step++; at = ms; }
}

// Two copies with tools/chaos between them, which cuts the line when this log asks for it.
// "revlag": the client is out of sight for a moment, first while the host waits, then in the
// middle of a revive. "revgone": it is gone for good while the host is down; later the client
// is down itself when its level changes.
static void ReviveCutLine(int ms)
{
    Line l;
    l.n = 0;
    put(&l, "[TEST] cut the line for ms="); put_int(&l, ms);
    log_line(&l);
}

static void ReviveLagTest(BYTE* hero, DWORD ms)
{
    static int step = 0, gap = 0;
    static DWORD at = 0;
    DWORD t = ms - at;
    int host = g_game.relay.is_host, other = host ? 1 : 0, next = 0, state = g_revive.me.state;
    BYTE* friend_ = (BYTE*)g_game.puppets[other];
    BYTE* pc = HeroController(hero);
    if (!pc) return;
    if (!friend_ && step) gap = 1;
    if (host) switch (step) {
    case 0: if (!friend_ || !g_revive.peer[other].known || t < 4000) break;
        Hurt(hero); ReviveCutLine(3500); next = 1; break;
    case 1: if ((!gap || !friend_ || t < 2000) && t < 9000) break;
        ReviveNote("friend back after ms", (int)t);
        ReviveCheck("still down after the friend was out of sight", gap && friend_ && state == COOP_REVIVE_DOWN && !IsDead(hero)); next = 1; break;
    case 2: if (state == COOP_REVIVE_DOWN && t < 9000) break;
        ReviveCheck("and revived afterwards", state == COOP_REVIVE_UP && !IsDead(hero)); next = 1; break;
    case 3: if (t < 3500) break;
        Hurt(hero); next = 1; break;
    case 4: if (!g_revive.being_helped && t < 5000) { break; }
        ReviveCheck("being revived again", g_revive.being_helped); next = 1; break;
    case 5: if (t < 1000) break;
        ReviveCutLine(3500); gap = 0; next = 1; break;
    case 6: if (state == COOP_REVIVE_DOWN && t < 9000) break;
        ReviveNote("up or dead after ms", (int)t);
        ReviveCheck("a revive goes on through a gap", gap && state == COOP_REVIVE_UP && !IsDead(hero)); next = 1; break;
    case 7: if ((!friend_ || t < 1500) && t < 8000) break;
        ReviveCheck("the friend is back", friend_ && !IsDead(hero)); ReviveDone(); next = 1; break;
    } else switch (step) {
    case 0: if (!coop_revive_peer_down(&g_revive, other) || !friend_) break;
        MovePuppet(hero, (const FVec*)(friend_ + ACTOR_LOCATION_OFF), (const FRot*)(hero + ACTOR_ROTATION_OFF)); next = 1; break;
    case 1: if (!gap || !friend_) break;
        ReviveCheck("the host is still down", coop_revive_peer_down(&g_revive, other)); next = 1; break;
    case 2: case 4:
        pc[PC_USE_BUTTON_OFF] = 1;
        if (coop_revive_peer_down(&g_revive, other) && t < 12000) break;
        pc[PC_USE_BUTTON_OFF] = 0;
        ReviveCheck("client sees the host up", g_revive.peer[other].status.state == COOP_REVIVE_UP);
        if (step == 4) ReviveDone();
        next = 1; break;
    case 3: if (coop_revive_peer_down(&g_revive, other)) next = 1;
        break;
    }
    if (next) { step++; at = ms; }
}

static void ReviveGoneTest(BYTE* hero, DWORD ms)
{
    static int step = 0;
    static DWORD at = 0;
    static BYTE* first;
    DWORD t = ms - at;
    int host = g_game.relay.is_host, other = host ? 1 : 0, next = 0, state = g_revive.me.state;
    BYTE* friend_ = (BYTE*)g_game.puppets[other];
    BYTE* pc = HeroController(hero);
    if (!pc) return;
    if (host) switch (step) {
    case 0: if (!friend_ || !g_revive.peer[other].known || t < 4000) break;
        first = hero; Hurt(hero); ReviveCutLine(9000); next = 1; break;
    case 1: if (!IsDead(hero) && t < 12000) break;
        ReviveNote("dead after ms", (int)t);
        ReviveCheck("dies soon after the friend is lost, not at once", IsDead(hero) && t > 5500 && t < 9000); next = 1; break;
    case 2: if (hero == first && t < 10000) break;
        if (hero != first && state != COOP_REVIVE_UP && t < 10000) break;   /* this test runs before ReviveTick */
        ReviveCheck("respawned without the friend", hero != first && state == COOP_REVIVE_UP && !g_held.hero); next = 1; break;
    case 3: if ((!friend_ || t < 1000) && t < 9000) break;
        ReviveCheck("the friend is back", friend_ && state == COOP_REVIVE_UP); next = 1; break;
    case 4: if (!coop_revive_peer_down(&g_revive, other) && t < 9000) break;
        ReviveCheck("host sees the client down", coop_revive_peer_down(&g_revive, other)); next = 1; break;
    case 5: if (coop_revive_peer_down(&g_revive, other) && t < 9000) break;
        ReviveCheck("and no longer after its level changed", !coop_revive_peer_down(&g_revive, other) && !IsDead(hero)); ReviveDone(); next = 1; break;
    } else switch (step) {
    case 0: if (coop_revive_peer_down(&g_revive, other)) next = 1;
        break;
    case 1: if (friend_ || t < 3000) break;
        next = 1; break;
    case 2: if (!friend_ || g_revive.peer[other].status.state != COOP_REVIVE_UP || !g_revive.peer[other].known || t < 1000) break;
        next = 1; break;
    case 3: if (t < 2500) break;
        Hurt(hero); next = 1; break;
    case 4: if (t < 1000) break; {
        WORD wide[64];
        FStr cmd = Wide("open Crash_Persistent#CP_BF_BurntForestStart", wide, 64), result = { NULL, 0, 0 };   /* as ol_world.h follows a friend */
        ReviveCheck("client is down", state == COOP_REVIVE_DOWN && !IsDead(hero));
        first = hero;
        VTBL_CALL(fn_ConsoleCommand, pc, CONSOLE_COMMAND_VTBL)(pc, &result, &cmd, 0);
        next = 1; break; }
    case 5: if ((hero == first || t < 3000) && t < 12000) break;
        ReviveNote("health on the new level", HealthOf(hero));
        ReviveCheck("up on the new level", hero != first && !IsDead(hero) && state == COOP_REVIVE_UP && HealthOf(hero) > 1);
        ReviveCheck("and free to move", !g_held.hero && !pc[PC_IGNORE_MOVE_OFF] && !(*(DWORD*)(hero + HERO_FLAGS_OFF) & (HERO_FORCED_CROUCH | HERO_GHOST)));
        next = 1; break;
    case 6: if (t < 9000) break;
        ReviveCheck("still fine later", !IsDead(hero) && state == COOP_REVIVE_UP);
        ReviveDone(); next = 1; break;
    }
    if (next) { step++; at = ms; }
}

// The nearest enemy finds a weak hero with a friend beside them ("hunted").
#define ENEMY_CLASS_RVA       0x0219FA30       /* UClass* of OLEnemyPawn */
#define WORLDINFO_PAWNS_OFF   0x06F4           /* first pawn, then Pawn.NextPawn */
#define PAWN_NEXT_OFF         0x0274
#define ENEMY_ATTACKS_PLAYER  0x20u
#define ENEMY_DAMAGE_OFF      0x73D8
static BYTE* FirstEnemy(void)
{
    CoopTArray actors;
    if (!ReadArray(*(BYTE**)(World() + 0x88) + ULEVEL_ACTORS_OFF, 100000, &actors) || !Readable(actors.Data[0], WORLDINFO_PAWNS_OFF + 8)) return NULL;
    BYTE* pawn = *(BYTE**)((BYTE*)actors.Data[0] + WORLDINFO_PAWNS_OFF);
    for (int n = 0; n < 512 && Readable(pawn, PAWN_HEALTH_OFF + 4); n++, pawn = *(BYTE**)(pawn + PAWN_NEXT_OFF))
        for (BYTE* c = *(BYTE**)(pawn + UOBJECT_CLASS_OFF); Readable(c, USTRUCT_SUPER_OFF + 8); c = *(BYTE**)(c + USTRUCT_SUPER_OFF))
            if (c == *(BYTE**)(g_moduleBase + ENEMY_CLASS_RVA) && Readable(pawn, ENEMY_CONFIG_OFF + 4)) return pawn;
    return NULL;
}

static void HuntedTest(BYTE* hero, DWORD ms)
{
    static int step = 0, lastMove = -1;
    static DWORD at = 0;
    DWORD t = ms - at;
    int next = 0;
    BYTE* enemy = FirstEnemy();
    if (enemy && enemy[OLPAWN_SPECIAL_OFF] != lastMove) { lastMove = enemy[OLPAWN_SPECIAL_OFF]; ReviveNote("enemy move", lastMove); }
    fn_HeroAnswer ask = ((fn_HeroAnswer**)hero)[0][CAN_BE_FATALITIZED_SLOT];
    switch (step) {
    case 0: if (!enemy) break;
        ReviveCheck("alone: may be killed by an animation", ask(hero) == 1);
        g_reviveFriend = 1; FriendSays(COOP_SLOT_NONE); next = 1; break;
    case 1: if (t < 300 || !enemy) break;
        ReviveCheck("with a friend: may not", ask(hero) == 0);
        ReviveNote("enemy damage", (int)*(float*)(enemy + ENEMY_DAMAGE_OFF));
        *(DWORD*)(enemy + ENEMY_CONFIG_OFF) = (*(DWORD*)(enemy + ENEMY_CONFIG_OFF) & ~ENEMY_IGNORES_PLAYER) | ENEMY_ATTACKS_PLAYER;
        {
            FVec to = *(FVec*)(enemy + ACTOR_LOCATION_OFF);
            const FVec* fwd = (const FVec*)(enemy + OLPAWN_FORWARD_OFF);
            to.x += fwd->x * 200.0f; to.y += fwd->y * 200.0f;
            MovePuppet(hero, &to, (const FRot*)(hero + ACTOR_ROTATION_OFF));
        }
        next = 1; break;
    case 2:
        if (g_revive.me.state == COOP_REVIVE_UP && !IsDead(hero) && t < 25000) { if (HealthOf(hero) > 10) SetHealth(hero, 10); break; }
        ReviveNote("hit after ms", (int)t);
        ReviveCheck("a real enemy hit puts the hero down", g_revive.me.state == COOP_REVIVE_DOWN && !IsDead(hero)); TakeScreenshot(hero); next = 1; break;
    case 3: if (t < 8000) break;
        ReviveCheck("left alone while down", g_revive.me.state == COOP_REVIVE_DOWN && HealthOf(hero) == 1 && !IsDead(hero) && hero[OLPAWN_SPECIAL_OFF] == 0);
        FriendSays(0); next = 1; break;
    case 4: if (t < 4500) break;
        ReviveCheck("up again beside the enemy", g_revive.me.state == COOP_REVIVE_UP && !IsDead(hero));
        ReviveDone(); next = 1; break;
    }
    if (next) { step++; at = ms; }
}

static int ReviveLookOn(BYTE* hero, int step, DWORD t)       /* 1 = next step */
{
    int down0 = coop_revive_peer_down(&g_revive, 0), down1 = coop_revive_peer_down(&g_revive, 1);
    switch (step) {
    case 0: return g_revive.peer[0].known && g_revive.peer[1].known;
    case 1: if (!down0 && t < 15000) return 0;
        ReviveCheck("sees the host down", down0); return 1;
    case 2: if (down0 && t < 15000) return 0;
        ReviveCheck("sees the host up again, unhurt itself", !down0 && g_revive.me.state == COOP_REVIVE_UP && HealthOf(hero) == 100); return 1;
    case 3: if (!(down0 && down1) && t < 15000) return 0;
        ReviveCheck("sees two players down", down0 && down1); return 1;
    default: if (t < 3000) return 0;
        ReviveCheck("both still down while someone stands", down0 && down1); return 1;
    }
}

static void RevivePairTest(BYTE* hero, DWORD ms)
{
    static int step = 0;
    static DWORD at = 0;
    static BYTE* first;
    DWORD t = ms - at;
    int host = g_game.relay.is_host, other = host ? 1 : 0, next = 0, down = 0;
    int waits = g_testPlayers > 2 && g_testMe < 2;           /* its second down lasts until the others are hurt */
    BYTE* friend_ = (BYTE*)g_game.puppets[other];
    BYTE* pc = HeroController(hero);
    if (!pc) return;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) down += coop_revive_peer_down(&g_revive, i);
    if (g_testMe > 1 && step < 5) {
        if (!ReviveLookOn(hero, step, t)) return;
        if (step == 4) { first = hero; Hurt(hero); }
        step++; at = ms;
        return;
    }
    switch (step) {
    case 0: if (!friend_ || !g_revive.peer[other].known || t < 1000) break;
        if (host && t < 4000) break;
        if (host) Hurt(hero);
        next = 1; break;
    case 1:
        if (host) {
            if (t < 500) break;
            ReviveCheck("host is down", g_revive.me.state == COOP_REVIVE_DOWN && !IsDead(hero)); next = 1; break;
        }
        if (!coop_revive_peer_down(&g_revive, other)) break;
        if (friend_) {                                       /* near its feet, looking at it */
            FVec to = *(FVec*)(friend_ + ACTOR_LOCATION_OFF);
            to.x += 130.0f;
            MovePuppet(hero, &to, (const FRot*)(hero + ACTOR_ROTATION_OFF));
            ((FRot*)(pc + ACTOR_ROTATION_OFF))->pitch = -6000;
        }
        ReviveNote("distance to the host", Moved(hero, (FVec*)(friend_ ? friend_ + ACTOR_LOCATION_OFF : hero + ACTOR_LOCATION_OFF)));
        ReviveCheck("client sees the host down", 1); next = 1; break;
    case 2:
        if (!host && t < 1500) break;                        /* lets the pose settle */
        if (!host) { TakeScreenshot(hero); ReviveCheck("the body lies down", friend_ && friend_[OLPAWN_LOCOMOTION_OFF] == 16 && (*(DWORD*)(friend_ + HERO_FLAGS_OFF) & HERO_GHOST)); }
        next = 1; break;
    case 3:
        if (host) {
            if (g_revive.me.state == COOP_REVIVE_DOWN && t < 15000) break;
            ReviveNote("health", HealthOf(hero));
            ReviveCheck("the client revived the host", g_revive.me.state == COOP_REVIVE_UP && HealthOf(hero) > COOP_REVIVE_HEALTH - 8 && !IsDead(hero));
            next = 1; break;
        }
        pc[PC_USE_BUTTON_OFF] = 1;                           /* the game's own "use is held" */
        if (coop_revive_peer_down(&g_revive, other) && t < 15000) break;
        pc[PC_USE_BUTTON_OFF] = 0;
        ReviveNote("held for ms", (int)t);
        ReviveCheck("client sees the host up", !coop_revive_peer_down(&g_revive, other) && t >= 3900 && t < 5500); next = 1; break;
    case 4: if (t < 3500) break;                             /* the host's 2 s without damage are over */
        first = hero; Hurt(hero); next = 1; break;
    case 5: if (!IsDead(hero) && t < 8000) break;
        ReviveNote("died after ms", (int)t);
        ReviveCheck(waits ? "down while someone stood, then dead" : "everyone down: dead at once", IsDead(hero) && (waits ? t > 2800 : t < 2000)); next = 1; break;
    case 6: if ((hero == first || hero[ACTOR_PHYSICS_OFF] != 1) && t < 12000) break;
        ReviveNote("respawned after ms", (int)t); ReviveCheck("respawned", hero != first && HealthOf(hero) == 100); next = 1; break;
    case 7: if ((TestPuppets() < g_testPlayers - 1 || down) && t < 8000) break;
        if (t < (g_testPlayers > 2 ? 3000u : 1000u)) break;
        ReviveCheck("all are up and see each other", TestPuppets() >= g_testPlayers - 1 && !down && g_revive.me.state == COOP_REVIVE_UP && g_revive.peer[other].status.state == COOP_REVIVE_UP);
        ReviveDone(); next = 1; break;
    }
    if (next) { step++; at = ms; }
}

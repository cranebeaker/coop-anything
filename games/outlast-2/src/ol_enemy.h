// Enemies (OLBot + OLEnemyPawn). The host runs them: each hunts the nearest player, and what
// they do to a puppet becomes a message for that player. A guest's own copies stop thinking
// and are placed from the host's states.
// Game thread only. Addresses are for the exe named in dinput8proxy.c.
#ifndef OL_ENEMY_H
#define OL_ENEMY_H

#define ENEMY_CLASS_RVA       0x0219FA30   /* UClass* of OLEnemyPawn */
#define UWORLD_LEVEL_OFF      0x88         /* PersistentLevel; its first actor is the WorldInfo */
#define WORLDINFO_PAWNS_OFF   0x06F4       /* first pawn, then Pawn.NextPawn */
#define PAWN_NEXT_OFF         0x0274
#define UOBJECT_OUTER_OFF     0x48
#define UOBJECT_NUMBER_OFF    0x54         /* FName number of the object's name */

#define ENEMY_BOT_OFF         0x6698
#define ENEMY_LOCO_OFF        0x6C2C       /* EAILocoMode */
#define ENEMY_STYLE_OFF       0x6C2E       /* 0 unaware, 1 alert */
#define ENEMY_BASE_VEL_OFF    0x6C54
#define ENEMY_SIZE            0x7060
#define OLPAWN_FORWARD_OFF    0x07A0       /* CharForward, CharRight */
#define OLPAWN_SLOT_OFF       0x07BC       /* FullBodyAnimSlot */
#define OLPAWN_BLEND_OFF      0x07C4       /* CustomBlendNode */
#define OLPAWN_REAL_VEL_OFF   0x07CC

#define BOT_PAWN_OFF          0x04A4
#define BOT_SIGHT_OFF         0x04B4       /* component; +0x98 bit 0 = sees its target */
#define BOT_TARGET_OFF        0x04BC       /* the one hero this enemy hunts */
#define BOT_ACTIVITY_OFF      0x04CC       /* EAIActivity: 3 patrol, 4 investigate, 5 chase, 7 death grip, 9 to 11 scripted */
#define BOT_SPAWNER_OFF       0x09E4       /* OLSeqAct_AISpawn, null if placed in the level */
#define BOT_FLAGS_OFF         0x0C14
#define BOT_BRAIN_DEAD        0x8000u      /* the game's own switch: it stops thinking and choosing targets */
#define BOT_SIZE              0x0D80
#define BOT_STOP_RVA          0x00DB3B20   /* what the game calls before it sets that switch */
#define ENEMY_SET_STYLE_RVA   0x00DE5280   /* (bot, style): swaps the animation sets */

#define NODE_CHILDREN_OFF     0x0128       /* TArray of 0x20 bytes, node at +8 */
#define SLOT_FLAGS_OFF        0x0140       /* bit 0 = playing */
#define SLOT_CHILD_OFF        0x0148
#define BLEND_ACTIVE_OFF      0x0164       /* bit 0 */
#define SEQ_RATE_OFF          0x0130
#define SEQ_FLAGS_OFF         0x0134       /* bit 1 = looping */
#define MESH_ANIMSETS_OFF     0x0394
#define ANIMSET_SEQS_OFF      0x007C
#define ANIMSEQ_NAME_OFF      0x0068
#define ANIMSEQ_LENGTH_OFF    0x00C4
#define SLOT_PLAY_RVA         0x003F0070   /* UAnimNodeSlot::PlayCustomAnim */
#define SLOT_STOP_RVA         0x003F0600   /* UAnimNodeSlot::StopCustomAnim */
typedef float (*fn_SlotPlay)(BYTE* slot, uintptr_t name, float rate, float in, float out, int loop, int override, float start, float end);
typedef void  (*fn_SlotStop)(BYTE* slot, float out);
typedef void  (*fn_BotCall)(BYTE* bot);
static void* PrepareHook(DWORD rva, const BYTE* prologue, int size);
static void ActivateHook(DWORD rva, int size, const void* detour);
typedef void  (*fn_SetStyle)(BYTE* bot, int style);

#define ENEMY_CONFIG_OFF      0x73E8       /* AIConfigData, starts with its flags */
#define ENEMY_IGNORES_PLAYER  0x2
#define HERO_IS_GHOST         0x100000u    /* bIsGhost */
#define HERO_EYE_OFF          0x7E74       /* EyeLocation: enemies look for this, not for the body */
#define HERO_EYE_HEIGHT       60.0f

#define ACTOR_IGNORES_ENCROACHERS 0x1000u  /* in ACTOR_FLAGS1_OFF, like ACTOR_HIDDEN */
#define ACTOR_FLAGS2_OFF      0x00F4
#define ACTOR_COLLIDES        0x80000000u
#define ACTOR_FLAGS3_OFF      0x00F8
#define ACTOR_BLOCKS          0x4u
#define PHYS_WALKING          1

#define ENEMY_MAX             32
#define ENEMY_HITS            16
#define ENEMY_SWITCH_RATIO    0.6f         /* change target only for a clearly nearer one (squared: 23 % nearer) */

typedef struct {
    BYTE*        puppet;                   /* who was hit; check it against the puppets before use */
    unsigned int enemy;                    /* id, 0 = not an enemy */
    int          damage;
    BYTE         type;                     /* the game's damage type */
    BYTE         non_fatal;
} EnemyHit;

typedef struct {
    BYTE*        pawn;                     /* NULL = free */
    int          name, number;             /* so a new pawn at an old address is not mistaken for it */
    unsigned int base, id;
    unsigned int anim;                     /* guest: animation started last, and how far the host was in it */
    int          anim_ms;
    int          taken;                    /* guest: the host runs it; "was" holds what it was before */
    struct { FVec at; DWORD hidden, brain_dead; int collide, block, ignore; BYTE physics; } was;
    int          listed;
} Enemy;
static Enemy g_enemies[ENEMY_MAX];

// ----- identity --------------------------------------------------------------------------
static unsigned int HashName(unsigned int h, int index, int number)
{
    char s[128];
    if (!NameByIndex(index, s, sizeof(s))) return 0;
    for (const char* c = s; *c; c++) h = (h ^ (BYTE)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c)) * 16777619u;
    h = (h ^ (unsigned)number) * 16777619u;
    return h ? h : 1;
}

// Hash of an object's name and all its owners' names: the same in every copy of the level files.
static unsigned int HashPath(const BYTE* obj)
{
    unsigned int h = 2166136261u;
    for (int i = 0; i < 16 && Readable(obj, UOBJECT_CLASS_OFF + 8); i++) {
        h = HashName(h, *(const int*)(obj + UOBJECT_NAME_OFF), *(const int*)(obj + UOBJECT_NUMBER_OFF));
        if (!h) return 0;
        obj = *(const BYTE* const*)(obj + UOBJECT_OUTER_OFF);
    }
    return h;
}

static BYTE* EnemyBot(const BYTE* pawn)
{
    BYTE* bot = *(BYTE* const*)(pawn + ENEMY_BOT_OFF);
    return Readable(bot, BOT_SIZE) && *(BYTE**)(bot + BOT_PAWN_OFF) == pawn ? bot : NULL;
}

// Lynn and Jessica are of the enemy class too, but they lead the player by the hand: every copy keeps its
// own. Run by the host, a guest's Lynn never ends the walk, and the scene after it never comes.
static int IsEnemy(const BYTE* pawn)
{
    const BYTE* want = *(const BYTE**)(g_moduleBase + ENEMY_CLASS_RVA);
    const BYTE* c = *(const BYTE* const*)(pawn + UOBJECT_CLASS_OFF);
    char name[24];
    if (ObjName(c, name, sizeof(name)) && (StrEq(name, "OLPawnLynn") || StrEq(name, "OLPawnJessica"))) return 0;
    for (int i = 0; want && i < 16 && Readable(c, USTRUCT_SUPER_OFF + 8); i++) {
        if (c == want) return Readable(pawn, ENEMY_SIZE);
        c = *(const BYTE* const*)(c + USTRUCT_SUPER_OFF);
    }
    return 0;
}

// Refreshes g_enemies from the world's pawn list, so every pointer in it is good until the
// engine runs again. The id is the spawner's path (or the pawn's own if the level placed it)
// plus how many earlier pawns came from that spawner.
// shortcut: an enemy that dies before a guest has seen it shifts the count for that spawner;
// send spawn events if a level is found that does this.
static int g_enemiesDropped = 0;                             /* the test reads it */
static void ListEnemies(void)
{
    const BYTE* world = World();
    const BYTE *level, *info;
    BYTE* pawn;
    CoopTArray actors;
    for (int i = 0; i < ENEMY_MAX; i++) g_enemies[i].listed = 0;
    if (!Readable(world, UWORLD_TICK_GROUP_OFF + 4)) goto done;
    level = *(const BYTE* const*)(world + UWORLD_LEVEL_OFF);
    if (!Readable(level, ULEVEL_ACTORS_OFF + sizeof(CoopTArray)) || !ReadArray(level + ULEVEL_ACTORS_OFF, 100000, &actors)) goto done;
    info = (const BYTE*)actors.Data[0];
    if (!Readable(info, WORLDINFO_PAWNS_OFF + 8)) goto done;
    pawn = *(BYTE* const*)(info + WORLDINFO_PAWNS_OFF);
    for (int n = 0; n < 512 && Readable(pawn, PAWN_HEALTH_OFF + 4); n++, pawn = *(BYTE**)(pawn + PAWN_NEXT_OFF)) {
        int name = *(int*)(pawn + UOBJECT_NAME_OFF), number = *(int*)(pawn + UOBJECT_NUMBER_OFF), at = -1, empty = -1;
        for (int i = 0; i < ENEMY_MAX && at < 0; i++) {
            Enemy* e = &g_enemies[i];
            if (e->pawn == pawn && e->name == name && e->number == number) at = i;
            else if (!e->pawn && empty < 0) empty = i;
        }
        if (at >= 0) { g_enemies[at].listed = EnemyBot(pawn) != NULL; continue; }
        if (empty < 0 || !IsEnemy(pawn)) continue;
        const BYTE* bot = EnemyBot(pawn);
        if (!bot) continue;                                  /* not set up yet */
        const BYTE* spawner = *(const BYTE* const*)(bot + BOT_SPAWNER_OFF);
        Enemy* e = &g_enemies[empty];
        e->pawn = pawn; e->name = name; e->number = number;
        e->base = HashPath(spawner ? spawner : pawn);
        e->id = 0; e->anim = 0; e->taken = 0;
        e->listed = 1;
        if (!e->base) e->pawn = NULL;
    }
done:                                                        /* also without a world: a map load frees them all */
    for (int i = 0; i < ENEMY_MAX; i++) {
        Enemy* e = &g_enemies[i];
        if (!e->listed && e->pawn) g_enemiesDropped++;
        if (!e->listed) { e->pawn = NULL; continue; }
        if (e->id) continue;
        int earlier = 0;
        for (int k = 0; k < ENEMY_MAX; k++)
            earlier += g_enemies[k].listed && g_enemies[k].base == e->base && g_enemies[k].number < e->number;
        int used;
        do {                                                 /* one that is gone is not counted, so a living one may have this id */
            e->id = (e->base ^ (unsigned)earlier++) * 16777619u;
            if (!e->id) e->id = 1;
            used = 0;
            for (int k = 0; k < ENEMY_MAX; k++) used |= k != i && g_enemies[k].listed && g_enemies[k].id == e->id;
        } while (used);
    }
}

static unsigned int EnemyId(const BYTE* pawn)
{
    for (int i = 0; i < ENEMY_MAX; i++) if (pawn && g_enemies[i].pawn == pawn) return g_enemies[i].id;
    return 0;
}

// CharForward and CharRight follow the rotation only while the pawn moves itself, and enemies
// read them on whom they attack. Neither puppets nor copies move themselves.
#define ROTATION_MATRIX_RVA   0x0007EBA0   /* (float out[4][4], FRot*, FVec* origin): rows are forward, right, up */
static void UpdateFacing(BYTE* pawn)
{
    static const FVec origin = { 0.0f, 0.0f, 0.0f };
    __declspec(align(16)) float m[4][4];
    ((void* (*)(float (*)[4], const FRot*, const FVec*))(g_moduleBase + ROTATION_MATRIX_RVA))(m, (const FRot*)(pawn + ACTOR_ROTATION_OFF), &origin);
    memcpy(pawn + OLPAWN_FORWARD_OFF, m[0], 12);
    memcpy(pawn + OLPAWN_FORWARD_OFF + 12, m[1], 12);
}

// ----- host: targets and hits ------------------------------------------------------------
static int CanBeHunted(BYTE* hero)
{
    return ActorListed(World(), hero) && Readable(hero, PAWN_HEALTH_OFF + 4) &&
           !(*(DWORD*)(hero + 0xF0) & 8) && *(int*)(hero + PAWN_HEALTH_OFF) > 0 &&   /* 8 = bDeleteMe */
           !(*(DWORD*)(hero + HERO_FLAGS_OFF) & HERO_IS_GHOST) &&   /* the game's "leave this one alone"; set on a player who is down */
           !(IsPuppet(hero) && *(DWORD*)(hero + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN);     /* that player is dead */
}

// Points every enemy at the nearest living player. heroes[0] is the local hero; NULL entries
// are skipped. Never in the middle of an attack, a grab or a scripted scene.
static void EnemiesPickTargets(BYTE* const* heroes, int count)
{
    BYTE* alive[COOP_MAX_PLAYERS + 1];
    int n = 0;
    for (int i = 0; i < count && n <= COOP_MAX_PLAYERS; i++) if (CanBeHunted(heroes[i])) alive[n++] = heroes[i];
    for (int k = 0; k < n; k++) {
        if (!IsPuppet(alive[k])) continue;                   /* nothing else keeps a puppet's eyes with its body */
        FVec eye = *(FVec*)(alive[k] + ACTOR_LOCATION_OFF);
        eye.z += HERO_EYE_HEIGHT;
        *(FVec*)(alive[k] + HERO_EYE_OFF) = eye;
        UpdateFacing(alive[k]);
    }
    ListEnemies();
    for (int i = 0; i < ENEMY_MAX; i++) {
        BYTE* pawn = g_enemies[i].pawn;
        BYTE* bot = pawn ? EnemyBot(pawn) : NULL;
        if (!bot || (*(DWORD*)(bot + BOT_FLAGS_OFF) & BOT_BRAIN_DEAD)) continue;
        BYTE* now = *(BYTE**)(bot + BOT_TARGET_OFF);
        BYTE* best = NULL;
        float bestD = 0, nowD = -1.0f;
        const float* e = (const float*)(pawn + ACTOR_LOCATION_OFF);
        for (int k = 0; k < n; k++) {
            const float* h = (const float*)(alive[k] + ACTOR_LOCATION_OFF);
            float x = h[0] - e[0], y = h[1] - e[1], z = h[2] - e[2], d = x * x + y * y + z * z;
            if (!best || d < bestD) { best = alive[k]; bestD = d; }
            if (alive[k] == now) nowD = d;
        }
        int busy = bot[BOT_ACTIVITY_OFF] == 7 || bot[BOT_ACTIVITY_OFF] >= 9 || pawn[OLPAWN_SPECIAL_OFF];
        if (now && now == heroes[0] && busy) continue;       /* also when it just died or went down: a killing scene still plays */
        if (nowD >= 0 && (best == now || bestD > nowD * ENEMY_SWITCH_RATIO || busy)) continue;
        if (n || heroes[0]) *(BYTE**)(bot + BOT_TARGET_OFF) = n ? best : heroes[0];   /* nobody left: as in the game, which has only this one */
    }
}

static EnemyHit g_hits[ENEMY_HITS];
static unsigned int g_hitsIn = 0, g_hitsOut = 0;

// The puppet's version of OLHero.NativeTakeDamage (table slot 407): remembers the hit for the
// player it belongs to, and does nothing to the puppet. `attacker` is a controller.
static int PuppetTakeDamage(BYTE* puppet, int damage, BYTE* attacker, BYTE type, const FVec* dir, int nonFatal)
{
    if (g_hitsIn - g_hitsOut < ENEMY_HITS) {
        EnemyHit* h = &g_hits[g_hitsIn++ % ENEMY_HITS];
        h->puppet = puppet;
        h->enemy = Readable(attacker, BOT_PAWN_OFF + 8) ? EnemyId(*(BYTE**)(attacker + BOT_PAWN_OFF)) : 0;
        h->damage = damage;
        h->type = type;
        h->non_fatal = nonFatal != 0;
    }
    return 1;                                                /* what OLPawn's own version returns */
}

static int EnemyTakeHit(EnemyHit* out)                       /* 0 = none waiting */
{
    if (g_hitsIn == g_hitsOut) return 0;
    *out = g_hits[g_hitsOut++ % ENEMY_HITS];
    return 1;
}

// Grabs and kills play a paired scene that needs the victim's player controller. Every one asks
// "can this hero do special move N?" first (slot 388), so a puppet always answers no, which the
// enemy handles as a failed grab. Only the multi-kill knock-down does not ask, so it is hooked.
// shortcut: a guest can be hit but not grabbed; needs the scene sent to the guest's own hero.
#define MULTI_KILL_RVA           0x00E83C40
static const BYTE kMultiKillPrologue[15] = {
    0x48,0x8B,0xC4, 0x48,0x89,0x58,0x18, 0x48,0x89,0x70,0x20, 0x55, 0x57, 0x41,0x56
};
typedef int (*fn_MultiKill)(BYTE* hero, const FVec* dir, float a, float b, float c, float d);
static fn_MultiKill g_originalMultiKill = NULL;
static int Hook_MultiKill(BYTE* hero, const FVec* dir, float a, float b, float c, float d)
{
    return IsPuppet(hero) ? 0 : g_originalMultiKill(hero, dir, a, b, c, d);
}

// The hit itself comes from an event in the attack animation, so a copy whose mind is off
// would still strike the guest's own hero while it plays the host's attack. The host decides hits.
#define TRY_DAMAGE_RVA           0x00DECF50  /* OLBot.TryDamageTarget(nonFatal) */
#define TRY_KNOCKBACK_RVA        0x00DEE1D0  /* OLBot.TryKnockbackTarget() */
static const BYTE kTryDamagePrologue[14] = {
    0x48,0x8B,0xC4, 0x55, 0x56, 0x57, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57
};
static const BYTE kTryKnockbackPrologue[20] = {
    0x48,0x8B,0xC4, 0x41,0x56, 0x48,0x81,0xEC,0xA0,0x00,0x00,0x00, 0x48,0xC7,0x40,0x88,0xFE,0xFF,0xFF,0xFF
};
typedef int (*fn_TryHit)(BYTE* bot, int nonFatal);
static fn_TryHit g_originalTryDamage = NULL, g_originalTryKnockback = NULL;
static int IsCopy(const BYTE* bot)                           /* the host runs it; the game also switches minds off itself */
{
    if (!(*(const DWORD*)(bot + BOT_FLAGS_OFF) & BOT_BRAIN_DEAD)) return 0;
    for (int i = 0; i < ENEMY_MAX; i++)
        if (g_enemies[i].pawn && g_enemies[i].pawn == *(BYTE* const*)(bot + BOT_PAWN_OFF)) return g_enemies[i].taken;
    return 0;
}
static int g_copyHitsBlocked = 0;                            /* the test reads it */
static int Hook_TryDamage(BYTE* bot, int nonFatal)
{
    if (IsCopy(bot)) { g_copyHitsBlocked++; return 0; }
    return g_originalTryDamage(bot, nonFatal);
}
static int Hook_TryKnockback(BYTE* bot, int unused) { return IsCopy(bot) ? 0 : g_originalTryKnockback(bot, unused); }

// All or nothing. 0 = wrong build, and PrepareHook has logged it.
static int InstallEnemyHooks(void)
{
    g_originalMultiKill = (fn_MultiKill)PrepareHook(MULTI_KILL_RVA, kMultiKillPrologue, sizeof(kMultiKillPrologue));
    g_originalTryDamage = (fn_TryHit)PrepareHook(TRY_DAMAGE_RVA, kTryDamagePrologue, sizeof(kTryDamagePrologue));
    g_originalTryKnockback = (fn_TryHit)PrepareHook(TRY_KNOCKBACK_RVA, kTryKnockbackPrologue, sizeof(kTryKnockbackPrologue));
    if (!g_originalMultiKill || !g_originalTryDamage || !g_originalTryKnockback) return 0;
    ActivateHook(MULTI_KILL_RVA, sizeof(kMultiKillPrologue), (const void*)&Hook_MultiKill);
    ActivateHook(TRY_DAMAGE_RVA, sizeof(kTryDamagePrologue), (const void*)&Hook_TryDamage);
    ActivateHook(TRY_KNOCKBACK_RVA, sizeof(kTryKnockbackPrologue), (const void*)&Hook_TryKnockback);
    return 1;
}

// ----- animation -------------------------------------------------------------------------
// The sequence node behind the one-off animation this pawn is playing, or NULL.
static const BYTE* HeaviestAnim(const BYTE* parent, int first, int last)
{
    CoopTArray kids = *(const CoopTArray*)(parent + NODE_CHILDREN_OFF);
    const BYTE* best = NULL;
    float weight = 0.0f;
    char cls[40];
    if (first < 0 || kids.Num < 0 || kids.Num > 64 || !Readable(kids.Data, (uintptr_t)kids.Num * 0x20)) return NULL;
    for (int i = first; i < last && i < kids.Num; i++) {
        const BYTE* node = *(const BYTE* const*)((const BYTE*)kids.Data + i * 0x20 + 8);
        if (!Readable(node, NODE_SEQ_TIME_OFF + 4) || *(const float*)(node + NODE_WEIGHT_OFF) <= weight) continue;
        if (!ObjName(*(void* const*)(node + UOBJECT_CLASS_OFF), cls, sizeof(cls)) || !StrEq(cls, "AnimNodeSequence")) continue;
        best = node; weight = *(const float*)(node + NODE_WEIGHT_OFF);
    }
    return best;
}

// Swings at a standing player come from the enemy's main animation tree, not from the one-off
// nodes. shortcut: found by name ("attack..."), check other enemy types when they are tested.
static const BYTE* AttackAnim(const BYTE* pawn)
{
    const BYTE* mesh = *(const BYTE* const*)(pawn + HERO_MESH_OFF);
    const BYTE* best = NULL;
    float weight = 0.2f;
    CoopTArray nodes;
    char name[64];
    if (!pawn[OLPAWN_SPECIAL_OFF] || !Readable(mesh, MESH_TICK_ARRAY_OFF + 16) ||
        !ReadArray(mesh + MESH_TICK_ARRAY_OFF, 4096, &nodes)) return NULL;
    for (int i = 0; i < nodes.Num; i++) {
        const BYTE* node = (const BYTE*)nodes.Data[i];
        if (!Readable(node, NODE_SEQ_TIME_OFF + 4) || *(const float*)(node + NODE_WEIGHT_OFF) <= weight) continue;
        if (!ObjName(*(void* const*)(node + UOBJECT_CLASS_OFF), name, sizeof(name)) || !StrEq(name, "AnimNodeSequence")) continue;
        if (!NameByIndex(*(const int*)(node + NODE_SEQ_NAME_OFF), name, sizeof(name))) continue;
        name[6] = 0;
        if (!StrEq(name, "attack")) continue;
        best = node; weight = *(const float*)(node + NODE_WEIGHT_OFF);
    }
    return best;
}

static const BYTE* OneOffAnim(const BYTE* pawn)
{
    const BYTE* slot = *(const BYTE* const*)(pawn + OLPAWN_SLOT_OFF);
    const BYTE* blend = *(const BYTE* const*)(pawn + OLPAWN_BLEND_OFF);
    const BYTE* node = NULL;
    if (Readable(slot, SLOT_CHILD_OFF + 4) && (*(const DWORD*)(slot + SLOT_FLAGS_OFF) & 1)) {
        int child = *(const int*)(slot + SLOT_CHILD_OFF);
        node = HeaviestAnim(slot, child, child + 1);
    }
    if (!node && Readable(blend, BLEND_ACTIVE_OFF + 4) && (*(const DWORD*)(blend + BLEND_ACTIVE_OFF) & 1))
        node = HeaviestAnim(blend, 0, 16);
    return node ? node : AttackAnim(pawn);
}

// Finds a sequence of this pawn by the hash of its name, so only animations it owns can be
// played. Remembers the last ones, because a search reads every name.
static const BYTE* FindSequence(const BYTE* pawn, unsigned int hash)
{
    static struct { const BYTE* mesh; unsigned int hash; const BYTE* seq; } known[16];
    static int next = 0;
    const BYTE* mesh = *(const BYTE* const*)(pawn + HERO_MESH_OFF);
    CoopTArray sets, seqs;
    if (!hash || !Readable(mesh, MESH_ANIMSETS_OFF + sizeof(CoopTArray)) || !ReadArray(mesh + MESH_ANIMSETS_OFF, 256, &sets)) return NULL;
    const BYTE* hint = NULL;
    int at = next;
    for (int i = 0; i < 16; i++) if (known[i].mesh == mesh && known[i].hash == hash) { hint = known[i].seq; at = i; }
again:
    for (int s = sets.Num - 1; s >= 0; s--) {                /* the engine searches from the last set back */
        const BYTE* set = (const BYTE*)sets.Data[s];
        if (!Readable(set, ANIMSET_SEQS_OFF + sizeof(CoopTArray)) || !ReadArray(set + ANIMSET_SEQS_OFF, 8192, &seqs)) continue;
        for (int q = 0; q < seqs.Num; q++) {
            const BYTE* seq = (const BYTE*)seqs.Data[q];
            if (hint && seq != hint) continue;
            if (!Readable(seq, ANIMSEQ_LENGTH_OFF + 4) ||
                HashName(2166136261u, *(const int*)(seq + ANIMSEQ_NAME_OFF), *(const int*)(seq + ANIMSEQ_NAME_OFF + 4)) != hash) continue;
            if (!hint) {
                known[at].mesh = mesh; known[at].hash = hash; known[at].seq = seq;
                if (at == next) next = (next + 1) & 15;
            }
            return seq;
        }
    }
    if (hint) { hint = NULL; goto again; }                   /* other sets now, or another mesh at the old address */
    return NULL;
}

// ----- state -----------------------------------------------------------------------------
// Host: the state of every enemy to be seen here. Returns how many were stored.
static int EnemiesRead(CoopEnemy* out, int cap)
{
    int n = 0;
    ListEnemies();
    for (int i = 0; i < ENEMY_MAX && n < cap; i++) {
        const BYTE* pawn = g_enemies[i].pawn;
        if (!pawn || *(const DWORD*)(pawn + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN) continue;   /* put aside here: the guests hide theirs */
        CoopEnemy* s = &out[n++];
        memset(s, 0, sizeof(*s));
        s->id = g_enemies[i].id;
        memcpy(s->pos, pawn + ACTOR_LOCATION_OFF, sizeof(s->pos));
        memcpy(s->vel, pawn + ACTOR_VELOCITY_OFF, sizeof(s->vel));
        s->yaw = (unsigned short)((const FRot*)(pawn + ACTOR_ROTATION_OFF))->yaw;
        s->loco = pawn[ENEMY_LOCO_OFF];
        s->style = pawn[ENEMY_STYLE_OFF];
        const BYTE* hunts = *(BYTE* const*)(EnemyBot(pawn) + BOT_TARGET_OFF);
        s->target = hunts && hunts == Hero() ? COOP_HOST_SLOT : COOP_SLOT_NONE;
        for (int k = 0; k < COOP_MAX_PLAYERS; k++) if (hunts && g_game.puppets[k] == hunts) s->target = (BYTE)k;
        const BYTE* node = OneOffAnim(pawn);
        if (!node) continue;
        float ms = *(const float*)(node + NODE_SEQ_TIME_OFF) * 1000.0f;
        s->anim = HashName(2166136261u, *(const int*)(node + NODE_SEQ_NAME_OFF), *(const int*)(node + NODE_SEQ_NAME_OFF + 4));
        s->anim_ms = ms > 0.0f && ms < 65535.0f ? (unsigned short)ms : 0;
        s->anim_loops = (BYTE)(*(const DWORD*)(node + SEQ_FLAGS_OFF) >> 1 & 1);
    }
    return n;
}

static int InRange(float v, float limit) { return v > -limit && v < limit; }   /* false for NaN */

// Guest: from now on the host runs this enemy. Its own mind stops, the way the game itself
// stops the ones it has put aside.
static void EnemyTake(Enemy* e, BYTE* bot)
{
    BYTE* pawn = e->pawn;
    DWORD flags = *(DWORD*)(pawn + ACTOR_FLAGS1_OFF);
    /* one taken over before it chose a target never would, and the game reads it unchecked in paired walks (0xE2B8A2) */
    if (!*(BYTE**)(bot + BOT_TARGET_OFF)) *(BYTE**)(bot + BOT_TARGET_OFF) = Hero();
    if (e->taken && IsCopy(bot)) return;                     /* else new, or the game itself woke it */
    if (!e->taken || e->was.brain_dead) {                    /* else hidden and without collision may be our own doing */
        e->was.at = *(const FVec*)(pawn + ACTOR_LOCATION_OFF);
        e->was.hidden = flags & ACTOR_HIDDEN;
        e->was.ignore = (flags & ACTOR_IGNORES_ENCROACHERS) != 0;
        e->was.collide = (*(DWORD*)(pawn + ACTOR_FLAGS2_OFF) & ACTOR_COLLIDES) != 0;
        e->was.block = (*(DWORD*)(pawn + ACTOR_FLAGS3_OFF) & ACTOR_BLOCKS) != 0;
        e->was.physics = pawn[ACTOR_PHYSICS_OFF];
    }
    e->taken = 1;
    e->was.brain_dead = *(DWORD*)(bot + BOT_FLAGS_OFF) & BOT_BRAIN_DEAD;
    if (e->was.brain_dead) return;
    ((fn_BotCall)(g_moduleBase + BOT_STOP_RVA))(bot);
    *(DWORD*)(bot + BOT_FLAGS_OFF) |= BOT_BRAIN_DEAD;
}

static void EnemyShow(Enemy* e, int show)
{
    if (!(*(DWORD*)(e->pawn + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN) == show) return;
    HidePuppet(e->pawn, !show);                              /* works on any actor */
    (*(fn_SetCollision*)(*(BYTE**)e->pawn + SET_COLLISION_VTBL))(e->pawn, show, show && e->was.block, 1);
}

// Guest: the host is silent, gone or in another level. Every enemy becomes this game's own
// again, where the host had it last. One the game had put aside goes back there.
static int g_handedBack = 0;                                 /* the test reads it */
static void EnemiesHandBack(void)
{
    int before = g_handedBack;
    ListEnemies();
    for (int i = 0; i < ENEMY_MAX; i++) {
        Enemy* e = &g_enemies[i];
        BYTE* pawn = e->pawn;
        BYTE* bot = pawn && e->taken ? EnemyBot(pawn) : NULL;
        if (!bot) continue;
        BYTE* slot = *(BYTE**)(pawn + OLPAWN_SLOT_OFF);
        if (e->anim && Readable(slot, SLOT_CHILD_OFF + 4)) ((fn_SlotStop)(g_moduleBase + SLOT_STOP_RVA))(slot, 0.2f);
        if (e->was.brain_dead) ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), pawn, &e->was.at, 0, 1, 0);
        else *(DWORD*)(bot + BOT_FLAGS_OFF) &= ~BOT_BRAIN_DEAD;
        HidePuppet(pawn, e->was.hidden != 0);
        (*(fn_SetCollision*)(*(BYTE**)pawn + SET_COLLISION_VTBL))(pawn, e->was.collide, e->was.block, e->was.ignore);
        /* any other physics belonged to a move that ended when it was taken over */
        pawn[ACTOR_PHYSICS_OFF] = e->was.brain_dead ? e->was.physics : PHYS_WALKING;
        e->anim = 0;
        e->taken = 0;
        g_handedBack++;
    }
    if (g_handedBack != before) log_write("[COOP] no enemies from the host, this game runs its own");
}

#define ENEMY_REPLAY_MS       300          /* the host's place in a move jumped back this far: the move began again */
static int g_moves = 0;                                      /* the test reads it */
static void EnemyPlay(Enemy* e, const CoopEnemy* s)
{
    BYTE* slot = *(BYTE**)(e->pawn + OLPAWN_SLOT_OFF);
    int again = !s->anim_loops && s->anim_ms + ENEMY_REPLAY_MS < e->anim_ms;
    e->anim_ms = s->anim_ms;
    if (!Readable(slot, SLOT_CHILD_OFF + 4) || (s->anim == e->anim && !(s->anim && again))) return;
    if (!s->anim) ((fn_SlotStop)(g_moduleBase + SLOT_STOP_RVA))(slot, 0.2f);
    else {
        const BYTE* seq = FindSequence(e->pawn, s->anim);
        float start = s->anim_ms * 0.001f;
        if (seq && start < *(const float*)(seq + ANIMSEQ_LENGTH_OFF)) {
            ((fn_SlotPlay)(g_moduleBase + SLOT_PLAY_RVA))(slot, *(const uintptr_t*)(seq + ANIMSEQ_NAME_OFF),
                                                          1.0f, 0.15f, 0.2f, s->anim_loops, 1, start, 0.0f);
            g_moves++;
        }
    }
    e->anim = s->anim;                                       /* also when not found: do not search every frame */
}

// Guest: places its own copies where the host says. Call every frame with the interpolated
// states: position, velocity and yaw feed the enemy's own walk, run and turn animations.
// Unknown ids and bad values are skipped. A copy the host does not list (dead there, or not
// there yet) is hidden until it does: left to itself, it could hurt this player while nobody
// else sees it. One that appears during a shared scene belongs to this copy's scene until that
// is over: the scene may wait until it has walked somewhere. Returns how many were placed.
static int EnemiesApply(const CoopEnemy* states, int count)
{
    BYTE* world = World();
    int placed = 0;
    if (!Readable(world, UWORLD_TICK_GROUP_OFF + 4) || WorldIsBusy(world)) return 0;
    ListEnemies();
    for (int k = 0; k < ENEMY_MAX; k++) {
        int listed = 0;
        for (int i = 0; i < count; i++) listed |= states[i].id == g_enemies[k].id;
        BYTE* bot = g_enemies[k].pawn ? EnemyBot(g_enemies[k].pawn) : NULL;
        if (!bot || (SceneRuns() && !g_enemies[k].taken)) continue;
        EnemyTake(&g_enemies[k], bot);
        EnemyShow(&g_enemies[k], listed);
    }
    for (int i = 0; i < count; i++) {
        const CoopEnemy* s = &states[i];
        Enemy* e = NULL;
        if (!coop_enemy_ok(s)) continue;
        for (int k = 0; k < ENEMY_MAX && !e; k++) if (g_enemies[k].pawn && g_enemies[k].id == s->id) e = &g_enemies[k];
        BYTE* bot = e && e->taken ? EnemyBot(e->pawn) : NULL;
        if (!bot) continue;
        BYTE* pawn = e->pawn;
        pawn[ACTOR_PHYSICS_OFF] = 0;                         /* PHYS_None: we place it */
        *(FRot*)(pawn + ACTOR_ROTATION_OFF) = (FRot){ 0, s->yaw, 0 };
        UpdateFacing(pawn);
        ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(world, pawn, (const FVec*)s->pos, 0, 1, 0);
        FVec vel = { s->vel[0], s->vel[1], 0.0f };
        *(FVec*)(pawn + ACTOR_VELOCITY_OFF) = vel;
        *(FVec*)(pawn + OLPAWN_REAL_VEL_OFF) = vel;
        *(FVec*)(pawn + ENEMY_BASE_VEL_OFF) = vel;
        if (pawn[ENEMY_STYLE_OFF] != s->style) ((fn_SetStyle)(g_moduleBase + ENEMY_SET_STYLE_RVA))(bot, s->style);
        EnemyPlay(e, s);
        placed++;
    }
    return placed;
}

// ----- network ---------------------------------------------------------------------------
static int g_hitsSent = 0, g_hitsTaken = 0;                  /* the test reads them */

// Host, every frame, before the network.
static void EnemiesHostTick(void)
{
    BYTE* heroes[COOP_MAX_PLAYERS + 1];
    EnemyHit hit;
    heroes[0] = Hero();
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) heroes[i + 1] = (BYTE*)g_game.puppets[i];
    EnemiesPickTargets(heroes, COOP_MAX_PLAYERS + 1);
    while (EnemyTakeHit(&hit)) {
        CoopMessage m;
        memset(&m, 0, sizeof(m));
        for (int i = 0; i < COOP_MAX_PLAYERS; i++) if (g_game.puppets[i] == hit.puppet) m.to = (BYTE)i;
        if (!hit.puppet || !m.to) continue;                  /* that player has left */
        m.kind = COOP_MSG_DAMAGE;
        m.id = hit.enemy;
        m.amount = (short)(hit.damage < 0 ? 0 : hit.damage > 32767 ? 32767 : hit.damage);
        m.type = hit.type;
        m.flags = hit.non_fatal ? COOP_DAMAGE_NON_FATAL : 0;
        g_hitsSent += coop_game_send_message(&g_game, &m);
    }
}

// Host: before a puppet is destroyed, or once the game itself did that. So no enemy keeps a
// pointer to it. Only compares the pointer, so the puppet may be gone already.
static void EnemiesForget(const BYTE* puppet)
{
    ListEnemies();
    for (int i = 0; i < ENEMY_MAX; i++) {
        BYTE* bot = g_enemies[i].pawn ? EnemyBot(g_enemies[i].pawn) : NULL;
        if (!bot || *(BYTE**)(bot + BOT_TARGET_OFF) != puppet) continue;
        *(BYTE**)(bot + BOT_TARGET_OFF) = Hero();
    }
}

static int  GameReadEnemies(void* user, CoopEnemy* out, int cap) { return EnemiesRead(out, cap); }

// Guest: the network calls this every frame while the host is in this level and heard.
static int g_hostRuns = 0;                                   /* 2 = called this frame, 1 = in an earlier one */
static void GameEnemies(void* user, const CoopEnemy* list, int count) { g_hostRuns = 2; EnemiesApply(list, count); }

// Guest, every frame, after the network.
static void EnemiesGuestTick(void)
{
    if (g_hostRuns == 1) EnemiesHandBack();
    if (g_hostRuns) g_hostRuns--;
}

// Guest: an enemy on the host hit this player's puppet, so the real hero takes it here.
#define HERO_TAKE_HIT_VTBL    0x0CB8       /* OLHero.NativeTakeDamage, the puppet's slot 407 */
#define DAMAGE_TYPES          14           /* it looks the type up in a table */
static void GameMessage(void* user, const CoopMessage* m)
{
    BYTE* hero = Hero();
    BYTE* bot = NULL;
    FVec dir = { 0.0f, 0.0f, 0.0f };
    if (m->kind != COOP_MSG_DAMAGE || !hero || m->type >= DAMAGE_TYPES || !Readable(*(BYTE**)(hero + PAWN_CONTROLLER_OFF), 8)) return;
    ListEnemies();
    for (int i = 0; i < ENEMY_MAX; i++) {
        const BYTE* pawn = g_enemies[i].pawn;
        if (!pawn || g_enemies[i].id != m->id) continue;
        bot = EnemyBot(pawn);
        dir = *(const FVec*)(pawn + OLPAWN_FORWARD_OFF);     /* it faces whom it hits */
    }
    g_hitsTaken++;
    (*(void (**)(BYTE*, int, BYTE*, BYTE, const FVec*, int))(*(BYTE**)hero + HERO_TAKE_HIT_VTBL))
        (hero, m->amount, bot, m->type, &dir, m->flags & COOP_DAMAGE_NON_FATAL);
}

// ----- test ------------------------------------------------------------------------------
// COOP_TEST=enemy, one copy, at a checkpoint with an enemy. A puppet is put in its view. For 5 s
// it must stay after the hero; then it may pick, and must chase the puppet and hit it, twice in
// two places. Its states are recorded meanwhile, then played back on it with its mind off.
#define ENEMY_REC_MAX 500
static CoopEnemy g_rec[ENEMY_REC_MAX];

static void LogEnemy(BYTE* pawn, BYTE* hero, BYTE* puppet)
{
    BYTE* bot = EnemyBot(pawn);
    if (!bot) return;
    BYTE* sight = *(BYTE**)(bot + BOT_SIGHT_OFF);
    BYTE* target = *(BYTE**)(bot + BOT_TARGET_OFF);
    const FVec* p = (const FVec*)(pawn + ACTOR_LOCATION_OFF);
    const FVec* v = (const FVec*)(pawn + ACTOR_VELOCITY_OFF);
    Line l;
    l.n = 0;
    put(&l, "[ENEMY] id=0x");  put_hex(&l, EnemyId(pawn), 8);
    put(&l, " target=");       put(&l, !target ? "none" : target == hero ? "hero" : target == puppet ? "puppet" : "other");
    put(&l, " activity=");     put_int(&l, bot[BOT_ACTIVITY_OFF]);
    put(&l, " sees=");         put_int(&l, Readable(sight, 0x9C) ? (int)(*(DWORD*)(sight + 0x98) & 1) : -1);
    if (Readable(sight, 0xC0)) {
        put(&l, "/0x");        put_hex(&l, *(DWORD*)(sight + 0x98), 4);
        put(&l, " dist=");     put_int(&l, (int)*(float*)(sight + 0xB0));
    }
    put(&l, " special=");      put_int(&l, pawn[OLPAWN_SPECIAL_OFF]);
    put(&l, " loco=");         put_int(&l, pawn[ENEMY_LOCO_OFF]);
    put(&l, " style=");        put_int(&l, pawn[ENEMY_STYLE_OFF]);
    put(&l, " physics=");      put_int(&l, pawn[ACTOR_PHYSICS_OFF]);
    const BYTE* mesh = *(const BYTE* const*)(pawn + HERO_MESH_OFF);
    if (Readable(mesh, MESH_TICK_ARRAY_OFF + 16)) {
        const CoopTArray* t = (const CoopTArray*)(mesh + MESH_TICK_ARRAY_OFF);
        put(&l, " nodes=");    put_int(&l, t->Num);
        put(&l, "@0x");        put_hex(&l, (uintptr_t)t->Data, 16);
        put(&l, "/");          put_int(&l, (int)ReadableBytes(t->Data));
    } else {
        MEMORY_BASIC_INFORMATION m;
        memset(&m, 0, sizeof(m));
        VirtualQuery(mesh, &m, sizeof(m));
        put(&l, " mesh=0x");   put_hex(&l, (uintptr_t)mesh, 16);
        put(&l, " state=0x");  put_hex(&l, m.State, 8);
        put(&l, " protect=0x"); put_hex(&l, m.Protect, 8);
        put(&l, " left=");     put_int(&l, (int)ReadableBytes(mesh));
    }
    const BYTE* node = OneOffAnim(pawn);
    char name[64];
    if (node && NameByIndex(*(const int*)(node + NODE_SEQ_NAME_OFF), name, sizeof(name))) {
        put(&l, " one-off=");  put(&l, name);
        put(&l, "@");          put_int(&l, (int)(*(const float*)(node + NODE_SEQ_TIME_OFF) * 1000));
    }
    put(&l, " at=");           put_int(&l, (int)p->x); put(&l, ","); put_int(&l, (int)p->y); put(&l, ","); put_int(&l, (int)p->z);
    put(&l, " vel=");          put_int(&l, (int)v->x); put(&l, ","); put_int(&l, (int)v->y);
    if (puppet) {
        const FVec* q = (const FVec*)(puppet + ACTOR_LOCATION_OFF);
        put(&l, " to puppet="); put_int(&l, (int)(q->x - p->x)); put(&l, ","); put_int(&l, (int)(q->y - p->y));
    }
    log_line(&l);
}

static void EnemyTest(BYTE* hero, BYTE** puppet, DWORD elapsed)
{
    static DWORD t0 = 0, logMs = 0, recMs = 0, playMs = 0, movedMs = 0;
    static FVec spot, start;
    static unsigned int attack = 0;
    static int recorded = 0, placed = 0, hits = 0, late = 0, drift = 0, last = -1, shown = 0, wrong = 0, chased = 0, stage = -1;
    static char lastAnim[LINE_MAX];
    CoopEnemy now[ENEMY_MAX];
    EnemyHit hit;
    Line l;
    l.n = 0;
    ListEnemies();
    BYTE* pawn = NULL;
    for (int i = 0; i < ENEMY_MAX && !pawn; i++) pawn = g_enemies[i].pawn;
    if (!*puppet) {
        if (!pawn) {                                         /* say why nothing happens */
            static int said = 0;
            const BYTE* world = World();
            CoopTArray actors;
            if (elapsed < 10000 || said || !ReadArray(*(const BYTE* const*)(world + UWORLD_LEVEL_OFF) + ULEVEL_ACTORS_OFF, 100000, &actors)) return;
            said = 1;
            put(&l, "[TEST] no enemy after 10 s; pawns (class, has a mind):");
            BYTE* p = *(BYTE* const*)((const BYTE*)actors.Data[0] + WORLDINFO_PAWNS_OFF);
            for (int n = 0; n < 8 && Readable(p, ENEMY_SIZE); n++, p = *(BYTE**)(p + PAWN_NEXT_OFF)) {
                char cls[64];
                if (!ObjName(*(void**)(p + UOBJECT_CLASS_OFF), cls, sizeof(cls))) break;
                put(&l, " "); put(&l, cls); put(&l, IsEnemy(p) && EnemyBot(p) ? "=1" : "=0");
            }
            log_line(&l);
            return;
        }
        start = *(const FVec*)(pawn + ACTOR_LOCATION_OFF);
        const FVec* fwd = (const FVec*)(pawn + OLPAWN_FORWARD_OFF);
        const FVec* right = fwd + 1;
        spot = start;                                        /* in its view, but not in its way */
        spot.x += fwd->x * 350.0f + right->x * 150.0f; spot.y += fwd->y * 350.0f + right->y * 150.0f;
        *puppet = SpawnPuppet(hero, &spot, (const FRot*)(pawn + ACTOR_ROTATION_OFF));
        /* The story makes this enemy ignore every player here, the hero too. Lift that, or
           "ignores the puppet" would prove nothing. Only this test does it. */
        put(&l, "[TEST] story told it to ignore players="); put_int(&l, (*(DWORD*)(pawn + ENEMY_CONFIG_OFF) & ENEMY_IGNORES_PLAYER) != 0);
        put(&l, "; the test lifts that");
        log_line(&l);
        *(DWORD*)(pawn + ENEMY_CONFIG_OFF) &= ~(DWORD)ENEMY_IGNORES_PLAYER;
        t0 = elapsed;
        log_write(*puppet ? "[TEST] enemy test started" : "[TEST ERROR] no puppet");
        return;
    }
    elapsed -= t0;
    FVec still = { 0.0f, 0.0f, 0.0f };
    FRot face = { 0, 0, 0 };
    (*puppet)[ACTOR_PHYSICS_OFF] = 0;
    MovePuppet(*puppet, &spot, &face);
    AnimatePuppet(*puppet, &still, &face, 0, 0);
    BYTE* bot = pawn ? EnemyBot(pawn) : NULL;
    if (!bot) return;
    const FVec* at = (const FVec*)(pawn + ACTOR_LOCATION_OFF);

    if (elapsed <= 5000) {
        if (*(BYTE**)(bot + BOT_TARGET_OFF) == *puppet) wrong++;
    } else if (elapsed < 23000) {
        BYTE* who[2] = { hero, *puppet };
        if (!shown) {
            const FVec* fwd = (const FVec*)(pawn + OLPAWN_FORWARD_OFF);
            shown = 1;
            spot = *at; spot.x += fwd->x * 250.0f; spot.y += fwd->y * 250.0f;
            log_write("[TEST] enemies now pick the nearest player");
        }
        EnemiesPickTargets(who, 2);
        if (bot[BOT_ACTIVITY_OFF] == 5 && *(BYTE**)(bot + BOT_TARGET_OFF) == *puppet) chased++;
        if (elapsed - recMs >= 50 && recorded < ENEMY_REC_MAX) {
            recMs = elapsed;
            int n = EnemiesRead(now, ENEMY_MAX);
            for (int i = 0; i < n; i++) if (now[i].id == EnemyId(pawn)) { g_rec[recorded++] = now[i]; break; }
            if ((pawn[OLPAWN_SPECIAL_OFF] == 130 || pawn[OLPAWN_SPECIAL_OFF] == 131) && recorded && g_rec[recorded - 1].anim) attack = g_rec[recorded - 1].anim;
        }
    }
    while (EnemyTakeHit(&hit)) {
        if (playMs) late++; else hits++;
        put(&l, "[TEST] puppet hit: damage="); put_int(&l, hit.damage);
        put(&l, " type=");                     put_int(&l, hit.type);
        put(&l, " non-fatal=");                put_int(&l, hit.non_fatal);
        put(&l, " enemy=0x");                  put_hex(&l, hit.enemy, 8);
        log_line(&l);
        l.n = 0;
        if (!movedMs) { movedMs = elapsed; spot = start; log_write("[TEST] the puppet runs away"); }
    }
    if (elapsed >= 23000 && recorded) {
        if (!playMs) { playMs = elapsed; log_write("[TEST] mind off, playing the recorded states"); }
        int k = (int)((elapsed - playMs) / 50);
        if (k < recorded) {
            const float* p = &at->x;
            /* before placing it again: did the engine move it since last time? */
            for (int a = 0; a < 3 && last >= 0; a++) if (!InRange(p[a] - g_rec[last].pos[a], 1.0f)) { drift++; break; }
            placed += EnemiesApply(&g_rec[k], 1);
            last = k;
        } else if (stage < 0) {
            CoopEnemy bad = g_rec[0];
            *(DWORD*)&bad.pos[0] = 0x7FC00000;               /* NaN */
            int refused = !EnemiesApply(&bad, 1);
            bad = g_rec[0]; bad.id ^= 1;
            refused += !EnemiesApply(&bad, 1);
            EnemiesApply(NULL, 0);                           /* the host lists none: out of sight... */
            int hides = (*(DWORD*)(pawn + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN) != 0;
            EnemiesApply(&g_rec[0], 1);                      /* ...until it does */
            hides = hides && !(*(DWORD*)(pawn + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN);
            CoopEnemy move = g_rec[0];                       /* one attack, then the same again */
            move.anim = attack; move.anim_loops = 0; move.anim_ms = 0;
            g_moves = 0;
            EnemiesApply(&move, 1); move.anim_ms = 700;
            EnemiesApply(&move, 1); move.anim_ms = 100;
            EnemiesApply(&move, 1); move.anim_ms = 150;
            EnemiesApply(&move, 1);
            put(&l, "[TEST] enemy done: ignored first=");    put_int(&l, !wrong);
            put(&l, " chased=");                  put_int(&l, chased > 0);
            put(&l, " hits=");                    put_int(&l, hits);
            put(&l, " states=");                  put_int(&l, recorded);
            put(&l, " placed=");                  put_int(&l, placed);
            put(&l, " drifted=");                 put_int(&l, drift);
            put(&l, " hits by the copy=");        put_int(&l, late);
            put(&l, " blocked=");                 put_int(&l, g_copyHitsBlocked);
            put(&l, " bad states refused=");      put_int(&l, refused); put(&l, " of 2");
            put(&l, " hidden while not listed="); put_int(&l, hides);
            put(&l, " repeated moves=");          put_int(&l, g_moves); put(&l, " of 2");
            log_line(&l);
            stage = 0;
            playMs = elapsed;
            recorded = 1;
        } else {
            /* in front of the hero's eyes: walks, stands, attacks; 2 s and one picture each */
            static const char* const kWhat[3] = { "[TEST] copy walking", "[TEST] copy standing", "[TEST] copy attacking" };
            DWORD t = elapsed - playMs;
            const FRot* eyes = (const FRot*)(hero + HERO_EYE_ROTATION_OFF);
            const FVec* fwd = (const FVec*)(hero + OLPAWN_FORWARD_OFF);
            CoopEnemy s = g_rec[0];
            memcpy(s.pos, hero + ACTOR_LOCATION_OFF, sizeof(s.pos));
            s.pos[0] += fwd->x * 170.0f; s.pos[1] += fwd->y * 170.0f;
            s.yaw = (unsigned short)(eyes->yaw + 32768);
            s.vel[0] = t < 2000 ? fwd->x * -110.0f : 0.0f;
            s.vel[1] = t < 2000 ? fwd->y * -110.0f : 0.0f;
            s.anim = t < 4000 ? 0 : attack;
            s.anim_ms = 0; s.anim_loops = 0;
            EnemiesApply(&s, 1);
            if (stage < 3 && t >= 2000u * (unsigned)stage + (stage == 2 ? 600u : 1500u)) { log_write(kWhat[stage++]); TakeScreenshot(hero); };
        }
    }
    if (elapsed - logMs >= 500) { logMs = elapsed; LogEnemy(pawn, hero, *puppet); LogAnimations(pawn, lastAnim); }
}

// The same with -Pair. The client stands in the way of the enemy and is hunted and hit until it
// is down. Then the enemy must leave it alone and hit the host's hero, who steps in front of it.
static CoopRevive g_revive;                                  /* ol_revive.h */
static void SetHealth(BYTE* hero, int health);
static void EnemyPairTest(BYTE* hero, DWORD elapsed)
{
    static DWORD logMs = 0;
    static int hunted = 0, done = 0, health = 0, wasAttacked = 0;
    static float moved = 0.0f;
    static FVec last, spot;
    static char lastAnim[LINE_MAX];
    BYTE* pawn = NULL;
    Line l;
    l.n = 0;
    ListEnemies();
    for (int i = 0; i < ENEMY_MAX && !pawn; i++) pawn = g_enemies[i].pawn;
    BYTE* bot = pawn ? EnemyBot(pawn) : NULL;
    if (!bot) return;
    const FVec* at = (const FVec*)(pawn + ACTOR_LOCATION_OFF);
    const FVec* fwd = (const FVec*)(pawn + OLPAWN_FORWARD_OFF);
    FRot face = { 0, 0, 0 };

    if (g_game.relay.is_host) {
        BYTE* puppet = (BYTE*)g_game.puppets[1];
        const BYTE* target = *(BYTE**)(bot + BOT_TARGET_OFF);
        static BYTE* gone = NULL;
        static int letGo = 0;
        static float side = 1.0f;
        static DWORD stoodMs = 0;
        DWORD* heroFlags = (DWORD*)(hero + HERO_FLAGS_OFF);
        if (g_hitsSent && !gone && puppet && target == puppet) {   /* behind the co-op code's back, with nobody else to hunt */
            gone = puppet;
            *heroFlags |= HERO_IS_GHOST;
            log_write("[TEST] the game destroys the client's puppet");
            DestroyPuppet(puppet);
            return;
        }
        if (gone && *heroFlags & HERO_IS_GHOST) {
            if (puppet == gone) return;                      /* not noticed yet */
            *heroFlags &= ~HERO_IS_GHOST;
            letGo = target != gone;
            log_write(letGo ? "[TEST] the enemy let go of it" : "[TEST ERROR] it is still a target");
        }
        *(DWORD*)(pawn + ENEMY_CONFIG_OFF) &= ~(DWORD)ENEMY_IGNORES_PLAYER;   /* set by the story here, see EnemyTest */
        if (puppet && target == puppet && bot[BOT_ACTIVITY_OFF] == 5) hunted = 1;
        static DWORD downSince = 0;                          /* the client is down: must be left alone, though it is the nearest */
        static int spared = 1;
        if (puppet && coop_revive_peer_down(&g_revive, 1)) {
            if (!downSince) { downSince = elapsed; log_write("[TEST] the client is down"); }
            if (elapsed - downSince > 200 && target == puppet) spared = 0;
        }
        if (letGo && !done && downSince && elapsed - downSince > 3000 && (!wasAttacked || elapsed - stoodMs > 6000)) {
            wasAttacked = 1;                                 /* and again on its other side if it cannot get there */
            stoodMs = elapsed;
            spot = *at; spot.x += fwd->x * 250.0f * side; spot.y += fwd->y * 250.0f * side;
            side = -side;
            MovePuppet(hero, &spot, &face);
            log_write("[TEST] the host's hero stands in front of the enemy");
        }
        if (wasAttacked && !done && target == hero && hunted && spared && *(int*)(hero + PAWN_HEALTH_OFF) < 100) {
            done = 1;
            put(&l, "[TEST] enemy pair host done: hunted the client, spared it while down, hits sent="); put_int(&l, g_hitsSent);
            put(&l, ", then hit the host");
            log_line(&l);
        }
        if (elapsed - logMs >= 500) { logMs = elapsed; LogEnemy(pawn, hero, puppet); }
        return;
    }

    /* The host fell silent: its enemies must hunt this player on their own, then be the host's again. */
    static int back = 0, ownSteps = 0, ownHits = 0, ownChase = 0, before = 0;
    static FVec own;
    if (g_handedBack && !IsCopy(bot)) {
        const DWORD* f = (const DWORD*)(pawn + ACTOR_FLAGS1_OFF);
        *(DWORD*)(pawn + ENEMY_CONFIG_OFF) &= ~(DWORD)ENEMY_IGNORES_PLAYER;   /* as on the host, see below */
        int h = *(int*)(hero + PAWN_HEALTH_OFF);
        if (!back) {
            back = 1; own = *at;
            spot = *at; spot.x += fwd->x * 300.0f; spot.y += fwd->y * 300.0f;
            put(&l, "[TEST] handed back: hidden="); put_int(&l, (f[0] & ACTOR_HIDDEN) != 0);
            put(&l, " collides=");  put_int(&l, (f[1] & ACTOR_COLLIDES) != 0);
            put(&l, " blocks=");    put_int(&l, (f[2] & ACTOR_BLOCKS) != 0);
            put(&l, " physics=");   put_int(&l, pawn[ACTOR_PHYSICS_OFF]);
            log_line(&l);
        } else if (h + 5 < before) ownHits++;
        before = h;
        float ox = at->x - own.x, oy = at->y - own.y;
        if (ox * ox + oy * oy > 400.0f) { ownSteps++; own = *at; }
        if (bot[BOT_ACTIVITY_OFF] == 5) ownChase = 1;
        hero[ACTOR_PHYSICS_OFF] = 0;
        MovePuppet(hero, &spot, &face);
        if (elapsed - logMs >= 500) { logMs = elapsed; LogEnemy(pawn, hero, NULL); }
        return;
    }
    if (!IsCopy(bot)) return;                                /* nothing from the host yet */
    if (back == 1) {
        back = 2;
        put(&l, "[TEST] taken over again: meanwhile it moved="); put_int(&l, ownSteps * 20);
        put(&l, " chased=");       put_int(&l, ownChase);
        put(&l, " hit the hero="); put_int(&l, ownHits);
        log_line(&l);
        l.n = 0;
    }
    int now = *(int*)(hero + PAWN_HEALTH_OFF);
    if (now <= 0) return;                                    /* dead: the test is over */
    if (!health) {
        health = now; last = *at;
        spot = *at; spot.x += fwd->x * 300.0f; spot.y += fwd->y * 300.0f;
        log_write("[TEST] the client's hero stands in front of the enemy");
    }
    if (now < health) health = now;
    static DWORD stoodMs = 0;
    static float side = 1.0f;
    if (!stoodMs) stoodMs = elapsed;
    if (g_revive.me.state == COOP_REVIVE_UP && elapsed - stoodMs > 6000) {          /* it walked past or cannot get here: try its other side */
        stoodMs = elapsed;
        spot = *at; spot.x += fwd->x * 300.0f * side; spot.y += fwd->y * 300.0f * side;
        side = -side;
    }
    float x = at->x - last.x, y = at->y - last.y;
    if (x * x + y * y > 400.0f) { moved += 20.0f; last = *at; }   /* counts whole steps of 20 */
    if (g_hitsTaken && !wasAttacked) { wasAttacked = 1; SetHealth(hero, 10); log_write("[TEST] the client's hero is weak now"); }
    hero[ACTOR_PHYSICS_OFF] = 0;
    MovePuppet(hero, &spot, &face);
    if (!done && g_hitsTaken > 1 && g_revive.me.state == COOP_REVIVE_DOWN && g_copyHitsBlocked && moved >= 200.0f) {
        done = 1;
        put(&l, "[TEST] enemy pair client done: down by an enemy of the host, the copy moved="); put_int(&l, (int)moved);
        put(&l, " hits received=");   put_int(&l, g_hitsTaken);
        put(&l, " lowest health=");   put_int(&l, health);
        put(&l, " hits by the copy itself blocked="); put_int(&l, g_copyHitsBlocked);
        log_line(&l);
    }
    if (elapsed - logMs >= 500) { logMs = elapsed; LogEnemy(pawn, hero, NULL); LogAnimations(pawn, lastAnim); }
}

// COOP_TEST=enemymap, -Pair. The client is hunted, then dies: no enemy may stay after its hidden
// puppet. Back again, it loads the map while it follows the host's enemies, then the host does.
static FStr Wide(const char* s, WORD* buf, int cap);
static void EnemyMapTest(BYTE* hero, DWORD elapsed)
{
    static int step = 0, frames = 0, wrong = 0, handed = 0;
    static DWORD since = 0, hiddenMs = 0;
    static FVec spot;
    static const char* const kHost[5] = { "hunts the client", "left the dead client alone", "the client is loading",
                                          "the client is back, loading the map here", "back here, the client too" };
    static const char* const kClient[4] = { "hit, dying now", "alive again and following, loading the map",
                                            "loaded and following again", "back in charge while the host loads" };
    BYTE* pawn = NULL;
    ListEnemies();
    for (int i = 0; i < ENEMY_MAX && !pawn; i++) pawn = g_enemies[i].pawn;
    BYTE* bot = pawn ? EnemyBot(pawn) : NULL;
    BYTE* pc = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    int host = g_game.relay.is_host, ok = 0, load = 0;
    if (!bot || !Readable(pc, 8) || IsDead(hero) || step == 5) { since = elapsed; return; }
    const FVec* at = (const FVec*)(pawn + ACTOR_LOCATION_OFF);
    const FVec* fwd = (const FVec*)(pawn + OLPAWN_FORWARD_OFF);
    if (host) {
        BYTE* puppet = (BYTE*)g_game.puppets[1];
        int hidden = puppet && *(DWORD*)(puppet + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN;
        int hunts = puppet && *(BYTE**)(bot + BOT_TARGET_OFF) == puppet;
        *(DWORD*)(pawn + ENEMY_CONFIG_OFF) &= ~(DWORD)ENEMY_IGNORES_PLAYER;   /* set by the story here, see EnemyTest */
        if (!hidden) hiddenMs = elapsed;
        else if (elapsed - hiddenMs > 200) { frames++; wrong += hunts; }
        if (step == 0) ok = hunts && g_hitsSent;
        if (step == 1) ok = frames && puppet && !hidden;
        if (step == 2) ok = !puppet;
        if (step == 3) { if (!puppet) since = elapsed; ok = load = elapsed - since > 5000; }
        if (step == 4) { if (!puppet) since = elapsed; ok = elapsed - since > 3000; }
    } else {
        int copy = IsCopy(bot);
        if (!copy) since = elapsed;
        if (step == 0 && copy) {
            FRot face = { 0, 0, 0 };
            if (!spot.x || (int)(elapsed - hiddenMs) > 6000) {   /* it walked past: stand in its way again */
                hiddenMs = elapsed;
                spot = *at; spot.x += fwd->x * 300.0f; spot.y += fwd->y * 300.0f;
            }
            hero[ACTOR_PHYSICS_OFF] = 0;
            MovePuppet(hero, &spot, &face);
            ok = g_hitsTaken > 0;
        }
        if (step == 1) ok = load = elapsed - since > 4000;
        if (step == 2) { ok = elapsed - since > 1500; handed = g_handedBack; }
        if (step == 3) ok = g_handedBack > handed;
        if (step == 4) ok = elapsed - since > 1000;
    }
    if (!ok) return;
    Line l;
    l.n = 0;
    if (step < 4 || host) { put(&l, "[TEST] enemies: "); put(&l, host ? kHost[step] : kClient[step]); log_line(&l); l.n = 0; }
    since = elapsed;
    if (!host && !step) {
        static const FVec zero = { 0.0f, 0.0f, 0.0f };
        hero[ACTOR_PHYSICS_OFF] = PHYS_WALKING;
        (*(void (**)(BYTE*, int, BYTE*, BYTE, const FVec*, int))(*(BYTE**)hero + HERO_TAKE_HIT_VTBL))(hero, 105, NULL, 6, &zero, 0);
    }
    if (++step == 5) {
        put(&l, wrong || !g_enemiesDropped ? "[TEST ERROR] enemy map " : "[TEST] enemy map ");
        put(&l, host ? "host" : "client");                put(&l, wrong || !g_enemiesDropped ? " failed" : " done");
        put(&l, ": let go of when the level went="); put_int(&l, g_enemiesDropped);
        if (host) { put(&l, " frames with the client dead="); put_int(&l, frames); put(&l, " still hunting it="); put_int(&l, wrong); }
        else      { put(&l, " handed back=");                 put_int(&l, g_handedBack); }
        log_line(&l);
    }
    if (load) {
        WORD wide[64];
        FStr cmd = Wide("open VSlice1_Persistent#CP_VS1_Cornfield1_3", wide, 64), result = { NULL, 0, 0 };
        (*(fn_ConsoleCommand*)(*(BYTE**)pc + CONSOLE_COMMAND_VTBL))(pc, &result, &cmd, 0);
    }
}

#endif // OL_ENEMY_H

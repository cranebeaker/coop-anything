// The parts of ol_enemy.h and ol_anim.h that only read memory, run on a small fake game.
// Nothing here calls into the game, so no hook or start-up code ends up in this program.
#define dllexport noinline                                   /* the proxy's export is not wanted here */
#include "../src/dinput8proxy.c"
#define memcpy test_memcpy                                   /* the proxy has its own */
#define memset test_memset
#pragma warning(disable: 4163)
#include "test_util.h"
#undef memcpy
#undef memset

static __declspec(align(16)) BYTE g_world[0x400], g_level[0x100], g_info[0x800], g_class[0x100], g_spawner[0x100];
static __declspec(align(16)) BYTE g_pawn[3][ENEMY_SIZE], g_bot[3][BOT_SIZE], g_hero[2][ENEMY_SIZE + 0x2000];
static BYTE g_name[2][32];
static void* g_names[2] = { g_name[0], g_name[1] };
static void* g_levels[1] = { g_level };
static void* g_actors[3] = { g_info, g_hero[0], g_hero[1] };

#define PTR(at) (*(void**)(at))
static void Array(BYTE* at, void** data, int n) { CoopTArray a = { data, n, n }; *(CoopTArray*)at = a; }

// Puts pawns `from` to `to` in the world's list.
static void ListPawns(int from, int to)
{
    PTR(g_info + WORLDINFO_PAWNS_OFF) = g_pawn[from];
    for (int i = from; i <= to; i++) PTR(g_pawn[i] + PAWN_NEXT_OFF) = i < to ? g_pawn[i + 1] : NULL;
}

static void MakeGame(void)
{
    g_moduleBase = (BYTE*)VirtualAlloc(NULL, 0x2200000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    memcpy(g_name[0] + FNAME_STR_OFF, "None", 5);
    memcpy(g_name[1] + FNAME_STR_OFF, "Attack", 7);
    Array(g_moduleBase + GNAMES_RVA, g_names, 2);
    PTR(g_moduleBase + GWORLD_RVA) = g_world;
    PTR(g_moduleBase + ENEMY_CLASS_RVA) = g_class;
    PTR(g_world + UWORLD_LEVEL_OFF) = g_level;
    Array(g_world + UWORLD_LEVELS_OFF, g_levels, 1);
    Array(g_level + ULEVEL_ACTORS_OFF, g_actors, 3);
    for (int i = 0; i < 3; i++) {
        PTR(g_pawn[i] + UOBJECT_CLASS_OFF) = g_class;
        *(int*)(g_pawn[i] + UOBJECT_NUMBER_OFF) = i + 1;
        PTR(g_pawn[i] + ENEMY_BOT_OFF) = g_bot[i];
        PTR(g_bot[i] + BOT_PAWN_OFF) = g_pawn[i];
        PTR(g_bot[i] + BOT_SPAWNER_OFF) = g_spawner;
    }
    for (int i = 0; i < 2; i++) *(int*)(g_hero[i] + PAWN_HEALTH_OFF) = 100;
}

static void test_ids_stay_apart(void)
{
    unsigned int all[3];
    ListPawns(0, 2);
    ListEnemies();
    for (int i = 0; i < 3; i++) all[i] = EnemyId(g_pawn[i]);
    CHECK(all[0] && all[1] && all[2] && all[0] != all[1] && all[1] != all[2] && all[0] != all[2]);

    PTR(g_info + WORLDINFO_PAWNS_OFF) = NULL;
    ListEnemies();
    ListPawns(0, 1);
    ListEnemies();
    ListPawns(1, 2);                                         // the first is gone when the third comes
    ListEnemies();
    CHECK(EnemyId(g_pawn[1]) == all[1]);
    CHECK(EnemyId(g_pawn[2]) == all[2]);                     // as in a copy where the first is still there
}

static void test_hidden_is_not_sent(void)
{
    CoopEnemy out[ENEMY_MAX];
    ListPawns(0, 1);
    CHECK(EnemiesRead(out, ENEMY_MAX) == 2);
    *(DWORD*)(g_pawn[0] + ACTOR_FLAGS1_OFF) |= ACTOR_HIDDEN;
    CHECK(EnemiesRead(out, ENEMY_MAX) == 1 && out[0].id == EnemyId(g_pawn[1]));
    *(DWORD*)(g_pawn[0] + ACTOR_FLAGS1_OFF) &= ~ACTOR_HIDDEN;
}

static void test_no_new_target_in_a_scene(void)
{
    BYTE* heroes[2] = { g_hero[0], g_hero[1] };
    BYTE** target = (BYTE**)(g_bot[0] + BOT_TARGET_OFF);
    ListPawns(0, 0);
    *target = g_hero[0];
    g_pawn[0][OLPAWN_SPECIAL_OFF] = 1;
    *(int*)(g_hero[0] + PAWN_HEALTH_OFF) = 0;                // killed, and the scene still plays
    EnemiesPickTargets(heroes, 2);
    CHECK(*target == g_hero[0]);
    g_pawn[0][OLPAWN_SPECIAL_OFF] = 0;
    EnemiesPickTargets(heroes, 2);
    CHECK(*target == g_hero[1]);
}

static void test_sequence_after_a_set_change(void)
{
    static __declspec(align(16)) BYTE mesh[0x500], set[2][0x100], seq[2][0x100];
    static void* sets[1];
    static void* seqs[2][1] = { { seq[0] }, { seq[1] } };
    unsigned int hash = HashName(2166136261u, 1, 0);
    PTR(g_pawn[0] + HERO_MESH_OFF) = mesh;
    Array(mesh + MESH_ANIMSETS_OFF, sets, 1);
    for (int i = 0; i < 2; i++) {
        *(int*)(seq[i] + ANIMSEQ_NAME_OFF) = 1;
        Array(set[i] + ANIMSET_SEQS_OFF, seqs[i], 1);
    }
    sets[0] = set[0];
    CHECK(FindSequence(g_pawn[0], hash) == seq[0]);
    sets[0] = set[1];                                        // the alert set, or a new enemy at the old address
    CHECK(FindSequence(g_pawn[0], hash) == seq[1]);
    CHECK(FindSequence(g_pawn[0], hash) == seq[1]);
    CHECK(FindSequence(g_pawn[0], hash + 1) == NULL);
}

static void test_pose_places(void)
{
    static BYTE body[COOP_MAX_PLAYERS + 40];
    for (int i = 1; i < COOP_MAX_PLAYERS; i++) g_game.puppets[i] = g_shown[i - 1].puppet = &body[i];
    for (int n = 0; n < 30; n++) {                           // one player comes back again and again
        g_game.puppets[7] = &body[COOP_MAX_PLAYERS + n];
        g_shown[FreeShown()].puppet = &body[COOP_MAX_PLAYERS + n];
        for (int i = 1; i < COOP_MAX_PLAYERS; i++) {
            int found = 0;
            for (int k = 0; k <= COOP_MAX_PLAYERS; k++) found += g_shown[k].puppet == g_game.puppets[i];
            CHECK(found == 1);
        }
    }
}

void test_entry(void)
{
    MakeGame();
    RUN(test_ids_stay_apart);
    RUN(test_hidden_is_not_sent);
    RUN(test_no_new_target_in_a_scene);
    RUN(test_sequence_after_a_set_change);
    RUN(test_pose_places);
    finish("enemy_test");
}

// The shared world (src/ol_world.h) on a made-up game: which checkpoint and story flags win when
// several players die, wait for the host, or stand in the menu. One copy; the others are faked.
#include "test_util.h"
#include "../src/coop_game.h"
#include "../src/coop_revive.h"

int _fltused = 0;
static DWORD g_now = 1000;
static DWORD Ticks(void) { return g_now; }
#define GetTickCount Ticks

// ----- what dinput8proxy.c gives ol_world.h -----
#define LINE_MAX 512
typedef struct { char s[LINE_MAX]; int n; } Line;
static void put(Line* l, const char* s) { while (*s && l->n < LINE_MAX - 1) l->s[l->n++] = *s++; }
static void put_int(Line* l, int v) { put(l, v ? "n" : "0"); }
static void put_hex(Line* l, uintptr_t v, int digits) { put(l, "x"); }
static void log_write(const char* s) { (void)s; }
static void log_line(Line* l) { l->s[l->n] = 0; }
static void log_changed(Line* l, char* last) { l->s[l->n] = 0; }

#define UOBJECT_CLASS_OFF    0x58
#define UWORLD_LEVELS_OFF    0x78
#define ULEVEL_ACTORS_OFF    0x68
#define PAWN_CONTROLLER_OFF  0x026C
#define CONSOLE_COMMAND_VTBL 0x0270
#define SET_HIDDEN_VTBL      0x0300
#define DOOR_FLAGS_OFF       0x02DC
#define DOOR_LOCKED          0x4u
#define DOOR_STATE_OFF       0x03C3
#define DOOR_BREAK_OFF       0x03C4
#define DOOR_RATIO_OFF       0x0430
#define DOOR_TARGET_OFF      0x0434
#define DOOR_GUID_OFF        0x0558
#define START_OPENING_RVA    0
#define START_CLOSING_RVA    0
#define LOCK_DOOR_RVA        0
#define UNLOCK_DOOR_RVA      0
#define MAX_DOORS            64
typedef struct { void** Data; int Num; int Max; } CoopTArray;
typedef struct { const WORD* Data; int Num; int Max; } FStr;
typedef FStr* (*fn_ConsoleCommand)(BYTE*, FStr*, const FStr*, int);
typedef void (*fn_SetHidden)(BYTE*, int);
typedef void (*fn_DoorCall)(BYTE*);
typedef void (*fn_StartClosing)(BYTE*, void*, float, int);
typedef void (*fn_StartOpening)(BYTE*, void*, float, float, int);

static BYTE* g_moduleBase;
static CoopGame g_game;
static CoopRevive g_revive;
static uintptr_t g_worldMem[0x100], g_levelMem[0x20], g_infoMem[0x100], g_gameMem[0x100], g_pcMem[0x200], g_hudMem[2], g_invMem[0x20], g_heroMem[2][0xD00];
static int g_heroNow, g_dead, g_menuOpen, g_cinematic, g_sceneRuns;
static BYTE* World(void) { return (BYTE*)g_worldMem; }
static BYTE* Hero(void) { return (BYTE*)g_heroMem[g_heroNow]; }
static int IsDead(const BYTE* hero) { return g_dead; }
static int SceneCinematic(const BYTE* hero) { return g_cinematic; }
static int SceneRuns(void) { return g_sceneRuns; }
static int WorldIsBusy(const BYTE* world) { return 0; }
static int Readable(const void* p, uintptr_t size) { return p && !((uintptr_t)p & 7); }
static int ReadArray(const void* at, int maxNum, CoopTArray* out) { *out = *(const CoopTArray*)at; return out->Num > 0; }
static int StrEq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int NameByIndex(int idx, char* out, int cap) { out[0] = 'C'; out[1] = (char)idx; out[2] = 0; return 1; }
static int ObjName(const void* obj, char* out, int cap) { return NameByIndex('W', out, cap); }
static int FindDoors(const BYTE* world, BYTE** out, int cap) { return 0; }
static void LogDoor(const char* tag, const BYTE* door) { }

#define WLD_OFFLINE
#include "../src/ol_world.h"

// ----- the network, faked -----
static CoopPlayerState g_other[COOP_MAX_PLAYERS];
static int g_heard[COOP_MAX_PLAYERS];
static CoopWorldEvent g_sent[1000];
static int g_sentCount;
int coop_interp_sample(const CoopInterp* it, int slot, unsigned int now, CoopPlayerState* out) { *out = g_other[slot]; return g_heard[slot]; }
int coop_game_send_event(CoopGame* g, const CoopWorldEvent* ev) { if (g_sentCount < 1000) g_sent[g_sentCount++] = *ev; return 1; }
void coop_game_stop(CoopGame* g) { g->relay.started = 0; }
static int UseSaveFolder(int guest) { return 1; }

// ----- the game, made up: a list of flags, 181 checkpoints in chapters of ten -----
static WldFlag g_flagList[WLD_FLAGS];
static WldName g_cpList[WLD_CHECKPOINTS];
static WldArray g_flagArray = { (BYTE*)g_flagList, WLD_FLAGS, WLD_FLAGS };
static uintptr_t g_cpListMem[0x60], g_cpActor[WLD_CHECKPOINTS][0x70];
static int g_loads, g_steps;
static WldArray* FlagList(void) { return &g_flagArray; }
static BYTE* CpList(void) { return (BYTE*)g_cpListMem; }
static int MenuOpen(BYTE* hud) { return g_menuOpen; }
static void FlagOn(const WldName* n) { g_flagList[n->index].bits |= WLD_FLAG_ACTIVE; }
static void FlagOff(const WldName* n) { g_flagList[n->index].bits &= ~WLD_FLAG_ACTIVE; }
static BYTE* FindCp(WldName n) { return (BYTE*)g_cpActor[n.index - 1]; }
static WldName* CpNow(void) { return (WldName*)((BYTE*)g_gameMem + WLD_GAME_CHECKPOINT_OFF); }
static void SetCp(int cp) { CpNow()->index = cp + 1; }
static int Cp(void) { return CpNow()->index - 1; }
static void Reached(BYTE* game, WldName n) { *CpNow() = n; g_steps++; }
static FStr* Command(BYTE* pc, FStr* result, const FStr* cmd, int log)   /* "open CW#C<checkpoint>" */
{
    g_loads++;
    SetCp((BYTE)cmd->Data[cmd->Num - 2] - 1);
    g_menuOpen = 0;
    g_heroNow ^= 1;
    return result;
}

static void Jump(DWORD rva, void* to)                        /* mov rax, to; jmp rax */
{
    static const BYTE kCode[12] = { 0x48,0xB8, 0,0,0,0,0,0,0,0, 0xFF,0xE0 };
    memcpy(g_moduleBase + rva, kCode, 12);
    memcpy(g_moduleBase + rva + 2, &to, 8);
}

static void put_array(void* at, void* data, int num) { CoopTArray a = { (void**)data, num, num }; memcpy(at, &a, sizeof(a)); }

static void build_game(void)
{
    static void *levels[1], *actors[1], *pcTable[0x100];
    g_moduleBase = (BYTE*)VirtualAlloc(NULL, 0x1C10000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    CHECK(g_moduleBase != NULL);
    Jump(WLD_FLAG_LIST_RVA, (void*)FlagList);  Jump(WLD_CP_LIST_RVA, (void*)CpList);
    Jump(WLD_FLAG_ON_RVA, (void*)FlagOn);      Jump(WLD_FLAG_OFF_RVA, (void*)FlagOff);
    Jump(WLD_CP_FIND_RVA, (void*)FindCp);      Jump(WLD_MENU_OPEN_RVA, (void*)MenuOpen);
    *(void**)(g_moduleBase + WLD_GAME_VTBL_RVA + WLD_CP_REACHED_VTBL) = (void*)Reached;
    pcTable[CONSOLE_COMMAND_VTBL / 8] = (void*)Command;
    levels[0] = g_levelMem; actors[0] = g_infoMem;
    put_array((BYTE*)g_worldMem + UWORLD_LEVELS_OFF, levels, 1);
    *(void**)((BYTE*)g_worldMem + WLD_LEVEL_OFF) = g_levelMem;
    put_array((BYTE*)g_levelMem + ULEVEL_ACTORS_OFF, actors, 1);
    *(void**)((BYTE*)g_infoMem + WLD_WORLDINFO_GAME_OFF) = g_gameMem;
    *(void**)g_gameMem = g_moduleBase + WLD_GAME_VTBL_RVA;
    *(void**)g_pcMem = pcTable;
    *(void**)((BYTE*)g_pcMem + WLD_PC_INVENTORY_OFF) = g_invMem;
    *(void**)((BYTE*)g_pcMem + WLD_PC_HUD_OFF) = g_hudMem;
    for (int i = 0; i < 2; i++) {
        *(void**)((BYTE*)g_heroMem[i] + PAWN_CONTROLLER_OFF) = g_pcMem;
        *(void**)((BYTE*)g_heroMem[i] + WLD_HERO_OLPC_OFF) = g_pcMem;
    }
    put_array((BYTE*)g_cpListMem + WLD_CP_ARRAY_OFF, g_cpList, WLD_CHECKPOINTS);
    for (int i = 0; i < WLD_CHECKPOINTS; i++) {
        g_cpList[i].index = i + 1;
        ((WldName*)((BYTE*)g_cpActor[i] + WLD_CP_CHAPTER_OFF))->index = 1 + i / 10;
    }
    for (int i = 0; i < WLD_FLAGS; i++) g_flagList[i].name.index = i;
}

static void run_ms(int ms) { for (; ms > 0; ms -= 100) { g_now += 100; WldTick(); } }

static int sent(BYTE kind, int id, int flags)
{
    int n = 0;
    for (int i = 0; i < g_sentCount; i++) n += g_sent[i].kind == kind && (int)g_sent[i].id == id && (flags < 0 || g_sent[i].flags == flags);
    return n;
}

static int receive(BYTE kind, int id, BYTE flags, int catchUp)
{
    CoopWorldEvent e = { (unsigned int)id, 0.0f, kind, flags, 0 };
    return WldGameApply(NULL, &e, catchUp);
}

static int flag_is_on(int f) { return (g_flagList[f].bits & WLD_FLAG_ACTIVE) != 0; }

// A new session with this copy in `slot`, in a level at `cp`, or at the main menu with cp -1.
static void start(int slot, int cp)
{
    memset(&g_game.relay, 0, sizeof(g_game.relay));
    memset(g_other, 0, sizeof(g_other));
    memset(g_heard, 0, sizeof(g_heard));
    for (int i = 0; i < WLD_FLAGS; i++) g_flagList[i].bits = 0;
    g_game.relay.started = 1;
    g_game.relay.is_host = slot == 0;
    g_game.relay.slot = slot;
    g_game.sessions++;
    g_dead = 0; g_menuOpen = cp < 0;
    SetCp(cp);
    g_sentCount = g_loads = g_steps = 0;
}

static void see(int slot, unsigned int level, BYTE flags) { g_heard[slot] = 1; g_other[slot].level = level; g_other[slot].flags = flags; }
static void die(void) { g_dead = 1; run_ms(7000); g_dead = 0; g_heroNow ^= 1; for (int i = 0; i < WLD_FLAGS; i++) g_flagList[i].bits = 0; }

static void test_wipe_goes_back_to_the_checkpoint(void)
{
    start(0, 4);
    see(1, 7, COOP_FLAG_DEAD); see(2, 7, COOP_FLAG_DEAD);
    run_ms(2000);
    receive(COOP_EVENT_STORY, 5, 1, 0);
    run_ms(400);
    CHECK(flag_is_on(5));
    g_sentCount = 0;
    die();
    run_ms(2000);
    CHECK(!flag_is_on(5) && sent(COOP_EVENT_CHECKPOINT, 4, COOP_CHECKPOINT_BACK) == 1 && sent(COOP_EVENT_STORY, 5, 0) == 1);
}

static void test_one_alive_keeps_the_world(void)
{
    start(0, 4);
    see(1, 7, COOP_FLAG_DEAD); see(2, 7, 0);
    run_ms(2000);
    receive(COOP_EVENT_STORY, 5, 1, 0);
    run_ms(400);
    die();
    run_ms(2000);
    CHECK(flag_is_on(5));
}

static void test_a_player_at_the_menu_does_not_count_as_alive(void)
{
    start(0, 4);
    see(1, 7, COOP_FLAG_DEAD); see(2, 0, 0);
    run_ms(2000);
    receive(COOP_EVENT_STORY, 5, 1, 0);
    run_ms(400);
    die();
    run_ms(2000);
    CHECK(!flag_is_on(5));
}

// The host is dead when a guest reaches the next checkpoint; then the guest dies too.
static void test_wipe_keeps_a_checkpoint_only_a_guest_reached(void)
{
    start(0, 4);
    see(1, 7, 0);
    run_ms(2000);
    g_sentCount = 0;
    g_dead = 1;
    run_ms(1000);
    receive(COOP_EVENT_STORY, 5, 1, 0);
    receive(COOP_EVENT_CHECKPOINT, 5, 0, 0);
    see(1, 7, COOP_FLAG_DEAD);
    die();
    run_ms(4000);
    CHECK(Cp() == 5 && g_steps == 1 && !g_loads && flag_is_on(5));
    CHECK(!sent(COOP_EVENT_CHECKPOINT, 4, -1));              /* it would take the guest back */
}

static void test_a_guest_waiting_for_the_host_shares_nothing(void)
{
    start(1, 20);
    g_game.relay.slot = -1;
    run_ms(3000);
    SetCp(21); g_flagList[9].bits |= WLD_FLAG_ACTIVE;        /* plays on in its own save */
    run_ms(3000);
    g_game.relay.slot = 1;
    run_ms(3000);
    CHECK(g_sentCount == 0);
    CHECK(receive(COOP_EVENT_CHECKPOINT, 2, COOP_CHECKPOINT_BACK, 1) && receive(COOP_EVENT_STORY, 9, 0, 1));
    run_ms(3000);
    CHECK(Cp() == 2 && !flag_is_on(9) && g_sentCount == 0);
}

// Connected at the menu, the guest presses Continue and gets a save further on than the host, who has
// just begun.
static void test_a_guests_old_save_does_not_move_the_others(void)
{
    start(1, -1);
    receive(COOP_EVENT_CHECKPOINT, 0, COOP_CHECKPOINT_BACK, 1);
    run_ms(200);                                             /* first WldTick of the session */
    receive(COOP_EVENT_CHECKPOINT, 0, COOP_CHECKPOINT_BACK, 1);
    run_ms(400);
    g_menuOpen = 0; g_heroNow ^= 1;
    SetCp(33); g_flagList[9].bits |= WLD_FLAG_ACTIVE;
    run_ms(5000);
    CHECK(Cp() == 0 && !flag_is_on(9) && g_sentCount == 0);
}

static void test_a_later_save_during_the_session_is_news(void)
{
    start(1, 4);
    run_ms(2000);
    g_heroNow ^= 1; SetCp(33);
    run_ms(3000);
    CHECK(Cp() == 33 && sent(COOP_EVENT_CHECKPOINT, 33, 0) == 1);
}

static void test_changes_wait_for_the_new_session(void)
{
    start(1, 4);
    run_ms(2000);
    start(1, 4);
    CHECK(!receive(COOP_EVENT_STORY, 5, 1, 1));              /* else the reset in WldTick would lose it */
    run_ms(2000);
    CHECK(receive(COOP_EVENT_STORY, 5, 1, 1));
    run_ms(400);
    CHECK(flag_is_on(5));
}

// While this copy loads the host's chapter, the host gets one checkpoint further.
static void test_one_load_is_enough(void)
{
    start(1, 4);
    run_ms(2000);
    receive(COOP_EVENT_CHECKPOINT, 12, 0, 0);
    run_ms(200);
    CHECK(Cp() == 12 && g_loads == 1);
    receive(COOP_EVENT_CHECKPOINT, 13, 0, 0);
    run_ms(3000);
    CHECK(Cp() == 13 && g_loads == 1 && g_steps == 1 && !g_wld.load);
    receive(COOP_EVENT_CHECKPOINT, 12, COOP_CHECKPOINT_BACK, 0);   /* going back still takes a load */
    run_ms(3000);
    CHECK(Cp() == 12 && g_loads == 2 && !g_sentCount);
}

// A cutscene that ends in the next chapter: the friend was there a moment earlier.
static void test_a_cutscene_gets_there_by_itself(void)
{
    start(1, 9);
    run_ms(2000);
    g_cinematic = 1;
    receive(COOP_EVENT_CHECKPOINT, 10, 0, 0);
    run_ms(3000);
    CHECK(Cp() == 9 && !g_loads);
    SetCp(10);
    run_ms(20000);
    CHECK(Cp() == 10 && !g_loads && !g_sentCount);
    start(1, 19);                                            /* one that does not lead there */
    run_ms(2000);
    receive(COOP_EVENT_CHECKPOINT, 20, 0, 0);
    run_ms(14000);
    CHECK(!g_loads);
    run_ms(3000);
    CHECK(Cp() == 20 && g_loads == 1);
    g_cinematic = 0;
}

static int order(int id, int count, BYTE flags, int catchUp)
{
    CoopWorldEvent e = { (unsigned int)id, (float)count, COOP_EVENT_CHECKPOINT, flags, 0 };
    return WldGameApply(NULL, &e, catchUp);
}

static int told(int id, float count)
{
    int n = 0;
    for (int i = 0; i < g_sentCount; i++) n += g_sent[i].kind == COOP_EVENT_CHECKPOINT && (int)g_sent[i].id == id && g_sent[i].flags == COOP_CHECKPOINT_BACK && g_sent[i].value == count;
    return n;
}

static void test_the_host_orders_a_checkpoint(void)
{
    start(0, 4);
    CHECK(!WldOrderCheckpoint(0, 0));                        /* not before the world is known */
    see(1, 7, 0);
    run_ms(2000);
    int before = g_wld.orders;                               /* any number, so that a new session is not taken for the last one */
    receive(COOP_EVENT_STORY, 5, 1, 0);
    run_ms(400);
    CHECK(flag_is_on(5) && WldOrderCheckpoint(0, 0) && !g_loads);
    g_flagList[5].bits = 0;                                  /* what a load does to it */
    CHECK(WldOrderCheckpoint(0, 1) && g_loads == 1);
    CHECK(!WldOrderCheckpoint(1, 1));                        /* one at a time */
    run_ms(3000);
    CHECK(Cp() == 4 && g_loads == 1 && told(4, (float)((before + 0) % 255 + 1)) == 1 && !flag_is_on(5));
    CHECK(WldOrderCheckpoint(-1, 1)); run_ms(3000);
    CHECK(Cp() == 3 && g_loads == 2 && told(3, (float)((before + 1) % 255 + 1)) == 1);
    CHECK(WldOrderCheckpoint(1, 1)); run_ms(3000);
    CHECK(Cp() == 4 && g_loads == 3 && told(4, (float)((before + 2) % 255 + 1)) == 1);
    see(1, 7, COOP_FLAG_DEAD);
    die();
    run_ms(2000);
    CHECK(told(4, 0.0f) == 2 && g_loads == 3);               /* at the start and now: a plain start-over is no order */

    start(0, 0); run_ms(2000);
    CHECK(!WldOrderCheckpoint(-1, 1) && WldOrderCheckpoint(1, 0));
    start(0, 180); run_ms(2000);
    CHECK(!WldOrderCheckpoint(1, 1) && WldOrderCheckpoint(-1, 0));
    g_dead = 1; CHECK(!WldOrderCheckpoint(-1, 1)); g_dead = 0;
    start(1, 4); run_ms(2000);
    CHECK(!WldOrderCheckpoint(0, 1) && !g_loads);            /* a guest */
}

static void test_a_guest_follows_an_order(void)
{
    start(1, 4);
    run_ms(2000);
    order(4, 0, 0, 1);
    run_ms(1000);
    CHECK(!g_loads);
    order(4, 1, COOP_CHECKPOINT_BACK, 0);                    /* the same one again */
    run_ms(3000);
    CHECK(g_loads == 1 && Cp() == 4);
    order(4, 1, COOP_CHECKPOINT_BACK, 1);                    /* repeated when the line comes back */
    run_ms(3000);
    CHECK(g_loads == 1);
    order(3, 2, COOP_CHECKPOINT_BACK, 0); run_ms(3000);
    CHECK(g_loads == 2 && Cp() == 3);
    order(4, 3, COOP_CHECKPOINT_BACK, 0); run_ms(3000);
    CHECK(g_loads == 3 && Cp() == 4);
    order(4, 0, COOP_CHECKPOINT_BACK, 0); run_ms(3000);
    CHECK(g_loads == 3 && !g_sentCount);
    g_dead = 1; order(4, 4, COOP_CHECKPOINT_BACK, 0); run_ms(3000);
    CHECK(g_loads == 3);                                     /* dead: once it is back */
    g_dead = 0; g_heroNow ^= 1; run_ms(3000);
    CHECK(g_loads == 4 && Cp() == 4);

    start(2, 30);                                            /* one who joins after an order is taken there once */
    run_ms(2000);
    order(4, 7, COOP_CHECKPOINT_BACK, 1);
    run_ms(5000);
    CHECK(g_loads == 1 && Cp() == 4);
}

// A shared scene saves its own checkpoint. The friend's may come first: raised from here, it would skip the scene.
static void test_a_shared_scene_reaches_its_own_checkpoint(void)
{
    start(1, 4);
    run_ms(2000);
    receive(COOP_EVENT_CHECKPOINT, 5, 0, 0);
    run_ms(1000);
    CHECK(Cp() == 4);                                        /* the word to start may come right after it */
    g_sceneRuns = 1;
    run_ms(20000);
    CHECK(Cp() == 4 && !g_steps);
    SetCp(5);                                                /* the scene did it */
    run_ms(1000);
    g_sceneRuns = 0;
    run_ms(3000);
    CHECK(Cp() == 5 && !g_steps && !g_loads && !g_sentCount);
    receive(COOP_EVENT_CHECKPOINT, 6, 0, 0);                 /* no scene: follows soon */
    run_ms(3000);
    CHECK(Cp() == 6 && g_steps == 1);
}

void test_entry(void)
{
    build_game();
    RUN(test_wipe_goes_back_to_the_checkpoint);
    RUN(test_one_alive_keeps_the_world);
    RUN(test_a_player_at_the_menu_does_not_count_as_alive);
    RUN(test_wipe_keeps_a_checkpoint_only_a_guest_reached);
    RUN(test_a_guest_waiting_for_the_host_shares_nothing);
    RUN(test_a_guests_old_save_does_not_move_the_others);
    RUN(test_a_later_save_during_the_session_is_news);
    RUN(test_changes_wait_for_the_new_session);
    RUN(test_one_load_is_enough);
    RUN(test_a_cutscene_gets_there_by_itself);
    RUN(test_a_shared_scene_reaches_its_own_checkpoint);
    RUN(test_the_host_orders_a_checkpoint);
    RUN(test_a_guest_follows_an_order);
    finish("world_test");
}

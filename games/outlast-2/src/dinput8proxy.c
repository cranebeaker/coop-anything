// Outlast 2 co-op: dinput8.dll proxy. Hooks UObject::ProcessEvent and, up to 20 times a
// second, logs the local hero's transform. It changes game code in that hook and to turn Steam
// cloud saves off. It changes game state only when co-op is on (COOP_ROLE, coop_game.h) or
// a test run asks for it.
// Every address and offset is for one exe (SHA-256 F7993204...54107), see NOTES.md 9 to 14.
#include "win_min.h"
#include "coop_game.h"

long _InterlockedIncrement(long volatile*);
long _InterlockedExchange(long volatile*, long);
#pragma intrinsic(_InterlockedIncrement, _InterlockedExchange)

#pragma function(memcpy, memset)
void* memcpy(void* dest, const void* src, size_t count)
{
    char* d = (char*)dest;
    const char* s = (const char*)src;
    while (count--) *d++ = *s++;
    return dest;
}

void* memset(void* dest, int c, size_t count)
{
    char* d = (char*)dest;
    while (count--) *d++ = (char)c;
    return dest;
}

// Forward declaration of DirectInput8Create
typedef HRESULT (WINAPI *fn_DirectInput8Create)(HINSTANCE, DWORD, REFIID, LPVOID*, void*);
static fn_DirectInput8Create g_pRealDirectInput8Create = NULL;

static char g_logPath[260] = "outlast2_coop.log";

static size_t str_len(const char* s)
{
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static void str_cat(char* dst, const char* src, size_t max_len)
{
    size_t dlen = str_len(dst);
    size_t slen = str_len(src);
    if (dlen + slen + 1 > max_len) return;
    for (size_t i = 0; i <= slen; i++) {
        dst[dlen + i] = src[i];
    }
}

// ================= Log lines: every append is bounded, so a long name only truncates =====
#define LINE_MAX 256
typedef struct { int n; char s[LINE_MAX]; } Line;

static void put_char(Line* l, char c)
{
    if (l->n < (int)sizeof(l->s) - 2) l->s[l->n++] = c;    /* 2 bytes stay free for CR LF */
}

static void put(Line* l, const char* s)
{
    while (s && *s) put_char(l, *s++);
}

static void put_hex(Line* l, uintptr_t v, int digits)
{
    while (digits-- > 0) put_char(l, "0123456789ABCDEF"[(v >> (digits * 4)) & 0xF]);
}

static void put_int(Line* l, int v)
{
    char tmp[10];
    int n = 0;
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    if (v < 0) put_char(l, '-');
    do { tmp[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) put_char(l, tmp[--n]);
}

static void put_2dig(Line* l, int v)
{
    put_char(l, (char)('0' + v / 10));
    put_char(l, (char)('0' + v % 10));
}

static void log_write(const char* msg)
{
    Line l;
    SYSTEMTIME st;
    DWORD written = 0;
    HANDLE f = CreateFileA(g_logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    GetLocalTime(&st);
    l.n = 0;
    put_char(&l, '[');
    put_2dig(&l, st.wHour);   put_char(&l, ':');
    put_2dig(&l, st.wMinute); put_char(&l, ':');
    put_2dig(&l, st.wSecond); put(&l, "] ");
    put(&l, msg);
    l.s[l.n++] = '\r';
    l.s[l.n++] = '\n';
    WriteFile(f, l.s, (DWORD)l.n, &written, NULL);         /* one write, so lines never interleave */
    CloseHandle(f);
}

static void log_line(Line* l)
{
    l->s[l->n] = '\0';
    log_write(l->s);
}

static void log_hex(const char* prefix, uintptr_t v)
{
    Line l;
    l.n = 0;
    put(&l, prefix); put(&l, "0x"); put_hex(&l, v, 16);
    log_line(&l);
}

// ================= Engine layout (this exe only) =========================================
#define GNAMES_RVA            0x021E2D80   /* TArray<FNameEntry*> */
#define GWORLD_RVA            0x0219C390   /* UWorld* */
#define FNAME_INDEX_OFF       0x08         /* bit 0 set = wide string */
#define FNAME_STR_OFF         0x14
#define UOBJECT_NAME_OFF      0x50         /* FName index */
#define UOBJECT_CLASS_OFF     0x58
#define UWORLD_LEVELS_OFF     0x78         /* TArray<ULevel*>, includes streamed sublevels */
#define ULEVEL_ACTORS_OFF     0x68         /* TTransArray<AActor*>, sparse */
#define ACTOR_LOCATION_OFF    0x0088       /* float x, y, z */
#define ACTOR_ROTATION_OFF    0x0094       /* int pitch, yaw, roll; 65536 = 360 degrees */
#define ACTOR_PHYSICS_OFF     0x00C8
#define ACTOR_VELOCITY_OFF    0x0194       /* float x, y, z */
#define PAWN_CONTROLLER_OFF   0x026C       /* not 8-aligned */
#define PAWN_HEALTH_OFF       0x0384

typedef struct { void** Data; int Num; int Max; } CoopTArray;

static BYTE* g_moduleBase = NULL;

// Bytes readable from p to the end of its memory region, 0 if p is not readable. An
// alignment test is not enough: following a garbage pointer took the game down once.
// shortcut: another thread can still free the memory between this check and the read;
// add a structured exception handler if a run ever crashes during level streaming.
static uintptr_t ReadableBytes(const void* p)
{
    MEMORY_BASIC_INFORMATION mbi;
    if ((uintptr_t)p < 0x10000) return 0;
    if (VirtualQuery(p, &mbi, sizeof(mbi)) != sizeof(mbi)) return 0;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & PAGE_GUARD) || !(mbi.Protect & PAGE_ANY_READ)) return 0;
    return (uintptr_t)mbi.BaseAddress + mbi.RegionSize - (uintptr_t)p;
}

static int Readable(const void* p, uintptr_t size)
{
    return ((uintptr_t)p & 7) == 0 && ReadableBytes(p) >= size;
}

// Copies a TArray header and checks its contents are readable. Returns 0 if unusable.
static int ReadArray(const void* at, int maxNum, CoopTArray* out)
{
    *out = *(const CoopTArray*)at;
    return out->Num > 0 && out->Num <= maxNum && Readable(out->Data, (uintptr_t)out->Num * 8);
}

// Resolves an FName index to its ANSI name. Returns 0 for wide or unusable entries.
static int NameByIndex(int idx, char* out, int cap)
{
    CoopTArray names;
    int i = 0;
    if (!ReadArray(g_moduleBase + GNAMES_RVA, 1 << 20, &names) || idx < 0 || idx >= names.Num) return 0;
    /* Entries are sized by string length and not always 8-aligned, so no alignment test. */
    const BYTE* entry = (const BYTE*)names.Data[idx];
    uintptr_t avail = ReadableBytes(entry);
    if (avail <= FNAME_STR_OFF || (*(const int*)(entry + FNAME_INDEX_OFF) & 1)) return 0;
    const char* src = (const char*)entry + FNAME_STR_OFF;
    avail -= FNAME_STR_OFF;
    while (i < cap - 1 && (uintptr_t)i < avail && src[i] >= 0x20 && src[i] < 0x7F) { out[i] = src[i]; i++; }
    out[i] = '\0';
    return i > 0;
}

static int ObjName(const void* obj, char* out, int cap)
{
    return Readable(obj, UOBJECT_CLASS_OFF + 8) &&
           NameByIndex(*(const int*)((const BYTE*)obj + UOBJECT_NAME_OFF), out, cap);
}

static int StrEq(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

#define OLHERO_VTBL_SLOTS     491
static void* g_puppetTable[OLHERO_VTBL_SLOTS];               /* every puppet's function table, see PuppetTable */
static int IsPuppet(const BYTE* actor) { return *(void* const* const*)actor == g_puppetTable; }

// Is this still an actor of a loaded level? Cheap: compares pointers, follows none.
static int ActorListed(const BYTE* world, const BYTE* actor)
{
    CoopTArray levels, actors;
    if (!actor || !Readable(world, UWORLD_LEVELS_OFF + sizeof(CoopTArray))) return 0;
    if (!ReadArray(world + UWORLD_LEVELS_OFF, 4096, &levels)) return 0;
    for (int li = 0; li < levels.Num; li++) {
        const BYTE* level = (const BYTE*)levels.Data[li];
        if (!Readable(level, ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) continue;
        if (!ReadArray(level + ULEVEL_ACTORS_OFF, 100000, &actors)) continue;
        for (int ai = 0; ai < actors.Num; ai++)
            if (actors.Data[ai] == actor) return Readable(actor, UOBJECT_CLASS_OFF + 8);
    }
    return 0;
}

// First actor whose class is exactly OLHero and that is not a puppet, over every loaded level.
static BYTE* FindHero(const BYTE* world, int* levelCount, int* actorCount)
{
    static int heroName = -1;                                /* names are never freed, so the index stays valid */
    char name[128];
    CoopTArray levels, actors;
    *levelCount = *actorCount = 0;
    if (!ReadArray(world + UWORLD_LEVELS_OFF, 4096, &levels)) return NULL;
    *levelCount = levels.Num;
    for (int li = 0; li < levels.Num; li++) {
        const BYTE* level = (const BYTE*)levels.Data[li];
        if (!Readable(level, ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) continue;
        if (!ReadArray(level + ULEVEL_ACTORS_OFF, 100000, &actors)) continue;
        *actorCount += actors.Num;
        for (int ai = 0; ai < actors.Num; ai++) {
            BYTE* actor = (BYTE*)actors.Data[ai];
            if (!actor || !Readable(actor, UOBJECT_CLASS_OFF + 8) || IsPuppet(actor)) continue;
            const BYTE* cls = *(const BYTE**)(actor + UOBJECT_CLASS_OFF);
            if (!Readable(cls, UOBJECT_CLASS_OFF + 8)) continue;
            int idx = *(const int*)(cls + UOBJECT_NAME_OFF);
            if (heroName < 0 && NameByIndex(idx, name, sizeof(name)) && StrEq(name, "OLHero")) heroName = idx;
            if (idx == heroName) return actor;
        }
    }
    return NULL;
}

// Logs a line only when it differs from `last` (LINE_MAX bytes, updated here).
static void log_changed(Line* l, char* last)
{
    l->s[l->n] = '\0';
    if (StrEq(l->s, last)) return;
    memcpy(last, l->s, (size_t)l->n + 1);
    put(l, " ms=");
    put_int(l, (int)(GetTickCount() & 0xFFFFF));
    log_line(l);
}

// Test runs only (COOP_TEST_RUN set by the launcher): 30 fps, so a run beside another game
// stays light. Rewritten on every report because applying video settings raises it again.
#define GENGINE_RVA                 0x0219B4A8
#define ENGINE_MAX_SMOOTHED_FPS_OFF 0x804
static void CapFrameRate(void)
{
    static int state = 0;                                    /* 0 = not read, 1 = on, -1 = off */
    char v[4];
    Line l;
    if (!state) state = GetEnvironmentVariableA("COOP_TEST_RUN", v, sizeof(v)) ? 1 : -1;
    BYTE* engine = *(BYTE**)(g_moduleBase + GENGINE_RVA);
    if (state < 0 || !Readable(engine, ENGINE_MAX_SMOOTHED_FPS_OFF + 4)) return;
    float* fps = (float*)(engine + ENGINE_MAX_SMOOTHED_FPS_OFF);
    if (*fps == 30.0f) return;
    l.n = 0;
    put(&l, "[TEST] frame rate cap was "); put_int(&l, (int)*fps);
    if (*fps > 30.0f && *fps < 1000.0f) { *fps = 30.0f; put(&l, ", now 30"); }
    else { state = -1; put(&l, "; not a frame rate, left alone"); }
    log_line(&l);
}

// ================= Engine calls (game thread only) =======================================
// Same arguments as the engine's own script functions pass (Actor.Spawn at 0x6A6DA0,
// SetLocation at 0x4DDCC0, ConsoleCommand at 0x4DD620).
typedef struct { float x, y, z; } FVec;
typedef struct { int pitch, yaw, roll; } FRot;
typedef struct { const WORD* Data; int Num; int Max; } FStr;       /* Num counts the final 0 */
typedef BYTE* (*fn_SpawnActor)(BYTE* world, void* cls, uintptr_t name, const FVec* loc, const FRot* rot,
                               void* actorTemplate, int noCollisionFail, int remoteOwned, void* owner,
                               void* instigator, int noFail);
typedef int (*fn_FarMoveActor)(BYTE* world, BYTE* actor, const FVec* dest, int test, int noCheck, int attached);
typedef FStr* (*fn_ConsoleCommand)(BYTE* self, FStr* result, const FStr* command, int writeToLog);
#define SPAWN_ACTOR_RVA       0x00569510
#define FAR_MOVE_ACTOR_RVA    0x0056B540
#define DESTROY_ACTOR_RVA     0x0056A1E0
typedef int (*fn_DestroyActor)(BYTE* world, BYTE* actor, int netForce);
#define CONSOLE_COMMAND_VTBL  0x0270

#define UWORLD_IN_TICK_OFF    0x01D8
#define UWORLD_TICK_GROUP_OFF 0x01E0       /* 1 = async work running */

// The engine's own test before it complains "Can't spawn/move collidable actor during async work!".
static int WorldIsBusy(const BYTE* world)
{
    return *(const int*)(world + UWORLD_IN_TICK_OFF) && *(const int*)(world + UWORLD_TICK_GROUP_OFF) == 1;
}

static BYTE* World(void) { return *(BYTE**)(g_moduleBase + GWORLD_RVA); }

#define CONTROLLER_HERO_OFF   0x0C38       /* OLPlayerController's own hero */
#define USTRUCT_SUPER_OFF     0x80
#define USTRUCT_SIZE_OFF      0x90         /* PropertiesSize */
#define DEFAULT_OBJECT_RVA    0x00056020   /* UClass::GetDefaultObject(force) */
#define OLPAWN_VTBL_RVA       0x01BAF080
#define UOBJECT_VTBL_SLOTS    77
#define OLPAWN_VTBL_SLOTS     411
typedef BYTE* (*fn_GetDefaultObject)(void* cls, int force);

// OLHero's native code reads its player controller in 106 functions without checking that it
// has one. A puppet therefore gets a function table of its own: OLHero's, with everything
// between UObject and OLPawn taken from OLPawn. It keeps the hero's data, mesh and clean-up,
// and behaves like a character nobody plays.
static void** PuppetTable(void* const* heroTable, void* heroClass)
{
    void* const* pawnTable = (void* const*)(g_moduleBase + OLPAWN_VTBL_RVA);
    BYTE* pawnClass = *(BYTE**)((BYTE*)heroClass + USTRUCT_SUPER_OFF);
    char name[32];
    if (g_puppetTable[0]) return g_puppetTable;
    if (!ObjName(pawnClass, name, sizeof(name)) || !StrEq(name, "OLPawn")) return NULL;
    BYTE* pawnDefault = ((fn_GetDefaultObject)(g_moduleBase + DEFAULT_OBJECT_RVA))(pawnClass, 0);
    if (!Readable(pawnDefault, 8) || *(void* const**)pawnDefault != pawnTable) return NULL;
    for (int i = 0; i < OLHERO_VTBL_SLOTS; i++)
        g_puppetTable[i] = i >= UOBJECT_VTBL_SLOTS && i < OLPAWN_VTBL_SLOTS ? pawnTable[i] : heroTable[i];
    return g_puppetTable;
}

#define HERO_MESH_OFF         0x044C       /* Pawn.Mesh, the visible body */
#define HERO_HEADMESH_OFF     0x66A4       /* OLHero.HeadMesh: 02_Blake.Blake_head, hidden by default */
#define SET_BODY_SETUP_RVA    0x00EF1D60   /* OLHero: set body setup (EHeroBodySetup) */
#define HBS_NOPROXY           1            /* head on the visible body, body casts its own shadow */
#define UPDATE_POCKETS_RVA    0x00F02660   /* OLHero: hides pocket batteries and bandages unless in use */
#define SET_HIDDEN_VTBL       0x04D0       /* UPrimitiveComponent */
#define GET_MATERIAL_VTBL     0x0538       /* UMeshComponent */
#define SET_MATERIAL_VTBL     0x0540
#define BLAKE_ARMS_MATERIAL   2            /* element of 02_Blake.Blake */
typedef void  (*fn_SetBodySetup)(BYTE* hero, int setup);
typedef void  (*fn_UpdatePockets)(BYTE* hero);
typedef void  (*fn_SetHidden)(BYTE* comp, int hidden);
typedef void* (*fn_GetMaterial)(BYTE* comp, int element);
typedef void  (*fn_SetMaterial)(BYTE* comp, int element, void* material);

// The player's own head is a separate mesh that only casts a shadow. Move it onto the visible
// body and show it. It ships without a material, so it borrows the skin of the arms.
static void ShowPuppetHead(BYTE* puppet)
{
    BYTE* body = *(BYTE**)(puppet + HERO_MESH_OFF);
    BYTE* head = *(BYTE**)(puppet + HERO_HEADMESH_OFF);
    if (!Readable(body, 8) || !Readable(head, 8)) { log_write("[PUPPET ERROR] no body or head mesh"); return; }
    ((fn_SetBodySetup)(g_moduleBase + SET_BODY_SETUP_RVA))(puppet, HBS_NOPROXY);
    ((fn_UpdatePockets)(g_moduleBase + UPDATE_POCKETS_RVA))(puppet);
    void* skin = (*(fn_GetMaterial*)(*(BYTE**)body + GET_MATERIAL_VTBL))(body, BLAKE_ARMS_MATERIAL);
    if (skin) (*(fn_SetMaterial*)(*(BYTE**)head + SET_MATERIAL_VTBL))(head, 0, skin);
    (*(fn_SetHidden*)(*(BYTE**)head + SET_HIDDEN_VTBL))(head, 0);

    Line l;
    l.n = 0;
    put(&l, "[PUPPET] head on body=");  put_int(&l, *(BYTE**)(head + 0x0124) == body);
    put(&l, " hidden=");                put_int(&l, (int)(*(DWORD*)(head + 0x0188) >> 2 & 1));
    put(&l, " skin=0x");                put_hex(&l, (uintptr_t)skin, 16);
    log_line(&l);
}

// Spawns a hero that no player controls. A new OLHero makes itself the local controller's
// hero during start-up, which would hand it the camera, so that link is put back.
static BYTE* SpawnPuppet(BYTE* hero, const FVec* loc, const FRot* rot)
{
    BYTE* controller = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    void* cls = *(void**)(hero + UOBJECT_CLASS_OFF);
    void** table = PuppetTable(*(void* const**)hero, cls);
    if (!table || !Readable(controller, CONTROLLER_HERO_OFF + 8)) {
        log_write("[PUPPET ERROR] unexpected class layout or no controller; not spawning");
        return NULL;
    }
    BYTE* puppet = ((fn_SpawnActor)(g_moduleBase + SPAWN_ACTOR_RVA))(World(), cls, 0,
                       loc, rot, NULL, 1, 0, NULL, NULL, 0);
    *(BYTE**)(controller + CONTROLLER_HERO_OFF) = hero;
    if (!puppet) return NULL;
    *(void***)puppet = table;
    ShowPuppetHead(puppet);
    return puppet;
}

// Logs every actor field that points at `target`: what else a spawn has repointed.
static void LogReferences(const BYTE* target)
{
    CoopTArray levels, actors;
    char cls[64];
    if (!ReadArray(World() + UWORLD_LEVELS_OFF, 4096, &levels)) return;
    for (int li = 0; li < levels.Num; li++) {
        if (!Readable(levels.Data[li], ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) continue;
        if (!ReadArray((BYTE*)levels.Data[li] + ULEVEL_ACTORS_OFF, 100000, &actors)) continue;
        for (int ai = 0; ai < actors.Num; ai++) {
            const BYTE* a = (const BYTE*)actors.Data[ai];
            if (a == target || !Readable(a, UOBJECT_CLASS_OFF + 8)) continue;
            const BYTE* c = *(const BYTE**)(a + UOBJECT_CLASS_OFF);
            if (!Readable(c, USTRUCT_SIZE_OFF + 4)) continue;
            int size = *(const int*)(c + USTRUCT_SIZE_OFF);
            if (size <= 0 || !Readable(a, (uintptr_t)size)) continue;
            for (int o = 0; o + 8 <= size; o += 4) {
                if (*(const BYTE* const*)(a + o) != target) continue;
                Line l;
                l.n = 0;
                put(&l, "[TEST] still points at the puppet: ");
                put(&l, ObjName(c, cls, sizeof(cls)) ? cls : "?");
                put(&l, "+0x"); put_hex(&l, (uintptr_t)o, 4);
                log_line(&l);
            }
        }
    }
}

static int MovePuppet(BYTE* puppet, const FVec* loc, const FRot* rot)
{
    *(FRot*)(puppet + ACTOR_ROTATION_OFF) = *rot;            /* the move below updates the body from it */
    return ((fn_FarMoveActor)(g_moduleBase + FAR_MOVE_ACTOR_RVA))(World(), puppet, loc, 0, 1, 0);
}

// ================= Co-op: the game side of coop_game.c ===================================
static CoopGame g_game;

static unsigned int GameNow(void* user) { return GetTickCount(); }
static void GameLog(void* user, const char* line) { log_write(line); }

// The hero found last time, if the level still lists it; otherwise a full search.
static BYTE* Hero(void)
{
    static BYTE* hero = NULL;
    BYTE* world = World();
    char cls[16];
    int levels, actors;
    if (ActorListed(world, hero) && !IsPuppet(hero) &&
        ObjName(*(void**)(hero + UOBJECT_CLASS_OFF), cls, sizeof(cls)) && StrEq(cls, "OLHero") &&
        Readable(hero, PAWN_HEALTH_OFF + 4)) return hero;
    hero = Readable(world, UWORLD_LEVELS_OFF + sizeof(CoopTArray)) ? FindHero(world, &levels, &actors) : NULL;
    if (hero && !Readable(hero, PAWN_HEALTH_OFF + 4)) hero = NULL;
    return hero;
}

static int GameReadHero(void* user, CoopPlayerState* out)
{
    const BYTE* hero = Hero();
    if (!hero) return 0;
    memcpy(out->pos, hero + ACTOR_LOCATION_OFF, sizeof(out->pos));
    memcpy(out->vel, hero + ACTOR_VELOCITY_OFF, sizeof(out->vel));
    const FRot* rot = (const FRot*)(hero + ACTOR_ROTATION_OFF);
    out->yaw = (float)(rot->yaw & 0xFFFF) * (360.0f / 65536.0f);
    out->pitch = (float)(rot->pitch & 0xFFFF) * (360.0f / 65536.0f);
    if (*(const int*)(hero + PAWN_HEALTH_OFF) <= 0) out->flags = COOP_FLAG_DEAD;
    return 1;
}

static FRot PuppetRotation(const CoopPlayerState* s)
{
    FRot rot = { 0, (int)(s->yaw * (65536.0f / 360.0f)), 0 }; /* the body stays upright; pitch is for the head */
    return rot;
}

static int GameMovePuppet(void* user, void* puppet, const CoopPlayerState* to)
{
    BYTE* p = (BYTE*)puppet;
    FRot rot = PuppetRotation(to);
    if (!ActorListed(World(), p) || !IsPuppet(p)) return 0;  /* level change or clean-up took it */
    p[ACTOR_PHYSICS_OFF] = 0;                                /* PHYS_None: we place it, gravity must not */
    memcpy(p + ACTOR_VELOCITY_OFF, to->vel, sizeof(to->vel));
    MovePuppet(p, (const FVec*)to->pos, &rot);
    return 1;
}

static void* GameSpawnPuppet(void* user, int slot, const CoopPlayerState* at)
{
    BYTE* hero = Hero();
    FRot rot = PuppetRotation(at);
    return hero ? SpawnPuppet(hero, (const FVec*)at->pos, &rot) : NULL;
}

static void GameRemovePuppet(void* user, void* puppet)
{
    if (ActorListed(World(), (BYTE*)puppet) && IsPuppet((BYTE*)puppet))
        ((fn_DestroyActor)(g_moduleBase + DESTROY_ACTOR_RVA))(World(), (BYTE*)puppet, 0);
}

static void CoopTick(void)
{
    static const CoopGameCalls calls = { NULL, GameNow, GameLog, GameReadHero, GameSpawnPuppet, GameMovePuppet, GameRemovePuppet };
    static int asked = 0;
    const BYTE* world = World();
    if (Readable(world, UWORLD_TICK_GROUP_OFF + 4) && WorldIsBusy(world)) return;
    if (!asked) { asked = 1; coop_game_start_from_env(&g_game, &calls); }
    coop_game_tick(&g_game);
}

// ================= In-game tests, chosen by the launcher (COOP_TEST) =====================
// Start once the hero has stood still for 5 s.
//   hop     throws the hero up and sideways, so the log shows whether location and velocity agree
//   puppet  spawns a second OLHero in front of the hero, slides it about, takes a screenshot
#define PHYS_WALKING 1
#define PHYS_FALLING 2
static BYTE* g_puppet = NULL;

static void TestStep(BYTE* hero)
{
    static char test[8];
    static int state = 0;                                    /* 0 = not read, 1 = armed, 2 = running, -1 = off */
    static DWORD since = 0;
    static FVec home;
    static int shot = 0;
    Line l;
    DWORD now = GetTickCount();
    if (!state) state = GetEnvironmentVariableA("COOP_TEST", test, sizeof(test)) ? 1 : -1;
    if (state < 0 || WorldIsBusy(World())) return;
    l.n = 0;

    if (state == 1) {
        if (hero[ACTOR_PHYSICS_OFF] != PHYS_WALKING) { since = 0; return; }
        if (!since) since = now;
        if (now - since < 5000) return;
        since = now;
        state = 2;
        if (StrEq(test, "hop")) {
            float* vel = (float*)(hero + ACTOR_VELOCITY_OFF);
            vel[0] = 150.0f; vel[1] = 0.0f; vel[2] = 700.0f;
            hero[ACTOR_PHYSICS_OFF] = PHYS_FALLING;
            put(&l, "[TEST] hop: velocity set to 150,0,700 ms="); put_int(&l, (int)(now & 0xFFFFF));
            log_line(&l);
            state = -1;
            return;
        }
        log_write("[TEST] spawning a second OLHero");
        home = *(FVec*)(hero + ACTOR_LOCATION_OFF);
        home.x += 205.0f; home.y += 144.0f;                  /* 250 units along yaw 6432 */
        g_puppet = SpawnPuppet(hero, &home, (FRot*)(hero + ACTOR_ROTATION_OFF));
        put(&l, "[TEST] spawn returned 0x"); put_hex(&l, (uintptr_t)g_puppet, 16);
        log_line(&l);
        if (g_puppet) LogReferences(g_puppet);
        else state = -1;
        return;
    }

    if (!g_puppet) { state = -1; return; }                   /* a level change freed it */

    /* 0..100..0 units sideways over 4 s, turning to face along the slide */
    int phase = (int)((now - since) % 4000);
    float slide = (float)(phase < 2000 ? phase : 4000 - phase) * 0.05f;
    FVec to = home;
    FRot rot = { 0, phase < 2000 ? 16384 : -16384, 0 };
    to.y += slide;
    g_puppet[ACTOR_PHYSICS_OFF] = 0;                         /* PHYS_None: we place it, gravity must not */
    MovePuppet(g_puppet, &to, &rot);
    if (shot < 3 && now - since > 1500u + 1500u * (unsigned)shot) {
        static const WORD kShot[] = { 's','h','o','t',0 };
        FStr cmd = { kShot, 5, 5 }, result = { NULL, 0, 0 };
        BYTE* controller = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
        shot++;
        if (Readable(controller, 8)) {
            (*(fn_ConsoleCommand*)(*(BYTE**)controller + CONSOLE_COMMAND_VTBL))(controller, &result, &cmd, 0);
            log_write("[TEST] screenshot requested");        /* the result string leaks; tests only */
        }
    }
}

static void LogPawn(const char* tag, const BYTE* pawn, char* last)
{
    Line l;
    l.n = 0;
    const float* loc = (const float*)(pawn + ACTOR_LOCATION_OFF);
    const int*   rot = (const int*)(pawn + ACTOR_ROTATION_OFF);
    const float* vel = (const float*)(pawn + ACTOR_VELOCITY_OFF);
    put(&l, tag); put(&l, " 0x"); put_hex(&l, (uintptr_t)pawn, 16);
    put(&l, " loc=");           for (int k = 0; k < 3; k++) { if (k) put_char(&l, ','); put_int(&l, (int)loc[k]); }
    put(&l, " pitch,yaw,roll="); for (int k = 0; k < 3; k++) { if (k) put_char(&l, ','); put_int(&l, rot[k]); }
    put(&l, " vel=");           for (int k = 0; k < 3; k++) { if (k) put_char(&l, ','); put_int(&l, (int)vel[k]); }
    put(&l, " physics=");       put_int(&l, pawn[ACTOR_PHYSICS_OFF]);
    put(&l, " health=");        put_int(&l, *(const int*)(pawn + PAWN_HEALTH_OFF));
    log_changed(&l, last);
}

// Logs where the hero is right now. The hero is looked up every time and never cached: a
// level change or respawn frees it, and a stale pointer would read reused memory.
// g_puppet is dropped once it has left the loaded levels, or its memory was reused.
static void ReportHero(void)
{
    static char lastHero[LINE_MAX], lastPuppet[COOP_MAX_PLAYERS][LINE_MAX];
    Line l;
    int levels, actors;
    l.n = 0;
    const BYTE* world = World();
    if (!Readable(world, UWORLD_TICK_GROUP_OFF + 4)) {
        put(&l, "[WORLD] no world loaded");
        log_changed(&l, lastHero);
        return;
    }
    if (g_puppet && !(ActorListed(world, g_puppet) && IsPuppet(g_puppet))) {
        g_puppet = NULL;
        log_write("[PUPPET] gone");
    }
    BYTE* hero = FindHero(world, &levels, &actors);
    if (!hero || !Readable(hero, PAWN_HEALTH_OFF + 4)) {
        put(&l, hero ? "[WORLD] OLHero found but not readable" : "[WORLD] no OLHero");
        put(&l, ", levels=");  put_int(&l, levels);
        put(&l, " actors=");   put_int(&l, actors);
        log_changed(&l, lastHero);
        return;
    }
    LogPawn("[HERO]", hero, lastHero);
    TestStep(hero);
    if (g_puppet) LogPawn("[PUPPET]", g_puppet, lastPuppet[0]);
    for (int i = 0; i < COOP_MAX_PLAYERS; i++)
        if (ActorListed(world, (BYTE*)g_game.puppets[i])) LogPawn("[PUPPET]", (BYTE*)g_game.puppets[i], lastPuppet[i]);
}

// ================= UObject::ProcessEvent hook ============================================
#define REPORT_INTERVAL_MS 50

typedef void (__fastcall *fn_ProcessEvent)(void* pObject, void* pFunction, void* pParms, void* pResult);
static fn_ProcessEvent g_originalProcessEvent = NULL;
static volatile long g_calls = 0;
static volatile long g_reporting = 0;
static DWORD g_lastReport = 0, g_lastTick = 0;
static int g_layoutOk = 0;

static void CheckCloudSavesOff(void);

static void Report(void)
{
    static int checked = 0;
    char name[16];
    if (!checked) {
        checked = 1;
        /* EName 0 is "None" in every UE3 build: a cheap guard against a wrong layout. */
        g_layoutOk = NameByIndex(0, name, sizeof(name)) && StrEq(name, "None");
        log_write(g_layoutOk ? "[HOOK] first ProcessEvent; name table OK"
                             : "[HOOK ERROR] name table is not where expected; reporting is off");
    }
    CheckCloudSavesOff();
    CapFrameRate();
    if (g_layoutOk) ReportHero();
}

static void __fastcall Hook_ProcessEvent(void* pObject, void* pFunction, void* pParms, void* pResult)
{
    long n = _InterlockedIncrement(&g_calls);
    /* The clock is read on every 16th call only. */
    if ((n == 1 || (n & 15) == 0) && !_InterlockedExchange(&g_reporting, 1)) {
        DWORD now = GetTickCount();
        if (n == 1 || now - g_lastReport >= REPORT_INTERVAL_MS) {
            Report();
            g_lastReport = now;
        }
        if (g_layoutOk && now != g_lastTick) {               /* the clock steps about every 16 ms */
            g_lastTick = now;
            CoopTick();
        }
        _InterlockedExchange(&g_reporting, 0);
    }
    g_originalProcessEvent(pObject, pFunction, pParms, pResult);
}

// ================= Inline hooks ==========================================================
static void WriteAbsoluteJump(BYTE* at, const void* to)
{
    at[0] = 0xFF; at[1] = 0x25;                              /* jmp [rip+0], then the address */
    at[2] = at[3] = at[4] = at[5] = 0x00;
    *(uintptr_t*)(at + 6) = (uintptr_t)to;
}

// First half: checks the function and copies its start. `prologue` is its first `size` bytes
// (14 or more, whole instructions, none RIP-relative); all are checked, because the first,
// wrong ProcessEvent target had passed a 5-byte check. Returns the address that calls the
// original, or NULL.
static void* PrepareHook(DWORD rva, const BYTE* prologue, int size)
{
    BYTE* target = g_moduleBase + rva;
    DWORD oldProtect = 0;
    int same = ReadableBytes(target) >= (uintptr_t)size;
    for (int i = 0; same && i < size; i++) same = target[i] == prologue[i];
    if (!same) { log_hex("[HOOK ERROR] wrong build, not hooking RVA ", rva); return NULL; }

    BYTE* trampoline = (BYTE*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!trampoline) { log_write("[HOOK ERROR] VirtualAlloc failed."); return NULL; }
    memcpy(trampoline, target, (size_t)size);
    WriteAbsoluteJump(trampoline + size, target + size);
    return VirtualProtect(target, (size_t)size, PAGE_EXECUTE_READWRITE, &oldProtect) ? trampoline : NULL;
}

// Second half: redirects it to `detour`, once the caller has stored the trampoline its detour will use.
// shortcut: other threads are not suspended while the bytes change, which is fine from
// DllMain, before any game code; suspend them if a hook is ever installed later.
static void ActivateHook(DWORD rva, int size, const void* detour)
{
    BYTE* target = g_moduleBase + rva;
    DWORD oldProtect = 0;
    WriteAbsoluteJump(target, detour);
    for (int i = 14; i < size; i++) target[i] = 0x90;
    VirtualProtect(target, (size_t)size, PAGE_EXECUTE_READ, &oldProtect);
    FlushInstructionCache((HANDLE)(long long)-1, target, (size_t)size);
}

// The AActor override (0x39D870) tail-jumps here, so one hook covers actors too.
#define PROCESSEVENT_RVA 0x76FB0
static const BYTE kProcessEventPrologue[17] = {
    0x40,0x55, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57,   /* push rbp, r12, r13, r14, r15 */
    0x48,0x81,0xEC,0xC0,0x00,0x00,0x00                       /* sub rsp, 0C0h */
};

// ================= Keep saves away from the player's own =================================
// The game saves through SteamRemoteStorage when this pointer is set and to local
// OLGame\SaveData files when it is null. It is stored once, during Steam start-up, so that
// one instruction is removed before it runs. "Does a cloud profile exist?" uses the pointer
// without checking it, so it is made to answer no, which is the normal first-run path.
// Fails closed: no game rather than shared saves.
#define CLOUD_POINTER_RVA 0x0219E618
typedef struct { DWORD rva; BYTE from[7]; BYTE to[7]; } CodePatch;
static const CodePatch kCloudPatches[2] = {
    { 0x00C974BA, { 0x48,0x89,0x0D,0x57,0x71,0x50,0x01 },    /* mov [pointer], rcx */
                  { 0x90,0x90,0x90,0x90,0x90,0x90,0x90 } },
    { 0x00C9B7B0, { 0x40,0x57,0x48,0x81,0xEC,0xE0,0x00 },    /* CloudProfileExists() */
                  { 0x31,0xC0,0xC3,0x90,0x90,0x90,0x90 } },  /* return 0 */
};

static void CheckCloudSavesOff(void)                         /* every report: something may yet set it */
{
    if (*(void**)(g_moduleBase + CLOUD_POINTER_RVA)) {
        log_write("[SAVES ERROR] cloud saves are on; closing the game");
        ExitProcess(9);
    }
}

static int DisableCloudSaves(void)
{
    for (int k = 0; k < 2; k++) {
        const CodePatch* c = &kCloudPatches[k];
        BYTE* at = g_moduleBase + c->rva;
        DWORD oldProtect = 0;
        int ok = ReadableBytes(at) >= sizeof(c->from);
        for (int i = 0; ok && i < (int)sizeof(c->from); i++) ok = at[i] == c->from[i];
        if (!ok || !VirtualProtect(at, sizeof(c->to), PAGE_EXECUTE_READWRITE, &oldProtect)) {
            log_write("[SAVES ERROR] cannot turn cloud saves off (wrong build?); closing the game");
            return 0;
        }
        memcpy(at, c->to, sizeof(c->to));
        VirtualProtect(at, sizeof(c->to), oldProtect, &oldProtect);
        FlushInstructionCache((HANDLE)(long long)-1, at, sizeof(c->to));
    }
    if (*(void**)(g_moduleBase + CLOUD_POINTER_RVA)) return 0;
    log_write("[SAVES] cloud saves off, using local files");
    return 1;
}

static void InstallHooks(void)
{
    g_originalProcessEvent = (fn_ProcessEvent)PrepareHook(PROCESSEVENT_RVA, kProcessEventPrologue, sizeof(kProcessEventPrologue));
    if (!g_originalProcessEvent) return;
    ActivateHook(PROCESSEVENT_RVA, sizeof(kProcessEventPrologue), (const void*)&Hook_ProcessEvent);
    log_write("[HOOK] UObject::ProcessEvent hooked");
}

static BOOL LoadRealDirectInput8(void)
{
    if (g_pRealDirectInput8Create)
        return TRUE;

    char sysDir[260];
    UINT len = GetSystemDirectoryA(sysDir, 260);
    if (len == 0 || len >= 260)
        return FALSE;

    str_cat(sysDir, "\\dinput8.dll", 260);
    HMODULE hReal = LoadLibraryA(sysDir);
    if (!hReal)
        return FALSE;

    g_pRealDirectInput8Create = (fn_DirectInput8Create)GetProcAddress(hReal, "DirectInput8Create");
    return (g_pRealDirectInput8Create != NULL);
}

// Exported DirectInput8Create
__declspec(dllexport) HRESULT WINAPI DirectInput8Create(
    HINSTANCE hinst, DWORD dwVersion, REFIID riidltf,
    LPVOID *ppvOut, void* punkOuter)
{
    if (!LoadRealDirectInput8())
        return E_FAIL;
    return g_pRealDirectInput8Create(hinst, dwVersion, riidltf, ppvOut, punkOuter);
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);

        char modPath[260];
        if (GetModuleFileNameA(hinstDLL, modPath, 260) > 0) {
            char* p = NULL;
            for (int i = 0; modPath[i]; i++) {
                if (modPath[i] == '\\' || modPath[i] == '/') p = &modPath[i];
            }
            if (p) {
                *(p + 1) = '\0';
                g_logPath[0] = '\0';
                str_cat(g_logPath, modPath, 260);
                str_cat(g_logPath, "outlast2_coop.log", 260);
            }
        }

        log_write("[INIT] Outlast 2 Co-op Proxy DLL (dinput8.dll) attached.");
        /* The exe imports this DLL, so this runs before any game code: nothing to race with. */
        g_moduleBase = (BYTE*)GetModuleHandleA(NULL);
        log_hex("[INIT] module base ", (uintptr_t)g_moduleBase);
        if (!DisableCloudSaves()) return FALSE;              /* Windows then refuses to start the game */
        InstallHooks();
    }
    return TRUE;
}

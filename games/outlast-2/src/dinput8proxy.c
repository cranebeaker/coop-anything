// Outlast 2 co-op: dinput8.dll proxy. Runs co-op from a hook on UObject::ProcessEvent, adds
// CO-OP to the main menu (ol_menu.h), hooks what reviving, enemies and quitting need, and turns
// Steam cloud saves off. It changes game state only when co-op is on or a test run asks for it.
// Every address and offset is for one exe (SHA-256 F7993204...54107), see NOTES.md 9 to 14.
#include "win_min.h"
#include "coop_game.h"
#include "coop_config.h"
#include "coop_revive.h"
#include "coop_net.h"
#include "coop_auth.h"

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
static char g_configPath[260] = "outlast2_coop.ini";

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

// Started by tests/run_test_client.ps1?
static int IsTestRun(void)
{
    static int state = 0;                                    /* 0 = not read, 1 = yes, -1 = no */
    char v[4];
    if (!state) state = GetEnvironmentVariableA("COOP_TEST_RUN", v, sizeof(v)) ? 1 : -1;
    return state > 0;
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
#define ACTOR_FLAGS_OFF       0x00F8
#define ACTOR_BLOCKS_ACTORS   0x4u         /* bBlockActors */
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

// An object can lie across two regions, so the next one is asked too. Without that, doors and
// the player's inventory were "unreadable" in some runs.
static int ReadableSpan(const void* p, uintptr_t size)      /* p need not be aligned */
{
    const BYTE* at = (const BYTE*)p;
    for (;;) {
        uintptr_t n = ReadableBytes(at);
        if (n >= size) return 1;
        if (!n) return 0;
        at += n; size -= n;
    }
}
static int Readable(const void* p, uintptr_t size) { return !((uintptr_t)p & 7) && ReadableSpan(p, size); }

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
    if (!ReadableSpan(entry, FNAME_STR_OFF + 1) || (*(const int*)(entry + FNAME_INDEX_OFF) & 1)) return 0;
    const char* src = (const char*)entry + FNAME_STR_OFF;
    uintptr_t avail = ReadableBytes(src);
    /* a name can lie across two regions too: cut short, it would not be found for the whole session */
    while (i < cap - 1 && ((uintptr_t)i < avail || (avail += ReadableBytes(src + i)) > (uintptr_t)i) && src[i] >= 0x20 && src[i] < 0x7F) { out[i] = src[i]; i++; }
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
    static int off = 0;
    Line l;
    BYTE* engine = *(BYTE**)(g_moduleBase + GENGINE_RVA);
    if (off || !IsTestRun() || !Readable(engine, ENGINE_MAX_SMOOTHED_FPS_OFF + 4)) return;
    float* fps = (float*)(engine + ENGINE_MAX_SMOOTHED_FPS_OFF);
    if (*fps == 30.0f) return;
    l.n = 0;
    put(&l, "[TEST] frame rate cap was "); put_int(&l, (int)*fps);
    if (*fps > 30.0f && *fps < 1000.0f) { *fps = 30.0f; put(&l, ", now 30"); }
    else { off = 1; put(&l, "; not a frame rate, left alone"); }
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

#define LOCAL_CONTROLLER_RVA  0x0219FF58   /* OLPlayerController*, never cleared: check before use */
#define CONTROLLER_HERO_OFF   0x0C38       /* OLPlayerController's own hero */
#define CONTROLLER_EFFECTS_OFF 0x0C60      /* its FXManager */
#define EFFECTS_MODE_OFF      0x161C       /* byte: 0 normal, else camcorder, night vision, ... */
#define SET_SCREEN_MODE_RVA   0x00E4D1B0
typedef void (*fn_SetScreenMode)(BYTE* effects, int mode);
#define USTRUCT_SUPER_OFF     0x80
#define USTRUCT_SIZE_OFF      0x90         /* PropertiesSize */
#define DEFAULT_OBJECT_RVA    0x00056020   /* UClass::GetDefaultObject(force) */
#define RET_ZERO_RVA          0x00004DA0   /* an empty engine function */
#define OLPAWN_VTBL_RVA       0x01BAF080
#define UOBJECT_VTBL_SLOTS    77
#define OLPAWN_VTBL_SLOTS     399          /* what follows in memory is another class's table */
typedef BYTE* (*fn_GetDefaultObject)(void* cls, int force);

static int PuppetTakeDamage(BYTE* puppet, int damage, BYTE* attacker, BYTE type, const FVec* dir, int nonFatal);  /* ol_enemy.h */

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
    /* OLHero's own functions that still use the controller or act on the player; nothing needs their result. */
    static const WORD kStubbed[] = { 400, 403, 404, 408, 409, 410, 412, 413, 415, 422, 432, 433, 434, 435, 437, 441, 443, 465, 470, 476 };
    for (int i = 0; i < (int)(sizeof(kStubbed) / sizeof(kStubbed[0])); i++)
        g_puppetTable[kStubbed[i]] = g_moduleBase + RET_ZERO_RVA;
    g_puppetTable[407] = (void*)&PuppetTakeDamage;           /* enemy hits, see ol_enemy.h */
    g_puppetTable[388] = g_moduleBase + 0x4D70;              /* CanDoSpecialMove: no, so nothing can grab a puppet */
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
#define COMP_SCALE_OFF        0x0248       /* UPrimitiveComponent.Scale */
#define COMP_MOVED_RVA        0x003C4A90   /* what SetScale calls after a change */
#define PUPPET_SCALE          0.95f        /* friends looked too tall: the top of the head comes down to about the eye level of who looks */
#define BLAKE_ARMS_MATERIAL   2            /* element of 02_Blake.Blake */
typedef void  (*fn_SetBodySetup)(BYTE* hero, int setup);
typedef void  (*fn_UpdatePockets)(BYTE* hero);
typedef void  (*fn_SetHidden)(BYTE* comp, int hidden);
typedef void  (*fn_CompMoved)(BYTE* comp);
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
    /* only the drawing: head and camcorder hang on this mesh, the collision cylinder does not */
    *(float*)(body + COMP_SCALE_OFF) = PUPPET_SCALE;
    ((fn_CompMoved)(g_moduleBase + COMP_MOVED_RVA))(body);

    Line l;
    l.n = 0;
    put(&l, "[PUPPET] head on body=");  put_int(&l, *(BYTE**)(head + 0x0124) == body);
    put(&l, " hidden=");                put_int(&l, (int)(*(DWORD*)(head + 0x0188) >> 2 & 1));
    put(&l, " skin=0x");                put_hex(&l, (uintptr_t)skin, 16);
    log_line(&l);
}

#include "ol_life.h"

// Spawns a hero that no player controls. A new OLHero makes itself the local controller's
// hero during start-up, which would hand it the camera, so that link is put back.
static BYTE* SpawnPuppet(BYTE* hero, const FVec* loc, const FRot* rot)
{
    BYTE* controller = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    void* cls = *(void**)(hero + UOBJECT_CLASS_OFF);
    void** table = PuppetTable(*(void* const**)hero, cls);
    if (!table) {
        log_write("[PUPPET ERROR] unexpected class layout; not spawning");
        return NULL;
    }
    if (!Readable(controller, CONTROLLER_HERO_OFF + 8) || *(BYTE**)(controller + CONTROLLER_HERO_OFF) != hero)
        return NULL;                                         /* hero just made or mid-respawn: try again later */
    BYTE* effects = *(BYTE**)(controller + CONTROLLER_EFFECTS_OFF);
    int hasEffects = Readable(effects, EFFECTS_MODE_OFF + 4);
    BYTE mode = hasEffects ? effects[EFFECTS_MODE_OFF] : 0;
    BYTE* puppet = SpawnWithoutTouch(cls, table, loc, rot);
    *(BYTE**)(controller + CONTROLLER_HERO_OFF) = hero;
    /* OLHero's start-up also resets the player's screen, which would end night vision */
    if (hasEffects && mode) ((fn_SetScreenMode)(g_moduleBase + SET_SCREEN_MODE_RVA))(effects, mode);
    if (!puppet) return NULL;
    *(DWORD*)(puppet + ACTOR_FLAGS_OFF) &= ~ACTOR_BLOCKS_ACTORS;  /* players walk through each other, never get stuck */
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

#define PAWN_FLAGS_OFF        0x0290
#define PAWN_CROUCHED         0x10u        /* bIsCrouched */
#define HERO_FLAGS_OFF        0x68CC
#define HERO_FORCED_CROUCH    0x8000u      /* bForcedCrouch */
#define OLPAWN_LOCOMOTION_OFF 0x07F0       /* ELocomotionMode: 0 walk, 1 fall, 16 free crawl */
#define OLPAWN_SPECIAL_OFF    0x07F2       /* ESpecialMoveType: 0 none */
#define HERO_EYE_ROTATION_OFF 0x7E80       /* the turn-on-the-spot nodes read this, not Rotation */
#define MESH_TICK_ARRAY_OFF   0x0298       /* every node of the running animation tree */
#define MESH_NO_NOTIFIES_OFF  0x0808       /* bit 1 = bNoAnimNotifies */
#define NODE_WEIGHT_OFF       0x00AC
#define NODE_SEQ_NAME_OFF     0x0128
#define NODE_SEQ_TIME_OFF     0x0138

#define HERO_POSTURE_NODE_OFF   0x74F0     /* AnimNodes.BlendByPostureWalking of the body */
#define HERO_POSTURE_SHADOW_OFF 0x76C8     /* the same node of the shadow copy */
#define POSTURE_FLAGS_OFF       0x0164     /* bit 1 = UpdateInTick */
#define POSTURE_BLEND_TIME_OFF  0x0168

// The walking posture node picks stand or crouch only when it becomes relevant (the real hero
// passes through a crouch move first). UpdateInTick makes it re-read the flag every frame.
static void KeepPostureUpdated(BYTE* puppet)
{
    static const int kNodes[2] = { HERO_POSTURE_NODE_OFF, HERO_POSTURE_SHADOW_OFF };
    for (int i = 0; i < 2; i++) {
        BYTE* node = *(BYTE**)(puppet + kNodes[i]);
        char cls[32];
        if (!Readable(node, POSTURE_BLEND_TIME_OFF + 4)) continue;
        if (!ObjName(*(void**)(node + UOBJECT_CLASS_OFF), cls, sizeof(cls)) || !StrEq(cls, "OLAnimBlendByPosture")) continue;
        *(DWORD*)(node + POSTURE_FLAGS_OFF) |= 1;
        *(float*)(node + POSTURE_BLEND_TIME_OFF) = 0.3f;     /* default is 1 s */
    }
}

// The hero's animation tree picks idle, walk, run, strafe and crouch from these fields alone.
// `velocity` is world space, units per second; keep z at 0 on the ground, because the walk/run
// blend uses its full length.
static void AnimatePuppet(BYTE* puppet, const FVec* velocity, const FRot* view, int crouched, BYTE locomotion)
{
    BYTE* mesh = *(BYTE**)(puppet + HERO_MESH_OFF);
    *(FVec*)(puppet + ACTOR_VELOCITY_OFF) = *velocity;
    *(FRot*)(puppet + HERO_EYE_ROTATION_OFF) = *view;
    /* bIsCrouched had no effect on a puppet; this flag alone selects the crouched pose */
    KeepPostureUpdated(puppet);
    if (crouched) *(DWORD*)(puppet + HERO_FLAGS_OFF) |= HERO_FORCED_CROUCH;
    else          *(DWORD*)(puppet + HERO_FLAGS_OFF) &= ~HERO_FORCED_CROUCH;
    puppet[OLPAWN_LOCOMOTION_OFF] = locomotion;
    puppet[OLPAWN_SPECIAL_OFF] = 0;
    /* walk-cycle events call hero code that may need a player controller */
    if (Readable(mesh, MESH_NO_NOTIFIES_OFF + 4)) *(DWORD*)(mesh + MESH_NO_NOTIFIES_OFF) |= 1;
}

// Logs the animations that currently shape the body, e.g. "player_walk_forward w=98 t=412".
static void LogAnimations(const BYTE* pawn, char* last)
{
    const BYTE* mesh = *(const BYTE* const*)(pawn + HERO_MESH_OFF);
    CoopTArray nodes;
    char name[64];
    Line l;
    l.n = 0;
    put(&l, "[ANIM]");
    if (!Readable(mesh, MESH_TICK_ARRAY_OFF + 16) || !ReadArray(mesh + MESH_TICK_ARRAY_OFF, 4096, &nodes)) return;
    for (int i = 0; i < nodes.Num; i++) {
        const BYTE* n = (const BYTE*)nodes.Data[i];
        if (!Readable(n, NODE_SEQ_TIME_OFF + 4) || *(const float*)(n + NODE_WEIGHT_OFF) < 0.2f) continue;
        if (!ObjName(*(const BYTE* const*)(n + UOBJECT_CLASS_OFF), name, sizeof(name)) || !StrEq(name, "AnimNodeSequence")) continue;
        if (!NameByIndex(*(const int*)(n + NODE_SEQ_NAME_OFF), name, sizeof(name))) continue;
        put(&l, " "); put(&l, name);
        put(&l, " w="); put_int(&l, (int)(*(const float*)(n + NODE_WEIGHT_OFF) * 100));
        put(&l, " t="); put_int(&l, (int)(*(const float*)(n + NODE_SEQ_TIME_OFF) * 1000));
    }
    log_changed(&l, last);
}

// ================= Doors =================================================================
#define DOOR_FLAGS_OFF        0x02DC
#define DOOR_LOCKED           0x4u
#define DOOR_STATE_OFF        0x03C3       /* 0 idle, 1 opening, 2 closing, 3 held by a player, 4 animating, 5 cutscene */
#define DOOR_BREAK_OFF        0x03C4       /* 2 = broken */
#define DOOR_RATIO_OFF        0x0430       /* 0 closed .. 1 open */
#define DOOR_TARGET_OFF       0x0434
#define DOOR_GUID_OFF         0x0558       /* same in every copy of the game's files */
#define DOOR_SIZE             0x0574
typedef void (*fn_StartOpening)(BYTE* door, BYTE* pawn, float speed, float angle, int silent);
typedef void (*fn_StartClosing)(BYTE* door, BYTE* pawn, float speed, int sound);
typedef void (*fn_DoorCall)(BYTE* door);
#define START_OPENING_RVA     0x00E0F140
#define START_CLOSING_RVA     0x00E0F650
#define LOCK_DOOR_RVA         0x00E11960
#define UNLOCK_DOOR_RVA       0x00E119C0
#define MAX_DOORS             64

// The loaded doors. Returns how many were stored.
static int FindDoors(const BYTE* world, BYTE** out, int cap)
{
    static int doorName = -1;
    CoopTArray levels, actors;
    char name[32];
    int n = 0;
    if (!ReadArray(world + UWORLD_LEVELS_OFF, 4096, &levels)) return 0;
    for (int li = 0; li < levels.Num; li++) {
        const BYTE* level = (const BYTE*)levels.Data[li];
        if (!Readable(level, ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) continue;
        if (!ReadArray(level + ULEVEL_ACTORS_OFF, 100000, &actors)) continue;
        for (int ai = 0; ai < actors.Num && n < cap; ai++) {
            BYTE* actor = (BYTE*)actors.Data[ai];
            if (!actor || !Readable(actor, UOBJECT_CLASS_OFF + 8)) continue;
            const BYTE* cls = *(const BYTE**)(actor + UOBJECT_CLASS_OFF);
            if (!Readable(cls, UOBJECT_CLASS_OFF + 8)) continue;
            int idx = *(const int*)(cls + UOBJECT_NAME_OFF);
            if (doorName < 0 && NameByIndex(idx, name, sizeof(name)) && StrEq(name, "OLDoor")) doorName = idx;
            if (idx == doorName && Readable(actor, DOOR_SIZE)) out[n++] = actor;
        }
    }
    return n;
}

static void LogDoor(const char* tag, const BYTE* door)
{
    Line l;
    l.n = 0;
    const DWORD* guid = (const DWORD*)(door + DOOR_GUID_OFF);
    const float* loc = (const float*)(door + ACTOR_LOCATION_OFF);
    put(&l, tag);
    put(&l, " id=");      for (int k = 0; k < 4; k++) put_hex(&l, guid[k], 8);
    put(&l, " loc=");     for (int k = 0; k < 3; k++) { if (k) put_char(&l, ','); put_int(&l, (int)loc[k]); }
    put(&l, " state=");   put_int(&l, door[DOOR_STATE_OFF]);
    put(&l, " broken=");  put_int(&l, door[DOOR_BREAK_OFF]);
    put(&l, " locked=");  put_int(&l, (*(const DWORD*)(door + DOOR_FLAGS_OFF) & DOOR_LOCKED) != 0);
    put(&l, " ratio%=");  put_int(&l, (int)(*(const float*)(door + DOOR_RATIO_OFF) * 100));
    put(&l, " target%="); put_int(&l, (int)(*(const float*)(door + DOOR_TARGET_OFF) * 100));
    log_line(&l);
}

// Test: lists the doors, then opens, closes, locks and unlocks the first free one, 3 s each.
static void DoorTest(DWORD elapsed)
{
    static BYTE* door = NULL;
    static int step = -1;
    static DWORD logMs = 0;
    if (step < 0) {
        BYTE* doors[MAX_DOORS];
        int n = FindDoors(World(), doors, MAX_DOORS);
        for (int i = 0; i < n; i++) {
            LogDoor("[DOOR]", doors[i]);
            if (!door && !doors[i][DOOR_STATE_OFF] && doors[i][DOOR_BREAK_OFF] != 2 &&
                !(*(DWORD*)(doors[i] + DOOR_FLAGS_OFF) & DOOR_LOCKED)) door = doors[i];
        }
        log_write(door ? "[TEST] door test started" : "[TEST] no free door here");
        step = 0;
    }
    if (!door || !ActorListed(World(), door)) return;
    if (step < 4 && elapsed >= 3000u * (DWORD)step) {
        static const char* const kStep[4] = { "[TEST] opening", "[TEST] closing", "[TEST] locking", "[TEST] unlocking" };
        log_write(kStep[step]);
        if (step == 0) ((fn_StartOpening)(g_moduleBase + START_OPENING_RVA))(door, NULL, 0.0f, 0.0f, 0);
        if (step == 1) ((fn_StartClosing)(g_moduleBase + START_CLOSING_RVA))(door, NULL, 0.0f, 0);
        if (step == 2) ((fn_DoorCall)(g_moduleBase + LOCK_DOOR_RVA))(door);
        if (step == 3) ((fn_DoorCall)(g_moduleBase + UNLOCK_DOOR_RVA))(door);
        step++;
    }
    if (elapsed - logMs >= 500) { logMs = elapsed; LogDoor("[DOOR]", door); }
}

// ================= Co-op: the game side of coop_game.c ===================================
static CoopGame g_game;
static void ReadPose(const BYTE* hero, CoopPlayerState* out);         /* ol_anim.h */
static void ApplyPose(BYTE* puppet, const CoopPlayerState* s);
static void ForgetPose(const BYTE* puppet);
static void ReviveTick(void);                                         /* ol_revive.h */
static void ReviveReadPose(CoopPlayerState* out);
static void ReviveReceive(const CoopWorldEvent* ev, int catch_up);
static void SceneTick(void);                                          /* ol_scene.h */
static int SceneHides(const CoopPlayerState* to);
static int SceneCinematic(const BYTE* hero);
static int SceneRuns(void);
static void AdminTick(void);                                          /* ol_admin.h */
static void AdminReceive(const CoopMessage* m);
static int AdminIsOn(int cmd);
static int AdminHidesUs(void);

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

static void TakeScreenshot(BYTE* hero);
#include "ol_enemy.h"

static int GameReadHero(void* user, CoopPlayerState* out)
{
    const BYTE* hero = Hero();
    if (!hero) return 0;
    memcpy(out->pos, hero + ACTOR_LOCATION_OFF, sizeof(out->pos));
    memcpy(out->vel, hero + ACTOR_VELOCITY_OFF, sizeof(out->vel));
    const FRot* rot = (const FRot*)(hero + ACTOR_ROTATION_OFF);
    out->yaw = (float)(rot->yaw & 0xFFFF) * (360.0f / 65536.0f);
    const FRot* eyes = (const FRot*)(hero + HERO_EYE_ROTATION_OFF);
    out->pitch = (float)(eyes->pitch & 0xFFFF) * (360.0f / 65536.0f);
    out->level = LevelId();
    if (IsDead(hero)) out->flags |= COOP_FLAG_DEAD;
    if (*(const DWORD*)(hero + PAWN_FLAGS_OFF) & PAWN_CROUCHED) out->flags |= COOP_FLAG_CROUCH;
    ReadPose(hero, out);
    ReviveReadPose(out);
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
    if (!ActorListed(World(), p) || !IsPuppet(p)) { EnemiesForget(p); return 0; }  /* level change or clean-up took it */
    p[ACTOR_PHYSICS_OFF] = 0;                                /* PHYS_None: we place it, gravity must not */
    MovePuppet(p, (const FVec*)to->pos, &rot);
    int dead = (to->flags & COOP_FLAG_DEAD) != 0;
    HidePuppet(p, dead || SceneHides(to));
    FVec vel = { dead ? 0.0f : to->vel[0], dead ? 0.0f : to->vel[1], 0.0f };
    FRot view = { (int)(to->pitch * (65536.0f / 360.0f)), rot.yaw, 0 };
    AnimatePuppet(p, &vel, &view, to->flags & COOP_FLAG_CROUCH, 0);
    ApplyPose(p, to);
    return 1;
}

static void* GameSpawnPuppet(void* user, int slot, const CoopPlayerState* at)
{
    BYTE* hero = Hero();
    FRot rot = PuppetRotation(at);
    BYTE* puppet = hero ? SpawnPuppet(hero, (const FVec*)at->pos, &rot) : NULL;
    ForgetPose(puppet);
    if (puppet && SceneHides(at)) HidePuppet(puppet, 1);     /* a scene that loads a map: the first move can be a second away */
    return puppet;
}

static void GameRemovePuppet(void* user, void* puppet)
{
    EnemiesForget((BYTE*)puppet);
    DestroyPuppet((BYTE*)puppet);
}

#include "ol_world.h"

static int GameApply(void* user, const CoopWorldEvent* ev, int catch_up)
{
    if (ev->kind != COOP_EVENT_REVIVE) return WldGameApply(user, ev, catch_up);
    ReviveReceive(ev, catch_up);
    return 1;
}

static void GameReceive(void* user, const CoopMessage* m)
{
    if (m->kind == COOP_MSG_ADMIN) AdminReceive(m);
    else GameMessage(user, m);
}

static const CoopGameCalls kCoopCalls = { NULL, GameNow, GameLog, GameReadHero, GameSpawnPuppet, GameMovePuppet, GameRemovePuppet,
                                          GameApply, GameReadEnemies, GameEnemies, GameReceive };

typedef void (__fastcall *fn_ProcessEvent)(void* pObject, void* pFunction, void* pParms, void* pResult);
static fn_ProcessEvent g_originalProcessEvent = NULL;
#include "ol_menu.h"

// 0 = the engine is mid-way through its frame; call again.
static int CoopTick(void)
{
    static int asked = 0;
    const BYTE* world = World();
    if (Readable(world, UWORLD_TICK_GROUP_OFF + 4) && WorldIsBusy(world)) return 0;
    if (!asked) {
        asked = 1;
        coop_game_start_from_env(&g_game, &kCoopCalls);
    }
    if (g_game.relay.started && g_game.relay.is_host) EnemiesHostTick();
    coop_game_tick(&g_game);
    EnemiesGuestTick();
    ReviveTick();
    SceneTick();
    AdminTick();
    WldTick();   /* last: it can start a map load */
    return 1;
}

// ================= In-game tests, chosen by the launcher (COOP_TEST) =====================
// Start once the hero has stood still for 5 s.
//   hop     throws the hero up and sideways, so the log shows whether location and velocity agree
//   puppet  spawns a second OLHero in front of the hero; it stands, walks, runs and crouches on the spot
//   door    opens, closes, locks and unlocks a door
//   enemy   puts a puppet near an enemy: ignored, hunted, hit, then the enemy replayed with its mind off
//   enemymap  two copies: enemies while the client dies, then while each copy loads the map again
//   world   doors, story flags, checkpoints and the key: one copy alone, or two with -Pair; see ol_world.h
//   wwipe   two copies: both die at once; wback: the host goes back to earlier checkpoints
//   saves   two copies: which save files co-op writes to
//   mainmenu  two copies started without a map: new game, continue, quitting to the menu, late start of co-op
//   wdeath  two copies: each player dies once while the other changes doors and flags
//   pair    two copies: the client walks its own hero about, the host logs and photographs the puppet
//   anims   a second OLHero goes through every state a player can be in, see ol_anim.h
//   menu    at the main menu: walks through the CO-OP pages with real key presses
//   menuadmin  two copies: the pause menu's CO-OP pages by key presses, see ol_menu.h
//   menupair  two copies started without a role: one hosts and one joins through the CO-OP pages, then the other way round
//   life    two copies: the client destroys its puppet, dies, reloads and changes map; the host watches
//   revive  the hero goes down, is revived, and dies when nobody comes; alone or with two copies, see ol_revive.h
//   revlag, revgone  two copies with a line that gets cut while someone is down, see ol_revive.h
//   scene   two copies: one reaches a cutscene and waits for the other, see ol_scene.h; needs a map with one near
//   admin   two copies: the host gives every admin command once, see ol_admin.h
//   hunted  a real enemy attacks a weak hero whose friend is near; needs a map with an enemy
#include "ol_life.h"
#define PHYS_FALLING 2
static BYTE* g_puppet = NULL;
static int g_worldPair = 0;

static void TakeScreenshot(BYTE* hero)
{
    static const WORD kShot[] = { 's','h','o','t',0 };
    FStr cmd = { kShot, 5, 5 }, result = { NULL, 0, 0 };
    BYTE* controller = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    if (!Readable(controller, 8)) return;
    (*(fn_ConsoleCommand*)(*(BYTE**)controller + CONSOLE_COMMAND_VTBL))(controller, &result, &cmd, 0);
    log_write("[TEST] screenshot requested");                /* the result string leaks; tests only */
}

static void* PrepareHook(DWORD rva, const BYTE* prologue, int size);
static void ActivateHook(DWORD rva, int size, const void* detour);

#include "ol_anim.h"
#include "ol_revive.h"
#include "ol_scene.h"
#include "ol_admin.h"

static void TestStep(BYTE* hero)
{
    static char test[16];
    static int state = 0;                                    /* 0 = not read, 1 = armed, 2 = running, -1 = off */
    static DWORD since = 0;
    static FVec home;
    static int shot = 0;
    Line l;
    DWORD now = GetTickCount();
    if (!state) state = GetEnvironmentVariableA("COOP_TEST", test, sizeof(test)) ? 1 : -1;
    if (state < 0 || WorldIsBusy(World())) return;
    if (StrEq(test, "mainmenu")) { WldMainMenuTest(hero); return; }   /* starts in the menu, not once the hero stands */
    l.n = 0;
    if (StrEq(test, "menu")) { MenuTest(hero); return; }
    if (StrEq(test, "menupair")) { MenuPairTest(hero); return; }
    if (StrEq(test, "menustart")) { MenuStartTest(hero); return; }
    if (StrEq(test, "scene")) SceneTestWatch(hero);

    if (state == 1) {
        static DWORD first = 0;
        if (!first) first = now;
        if (hero[ACTOR_PHYSICS_OFF] != PHYS_WALKING && (!StrEq(test, "scene") || now - first < 40000)) { since = 0; return; }   /* on a raft it never stands */
        if (!TestReady() || !since) since = now;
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
        home = *(FVec*)(hero + ACTOR_LOCATION_OFF);
        home.x += 205.0f; home.y += 144.0f;                  /* 250 units along yaw 6432 */
        if (StrEq(test, "door") || StrEq(test, "enemy") || StrEq(test, "enemymap")) return;
        if (StrEq(test, "world") || StrEq(test, "wdeath")) { g_worldPair = g_game.relay.started; return; }
        if (StrEq(test, "wwipe") || StrEq(test, "wback") || StrEq(test, "scene") || StrEq(test, "admin") || StrEq(test, "menuadmin")) return;
        if (StrEq(test, "life") || StrEq(test, "saves")) { g_wldOff = 1; return; }  /* it wants the players in different chapters */
        if (StrEq(test, "pair")) { log_write("[TEST] pair started"); return; }
        if (StrEq(test, "anims") && AnimPair()) { log_write("[TEST] anims: two copies"); return; }
        if ((StrEq(test, "revive") && AnimPair()) || StrEq(test, "hunted") || StrEq(test, "revlag") || StrEq(test, "revgone")) return;
        log_write("[TEST] spawning a second OLHero");
        g_puppet = SpawnPuppet(hero, &home, (FRot*)(hero + ACTOR_ROTATION_OFF));
        put(&l, "[TEST] spawn returned 0x"); put_hex(&l, (uintptr_t)g_puppet, 16);
        log_line(&l);
        if (g_puppet) LogReferences(g_puppet);
        else state = -1;
        return;
    }

    if (StrEq(test, "menuadmin")) { MenuAdminTest(hero, now - since); return; }
    if (StrEq(test, "admin")) { AdminTest(hero, now - since); return; }
    if (StrEq(test, "scene")) { SceneTest(hero, now - since); return; }
    if (StrEq(test, "world")) { if (g_worldPair) WldPairTest(hero); else WldTest(hero); return; }
    if (StrEq(test, "wwipe")) { WldWipeTest(hero); return; }
    if (StrEq(test, "wback")) { WldBackTest(hero); return; }
    if (StrEq(test, "saves")) { WldSavesTest(hero); return; }
    if (StrEq(test, "wdeath")) { WldDeathTest(hero); return; }
    if (StrEq(test, "life")) { LifeTest(hero, now - since); return; }
    if (StrEq(test, "enemymap")) { EnemyMapTest(hero, now - since); return; }
    if (StrEq(test, "anims") && AnimPair()) { AnimPairTest(hero, &home, now - since); return; }
    if (StrEq(test, "hunted")) { HuntedTest(hero, now - since); return; }
    if (StrEq(test, "revlag")) { ReviveLagTest(hero, now - since); return; }
    if (StrEq(test, "revgone")) { ReviveGoneTest(hero, now - since); return; }
    if (StrEq(test, "revive")) {
        if (AnimPair()) RevivePairTest(hero, now - since);
        else            ReviveAloneTest(hero, g_puppet, &home, now - since);
        return;
    }
    int pair = StrEq(test, "pair");
    if (StrEq(test, "enemy")) {
        if (AnimPair()) EnemyPairTest(hero, now - since);
        else            EnemyTest(hero, &g_puppet, now - since);
        return;
    }
    if (!pair && !g_puppet && !StrEq(test, "door")) { state = -1; return; }          /* a level change freed it */

    if (StrEq(test, "door")) { DoorTest(now - since); return; }
    if (StrEq(test, "anims")) { AnimTest(hero, g_puppet, &home, now - since); return; }
    int step = (int)((now - since) / 3000);
    const BYTE* shown = pair ? (const BYTE*)g_game.puppets[1] : g_puppet;
    if (pair) PairWatch(&home);
    if (pair && !g_game.relay.is_host) {
        /* 0..200..0 units sideways, 2 s each way; crouched on every second round trip */
        int phase = (int)((now - since) % 4000), back = phase >= 2000;
        FVec to = home, vel = { 0.0f, back ? -100.0f : 100.0f, 0.0f };
        FRot rot = { 0, back ? -16384 : 16384, 0 };
        to.x += PAIR_SPACING * (float)(g_testMe - 1);
        to.y += (float)(back ? 4000 - phase : phase) * 0.1f;
        hero[ACTOR_PHYSICS_OFF] = 0;                         /* PHYS_None: we place it, gravity must not */
        MovePuppet(hero, &to, &rot);
        *(FVec*)(hero + ACTOR_VELOCITY_OFF) = vel;
        if ((now - since) / 4000 & 1) *(DWORD*)(hero + PAWN_FLAGS_OFF) |= PAWN_CROUCHED;
        else                          *(DWORD*)(hero + PAWN_FLAGS_OFF) &= ~PAWN_CROUCHED;
        return;
    }
    if (!pair) {
        /* 3 s each, on the spot: stand, walk, run, crouch-walk */
        static const float kSpeed[4] = { 0.0f, 200.0f, 450.0f, 75.0f };
        FVec vel = { 0.0f, kSpeed[step & 3], 0.0f };
        FRot rot = { 0, 16384, 0 };
        g_puppet[ACTOR_PHYSICS_OFF] = 0;
        MovePuppet(g_puppet, &home, &rot);
        AnimatePuppet(g_puppet, &vel, &rot, (step & 3) == 3, 0);
    }
    static char lastAnim[LINE_MAX];
    static DWORD animMs = 0;
    if (now - animMs >= 700 && ActorListed(World(), shown)) { animMs = now; LogAnimations(shown, lastAnim); }
    if (shot < 4 && now - since > 2000u + 3000u * (unsigned)shot) {
        shot++;
        TakeScreenshot(hero);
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

// Test runs only: logs where the hero is right now. The hero is looked up every time and never cached: a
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
        /* one start in seven loaded the level without a hero: does the game itself have one? */
        const BYTE* controller = *(const BYTE* const*)(g_moduleBase + LOCAL_CONTROLLER_RVA);
        put(&l, " game's own hero=0x");
        put_hex(&l, Readable(controller, CONTROLLER_HERO_OFF + 8) ? *(const uintptr_t*)(controller + CONTROLLER_HERO_OFF) : 0, 16);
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
    if (g_layoutOk && IsTestRun()) ReportHero();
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
        /* the clock steps about every 16 ms */
        if (g_layoutOk && now != g_lastTick && CoopTick()) g_lastTick = now;
        _InterlockedExchange(&g_reporting, 0);
    }
    if (g_layoutOk && !_InterlockedExchange(&g_reporting, 1)) {
        MenuOnEvent(pObject, pFunction);
        _InterlockedExchange(&g_reporting, 0);
    }
    if (MenuEvent(pObject, pFunction, (BYTE*)pParms)) return;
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

// The engine's shutdown, called once after its main loop with the world still loaded. Saying
// goodbye here lets friends see the player leave at once, not after seconds of silence.
#define ENGINE_EXIT_RVA 0xD02350
static const BYTE kEngineExitPrologue[15] = {
    0x48,0x8B,0xC4, 0x48,0x89,0x48,0x08, 0x55, 0x57, 0x41,0x54, 0x41,0x56, 0x41,0x57   /* mov rax,rsp; mov [rax+8],rcx; pushes */
};
typedef void (*fn_EngineExit)(void* unused);
static fn_EngineExit g_originalEngineExit = NULL;

static void Hook_EngineExit(void* unused)
{
    _InterlockedExchange(&g_reporting, 1);                   /* and it stays 1: no more ticks while the world is taken apart */
    if (g_game.relay.started) {
        coop_game_stop(&g_game);
        log_write("[COOP] left, the game is closing");
    }
    g_originalEngineExit(unused);
}

// A crash of the game itself, seen at the start of Burnt Forest with and without co-op: the
// physics library sometimes hands back a garbage "surface I touched" pointer. The game's two
// functions that read it already treat NULL as "no surface", so garbage gets the same answer.
// NULL never reaches the originals: the copied prologues hold a relative jump for that case.
#define SURFACE_OWNER_RVA    0xDF9750
#define SURFACE_ACCEPTED_RVA 0xDF9790
static const BYTE kSurfaceOwnerPrologue[14] = {
    0x48,0x83,0xEC,0x28, 0x48,0x85,0xC9, 0x74,0x30, 0x48,0x8B,0x01, 0x85,0xD2   /* sub rsp,28h; test rcx; je; mov rax,[rcx]; test edx */
};
static const BYTE kSurfaceAcceptedPrologue[15] = {
    0x40,0x53, 0x48,0x83,0xEC,0x20, 0x48,0x85,0xC9, 0x0F,0x84,0x98,0x00,0x00,0x00   /* push rbx; sub rsp,20h; test rcx; je */
};
typedef void* (*fn_SurfaceOwner)(void* surface, unsigned int kind);
typedef BYTE (*fn_SurfaceAccepted)(void* surface, unsigned int kind);
static fn_SurfaceOwner g_originalSurfaceOwner = NULL;
static fn_SurfaceAccepted g_originalSurfaceAccepted = NULL;

static int IsSurface(void* const* surface)
{
    static int logged = 0;
    if (!surface) return 0;
    if (Readable(surface, 8) && Readable(*surface, 0x68)) return 1;
    if (!logged) log_write("[FIX] ignored a bad surface pointer that would have crashed the game");
    logged = 1;
    return 0;
}
static void* Hook_SurfaceOwner(void* surface, unsigned int kind) { return IsSurface(surface) ? g_originalSurfaceOwner(surface, kind) : NULL; }
static BYTE Hook_SurfaceAccepted(void* surface, unsigned int kind) { return IsSurface(surface) ? g_originalSurfaceAccepted(surface, kind) : 1; }

static void InstallSurfaceFix(void)                          /* one at a time: both are on one memory page */
{
    g_originalSurfaceOwner = (fn_SurfaceOwner)PrepareHook(SURFACE_OWNER_RVA, kSurfaceOwnerPrologue, sizeof(kSurfaceOwnerPrologue));
    if (!g_originalSurfaceOwner) return;
    ActivateHook(SURFACE_OWNER_RVA, sizeof(kSurfaceOwnerPrologue), (const void*)&Hook_SurfaceOwner);
    g_originalSurfaceAccepted = (fn_SurfaceAccepted)PrepareHook(SURFACE_ACCEPTED_RVA, kSurfaceAcceptedPrologue, sizeof(kSurfaceAcceptedPrologue));
    if (!g_originalSurfaceAccepted) return;
    ActivateHook(SURFACE_ACCEPTED_RVA, sizeof(kSurfaceAcceptedPrologue), (const void*)&Hook_SurfaceAccepted);
    log_write("[HOOK] surface crash fix is on");
}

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

static int ApplyPatch(const CodePatch* c)
{
    BYTE* at = g_moduleBase + c->rva;
    DWORD oldProtect = 0;
    if (ReadableBytes(at) < sizeof(c->from)) return 0;
    for (int i = 0; i < (int)sizeof(c->from); i++) if (at[i] != c->from[i]) return 0;
    if (!VirtualProtect(at, sizeof(c->to), PAGE_EXECUTE_READWRITE, &oldProtect)) return 0;
    memcpy(at, c->to, sizeof(c->to));
    VirtualProtect(at, sizeof(c->to), oldProtect, &oldProtect);
    FlushInstructionCache((HANDLE)(long long)-1, at, sizeof(c->to));
    return 1;
}

static int DisableCloudSaves(void)
{
    for (int k = 0; k < 2; k++) {
        if (!ApplyPatch(&kCloudPatches[k])) {
            log_write("[SAVES ERROR] cannot turn cloud saves off (wrong build?); closing the game");
            return 0;
        }
    }
    if (*(void**)(g_moduleBase + CLOUD_POINTER_RVA)) return 0;
    log_write("[SAVES] cloud saves off, using local files");
    return 1;
}

// Who joins gets the host's checkpoints, and the game would write them into whatever save that
// player continued. So it keeps its saves in another folder, and its own ones stay as they are.
// guest = 0 goes back to the player's own. 0 = failed.
static int UseSaveFolder(int guest)
{
    static int now = 0;
    static const DWORD kPaths[6] = { 0x019C0ABC, 0x019C9454, 0x019C983C, 0x019C9C3C, 0x019C9CE4, 0x01BE4D8C };  /* L"...SaveData\\..." */
    static const WORD names[2][9] = { { 'S','a','v','e','D','a','t','a','\\' }, { 'S','a','v','e','C','o','o','p','\\' } };
    const WORD *from = names[now], *to = names[guest];
    DWORD oldProtect = 0;
    if (guest == now) return 1;
    for (int i = 0; i < 12; i++) {                           /* first check all six, then change them: never some */
        BYTE* at = g_moduleBase + kPaths[i % 6];
        int same = 0;
        if (ReadableBytes(at) < sizeof(names[0])) break;
        while (same < 9 && ((const WORD*)at)[same] == from[same]) same++;
        if (same < 9) break;
        if (i < 6) continue;
        if (!VirtualProtect(at, sizeof(names[0]), PAGE_READWRITE, &oldProtect)) break;
        memcpy(at, to, sizeof(names[0]));
        VirtualProtect(at, sizeof(names[0]), oldProtect, &oldProtect);
        if (i < 11) continue;
        now = guest;
        log_write(guest ? "[SAVES] joining: saves go to OLGame\\SaveCoop" : "[SAVES] saves go to OLGame\\SaveData again");
        BYTE* engine = *(BYTE**)(g_moduleBase + GENGINE_RVA);   /* its list of saves is of the other folder */
        if (Readable(engine, 8)) (*(void (**)(BYTE*))(*(BYTE**)engine + WLD_REFRESH_VTBL))(engine);
        return 1;
    }
    log_write("[SAVES ERROR] cannot keep your own saves apart (wrong build?); not joining");
    return 0;
}

// Test runs only: about a second after start-up the game replaces -ResX/-ResY with the size
// stored in the player profile, or with the desktop size when the monitor does not list it.
static const CodePatch kWindowSizePatches[3] = {
    { 0x00F9DA17, { 0x89,0x0D,0xC7,0xC5,0x03,0x01,0x8B },    /* mov [new width], ecx */
                  { 0x90,0x90,0x90,0x90,0x90,0x90,0x8B } },
    { 0x00F9DA20, { 0x89,0x15,0xC2,0xC5,0x03,0x01,0xE8 },    /* mov [new height], edx */
                  { 0x90,0x90,0x90,0x90,0x90,0x90,0xE8 } },
    { 0x00F9DA2D, { 0x75,0x1E,0x44,0x8B,0x05,0x6E,0x0D },    /* jne: size is a monitor mode */
                  { 0xEB,0x1E,0x44,0x8B,0x05,0x6E,0x0D } },
};

static void KeepTestWindowSize(void)
{
    if (!IsTestRun()) return;
    for (int k = 0; k < 3; k++)
        if (!ApplyPatch(&kWindowSizePatches[k])) { log_write("[TEST] cannot keep the window size (wrong build?)"); return; }
}

// Test runs only: the invisible desktop does not stop the game from locking the owner's
// mouse (ClipCursor is shared by all desktops). These imports do nothing instead.
static uintptr_t WINAPI DoNothing(void) { return 0; }
static int LeaveInputAlone(void)
{
    static const DWORD kImports[] = {
        0x01731F60, /* ClipCursor */   0x01731D58, /* SetCursorPos */        0x01731FB0, /* SendInput */
        0x01731D18, /* SetCapture */   0x01731EE0, /* SetForegroundWindow */ 0x01731D78, /* SetWindowsHookExW */
    };
    if (!IsTestRun()) return 1;
    for (int i = 0; i < (int)(sizeof(kImports) / sizeof(kImports[0])); i++) {
        void** import = (void**)(g_moduleBase + kImports[i]);
        DWORD oldProtect = 0;
        if (!VirtualProtect(import, sizeof(*import), PAGE_READWRITE, &oldProtect)) {
            log_write("[TEST ERROR] cannot keep the game off the mouse; closing the game");
            return 0;
        }
        *import = (void*)&DoNothing;
        VirtualProtect(import, sizeof(*import), oldProtect, &oldProtect);
    }
    log_write("[TEST] mouse, keyboard and focus calls are off");
    return 1;
}

static void InstallHooks(void)
{
    g_originalProcessEvent = (fn_ProcessEvent)PrepareHook(PROCESSEVENT_RVA, kProcessEventPrologue, sizeof(kProcessEventPrologue));
    if (!g_originalProcessEvent) return;
    ActivateHook(PROCESSEVENT_RVA, sizeof(kProcessEventPrologue), (const void*)&Hook_ProcessEvent);
    log_write("[HOOK] UObject::ProcessEvent hooked");
    g_originalEngineExit = (fn_EngineExit)PrepareHook(ENGINE_EXIT_RVA, kEngineExitPrologue, sizeof(kEngineExitPrologue));
    if (g_originalEngineExit) ActivateHook(ENGINE_EXIT_RVA, sizeof(kEngineExitPrologue), (const void*)&Hook_EngineExit);
    InstallSurfaceFix();
    InstallReviveHooks();
    InstallSceneHook();
    if (InstallEnemyHooks()) log_write("[HOOK] enemy functions hooked");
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
                g_configPath[0] = '\0';
                str_cat(g_configPath, modPath, 260);
                str_cat(g_configPath, "outlast2_coop.ini", 260);
            }
        }

        log_write("[INIT] Outlast 2 Co-op Proxy DLL (dinput8.dll) attached.");
        /* The exe imports this DLL, so this runs before any game code: nothing to race with. */
        g_moduleBase = (BYTE*)GetModuleHandleA(NULL);
        log_hex("[INIT] module base ", (uintptr_t)g_moduleBase);
        const char* error = coop_config_load(g_configPath);
        if (error) log_write(error);
        char role[8];
        int guest = GetEnvironmentVariableA("COOP_ROLE", role, sizeof(role)) && StrEq(role, "client");
        if (!DisableCloudSaves() || !UseSaveFolder(guest)) return FALSE;   /* Windows then refuses to start the game */
        if (!LeaveInputAlone()) return FALSE;
        KeepTestWindowSize();
        InstallHooks();
    }
    return TRUE;
}

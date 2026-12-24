// Outlast 2 co-op: dinput8.dll proxy. Hooks UObject::ProcessEvent and, up to 20 times a
// second, logs the local hero's transform. It changes game code in that hook and to turn Steam
// cloud saves off, and no game state (except
// during test runs, when the launcher asks for it).
// Every address and offset is for one exe (SHA-256 F7993204...54107), see NOTES.md 9 to 14.
#include "win_min.h"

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
typedef struct { int n; char s[256]; } Line;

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

// First actor whose class is exactly className, over every loaded level.
static BYTE* FindActorByClass(const BYTE* world, const char* className, int* levelCount, int* actorCount)
{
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
            if (!Readable(actor, UOBJECT_CLASS_OFF + 8)) continue;
            if (ObjName(*(void**)(actor + UOBJECT_CLASS_OFF), name, sizeof(name)) && StrEq(name, className))
                return actor;
        }
    }
    return NULL;
}

// Logs a line only when it differs from the previous one.
static void log_changed(Line* l)
{
    static char last[sizeof(l->s)];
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

// Test runs only (COOP_TEST_HOP): once the hero has stood still for 5 s, throw it up and
// sideways, so the log shows whether location and velocity agree.
#define PHYS_WALKING 1
#define PHYS_FALLING 2
static void TestHop(BYTE* hero)
{
    static int state = 0;                                    /* 0 = not read, 1 = armed, -1 = done or off */
    static DWORD standingSince = 0;
    char v[4];
    DWORD now = GetTickCount();
    if (!state) state = GetEnvironmentVariableA("COOP_TEST_HOP", v, sizeof(v)) ? 1 : -1;
    if (state < 0) return;
    if (hero[ACTOR_PHYSICS_OFF] != PHYS_WALKING) { standingSince = 0; return; }
    if (!standingSince) standingSince = now;
    if (now - standingSince < 5000) return;
    float* vel = (float*)(hero + ACTOR_VELOCITY_OFF);
    vel[0] = 150.0f; vel[1] = 0.0f; vel[2] = 700.0f;
    hero[ACTOR_PHYSICS_OFF] = PHYS_FALLING;
    state = -1;
    Line l;
    l.n = 0;
    put(&l, "[TEST] hop: velocity set to 150,0,700 ms="); put_int(&l, (int)(now & 0xFFFFF));
    log_line(&l);
}

// Logs where the hero is right now. The hero is looked up every time and never cached: a
// level change or respawn frees it, and a stale pointer would read reused memory.
static void ReportHero(void)
{
    Line l;
    int levels, actors;
    l.n = 0;
    const BYTE* world = *(const BYTE**)(g_moduleBase + GWORLD_RVA);
    if (!Readable(world, UWORLD_LEVELS_OFF + sizeof(CoopTArray))) {
        put(&l, "[WORLD] no world loaded");
        log_changed(&l);
        return;
    }
    BYTE* hero = FindActorByClass(world, "OLHero", &levels, &actors);
    if (!hero || !Readable(hero, PAWN_HEALTH_OFF + 4)) {
        put(&l, hero ? "[WORLD] OLHero found but not readable" : "[WORLD] no OLHero");
        put(&l, ", levels=");  put_int(&l, levels);
        put(&l, " actors=");   put_int(&l, actors);
        log_changed(&l);
        return;
    }
    const float* loc = (const float*)(hero + ACTOR_LOCATION_OFF);
    const int*   rot = (const int*)(hero + ACTOR_ROTATION_OFF);
    const float* vel = (const float*)(hero + ACTOR_VELOCITY_OFF);
    put(&l, "[HERO] 0x"); put_hex(&l, (uintptr_t)hero, 16);
    put(&l, " loc=");           for (int k = 0; k < 3; k++) { if (k) put_char(&l, ','); put_int(&l, (int)loc[k]); }
    put(&l, " pitch,yaw,roll="); for (int k = 0; k < 3; k++) { if (k) put_char(&l, ','); put_int(&l, rot[k]); }
    put(&l, " vel=");           for (int k = 0; k < 3; k++) { if (k) put_char(&l, ','); put_int(&l, (int)vel[k]); }
    put(&l, " physics=");       put_int(&l, hero[ACTOR_PHYSICS_OFF]);
    put(&l, " health=");        put_int(&l, *(const int*)(hero + PAWN_HEALTH_OFF));
    log_changed(&l);
    TestHop(hero);
}

// ================= UObject::ProcessEvent hook ============================================
#define REPORT_INTERVAL_MS 50

typedef void (__fastcall *fn_ProcessEvent)(void* pObject, void* pFunction, void* pParms, void* pResult);
static fn_ProcessEvent g_originalProcessEvent = NULL;
static volatile long g_calls = 0;
static volatile long g_reporting = 0;
static DWORD g_lastReport = 0;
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
        _InterlockedExchange(&g_reporting, 0);
    }
    g_originalProcessEvent(pObject, pFunction, pParms, pResult);
}

// The AActor override (0x39D870) tail-jumps here, so one hook covers actors too. All 17
// bytes are checked: the first, wrong target had passed a 5-byte check.
#define PROCESSEVENT_RVA 0x76FB0
static const BYTE kProcessEventPrologue[17] = {
    0x40,0x55, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57,   /* push rbp, r12, r13, r14, r15 */
    0x48,0x81,0xEC,0xC0,0x00,0x00,0x00                       /* sub rsp, 0C0h */
};
#define STOLEN ((int)sizeof(kProcessEventPrologue))          /* whole instructions, none RIP-relative */

static void WriteAbsoluteJump(BYTE* at, const void* to)
{
    at[0] = 0xFF; at[1] = 0x25;                              /* jmp [rip+0], then the address */
    at[2] = at[3] = at[4] = at[5] = 0x00;
    *(uintptr_t*)(at + 6) = (uintptr_t)to;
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

static void CheckCloudSavesOff(void)
{
    if (*(void**)(g_moduleBase + CLOUD_POINTER_RVA)) {
        log_write("[SAVES ERROR] cloud saves are on; closing the game");
        ExitProcess(9);
    }
}

static void DisableCloudSaves(void)
{
    for (int k = 0; k < 2; k++) {
        const CodePatch* c = &kCloudPatches[k];
        BYTE* at = g_moduleBase + c->rva;
        DWORD oldProtect = 0;
        int ok = ReadableBytes(at) >= sizeof(c->from);
        for (int i = 0; ok && i < (int)sizeof(c->from); i++) ok = at[i] == c->from[i];
        if (!ok || !VirtualProtect(at, sizeof(c->to), PAGE_EXECUTE_READWRITE, &oldProtect)) {
            log_write("[SAVES ERROR] cannot turn cloud saves off (wrong build?); closing the game");
            ExitProcess(9);
        }
        memcpy(at, c->to, sizeof(c->to));
        VirtualProtect(at, sizeof(c->to), oldProtect, &oldProtect);
        FlushInstructionCache((HANDLE)(long long)-1, at, sizeof(c->to));
    }
    CheckCloudSavesOff();                                    /* too late if Steam already started */
    log_write("[SAVES] cloud saves off, using local files");
}

static void InstallProcessEventHook(void)
{
    BYTE* target = g_moduleBase + PROCESSEVENT_RVA;
    DWORD oldProtect = 0;

    if (ReadableBytes(target) < (uintptr_t)STOLEN) {
        log_write("[HOOK ERROR] target not readable - wrong build. Not hooking.");
        return;
    }
    for (int i = 0; i < STOLEN; i++) {
        if (target[i] != kProcessEventPrologue[i]) {
            log_write("[HOOK ERROR] prologue mismatch - wrong build. Not hooking.");
            return;
        }
    }

    BYTE* trampoline = (BYTE*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!trampoline) { log_write("[HOOK ERROR] VirtualAlloc failed."); return; }
    memcpy(trampoline, target, STOLEN);
    WriteAbsoluteJump(trampoline + STOLEN, target + STOLEN);
    g_originalProcessEvent = (fn_ProcessEvent)trampoline;

    /* shortcut: other threads are not suspended while 17 bytes change. The first call comes
       about 5 s after this runs; suspend them if the hook is ever installed later. */
    if (!VirtualProtect(target, STOLEN, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        log_write("[HOOK ERROR] VirtualProtect failed.");
        return;
    }
    WriteAbsoluteJump(target, (const void*)&Hook_ProcessEvent);
    for (int i = 14; i < STOLEN; i++) target[i] = 0x90;
    VirtualProtect(target, STOLEN, oldProtect, &oldProtect);
    FlushInstructionCache((HANDLE)(long long)-1, target, STOLEN);
    log_write("[HOOK] UObject::ProcessEvent hooked");
}

static DWORD WINAPI ModWorkerThread(LPVOID param)
{
    Sleep(800); // Wait for modules to settle

    g_moduleBase = (BYTE*)GetModuleHandleA(NULL);
    log_hex("[INIT] module base ", (uintptr_t)g_moduleBase);
    DisableCloudSaves();
    InstallProcessEventHook();
    return 0;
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
        CreateThread(NULL, 0, ModWorkerThread, NULL, 0, NULL);
    }
    return TRUE;
}

#include "win_min.h"
#include "coop_protocol.h"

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

static void log_write(const char* msg)
{
    HANDLE hFile = CreateFileA(g_logPath, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return;
    SetFilePointer(hFile, 0, NULL, FILE_END);

    SYSTEMTIME st;
    GetLocalTime(&st);
    char header[64];
    // Simple manual formatting: [HH:MM:SS] 
    header[0] = '[';
    header[1] = '0' + (st.wHour / 10); header[2] = '0' + (st.wHour % 10); header[3] = ':';
    header[4] = '0' + (st.wMinute / 10); header[5] = '0' + (st.wMinute % 10); header[6] = ':';
    header[7] = '0' + (st.wSecond / 10); header[8] = '0' + (st.wSecond % 10); header[9] = ']';
    header[10] = ' '; header[11] = '\0';

    DWORD written = 0;
    WriteFile(hFile, header, (DWORD)str_len(header), &written, NULL);
    WriteFile(hFile, msg, (DWORD)str_len(msg), &written, NULL);
    WriteFile(hFile, "\r\n", 2, &written, NULL);
    CloseHandle(hFile);
}

static void log_hex(const char* prefix, uintptr_t val)
{
    char buf[128];
    size_t i = 0;
    while (prefix && prefix[i] && i < 64) {
        buf[i] = prefix[i];
        i++;
    }
    buf[i++] = '0'; buf[i++] = 'x';
    for (int shift = 60; shift >= 0; shift -= 4) {
        int nibble = (int)((val >> shift) & 0xF);
        buf[i++] = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
    }
    buf[i] = '\0';
    log_write(buf);
}

static void log_hex_bytes(const char* prefix, const void* p, int len)
{
    static const char kHex[] = "0123456789ABCDEF";
    char buf[1024];
    size_t i = 0;
    while (prefix && prefix[i] && i < 64) {
        buf[i] = prefix[i];
        i++;
    }
    /* Two hex digits per byte. The earlier version emitted a single character per
       byte ('0'+byte, or 'A'+byte-10 for byte >= 10), so anything above 0x0F came
       out as unreadable garbage - which made the first captured UObject header
       look like noise. Object headers are read through this, so it has to be exact. */
    const unsigned char* b = (const unsigned char*)p;
    if (len < 0) len = 0;
    if ((size_t)len * 3u > sizeof(buf) - i - 1u) {
        len = (int)((sizeof(buf) - i - 1u) / 3u);
    }
    for (int j = 0; j < len; j++) {
        unsigned char byte = b[j];
        buf[i++] = kHex[(byte >> 4) & 0x0F];
        buf[i++] = kHex[byte & 0x0F];
        if (j < len - 1) {
            buf[i++] = ' ';
        }
    }
    buf[i] = '\0';
    log_write(buf);
}

// Global hook variables for ProcessEvent
// Target RVA: 0x76FB0 = UObject::ProcessEvent (vtable slot 68).
// Confirmed statically against this exe (SHA-256 F7993204...54107): slot 68 of the
// 2015-vtable UObject family holds 0x76FB0 in 1687 vtables and the AActor override
// 0x39D870 in the other 328, and that override tail-jumps here, so hooking 0x76FB0
// covers actors too. See NOTES.md section 9. The previous RVA 0x4DA80 was not
// ProcessEvent at all (zero vtable references anywhere in the image).
typedef void (__fastcall *fn_ProcessEvent)(void* pObject, void* pFunction, void* pParms, void* pResult);
static fn_ProcessEvent g_originalProcessEvent = NULL;
static volatile unsigned long g_processEventCount = 0;

// Minimal 64-bit trampoline buffer (allocated in 2GB range of target)
static BYTE* g_trampoline = NULL;

// ================= Phase 3 prep: world actor dump & puppet spawn scaffolding =================
// NOTE: The global UObject array accessor (GObject/GNames) for Outlast 2's UE3 build is
// not yet resolved at runtime (see NOTES.md §6). Phase 3 scaffolding consumes actor
// pointers surfaced through the ProcessEvent hook and is wired to the first captured
// ProcessEvent context. Do not hardcode global addresses before runtime verification.

static int g_coopPhase = 0; // 0 = solo testing, 1 = host, 2 = client
static void* g_coopHeroObject = NULL; // local hero (OLHero) object, host-side
static void* g_coopRemotePuppets[8] = { NULL };
static int g_coopPuppetCount = 0;

// Phase 3: local player state buffer, filled from the local pawn once identified
// via captured ProcessEvent context; broadcast at COOP_TICK_RATE to the relay.
static CoopPlayerState g_localPlayerState = {0};
static unsigned int g_localStateSeq = 0;

static CoopPlayerState* NextLocalState(void)
{
    g_localStateSeq++;
    g_localPlayerState.hdr.magic = COOP_MAGIC;
    g_localPlayerState.hdr.version = COOP_PROTO_VERSION;
    g_localPlayerState.hdr.type = COOP_PKT_PLAYER_STATE;
    g_localPlayerState.hdr.seq = g_localStateSeq;
    return &g_localPlayerState;
}

static void LogActorContext(const char* tag, void* pActor)
{
    if (!pActor) return;
    log_hex(tag, (uintptr_t)pActor);
    log_hex_bytes(tag, pActor, 32);
}

// Phase 3: world actor dump. Entry requires the resolved UObject array accessor:
//   - UObject** GObject array + count (name/address TBD - verify at runtime)
//   - For UE3-style builds the array may also be reachable via UClass children/outer.
// void DumpWorldActors(void* pArray, int nCount) { ... }
static void DumpWorldActorsNow(void)
{
    log_write("[PHASE3] DumpWorldActors invoked (scaffolding only - array accessor unresolved).");
}

// Phase 3: remote puppet spawn. Host spawns a puppet OLHero for a remote slot;
// client feeds input. Class spawning goes through the engine (World->SpawnActor),
// address to be resolved once captured.
static void RequestRemotePuppetSpawn(int slot, void* pSpawnClass)
{
    if (g_coopPhase < 1) return; // solo phase only
    if (slot < 0 || slot >= 8) return;
    log_write("[PHASE3] Remote puppet spawn requested (host authoritative).");
    g_coopRemotePuppets[slot] = pSpawnClass; // placeholder until real spawn path is wired
    g_coopPuppetCount++;
}


// ================= Engine globals (candidate addresses under verification) =================
// RVAs reported by static analysis of this exe (SHA-256 F7993204...54107) and logged for
// runtime confirmation on the first ProcessEvent. NOTHING depends on them being right:
// ReportEngineGlobals only reads and logs. See NOTES.md section 10.
#define GNAMES_RVA   0x021E2D80   /* TArray<FNameEntry*>: Data, Num at +8, Max at +0xC */
#define GOBJECTS_RVA 0x021E2DC8   /* TArray<UObject*>:    Data, Num at +8, Max at +0xC */
#define FNAME_STR_OFF 0x14        /* chars; wide iff *(INT*)(entry+8) & 1 */
#define UOBJECT_CLASS_OFF 0x58    /* UObject::Class, per the GObjects IsA() walk */

typedef struct { void** Data; int Num; int Max; } CoopTArray;

static BYTE* g_moduleBase = NULL;

// Copies an FNameEntry's ANSI chars into out. Returns 0 if the entry looks unusable.
static int NameFromEntry(void* entry, char* out, int cap)
{
    if (!entry) return 0;
    int index = *(int*)((BYTE*)entry + 8);
    if (index & 1) return 0;                      /* wide name: not needed for this check */
    const char* src = (const char*)entry + FNAME_STR_OFF;
    int i = 0;
    while (i < cap - 1 && src[i] >= 0x20 && src[i] < 0x7F) { out[i] = src[i]; i++; }
    out[i] = '\0';
    return i > 0;
}

static const char* NameByIndex(CoopTArray* names, int idx, char* out, int cap)
{
    if (idx < 0 || idx >= names->Num || !names->Data) return NULL;
    return NameFromEntry(names->Data[idx], out, cap) ? out : NULL;
}

// Brute-force the offset of a UObject's FName by trying every 4-byte slot in the header
// as a name index and keeping the ones that resolve to a printable name. Self-calibrating:
// it does not assume a layout, it reports what the layout turns out to be.
static void ProbeNameOffsets(const char* label, void* obj, CoopTArray* names)
{
    char buf[128];
    char line[256];
    if (!obj) return;
    for (int off = 0x20; off <= 0x80; off += 4) {
        int idx = *(int*)((BYTE*)obj + off);
        const char* n = NameByIndex(names, idx, buf, sizeof(buf));
        if (n && buf[0]) {
            int i = 0;
            while (label[i] && i < 60) { line[i] = label[i]; i++; }
            line[i++] = ' '; line[i++] = '+'; line[i++] = '0'; line[i++] = 'x';
            line[i++] = "0123456789ABCDEF"[(off >> 4) & 0xF];
            line[i++] = "0123456789ABCDEF"[off & 0xF];
            line[i++] = ' '; line[i++] = '='; line[i++] = ' ';
            for (int k = 0; buf[k] && i < (int)sizeof(line) - 1; k++) line[i++] = buf[k];
            line[i] = '\0';
            log_write(line);
        }
    }
}

static void ReportEngineGlobals(void* pObject, void* pFunction)
{
    char buf[128];
    if (!g_moduleBase) return;
    CoopTArray* names = (CoopTArray*)(g_moduleBase + GNAMES_RVA);
    CoopTArray* objs  = (CoopTArray*)(g_moduleBase + GOBJECTS_RVA);

    log_write("[GLOBALS] --- verifying candidate GNames/GObjects addresses ---");
    log_hex("[GLOBALS] GNames.Data  : ", (uintptr_t)names->Data);
    log_hex("[GLOBALS] GNames.Num   : ", (uintptr_t)(unsigned)names->Num);
    log_hex("[GLOBALS] GNames.Max   : ", (uintptr_t)(unsigned)names->Max);
    log_hex("[GLOBALS] GObjects.Data: ", (uintptr_t)objs->Data);
    log_hex("[GLOBALS] GObjects.Num : ", (uintptr_t)(unsigned)objs->Num);
    log_hex("[GLOBALS] GObjects.Max : ", (uintptr_t)(unsigned)objs->Max);

    // EName 0 is "None" in every UE3 build: the single strongest check on GNames.
    if (names->Num > 0 && NameByIndex(names, 0, buf, sizeof(buf))) {
        char line[160]; int i = 0;
        const char* pre = "[GLOBALS] GNames[0] = ";
        while (pre[i]) { line[i] = pre[i]; i++; }
        for (int k = 0; buf[k] && i < 150; k++) line[i++] = buf[k];
        line[i] = '\0';
        log_write(line);
        log_write((buf[0]=='N'&&buf[1]=='o'&&buf[2]=='n'&&buf[3]=='e'&&buf[4]=='\0')
                  ? "[GLOBALS] CONFIRMED: GNames[0] == \"None\"."
                  : "[GLOBALS] WARNING: GNames[0] is not \"None\" - address or layout wrong.");
    } else {
        log_write("[GLOBALS] FAILED: could not read GNames[0].");
    }

    // The hooked call's own object and UFunction, named via the same table.
    ProbeNameOffsets("[GLOBALS] object", pObject, names);
    ProbeNameOffsets("[GLOBALS] function", pFunction, names);
    void* cls = *(void**)((BYTE*)pObject + UOBJECT_CLASS_OFF);
    log_hex("[GLOBALS] object->Class: ", (uintptr_t)cls);
    ProbeNameOffsets("[GLOBALS] class", cls, names);
    log_write("[GLOBALS] --- end ---");
}

static void __fastcall Hook_ProcessEvent(void* pObject, void* pFunction, void* pParms, void* pResult)
{
    g_processEventCount++;
    if (g_processEventCount == 1) {
        log_write("[HOOK] *** FIRST ProcessEvent call intercepted successfully! ***");
        log_hex("[HOOK] Target Object: ", (uintptr_t)pObject);
        log_hex("[HOOK] Target Function: ", (uintptr_t)pFunction);
        log_hex_bytes("[HOOK] Object header (first 32 bytes): ", pObject, 32);
        log_hex_bytes("[HOOK] Function header (first 32 bytes): ", pFunction, 32);
        ReportEngineGlobals(pObject, pFunction);
    } else if (g_processEventCount == 100 || g_processEventCount == 1000 || (g_processEventCount % 10000) == 0) {
        log_hex("[HOOK] ProcessEvent tick count: ", g_processEventCount);
    }

    if (g_originalProcessEvent) {
        g_originalProcessEvent(pObject, pFunction, pParms, pResult);
    }
}

// UObject::ProcessEvent prologue, all 17 bytes (checking 5 is too weak: the old wrong
// target also passed a 5-byte check, which is part of why it went unnoticed for so long):
//   40 55                push rbp
//   41 54                push r12
//   41 55                push r13
//   41 56                push r14
//   41 57                push r15
//   48 81 EC C0 00 00 00 sub rsp, 0C0h
static const BYTE kProcessEventPrologue[17] = {
    0x40,0x55, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57,
    0x48,0x81,0xEC,0xC0,0x00,0x00,0x00
};
#define PROCESSEVENT_RVA    0x76FB0
#define PROCESSEVENT_STOLEN 17   /* whole instructions; 10 would not fit a 14-byte jmp */

// Function to install hook at UObject::ProcessEvent
static void InstallProcessEventHook(HMODULE hExe)
{
    g_moduleBase = (BYTE*)hExe;
    BYTE* target = (BYTE*)hExe + PROCESSEVENT_RVA;
    log_hex("[HOOK] Target function address: ", (uintptr_t)target);

    for (int i = 0; i < (int)sizeof(kProcessEventPrologue); i++) {
        if (target[i] != kProcessEventPrologue[i]) {
            log_write("[HOOK ERROR] Target prologue mismatch - wrong build or wrong address. Refusing to hook.");
            log_hex("[HOOK ERROR] First mismatching byte offset: ", (uintptr_t)i);
            log_hex_bytes("[HOOK ERROR] Found: ", target, 17);
            return;
        }
    }
    log_write("[HOOK] Prologue verified: all 17 bytes of UObject::ProcessEvent.");

    // Allocate trampoline buffer within 2GB of target (or 64-bit absolute)
    // 64-bit absolute jmp pattern:
    // FF 25 00 00 00 00 [8-byte target address]
    // Total: 14 bytes
    g_trampoline = (BYTE*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_trampoline) {
        log_write("[HOOK ERROR] VirtualAlloc for trampoline failed.");
        return;
    }

    // Stolen prologue is PROCESSEVENT_STOLEN bytes (the five pushes plus the sub rsp).
    // None of it is RIP-relative, so it relocates into the trampoline unchanged.
    for (int i = 0; i < PROCESSEVENT_STOLEN; i++) {
        g_trampoline[i] = target[i];
    }
    // Trampoline then jumps back to target + PROCESSEVENT_STOLEN
    {
        uintptr_t resumeAddr = (uintptr_t)(target + PROCESSEVENT_STOLEN);
        BYTE* j = g_trampoline + PROCESSEVENT_STOLEN;
        j[0] = 0xFF; j[1] = 0x25;                      /* jmp [rip+0] */
        j[2] = 0x00; j[3] = 0x00; j[4] = 0x00; j[5] = 0x00;
        *(uintptr_t*)(j + 6) = resumeAddr;
    }

    g_originalProcessEvent = (fn_ProcessEvent)g_trampoline;

    // Patch target with a 14-byte absolute jump to our hook, NOP the remaining
    // stolen bytes so a disassembler (and any code that reads back) sees clean padding.
    DWORD oldProtect = 0;
    if (VirtualProtect(target, PROCESSEVENT_STOLEN, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        target[0] = 0xFF; target[1] = 0x25;            /* jmp [rip+0] */
        target[2] = 0x00; target[3] = 0x00; target[4] = 0x00; target[5] = 0x00;
        *(uintptr_t*)(&target[6]) = (uintptr_t)&Hook_ProcessEvent;
        for (int i = 14; i < PROCESSEVENT_STOLEN; i++) {
            target[i] = 0x90;
        }

        VirtualProtect(target, PROCESSEVENT_STOLEN, oldProtect, &oldProtect);
        log_write("[HOOK SUCCESS] UObject::ProcessEvent hooked (14-byte absolute jump, 17 bytes stolen).");
    } else {
        log_write("[HOOK ERROR] VirtualProtect on target failed.");
    }
}

static DWORD WINAPI ModWorkerThread(LPVOID param)
{
    Sleep(800); // Wait for modules to settle

    HMODULE hExe = GetModuleHandleA(NULL);
    log_write("=================================================");
    log_write("Outlast 2 Co-op Mod - Stage 1 Proxy DLL Active");
    log_hex("Module Base Address: ", (uintptr_t)hExe);
    log_hex("Process ID: ", GetCurrentProcessId());
    log_write("=================================================");

    InstallProcessEventHook(hExe);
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

#include "win_min.h"
#include "coop_protocol.h"
#include "coop_relay.h"
#include "coop_events.h"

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
// comp137: runtime debug switches (probe file: dbgdi=1 dbgiat=1 dbglabel=1 dbgpe=1 dbggate=1).
// 1 = bypass that hook/part; 0 = normal. Used to find which part breaks window focus changes.
static volatile int g_dbgNoDI = 0, g_dbgNoIAT = 0, g_dbgNoLabel = 0, g_dbgNoPE = 0, g_dbgNoGate = 0;
// comp139: OL2COOP_VANILLA=1 installs NO hooks at all (no PE hook, no IAT hooks, no DI vtable
// patch, no coop runtime, no label); only HeroSamplerThread + AutoMenuThread run (read-only).
static int g_vanilla = 0;
// comp142: OL2COOP_HOOKS bit mask (default 7): 1 = ProcessEvent inline hook, 2 = IAT key/cursor
// hooks, 4 = DirectInput vtable patch. Lets a test install one hook group at a time.
static int g_hooks = 7;
static int g_dbgNoSync = 0; // OL2COOP_NOSYNC=1: relay loop skips ia_sync_poll/gate_mat_poll (comp144)

// comp300: hang watchdog. A small thread logs one heartbeat line every 250 ms with the counters of every
// subsystem (game tick, relay loop iterations + last stage, relay pump, event poll, label, spawn, state send,
// auto menu) so the log shows which subsystem stopped last when the game or the module stalls. OL2COOP_WD=0 off.
static volatile unsigned long g_wdIter = 0, g_wdStage = 0, g_wdRelay = 0, g_wdEvt = 0, g_wdLabel = 0, g_wdSpawn = 0, g_wdState = 0, g_wdMenu = 0;
// comp325: watchdog cooperative recovery. After 1000 ms in one runtime-loop stage the watchdog raises g_wdAbort;
// the runtime loop's optional work (long scan loops, host event poll, [CF]/[CAM]/[PD]/[COOP] diagnostics) checks it
// and yields. No thread restart and no engine call from the watchdog; sync/pose/send work stays untouched.
volatile int g_wdAbort = 0;
static volatile unsigned long g_wdSlowStage = 0, g_wdRecoverN = 0;
// comp300: test-only overrides for the sender state (probe commands fflag=<n>, ffam=<n>; -1 = off). Used to prove the receiver flag override.
static int g_forceFam = -1, g_forceFlag = -1;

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

void log_write(const char* msg)
{
    // comp331: one FILE_APPEND_DATA handle + one WriteFile per line. Before this, each log line did
    // SetFilePointer(FILE_END) + three WriteFile calls; two threads writing at the same time wrote at the
    // same offset, so lines merged or vanished (hand332 client: the 16:54:11 "apply ia k" line was lost).
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[1400];
    int n = 0;
    line[n++] = '[';
    line[n++] = (char)('0' + (st.wHour / 10)); line[n++] = (char)('0' + (st.wHour % 10)); line[n++] = ':';
    line[n++] = (char)('0' + (st.wMinute / 10)); line[n++] = (char)('0' + (st.wMinute % 10)); line[n++] = ':';
    line[n++] = (char)('0' + (st.wSecond / 10)); line[n++] = (char)('0' + (st.wSecond % 10)); line[n++] = ']';
    line[n++] = ' ';
    for (int m = 0; msg && msg[m] && n < (int)sizeof(line) - 3; m++) {
        char c = msg[m];
        line[n++] = (c == '\r' || c == '\n') ? ' ' : c;
    }
    line[n++] = '\r'; line[n++] = '\n';

    HANDLE hFile = CreateFileA(g_logPath, 0x0004 /* FILE_APPEND_DATA */, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(hFile, line, (DWORD)n, &written, NULL);
    CloseHandle(hFile);
}

void log_hex(const char* prefix, uintptr_t val)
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

static DWORD WINAPI watchdog_thread(LPVOID p);
void log_hex_bytes(const char* prefix, const void* p, int len)
{
    char buf[1024];
    size_t i = 0;
    while (prefix && prefix[i] && i < 64) {
        buf[i] = prefix[i];
        i++;
    }
    buf[i++] = '0'; buf[i++] = 'x';
    const unsigned char* b = (const unsigned char*)p;
    for (int j = 0; j < len; j++) {
        unsigned int byte = b[j] & 0xFF;
        unsigned int hi = byte >> 4;
        unsigned int lo = byte & 0xF;
        buf[i++] = (char)(hi < 10 ? ('0' + hi) : ('A' + hi - 10));
        buf[i++] = (char)(lo < 10 ? ('0' + lo) : ('A' + lo - 10));
        if (j < len - 1) {
            buf[i++] = ' ';
        }
    }
    buf[i] = '\0';
    log_write(buf);
}

// Global hook variables for ProcessEvent
// Target RVA: 0x76FB0 (verified UObject::ProcessEvent: checks FunctionFlags at
// +0xD8 for FUNC_NATIVE (0x400), builds an FFrame and runs script bytecode).
// The earlier RVA 0x4DA80 was a linked-list/array helper, not ProcessEvent.
#define PROCESS_EVENT_RVA 0x76FB0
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

// ================= Runtime probe: find GObjects / GNames / names =================
// The engine's object array and name table are heap globals; locate them without
// hardcoded addresses by scanning committed private memory for pointers we know from
// live ProcessEvent calls (object/function pointers) and for the FName "ByteProperty".

static HMODULE g_hExe = NULL;
static uintptr_t g_imageBase = 0;
static uintptr_t g_imageEnd = 0;
static uintptr_t g_knownObjects[32];
static int g_knownObjectCount = 0;
static uintptr_t g_knownFuncs[32];
static int g_knownFuncCount = 0;
static uintptr_t g_gobjectsData = 0;
static uintptr_t g_gobjectsCount = 0;
static uintptr_t g_gnamesData = 0;

static int mem_is_readable(DWORD prot)
{
    if (prot & PAGE_GUARD) return 0;
    DWORD base = prot & 0xFF;
    return base == PAGE_READONLY || base == PAGE_READWRITE || base == PAGE_WRITECOPY ||
           base == PAGE_EXECUTE_READ || base == PAGE_EXECUTE_READWRITE;
}

static int safe_read_u64(uintptr_t addr, uintptr_t* out)
{
    if (addr < 0x10000 || addr > 0x00007FFFFFFFFFFFULL || (addr & 7) != 0) return 0;
    static uintptr_t cacheBase = 0, cacheEnd = 0;
    if (addr < cacheBase || addr + 8 > cacheEnd) {
        MEMORY_BASIC_INFORMATION mbi;
        if (VirtualQuery((const void*)addr, &mbi, sizeof(mbi)) == 0) return 0;
        if (mbi.State != MEM_COMMIT || !mem_is_readable(mbi.Protect)) return 0;
        cacheBase = (uintptr_t)mbi.BaseAddress;
        cacheEnd = cacheBase + mbi.RegionSize;
        if (addr < cacheBase || addr + 8 > cacheEnd) return 0;
    }
    *out = *(volatile uintptr_t*)addr;
    return 1;
}

static int ptr_is_uobject(uintptr_t p)
{
    uintptr_t vt = 0;
    if (!safe_read_u64(p, &vt)) return 0;
    return vt >= g_imageBase && vt < g_imageEnd;
}

static void probe_remember(void* pObject, void* pFunction)
{
    uintptr_t o = (uintptr_t)pObject, f = (uintptr_t)pFunction;
    if (o && g_knownObjectCount < 32) {
        int seen = 0;
        for (int i = 0; i < g_knownObjectCount; i++) if (g_knownObjects[i] == o) seen = 1;
        if (!seen) g_knownObjects[g_knownObjectCount++] = o;
    }
    if (f && g_knownFuncCount < 32) {
        int seen = 0;
        for (int i = 0; i < g_knownFuncCount; i++) if (g_knownFuncs[i] == f) seen = 1;
        if (!seen) g_knownFuncs[g_knownFuncCount++] = f;
    }
}

// Scans a memory range for an aligned 64-bit value. Returns hit count.
static int scan_u64_value(uintptr_t from, uintptr_t to, uintptr_t value, uintptr_t* hits, int maxHits)
{
    int n = 0;
    uintptr_t p = (from + 7) & ~(uintptr_t)7;
    while (p + 8 <= to && n < maxHits) {
        if (*(volatile uintptr_t*)p == value) hits[n++] = p;
        p += 8;
    }
    return n;
}

// Scans committed private writable memory for an aligned 64-bit value.
// Progress is logged every 128 MB and total scanned bytes are capped so a
// bad region cannot hang the probe.
static int scan_memory_for_u64(uintptr_t value, uintptr_t* hits, int maxHits)
{
    int n = 0;
    uintptr_t addr = 0x10000;
    uintptr_t total = 0, nextReport = 128ULL * 1024 * 1024;
    unsigned long t0 = GetTickCount();
    MEMORY_BASIC_INFORMATION mbi;
    while (addr < 0x0000700000000000ULL && n < maxHits) {
        if (VirtualQuery((const void*)addr, &mbi, sizeof(mbi)) == 0) {
            addr += 0x10000;
            continue;
        }
        uintptr_t base = (uintptr_t)mbi.BaseAddress;
        uintptr_t size = mbi.RegionSize;
        if (base + size <= addr) break;
        uintptr_t sp = (uintptr_t)&mbi;
        int isStack = (sp >= base && sp < base + size);
        if (!isStack && size >= 0x800000ULL) {
            log_hex("[PROBE] big region base: ", base);
            log_hex("[PROBE] big region bytes: ", size);
            log_hex("[PROBE] big region protect/type: ", ((uintptr_t)mbi.Protect << 32) | (mbi.Type & 0xFFFFFFFF));
        }
        if (!isStack && mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE &&
            (mbi.Protect & 0xFF) == PAGE_READWRITE && !(mbi.Protect & PAGE_GUARD) &&
            size <= 0x80000000ULL) {
            int add = scan_u64_value(base, base + size, value, hits + n, maxHits - n);
            n += add;
            total += size;
            if (GetTickCount() - t0 > 15000UL) {
                log_hex("[PROBE] scan time cap reached, scanned bytes: ", total);
                break;
            }
            if (total >= nextReport) {
                log_hex("[PROBE] scan progress, bytes: ", total);
                nextReport += 128ULL * 1024 * 1024;
            }
        }
        addr = base + size;
    }
    log_hex("[PROBE] scan done, total bytes: ", total);
    return n;
}

static void probe_analyze_array(uintptr_t hit)
{
    uintptr_t start = hit, end = hit + 8;
    int zeroRun = 0, steps = 0, objs = 0;
    while (steps < 300000) {
        uintptr_t v = 0;
        if (!safe_read_u64(start - 8, &v)) break;
        if (v == 0) { if (++zeroRun > 64) break; }
        else { zeroRun = 0; if (!ptr_is_uobject(v)) break; }
        start -= 8; steps++;
    }
    zeroRun = 0; steps = 0;
    while (steps < 300000) {
        uintptr_t v = 0;
        if (!safe_read_u64(end, &v)) break;
        if (v == 0) { if (++zeroRun > 64) break; }
        else { zeroRun = 0; if (!ptr_is_uobject(v)) break; }
        end += 8; steps++;
    }
    for (uintptr_t p = start; p < end; p += 8) {
        uintptr_t v = 0;
        if (safe_read_u64(p, &v) && v) objs++;
    }
    uintptr_t elems = (end - start) / 8;
    if (elems >= 200) {
        log_hex("[PROBE] object-array candidate start: ", start);
        log_hex("[PROBE] object-array candidate end:   ", end);
        log_hex("[PROBE] object-array element count:   ", elems);
        log_hex("[PROBE] object-array non-null count:  ", (uintptr_t)objs);
    }
    if (elems > g_gobjectsCount) {
        g_gobjectsData = start;
        g_gobjectsCount = elems;
    }
}

static int find_bytes_in_region(uintptr_t from, uintptr_t to, const char* needle, int nlen, uintptr_t* out, int maxOut)
{
    int n = 0;
    if (nlen < 5) return 0;
    unsigned char c0 = (unsigned char)needle[0];
    unsigned long long rep = 0x0101010101010101ULL * (unsigned long long)c0;
    uintptr_t p = from;
    uintptr_t end = to - (uintptr_t)nlen;
    while (p + 8 <= end + 1 && n < maxOut) {
        unsigned long long w = *(volatile unsigned long long*)p;
        unsigned long long x = w ^ rep;
        unsigned long long hasZero = (x - 0x0101010101010101ULL) & ~x & 0x8080808080808080ULL;
        if (hasZero == 0) { p += 8; continue; }
        // Check the 8 bytes for a full match, then keep scanning.
        for (int k = 0; k < 8; k++) {
            uintptr_t q = p + (uintptr_t)k;
            if (q > end) break;
            if (((const unsigned char*)q)[0] != c0) continue;
            int match = 1;
            for (int j = 1; j < nlen; j++) {
                if (((const unsigned char*)q)[j] != (unsigned char)needle[j]) { match = 0; break; }
            }
            if (match) out[n++] = q;
        }
        p += 8;
    }
    return n;
}

static int scan_memory_for_bytes(const char* needle, int nlen, uintptr_t* hits, int maxHits)
{
    int n = 0;
    uintptr_t addr = 0x10000;
    uintptr_t total = 0, nextReport = 128ULL * 1024 * 1024;
    unsigned long t0 = GetTickCount();
    MEMORY_BASIC_INFORMATION mbi;
    while (addr < 0x0000700000000000ULL && n < maxHits) {
        if (VirtualQuery((const void*)addr, &mbi, sizeof(mbi)) == 0) { addr += 0x10000; continue; }
        uintptr_t base = (uintptr_t)mbi.BaseAddress;
        uintptr_t size = mbi.RegionSize;
        if (base + size <= addr) break;
        uintptr_t sp = (uintptr_t)&mbi;
        int isStack = (sp >= base && sp < base + size);
        if (!isStack && mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE &&
            mem_is_readable(mbi.Protect) && !(mbi.Protect & PAGE_GUARD) &&
            size <= 0x10000000ULL) {
            n += find_bytes_in_region(base, base + size, needle, nlen, hits + n, maxHits - n);
            total += size;
            if (total >= nextReport) {
                log_hex("[PROBE] byte-scan progress bytes: ", total);
                nextReport += 128ULL * 1024 * 1024;
            }
            if (GetTickCount() - t0 > 8000UL) {
                log_hex("[PROBE] byte-scan time cap, bytes: ", total);
                break;
            }
        }
        addr = base + size;
    }
    return n;
}

static void probe_find_gnames(void)
{
    uintptr_t strHits[8];
    int n = scan_memory_for_bytes("ByteProperty\0", 13, strHits, 8);
    log_hex("[PROBE] ByteProperty ASCII string hits: ", (uintptr_t)n);
    if (n == 0) {
        // Try UTF-16LE "ByteProperty\0" (26 bytes).
        char wide[26];
        const char* src = "ByteProperty";
        for (int i = 0; i < 13; i++) { wide[i * 2] = src[i]; wide[i * 2 + 1] = 0; }
        n = scan_memory_for_bytes(wide, 26, strHits, 8);
        log_hex("[PROBE] ByteProperty UTF16 string hits: ", (uintptr_t)n);
    }
    for (int i = 0; i < n; i++) {
        log_hex("[PROBE] ByteProperty str addr: ", strHits[i]);
        log_hex_bytes("[PROBE] FNameEntry bytes before string: ", (const void*)(strHits[i] - 16), 16);
        uintptr_t refs[8];
        int rn = scan_memory_for_u64(strHits[i], refs, 8);
        log_hex("[PROBE] FName pointer slot hits: ", (uintptr_t)rn);
        for (int r = 0; r < rn; r++) {
            log_hex("[PROBE]   slot addr: ", refs[r]);
            for (int k = -4; k <= 4; k++) {
                uintptr_t v = 0;
                if (safe_read_u64(refs[r] + (uintptr_t)(k * 8), &v)) {
                    if (v == strHits[i]) log_hex("[PROBE]     slot delta: ", (uintptr_t)(k * 8));
                }
            }
            // Walk back while entries look like strings (bounded; log progress).
            uintptr_t start = refs[r], slots = 1;
            for (int k = 1; k < 40000; k++) {
                uintptr_t v = 0;
                if (!safe_read_u64(refs[r] - (uintptr_t)k * 8, &v)) break;
                if (v == 0) { if (k > 8) break; continue; }
                // cheap sanity: pointer must be 8-aligned-looking and canonical user address
                if (v < 0x10000 || v > 0x00007FFFFFFFFFFFULL) break;
                uintptr_t check = 0;
                if (!safe_read_u64((v & ~(uintptr_t)7), &check)) break;
                slots = k + 1;
                (void)start;
            }
            log_hex("[PROBE]   slots walked back: ", slots - 1);
            log_hex("[PROBE]   candidate GNames base: ", refs[r] - (slots - 1) * 8);
        }
    }
}

static void probe_dump_pointers(const char* tag, uintptr_t obj)
{
    if (!obj) return;
    log_hex(tag, obj);
    for (int off = 0; off < 0x80; off += 8) {
        uintptr_t v = 0;
        if (!safe_read_u64(obj + (uintptr_t)off, &v)) continue;
        if (v < 0x10000 || v > 0x00007FFFFFFFFFFFULL) continue;
        uintptr_t probe = 0;
        if (!safe_read_u64(v & ~(uintptr_t)7, &probe)) continue;
        const unsigned char* b = (const unsigned char*)v;
        int printable = 0;
        for (int i = 0; i < 24; i++) {
            unsigned char c = b[i];
            if ((c >= 32 && c < 127) || (c == 0 && i > 0) || c == 0x20) printable++;
            else if (i % 2 == 1 && i + 1 < 24 && b[i + 1] == 0) { /* allow utf16-ish */ }
            else break;
        }
        if (printable >= 4) {
            log_hex("[PROBE]   ptr field off: ", (uintptr_t)off);
            log_hex_bytes("[PROBE]   pointed bytes: ", (const void*)v, 32);
        }
    }
}

// ---- Hot ProcessEvent object table (identify gameplay actors) ----
struct PeHot { void* obj; void* fn; unsigned long count; unsigned long lastTick; };
static struct PeHot g_hot[256];
static unsigned long g_probeStartTick = 0;

static void hot_record(void* obj, void* fn)
{
    uintptr_t h = (((uintptr_t)obj) >> 4) & 255;
    for (int i = 0; i < 12; i++) {
        struct PeHot* e = &g_hot[(h + (uintptr_t)i) & 255];
        if (e->obj == NULL) { e->obj = obj; e->fn = fn; e->count = 1; e->lastTick = GetTickCount(); return; }
        if (e->obj == obj) { e->count++; e->lastTick = GetTickCount(); return; }
    }
}

static void probe_dump_hot(void)
{
    for (int rank = 0; rank < 24; rank++) {
        int best = -1; unsigned long bestCount = 0;
        for (int i = 0; i < 256; i++) {
            if (g_hot[i].obj && g_hot[i].count > bestCount) { bestCount = g_hot[i].count; best = i; }
        }
        if (best < 0 || bestCount < 2) break;
        struct PeHot* e = &g_hot[best];
        log_hex("[HOT] rank obj: ", (uintptr_t)e->obj);
        log_hex("[HOT] rank count: ", (uintptr_t)e->count);
        log_hex("[HOT] rank fn: ", (uintptr_t)e->fn);
        log_hex_bytes("[HOT] obj bytes: ", e->obj, 64);
        e->count = 0; // mark dumped
    }
}

// Structurally locate the GObjects-like array: longest run of pointers whose first
// qword points into the game executable (UObject vtable).
static void probe_scan_object_arrays(void)
{
    uintptr_t bestStart[3] = {0, 0, 0}; unsigned long bestCount[3] = {0, 0, 0}; uintptr_t bestVt[3] = {0, 0, 0};
    uintptr_t addr = 0x10000;
    MEMORY_BASIC_INFORMATION mbi;
    int regionsChecked = 0, regionsSkipped = 0;
    unsigned long t0 = GetTickCount();
    while (addr < 0x0000700000000000ULL) {
        if (VirtualQuery((const void*)addr, &mbi, sizeof(mbi)) == 0) { addr += 0x10000; continue; }
        uintptr_t base = (uintptr_t)mbi.BaseAddress, size = mbi.RegionSize;
        if (base + size <= addr) break;
        uintptr_t sp = (uintptr_t)&mbi; int isStack = (sp >= base && sp < base + size);
        if (!isStack && mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE &&
            mem_is_readable(mbi.Protect) && !(mbi.Protect & PAGE_GUARD) &&
            size >= 0x40000ULL && size <= 0x4000000ULL) {
            unsigned long run = 0; uintptr_t runStart = 0;
            uintptr_t end = base + size;
            for (uintptr_t p = base; p + 8 <= end; p += 8) {
                uintptr_t v = *(volatile uintptr_t*)p;
                int ok = 0; uintptr_t vt = 0;
                if (v >= 0x10000ULL && v < 0x00007FFFFFFFFFFFULL && (v & 7) == 0) {
                    if (safe_read_u64(v, &vt) && vt >= g_imageBase && vt < g_imageEnd) ok = 1;
                }
                if (ok) {
                    if (!run) runStart = p;
                    run++;
                    if (run > bestCount[2]) {
                        // insert into sorted top 3
                        bestCount[2] = run; bestStart[2] = runStart; bestVt[2] = vt;
                        for (int k = 2; k > 0; k--) {
                            if (bestCount[k] > bestCount[k - 1]) {
                                unsigned long tc = bestCount[k - 1]; uintptr_t ts = bestStart[k - 1], tv = bestVt[k - 1];
                                bestCount[k - 1] = bestCount[k]; bestStart[k - 1] = bestStart[k]; bestVt[k - 1] = bestVt[k];
                                bestCount[k] = tc; bestStart[k] = ts; bestVt[k] = tv;
                            }
                        }
                    }
                } else {
                    run = 0;
                }
            }
            regionsChecked++;
            if (GetTickCount() - t0 > 110000UL) { log_write("[PROBE2] scan time cap hit"); break; }
        } else {
            regionsSkipped++;
        }
        addr = base + size;
    }
    log_hex("[PROBE2] array scan regions: ", (uintptr_t)regionsChecked);
    log_hex("[PROBE2] array scan skipped: ", (uintptr_t)regionsSkipped);
    log_hex("[PROBE2] array scan ms: ", (unsigned long)(GetTickCount() - t0));
    for (int c = 0; c < 3; c++) {
        if (bestCount[c] < 200) continue;
        log_hex("[PROBE2] candidate run count: ", (uintptr_t)bestCount[c]);
        log_hex("[PROBE2] candidate run start: ", bestStart[c]);
        log_hex("[PROBE2] candidate run vt: ", bestVt[c]);
        for (int i = 0; i < 8; i++) {
            uintptr_t obj = *(volatile uintptr_t*)(bestStart[c] + 8 * i);
            log_hex("[PROBE2] cand entry obj: ", obj);
        }
    }
}

// Scan the game image for global TArray triples: { ptr, num, max } with plausible counts.
static void probe_find_global_arrays(void)
{
    unsigned char* base = (unsigned char*)g_imageBase;
    size_t size = (size_t)(g_imageEnd - g_imageBase);
    if (size > 0x4000000ULL) size = 0x4000000ULL; // 64 MB cap
    int objCands = 0, nameCands = 0;
    for (size_t off = 0; off + 16 <= size; off += 8) {
        uintptr_t data = *(volatile uintptr_t*)(base + off);
        unsigned int num = *(volatile unsigned int*)(base + off + 8);
        unsigned int max = *(volatile unsigned int*)(base + off + 12);
        if (data < 0x10000ULL || data >= 0x00007FFFFFFFFFFFULL || (data & 7)) continue;
        if (max < num || max > 3000000U) continue;
        uintptr_t e0 = 0;
        if (!safe_read_u64(data, &e0) || e0 < 0x10000ULL || (e0 & 7)) continue;

        // Object array candidate: count 20k..500k, first entry points to an exe-vtable object.
        if (num >= 20000U && num <= 500000U && objCands < 8) {
            uintptr_t vt = 0;
            if (safe_read_u64(e0, &vt) && vt >= g_imageBase && vt < g_imageEnd) {
                log_hex("[TARR] OBJ global addr: ", (uintptr_t)(base + off));
                log_hex("[TARR] OBJ data ptr: ", data);
                log_hex("[TARR] OBJ num: ", (uintptr_t)num);
                log_hex("[TARR] OBJ max: ", (uintptr_t)max);
                log_hex("[TARR] OBJ entry0 vtable: ", vt);
                objCands++;
                continue;
            }
        }
        // Name array candidate: count 10k..1M, first entry points to a struct with a short ASCII name at +12/+16.
        if (num >= 10000U && num <= 1500000U && nameCands < 8) {
            unsigned char probeBuf[48];
            int ok = 1;
            for (int k = 0; k < 48; k += 8) {
                uintptr_t q = 0;
                if (!safe_read_u64(e0 + (uintptr_t)k, &q)) { ok = 0; break; }
                *(uintptr_t*)(probeBuf + k) = q;
            }
            if (ok) {
                int printableRun = 0;
                for (int k = 8; k < 48; k++) {
                    unsigned char c = probeBuf[k];
                    if ((c >= 32 && c < 127) || c == 0) {
                        if (c != 0) printableRun++;
                    } else { printableRun = 0; }
                    if (printableRun >= 6) break;
                }
                if (printableRun >= 6) {
                    log_hex("[TARR] NAME global addr: ", (uintptr_t)(base + off));
                    log_hex("[TARR] NAME data ptr: ", data);
                    log_hex("[TARR] NAME num: ", (uintptr_t)num);
                    log_hex("[TARR] NAME max: ", (uintptr_t)max);
                    log_hex_bytes("[TARR] NAME entry0 bytes: ", probeBuf, 48);
                    nameCands++;
                }
            }
        }
    }
    log_hex("[TARR] object candidates: ", (uintptr_t)objCands);
    log_hex("[TARR] name candidates: ", (uintptr_t)nameCands);
}

// Probe using the known GObjects global (RVA 0x21E2DC8) to learn object layout / find GNames.
static void probe_globals_deep(void)
{
    uintptr_t gaddr = g_imageBase + 0x21E2DC8ULL;
    uintptr_t data = 0;
    if (!safe_read_u64(gaddr, &data)) { log_write("[G] GObjects global unreadable"); return; }
    unsigned int num = *(volatile unsigned int*)(gaddr + 8);
    unsigned int max = *(volatile unsigned int*)(gaddr + 12);
    log_hex("[G] gobjects data: ", data);
    log_hex("[G] gobjects num: ", (uintptr_t)num);
    log_hex("[G] gobjects max: ", (uintptr_t)max);
    for (int i = 0; i < 8; i++) {
        uintptr_t o = 0, vt = 0;
        if (!safe_read_u64(data + 8 * (uintptr_t)i, &o)) break;
        safe_read_u64(o, &vt);
        log_hex("[G] entry obj: ", o);
        log_hex("[G] entry vt: ", vt);
        log_hex_bytes("[G] entry bytes: ", (const void*)o, 64);
    }

    // Top hot objects: find their index in GObjects, then look for that index inside the object.
    for (int rank = 0; rank < 6; rank++) {
        int best = -1; unsigned long bestCount = 0;
        for (int i = 0; i < 256; i++) {
            if (g_hot[i].obj && g_hot[i].count > bestCount) { bestCount = g_hot[i].count; best = i; }
        }
        if (best < 0) break;
        uintptr_t obj = (uintptr_t)g_hot[best].obj;
        g_hot[best].count = 0;
        long idx = -1;
        for (unsigned int i = 0; i < num; i++) {
            uintptr_t v = 0;
            if (safe_read_u64(data + 8 * (uintptr_t)i, &v) && v == obj) { idx = (long)i; break; }
        }
        log_hex("[G] hot obj: ", obj);
        log_hex("[G] hot index: ", (uintptr_t)idx);
        log_hex("[G] hot fn: ", (uintptr_t)obj);
        if (idx >= 0) {
            for (int off = 0; off < 0x120; off += 4) {
                unsigned int d = *(volatile unsigned int*)(obj + (uintptr_t)off);
                if (d == (unsigned int)idx) log_hex("[G] index dword at off: ", (uintptr_t)off);
            }
        }
        log_hex_bytes("[G] hot bytes: ", (const void*)obj, 160);
    }

    // Lenient scan of the game image for TArray triples with plausible counts (find GNames).
    unsigned char* base = (unsigned char*)g_imageBase;
    size_t size = (size_t)(g_imageEnd - g_imageBase);
    if (size > 0x4000000ULL) size = 0x4000000ULL;
    int logged = 0;
    for (size_t off = 0; off + 16 <= size && logged < 24; off += 8) {
        uintptr_t p = *(volatile uintptr_t*)(base + off);
        unsigned int n = *(volatile unsigned int*)(base + off + 8);
        unsigned int m = *(volatile unsigned int*)(base + off + 12);
        if (p < 0x10000ULL || p >= 0x00007FFFFFFFFFFFULL || (p & 7)) continue;
        if (n < 5000U || n > 3000000U || m < n || m > 4000000U) continue;
        if ((uintptr_t)(base + off) == gaddr) continue;
        uintptr_t e0 = 0;
        if (!safe_read_u64(p, &e0)) continue;
        if (e0 < 0x10000ULL || (e0 & 7)) continue;
        uintptr_t w0 = 0;
        if (!safe_read_u64(e0, &w0)) continue;
        log_hex("[G] TArray global: ", (uintptr_t)(base + off));
        log_hex("[G] TArray data: ", p);
        log_hex("[G] TArray num: ", (uintptr_t)n);
        log_hex("[G] TArray max: ", (uintptr_t)m);
        log_hex("[G] TArray e0: ", e0);
        log_hex_bytes("[G] TArray e0 bytes: ", (const void*)e0, 32);
        logged++;
    }
    log_hex("[G] TArray logged: ", (uintptr_t)logged);
}

// ---- Probe E: resolve names via GObjects (RVA 0x21E2DC8) + GNames (RVA 0x21E2D80) ----
uintptr_t g_gobjData = 0, g_gnameData = 0;
unsigned int g_gobjNum = 0, g_gnameNum = 0;

int safe_read_bytes(uintptr_t addr, void* out, size_t len)
{
    if (addr < 0x10000ULL || addr + len > 0x00007FFFFFFFFFFFULL) return 0;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((const void*)addr, &mbi, sizeof(mbi)) == 0) return 0;
    if (mbi.State != MEM_COMMIT || !mem_is_readable(mbi.Protect)) return 0;
    uintptr_t regEnd = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
    if (addr + len > regEnd) return 0;
    const unsigned char* s = (const unsigned char*)addr;
    for (size_t i = 0; i < len; i++) ((unsigned char*)out)[i] = s[i];
    return 1;
}

// comp153: crash logger (vectored exception handler) + spawn argument overrides.
// Logs fault code/rip/rva/access address, the general registers and the stack words that point
// into the game image (a readable call chain), then lets the normal crash handling continue.
static volatile uintptr_t g_sampHero, g_sampCam; // tentative decl (defined at the hero sampler)
typedef struct { DWORD code; DWORD flags; void* rec; void* addr; DWORD nparams; DWORD pad; unsigned __int64 info[15]; } OL2EXREC;
typedef struct { OL2EXREC* rec; void* ctx; } OL2EXPTRS;
static volatile uintptr_t g_vehSpawnActor = 0;
static volatile int g_spnA7 = 1, g_spnA8 = 0, g_spnA9 = 0;
static volatile int g_spnOver11C = 0; static volatile uintptr_t g_spn11C = 0;
static volatile int g_cmpAll = 0; // comp157: cmpall=1 -> always run pc_cmp_actor after a spawn
static volatile int g_cmpCopyMiss = 0; // comp155: copymiss=1 -> after a template-less spawn copy hero-only fields (8-byte aligned, clobbers 4-byte fields: comp155 crashed at 0xD2A6B8)
static volatile int g_meshScan = 0, g_cpMs = 0; // comp159: meshscan=1 / cpms=1|2
static volatile int g_cpMesh = 0; // comp157: cpmesh=1 -> copy hero-only fields of each matching component into the new actor's component
static volatile int g_cp1[8]; static volatile int g_cp1N = 0; // comp156: cp1=ofs[,ofs...] -> copy only these 8-byte fields from the live hero to the new actor
static long ol2_veh(OL2EXPTRS* ep)
{
    if (!ep || !ep->rec || !ep->ctx) return 0;
    DWORD code = ep->rec->code;
    if (code != 0xC0000005UL && code != 0xC000001DUL && code != 0xC0000094UL && code != 0xC0000095UL) return 0;
    unsigned char* c = (unsigned char*)ep->ctx;
    uintptr_t rax = *(uintptr_t*)(c + 0x78), rcx = *(uintptr_t*)(c + 0x80), rdx = *(uintptr_t*)(c + 0x88), rbx = *(uintptr_t*)(c + 0x90);
    uintptr_t rsp = *(uintptr_t*)(c + 0x98), rbp = *(uintptr_t*)(c + 0xA0), rsi = *(uintptr_t*)(c + 0xA8), rdi = *(uintptr_t*)(c + 0xB0);
    uintptr_t r8 = *(uintptr_t*)(c + 0xB8), r9 = *(uintptr_t*)(c + 0xC0), r12 = *(uintptr_t*)(c + 0xD8), r13 = *(uintptr_t*)(c + 0xE0), r14 = *(uintptr_t*)(c + 0xE8), r15 = *(uintptr_t*)(c + 0xF0);
    uintptr_t rip = *(uintptr_t*)(c + 0xF8);
    log_hex("[CRASH] code: ", code);
    log_hex("[CRASH] rip: ", rip);
    log_hex("[CRASH] rva: ", rip - g_imageBase);
    log_hex("[CRASH] av op: ", ep->rec->nparams > 0 ? ep->rec->info[0] : 0);
    log_hex("[CRASH] av addr: ", ep->rec->nparams > 1 ? ep->rec->info[1] : 0);
    log_hex("[CRASH] rax: ", rax); log_hex("[CRASH] rcx: ", rcx); log_hex("[CRASH] rdx: ", rdx); log_hex("[CRASH] rbx: ", rbx);
    log_hex("[CRASH] rsp: ", rsp); log_hex("[CRASH] rbp: ", rbp); log_hex("[CRASH] rsi: ", rsi); log_hex("[CRASH] rdi: ", rdi);
    log_hex("[CRASH] r8: ", r8); log_hex("[CRASH] r9: ", r9); log_hex("[CRASH] r12: ", r12); log_hex("[CRASH] r13: ", r13); log_hex("[CRASH] r14: ", r14); log_hex("[CRASH] r15: ", r15);
    log_hex("[CRASH] spawn actor: ", g_vehSpawnActor);
    log_hex("[CRASH] hero: ", g_sampHero);
    uintptr_t v = 0;
    if (rcx > 0x10000ULL) {
        if (safe_read_bytes(rcx + 0x6680, &v, 8)) log_hex("[CRASH] rcx+6680: ", v);
        if (safe_read_bytes(rcx + 0x58, &v, 8)) log_hex("[CRASH] rcx+58: ", v);
        if (safe_read_bytes(rcx + 0x68, &v, 8)) log_hex("[CRASH] rcx+68: ", v);
    }
    if (rsp > 0x10000ULL) {
        int n = 0;
        for (int i = 0; i < 128 && n < 32; i++) {
            uintptr_t w = 0;
            if (!safe_read_bytes(rsp + (uintptr_t)i * 8, &w, 8)) break;
            if (g_imageBase && w >= g_imageBase && w < g_imageBase + 0x4000000ULL) { log_hex("[CRASH] stk rva: ", w - g_imageBase); n++; }
        }
    }
    return 0; // EXCEPTION_CONTINUE_SEARCH
}

static int fname_lookup(unsigned int idx, char* out, int outsz)
{
    out[0] = 0;
    if (idx == 0 || idx >= g_gnameNum || !g_gnameData) return 0;
    uintptr_t ent = *(volatile uintptr_t*)(g_gnameData + 8 * (uintptr_t)idx);
    if (ent < 0x10000ULL) return 0;
    const char* s = (const char*)(ent + 0x14);
    int n = 0;
    while (n < outsz - 1 && n < 48) {
        unsigned char c = (unsigned char)s[n];
        if (c == 0) { out[n] = 0; return n; }
        if (c < 0x20 || c > 0x7E) return 0;
        out[n] = (char)c;
        n++;
    }
    out[n] = 0;
    return n;
}

int str_contains_ci(const char* hay, const char* needle)
{
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (needle[j]) {
            char a = hay[i + j]; char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            j++;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static void probe_names(void)
{
    uintptr_t gaddr = g_imageBase + 0x21E2DC8ULL;
    uintptr_t naddr = g_imageBase + 0x21E2D80ULL;
    if (!safe_read_u64(gaddr, &g_gobjData) || !safe_read_u64(naddr, &g_gnameData)) { log_write("[N] globals unreadable"); return; }
    g_gobjNum = *(volatile unsigned int*)(gaddr + 8);
    g_gnameNum = *(volatile unsigned int*)(naddr + 8);
    log_hex("[N] gobjNum: ", g_gobjNum);
    log_hex("[N] gnameNum: ", g_gnameNum);
    char nm[64];
    // 1. Sanity: names of a few indices.
    for (unsigned int i = 0; i < 8; i++) { fname_lookup(i, nm, 64); log_write(nm[0] ? nm : "<bad>"); }
    for (unsigned int i = 0x80; i < 0x90; i++) { fname_lookup(i, nm, 64); log_write(nm[0] ? nm : "<bad>"); }

    // 2. Name-offset discovery on hot objects and first GObjects entries: test every 4-byte offset.
    int loggedHot = 0;
    for (int i = 0; i < 256 && loggedHot < 6; i++) {
        if (g_hot[i].obj && g_hot[i].count > 0) {
            uintptr_t obj = (uintptr_t)g_hot[i].obj;
            log_hex("[N] HOBOBJ: ", obj);
            loggedHot++;
            for (int off = 0; off < 0x100; off += 4) {
                unsigned int idx = *(volatile unsigned int*)(obj + (uintptr_t)off);
                if (idx >= 1 && idx < g_gnameNum && fname_lookup(idx, nm, 64) >= 2) {
                    char line[96]; int k = 0; const char* p = "[N]   cand off=0x";
                    while (p[k]) { line[k] = p[k]; k++; }
                    const char* hx = "0123456789ABCDEF";
                    line[k++] = hx[(off >> 4) & 15]; line[k++] = hx[off & 15];
                    const char* q = " name="; while (*q) line[k++] = *q++;
                    for (int t = 0; nm[t] && k < 94; t++) line[k++] = nm[t];
                    line[k] = 0; log_write(line);
                }
            }
        }
    }
    for (int i = 0; i < 4; i++) {
        uintptr_t obj = 0; safe_read_u64(g_gobjData + 8 * (uintptr_t)i, &obj); if (!obj) continue;
        log_hex("[N] ENTRYOBJ: ", obj);
        for (int off = 0; off < 0x100; off += 4) {
            unsigned int idx = *(volatile unsigned int*)(obj + (uintptr_t)off);
            if (idx >= 1 && idx < g_gnameNum && fname_lookup(idx, nm, 64) >= 2) {
                char line[96]; int k = 0; const char* p = "[N]   cand off=0x";
                while (*p) line[k++] = *p++;
                const char* hx = "0123456789ABCDEF";
                line[k++] = hx[(off >> 4) & 15]; line[k++] = hx[off & 15];
                const char* q = " name="; while (*q) line[k++] = *q++;
                for (int t = 0; nm[t] && k < 94; t++) line[k++] = nm[t];
                line[k] = 0; log_write(line);
            }
        }
    }

    // 3. For each candidate name offset, scan all GObjects and count keyword hits.
    static const char* keys[5] = { "hero", "pawn", "controller", "player", "camera" };
    int offs[17] = { 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x30, 0x34, 0x38, 0x3C, 0x44, 0x48, 0x4C, 0x50, 0x54, 0x58, 0x5C };
    for (int oi = 0; oi < 17; oi++) {
        int off = offs[oi]; int hits = 0, total = 0, shown = 0;
        for (unsigned int i = 0; i < g_gobjNum; i++) {
            uintptr_t obj = *(volatile uintptr_t*)(g_gobjData + 8 * (uintptr_t)i);
            if (obj < 0x10000ULL) continue;
            unsigned int idx = *(volatile unsigned int*)(obj + (uintptr_t)off);
            if (idx == 0 || idx >= g_gnameNum) continue;
            if (fname_lookup(idx, nm, 64) < 3) continue;
            total++;
            for (int k = 0; k < 5; k++) {
                if (str_contains_ci(nm, keys[k])) {
                    hits++;
                    if (shown < 5) {
                        char line[120]; int z = 0; const char* p = "[N] HIT off=0x";
                        while (*p) line[z++] = *p++; const char* hx = "0123456789ABCDEF";
                        line[z++] = hx[(off >> 4) & 15]; line[z++] = hx[off & 15];
                        p = " i="; while (*p) line[z++] = *p++;
                        // decimal i
                        char tmp[12]; int tl = 0; unsigned int v = i; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; }
                        while (tl) line[z++] = tmp[--tl];
                        p = " obj="; while (*p) line[z++] = *p++;
                        for (int sh = 60; sh >= 0; sh -= 4) { int nb = (int)(((uintptr_t)obj >> sh) & 15); line[z++] = nb < 10 ? (char)('0' + nb) : (char)('A' + nb - 10); }
                        p = " name="; while (*p) line[z++] = *p++;
                        for (int t = 0; nm[t] && z < 118; t++) line[z++] = nm[t];
                        line[z] = 0; log_write(line); shown++;
                    }
                    break;
                }
            }
        }
        char line[64]; int z = 0; const char* p = "[N] OFFRES off=0x"; while (*p) line[z++] = *p++;
        const char* hx = "0123456789ABCDEF"; line[z++] = hx[(off >> 4) & 15]; line[z++] = hx[off & 15];
        p = " valid="; while (*p) line[z++] = *p++;
        char tmp[12]; int tl = 0; unsigned int v = total; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; } while (tl) line[z++] = tmp[--tl];
        p = " hits="; while (*p) line[z++] = *p++;
        tl = 0; v = hits; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; } while (tl) line[z++] = tmp[--tl];
        line[z] = 0; log_write(line);
    }
}

// ---- Probe F: dump full name table to file + deep object layout analysis ----
static char nm_scratch_global[96];
void names2_load_globals(void)
{
    // comp82: a joining client can get a world event before the module base is resolved (first hook);
    // dereferencing g_imageBase + RVA with g_imageBase == 0 crashed the client (AV 0xc93d).
    if (!g_imageBase) { g_gobjData = 0; g_gnameData = 0; g_gobjNum = 0; g_gnameNum = 0; return; }
    uintptr_t gaddr = g_imageBase + 0x21E2DC8ULL;
    uintptr_t naddr = g_imageBase + 0x21E2D80ULL;
    safe_read_u64(gaddr, &g_gobjData); safe_read_u64(naddr, &g_gnameData);
    g_gobjNum = *(volatile unsigned int*)(gaddr + 8);
    g_gnameNum = *(volatile unsigned int*)(naddr + 8);
}

static void names2_dump_table(void)
{
    char path[260]; int k = 0;
    while (g_logPath[k] && k < 240) { path[k] = g_logPath[k]; k++; }
    path[k] = 0;
    while (k > 0 && path[k - 1] != '\\' && path[k - 1] != '/') k--;
    const char* suffix = "outlast2_names.txt";
    for (int i = 0; suffix[i] && k < 258; i++) path[k++] = suffix[i];
    path[k] = 0;
    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { log_write("[N2] names file open failed"); return; }
    char buf[300];
    for (unsigned int i = 0; i < g_gnameNum; i++) {
        char nm[80]; int l = (i == 0) ? 0 : fname_lookup(i, nm, 80);
        int n = 0;
        unsigned int v = i; char tmp[12]; int tl = 0;
        if (!v) tmp[tl++] = '0';
        while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; }
        while (tl) buf[n++] = tmp[--tl];
        buf[n++] = '\t';
        if (l > 0) { for (int t = 0; nm[t] && n < 280; t++) buf[n++] = nm[t]; }
        else { const char* bad = "<bad>"; while (*bad) buf[n++] = *bad++; }
        buf[n++] = '\r'; buf[n++] = '\n';
        DWORD wr = 0; WriteFile(h, buf, (DWORD)n, &wr, NULL);
    }
    CloseHandle(h);
    log_hex("[N2] names written: ", g_gnameNum);
}

static void names2_dump_obj(const char* tag, uintptr_t obj)
{
    log_hex(tag, obj);
    log_hex_bytes("[N2] bytes: ", (const void*)obj, 256);
    char nm[80];
    for (int off = 0; off < 0x100; off += 4) {
        unsigned int idx = *(volatile unsigned int*)(obj + (uintptr_t)off);
        if (idx == 0 || idx >= g_gnameNum) continue;
        int l = fname_lookup(idx, nm, 80);
        if (l >= 2) {
            char line[140]; int z = 0; const char* p = "[N2] dword-name off=0x";
            while (*p) line[z++] = *p++; const char* hx = "0123456789ABCDEF";
            line[z++] = hx[(off >> 4) & 15]; line[z++] = hx[off & 15];
            p = " idx="; while (*p) line[z++] = *p++;
            char tmp[12]; int tl = 0; unsigned int v = idx; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; } while (tl) line[z++] = tmp[--tl];
            p = " name="; while (*p) line[z++] = *p++;
            for (int t = 0; nm[t] && z < 138; t++) line[z++] = nm[t];
            line[z] = 0; log_write(line);
        }
    }
    for (int off = 0; off < 0x100; off += 8) {
        uintptr_t pv = *(volatile uintptr_t*)(obj + (uintptr_t)off);
        if (pv < 0x10000ULL || pv >= 0x00007FFFFFFFFFFFULL || (pv & 7)) continue;
        char nb[48];
        if (safe_read_bytes(pv + 0x14, nb, 40)) {
            int l = 0; while (l < 36 && nb[l] >= 0x20 && nb[l] <= 0x7E) l++;
            if (l >= 3 && (l == 36 || nb[l] == 0)) {
                nb[l] = 0;
                char line[140]; int z = 0; const char* p = "[N2] qword-name off=0x";
                while (*p) line[z++] = *p++; const char* hx = "0123456789ABCDEF";
                line[z++] = hx[(off >> 4) & 15]; line[z++] = hx[off & 15];
                p = " ptr="; while (*p) line[z++] = *p++;
                for (int sh = 60; sh >= 0; sh -= 4) { int nb2 = (int)((pv >> sh) & 15); line[z++] = nb2 < 10 ? (char)('0' + nb2) : (char)('A' + nb2 - 10); }
                p = " str="; while (*p) line[z++] = *p++;
                for (int t = 0; nb[t] && z < 138; t++) line[z++] = nb[t];
                line[z] = 0; log_write(line);
            }
        }
    }
}

static void probe_names2(void)
{
    names2_load_globals();
    log_hex("[N2] gobjNum: ", g_gobjNum); log_hex("[N2] gnameNum: ", g_gnameNum);
    names2_dump_table();
    int logged = 0;
    for (int i = 0; i < 256 && logged < 6; i++) {
        if (g_hot[i].obj && g_hot[i].count > 0) { names2_dump_obj("[N2] HOTOBJ: ", (uintptr_t)g_hot[i].obj); logged++; }
    }
    for (int i = 0; i < 8; i++) {
        uintptr_t obj = 0; safe_read_u64(g_gobjData + 8 * (uintptr_t)i, &obj); if (obj) names2_dump_obj("[N2] ENTRYOBJ: ", obj);
    }
    log_hex("[N3] gnameData: ", g_gnameData);
    for (unsigned int di = 0; di < 4; di++) {
        uintptr_t e = 0;
        if (safe_read_u64(g_gnameData + 8 * (uintptr_t)di, &e)) {
            log_hex("[N3] data[i]: ", e);
            unsigned char eb[40];
            if (e >= 0x10000ULL && safe_read_bytes(e, eb, 40)) log_hex_bytes("[N3] data[i] bytes: ", eb, 40);
        }
    }
    // Keyword scan across all objects for every dword offset 0x00..0xFC.
    static const char* keys[6] = { "hero", "pawn", "controller", "player", "camera", "blake" };
    for (int off = 0; off < 0x100; off += 4) {
        int valid = 0, hits = 0, shown = 0;
        for (unsigned int i = 0; i < g_gobjNum; i++) {
            uintptr_t obj = *(volatile uintptr_t*)(g_gobjData + 8 * (uintptr_t)i);
            if (obj < 0x10000ULL) continue;
            unsigned int idx = *(volatile unsigned int*)(obj + (uintptr_t)off);
            if (idx == 0 || idx >= g_gnameNum) continue;
            int l = fname_lookup(idx, nm_scratch_global, 80);
            if (l < 3) continue;
            valid++;
            for (int k = 0; k < 6; k++) {
                if (str_contains_ci(nm_scratch_global, keys[k])) {
                    hits++;
                    if (shown < 6) {
                        char line[140]; int z = 0; const char* p = "[N2] HIT off=0x";
                        while (*p) line[z++] = *p++; const char* hx = "0123456789ABCDEF";
                        line[z++] = hx[(off >> 4) & 15]; line[z++] = hx[off & 15];
                        char tmp[12]; int tl = 0; unsigned int v = i; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; }
                        p = " i="; while (*p) line[z++] = *p++; while (tl) line[z++] = tmp[--tl];
                        p = " obj="; while (*p) line[z++] = *p++;
                        for (int sh = 60; sh >= 0; sh -= 4) { int nb2 = (int)(((uintptr_t)obj >> sh) & 15); line[z++] = nb2 < 10 ? (char)('0' + nb2) : (char)('A' + nb2 - 10); }
                        p = " name="; while (*p) line[z++] = *p++;
                        for (int t = 0; nm_scratch_global[t] && z < 138; t++) line[z++] = nm_scratch_global[t];
                        line[z] = 0; log_write(line); shown++;
                    }
                    break;
                }
            }
        }
        if (valid > 0 || hits > 0) {
            char line[80]; int z = 0; const char* p = "[N2] OFF off=0x"; while (*p) line[z++] = *p++;
            const char* hx = "0123456789ABCDEF"; line[z++] = hx[(off >> 4) & 15]; line[z++] = hx[off & 15];
            p = " valid="; while (*p) line[z++] = *p++;
            char tmp[12]; int tl = 0; unsigned int v = valid; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; } while (tl) line[z++] = tmp[--tl];
            p = " hits="; while (*p) line[z++] = *p++;
            tl = 0; v = hits; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; } while (tl) line[z++] = tmp[--tl];
            line[z] = 0; log_write(line);
        }
    }
}

// ---- Probe G: raw bytes of GNames entries to learn the real FNameEntry layout ----
static void probe_names3(void)
{
    names2_load_globals();
    log_hex("[E] gnameData: ", g_gnameData); log_hex("[E] gnameNum: ", g_gnameNum);
    log_hex("[E] gobjData: ", g_gobjData); log_hex("[E] gobjNum: ", g_gobjNum);
    static const unsigned int idxs[28] = { 0,1,2,3,4,5,6,7,8,9,10,50,100,500,1000,2000,3000,4000,5000,5500,5696,6000,10000,20000,30000,40000,50000,60000 };
    for (int k = 0; k < 28; k++) {
        unsigned int i = idxs[k];
        uintptr_t ent = 0;
        if (!safe_read_u64(g_gnameData + 8 * (uintptr_t)i, &ent)) { log_hex("[E] ent unreadable at idx: ", i); continue; }
        log_hex("[E] idx: ", i);
        log_hex("[E] ent: ", ent);
        unsigned char buf[64];
        if (ent >= 0x10000ULL && safe_read_bytes(ent, buf, 64)) {
            log_hex_bytes("[E] ent bytes: ", buf, 64);
        } else {
            log_write("[E] ent bytes unreadable");
        }
    }
}

// ---- Probe K: find live OLHero / OLPawn / OLHeroCamera / OLPlayerController objects and dump them ----
static int str_eq(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void dump_big(const char* tag, uintptr_t obj, int total)
{
    for (int off = 0; off < total; off += 256) {
        int n = total - off; if (n > 256) n = 256;
        log_hex_bytes(tag, (const void*)(obj + (uintptr_t)off), n);
    }
}

static void probe_hero_objects(void)
{
    names2_load_globals();
    log_hex("[K] gobjNum: ", g_gobjNum); log_hex("[K] gnameNum: ", g_gnameNum);
    static const char* targets[7] = { "OLHero", "OLPawn", "OLHeroCamera", "OLPlayerController", "OLCharacterProxy", "OLPawnLynn", "OLPawnJessica" };
    int matches = 0, dumps = 0;
    for (unsigned int i = 0; i < g_gobjNum; i++) {
        uintptr_t obj = *(volatile uintptr_t*)(g_gobjData + 8 * (uintptr_t)i);
        if (obj < 0x10000ULL) continue;
        for (int off = 0; off < 0x180; off += 4) {
            unsigned int idx = *(volatile unsigned int*)(obj + (uintptr_t)off);
            if (idx == 0 || idx >= g_gnameNum) continue;
            char nm[64];
            if (fname_lookup(idx, nm, 64) < 4) continue;
            int hit = 0;
            for (int t = 0; t < 7; t++) if (str_eq(nm, targets[t])) { hit = 1; break; }
            if (!hit) continue;
            matches++;
            char line[140]; int z = 0; const char* p = "[K] MATCH i=";
            while (*p) line[z++] = *p++;
            char tmp[12]; int tl = 0; unsigned int v = i; if (!v) tmp[tl++] = '0'; while (v) { tmp[tl++] = (char)('0' + v % 10); v /= 10; } while (tl) line[z++] = tmp[--tl];
            p = " obj="; while (*p) line[z++] = *p++;
            for (int sh = 60; sh >= 0; sh -= 4) { int nb = (int)(((uintptr_t)obj >> sh) & 15); line[z++] = nb < 10 ? (char)('0' + nb) : (char)('A' + nb - 10); }
            p = " off=0x"; while (*p) line[z++] = *p++; const char* hx = "0123456789ABCDEF";
            line[z++] = hx[(off >> 4) & 15]; line[z++] = hx[off & 15];
            p = " name="; while (*p) line[z++] = *p++;
            for (int t2 = 0; nm[t2] && z < 138; t2++) line[z++] = nm[t2];
            line[z] = 0; log_write(line);
            if (dumps < 10) {
                dumps++;
                log_hex("[K] DUMP obj: ", obj);
                dump_big("[K] bytes: ", obj, 0x600);
            }
            break; // one name match per object is enough
        }
    }
    log_hex("[K] total matches: ", (uintptr_t)matches);
}

// ---- Probe L: two dumps of the live OLHero object (A/B) to diff location/rotation ----
static uintptr_t find_live_hero(void)
{
    for (unsigned int i = 0; i < g_gobjNum; i++) {
        uintptr_t obj = *(volatile uintptr_t*)(g_gobjData + 8 * (uintptr_t)i);
        if (obj < 0x10000ULL) continue;
        unsigned int idx = *(volatile unsigned int*)(obj + 0x50);
        if (idx == 0 || idx >= g_gnameNum) continue;
        char nm[64];
        if (fname_lookup(idx, nm, 64) < 4) continue;
        if (str_eq(nm, "OLHero")) {
            log_hex("[L] hero index: ", i);
            log_hex("[L] hero obj: ", obj);
            return obj;
        }
    }
    return 0;
}

static void probe_hero_diff(void)
{
    names2_load_globals();
    log_hex("[L] gobjNum: ", g_gobjNum); log_hex("[L] gnameNum: ", g_gnameNum);
    uintptr_t hero = find_live_hero();
    if (!hero) { log_write("[L] hero not found"); return; }
    dump_big("[L] A: ", hero, 0x2000);
    log_write("[L] dump A done, sleeping 6500 ms");
    Sleep(6500);
    dump_big("[L] B: ", hero, 0x2000);
    log_write("[L] dump B done");
}

// ---- Probe M: watch OLHero and OLHeroCamera for the first change (intro -> gameplay) ----
#define PM_SZ 0x3000
static unsigned char pm_prevH[PM_SZ], pm_curH[PM_SZ], pm_prevC[PM_SZ], pm_curC[PM_SZ];
static int pm_hasPrevH = 0, pm_hasPrevC = 0, pm_dumpedH = 0, pm_dumpedC = 0;

static int pm_snapshot(uintptr_t obj, unsigned char* dst)
{
    int okChunks = 0;
    for (int off = 0; off < PM_SZ; off += 256) {
        if (safe_read_bytes(obj + (uintptr_t)off, dst + off, 256)) okChunks++;
        else memset(dst + off, 0, 256);
    }
    return okChunks;
}

static unsigned long pm_hash(const unsigned char* p)
{
    unsigned long h = 2166136261UL;
    for (int i = 0; i < PM_SZ; i++) { h ^= p[i]; h *= 16777619UL; }
    return h;
}

static int pm_memeq(const unsigned char* a, const unsigned char* b)
{
    for (int i = 0; i < PM_SZ; i++) if (a[i] != b[i]) return 0;
    return 1;
}

static uintptr_t find_live_by_name(const char* want)
{
    for (unsigned int i = 0; i < g_gobjNum; i++) {
        uintptr_t obj = *(volatile uintptr_t*)(g_gobjData + 8 * (uintptr_t)i);
        if (obj < 0x10000ULL) continue;
        unsigned int idx = *(volatile unsigned int*)(obj + 0x50);
        if (idx == 0 || idx >= g_gnameNum) continue;
        char nm[64];
        if (fname_lookup(idx, nm, 64) < 4) continue;
        if (str_eq(nm, want)) return obj;
    }
    return 0;
}

static void probe_watch_hero(int iterations)
{
    names2_load_globals();
    log_hex("[M] gobjNum: ", g_gobjNum);
    for (int it = 0; it < iterations; it++) {
        uintptr_t hero = find_live_by_name("OLHero");
        uintptr_t cam = find_live_by_name("OLHeroCamera");
        unsigned long hh = 0, hc = 0; int ch = 0, cc = 0;
        if (hero) { ch = pm_snapshot(hero, pm_curH); hh = pm_hash(pm_curH); }
        if (cam) { cc = pm_snapshot(cam, pm_curC); hc = pm_hash(pm_curC); }
        log_hex("[M] it: ", (uintptr_t)it);
        log_hex("[M] hero: ", hero);
        log_hex("[M] hero chunks: ", (uintptr_t)ch);
        log_hex("[M] hero hash: ", hh);
        log_hex("[M] cam hash: ", hc);
        if (hero && pm_hasPrevH && !pm_memeq(pm_prevH, pm_curH)) {
            log_hex("[M] HERO CHANGED at iter: ", (uintptr_t)it);
            if (!pm_dumpedH) {
                pm_dumpedH = 1;
                log_hex("[M] hero obj: ", hero);
                for (int off = 0; off < PM_SZ; off += 256) log_hex_bytes("[M] P: ", pm_prevH + off, 256);
                for (int off = 0; off < PM_SZ; off += 256) log_hex_bytes("[M] C: ", pm_curH + off, 256);
                log_write("[M] hero dumps done");
            }
        }
        if (cam && pm_hasPrevC && !pm_memeq(pm_prevC, pm_curC)) {
            log_hex("[M] CAM CHANGED at iter: ", (uintptr_t)it);
            if (!pm_dumpedC) {
                pm_dumpedC = 1;
                log_hex("[M] cam obj: ", cam);
                for (int off = 0; off < PM_SZ; off += 256) log_hex_bytes("[M] CP: ", pm_prevC + off, 256);
                for (int off = 0; off < PM_SZ; off += 256) log_hex_bytes("[M] CC: ", pm_curC + off, 256);
                log_write("[M] cam dumps done");
            }
        }
        if (hero && ch == PM_SZ / 256) { memcpy(pm_prevH, pm_curH, PM_SZ); pm_hasPrevH = 1; }
        if (cam && cc == PM_SZ / 256) { memcpy(pm_prevC, pm_curC, PM_SZ); pm_hasPrevC = 1; }
        Sleep(2000);
    }
    log_write("[M] watch done");
}

// ---- Probe N: externally-triggered snapshots of the live OLHero object (ol2_probe_cmd.txt) ----
static uintptr_t pn_guarded_find(const char* want)
{
    for (unsigned int i = 0; i < g_gobjNum; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        unsigned char b[8];
        if (!safe_read_bytes(obj + 0x50, b, 8)) continue;
        unsigned int idx = *(unsigned int*)b;
        if (idx == 0 || idx >= g_gnameNum) continue;
        char nm[64];
        if (fname_lookup(idx, nm, 64) < 4) continue;
        if (str_eq(nm, want)) return obj;
    }
    return 0;
}

static int pn_read_cmd(char* buf, int cap)
{
    char path[260]; int k = 0;
    while (g_logPath[k] && k < 240) { path[k] = g_logPath[k]; k++; }
    path[k] = 0;
    while (k > 0 && path[k - 1] != '\\' && path[k - 1] != '/') k--;
    const char* nm = "ol2_probe_cmd.txt";
    for (int i = 0; nm[i] && k < 258; i++) path[k++] = nm[i];
    path[k] = 0;
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD got = 0; ReadFile(h, buf, (DWORD)(cap - 1), &got, NULL);
    CloseHandle(h);
    buf[got] = 0;
    return (int)got;
}

static void probe_snap_cmd(void)
{
    names2_load_globals();
    log_hex("[S] gobjNum: ", g_gobjNum);
    uintptr_t hero = pn_guarded_find("OLHero");
    log_hex("[S] hero obj: ", hero);
    int lastSnap = 0;
    char buf[256];
    for (int tick = 0; tick < 1800; tick++) {
        Sleep(250);
        if (!pn_read_cmd(buf, 256)) continue;
        int snap = 0, found = 0;
        for (int i = 0; buf[i]; i++) {
            if (buf[i] == 's' && buf[i+1] == 'n' && buf[i+2] == 'a' && buf[i+3] == 'p' && buf[i+4] == '=') {
                int v = 0, j = i + 5;
                while (buf[j] >= '0' && buf[j] <= '9') { v = v * 10 + (buf[j] - '0'); j++; }
                if (j > i + 5) { snap = v; found = 1; }
            }
        }
        if (!found || snap == lastSnap || snap <= 0) continue;
        lastSnap = snap;
        int valid = 0;
        if (hero) {
            unsigned char nb[4];
            if (safe_read_bytes(hero + 0x50, nb, 4)) {
                unsigned int idx = *(unsigned int*)nb; char nm[64];
                if (idx != 0 && idx < g_gnameNum && fname_lookup(idx, nm, 64) >= 4 && str_eq(nm, "OLHero")) valid = 1;
            }
        }
        if (!valid) { log_write("[S] rescan hero"); hero = pn_guarded_find("OLHero"); }
        log_hex("[S] snap: ", (uintptr_t)snap);
        log_hex("[S] hero: ", hero);
        if (hero) {
            for (int off = 0; off < 0x2000; off += 256) {
                unsigned char ch[256];
                if (!safe_read_bytes(hero + (uintptr_t)off, ch, 256)) memset(ch, 0, 256);
                log_hex_bytes("[S] D:", ch, 256);
            }
        }
        log_write("[S] done");
    }
    log_write("[S] snap probe end");
}

// ---- Probe O: command console (scan / use=0xADDR / snap=N) with guarded reads ----
int pc_find(const char* buf, const char* key, int* after)
{
    for (int i = 0; buf[i]; i++) {
        int j = 0;
        while (key[j] && buf[i + j] == key[j]) j++;
        if (!key[j]) { if (after) *after = i + j; return 1; }
    }
    return 0;
}

int pc_parse_num(const char* s, int base, uintptr_t* out)
{
    uintptr_t v = 0; int n = 0;
    for (;;) {
        char c = *s;
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else break;
        v = v * (uintptr_t)base + (uintptr_t)d; n++; s++;
    }
    if (!n) return 0;
    *out = v; return 1;
}

// comp153: cmp=<actorHex> compares the live hero (g_sampHero) with another actor: class, component
// array and every 8-byte field in 0x0..0x400 that is zero on one and non-zero on the other.
static int pc_streq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int pc_ptr_class_name(uintptr_t p, char* out, int n) { out[0] = 0; uintptr_t cp = 0; if (p < 0x10000 || !g_gnameData || g_gnameNum <= 1000) return 0; if (!safe_read_bytes(p + 0x58, &cp, 8) || cp < 0x10000) return 0; return pc_obj_name_guarded(cp, g_gnameData, g_gnameNum, out, n) > 0 ? 1 : 0; }
// comp159: for each SkeletalMeshComponent pair, list the 4-byte-aligned fields that hold pointers to mesh/animation/material/physics objects
static void pc_mesh_scan(uintptr_t other)
{
    names2_load_globals();
    uintptr_t hero = g_sampHero; if (!hero) return;
    uintptr_t ha = 0, oa = 0; unsigned int hn = 0, on = 0;
    safe_read_bytes(hero + 0x68, &ha, 8); safe_read_bytes(hero + 0x70, &hn, 4);
    safe_read_bytes(other + 0x68, &oa, 8); safe_read_bytes(other + 0x70, &on, 4);
    unsigned int nc = hn < on ? hn : on;
    for (unsigned int i = 0; i < nc && i < 40; i++) {
        uintptr_t hp = 0, op = 0;
        if (!safe_read_bytes(ha + 8 * i, &hp, 8) || !safe_read_bytes(oa + 8 * i, &op, 8) || !hp || !op) continue;
        char cn[56]; if (!pc_ptr_class_name(hp, cn, 56) || !pc_streq(cn, "SkeletalMeshComponent")) continue;
        log_hex("[MS] comp i: ", (uintptr_t)i); log_hex("[MS] hero comp: ", hp); log_hex("[MS] other comp: ", op);
        for (int off = 0; off < 0x800; off += 4) {
            uintptr_t p = 0, q = 0;
            if (!safe_read_bytes(hp + off, &p, 8)) break;
            char pn[56]; if (p < 0x10000 || !pc_ptr_class_name(p, pn, 56)) continue;
            if (!(pc_find(pn, "SkeletalMesh", 0) || pc_find(pn, "Anim", 0) || pc_find(pn, "Physics", 0) || pc_find(pn, "Material", 0))) continue;
            safe_read_bytes(op + off, &q, 8);
            log_hex("[MS] ofs: ", (uintptr_t)off); log_hex("[MS] hero val: ", p); log_hex("[MS] other val: ", q); log_write("[MS] ptr class: "); log_write(pn); log_write("\n");
            if (g_cpMs) {
                int want = g_cpMs == 1; // 1: copy all mesh-class pointers that are null on the new component; 2: only SkeletalMesh/Anim/Physics (skip Material)
                if (want && g_cpMs == 2 && pc_find(pn, "Material", 0)) want = 0;
                if (want && !q) { int ok = safe_write_bytes(op + off, &p, 8); log_hex("[MC] copied ofs: ", (uintptr_t)off); log_hex("[MC] write ok: ", (uintptr_t)ok); }
            }
        }
    }
}
static void pc_cmp_actor(uintptr_t other)
{
    if (other < 0x10000ULL) { log_write("[CMP] no actor"); return; }
    names2_load_globals();
    uintptr_t hero = g_sampHero;
    if (!hero) { log_write("[CMP] no hero yet"); return; }
    log_hex("[CMP] hero: ", hero); log_hex("[CMP] other: ", other);
    uintptr_t hc = 0, oc = 0; safe_read_bytes(hero + 0x58, &hc, 8); safe_read_bytes(other + 0x58, &oc, 8);
    log_hex("[CMP] hero class: ", hc); log_hex("[CMP] other class: ", oc);
    { uintptr_t cam = 0; if (safe_read_bytes(hero + 0x6680, &cam, 8)) { log_hex("[CMP] hero+6680: ", cam); uintptr_t cc = 0; char cn[56]; cn[0] = 0; if (cam && safe_read_bytes(cam + 0x58, &cc, 8) && g_gnameData && g_gnameNum > 1000 && pc_obj_name_guarded(cc, g_gnameData, g_gnameNum, cn, 56) > 0) { log_write("[CMP] hero+6680 class: "); log_write(cn); log_write("\n"); } } }
    int n = 0, n2 = 0, n3 = 0;
    for (int off = 0; off < 0x8000; off += 8) {
        uintptr_t a = 0, b = 0; if (!safe_read_bytes(hero + off, &a, 8) || !safe_read_bytes(other + off, &b, 8)) break;
        if (a && !b) { if (n < 48) { log_hex("[CMP] hero-only ofs: ", (uintptr_t)off); log_hex("[CMP] hero val: ", a); } n++; }
        else if (!a && b) { if (n2 < 24) { log_hex("[CMP] other-only ofs: ", (uintptr_t)off); log_hex("[CMP] other val: ", b); } n2++; }
        else if (a != b && a && b) { if (n3 < 24) { log_hex("[CMP] diff ofs: ", (uintptr_t)off); log_hex("[CMP] diff hero: ", a); log_hex("[CMP] diff other: ", b); } n3++; }
    }
    log_hex("[CMP] diff total: ", (uintptr_t)n3);
    log_hex("[CMP] hero-only total: ", (uintptr_t)n); log_hex("[CMP] other-only total: ", (uintptr_t)n2);
    uintptr_t ha = 0, oa = 0; unsigned int hn = 0, on = 0;
    safe_read_bytes(hero + 0x68, &ha, 8); safe_read_bytes(hero + 0x70, &hn, 4);
    safe_read_bytes(other + 0x68, &oa, 8); safe_read_bytes(other + 0x70, &on, 4);
    log_hex("[CMP] hero comps ptr: ", ha); log_hex("[CMP] hero comps count: ", hn);
    log_hex("[CMP] other comps ptr: ", oa); log_hex("[CMP] other comps count: ", on);
    for (unsigned int i = 0; i < hn && i < 16; i++) {
        uintptr_t cp = 0; if (!safe_read_bytes(ha + 8 * i, &cp, 8) || !cp) continue;
        char nm[56]; nm[0] = 0; if (g_gnameData && g_gnameNum > 1000) pc_obj_name_guarded(cp, g_gnameData, g_gnameNum, nm, 56);
        log_hex("[CMP] hero comp i: ", (uintptr_t)i); log_hex("[CMP] hero comp ptr: ", cp); log_write("[CMP] hero comp name: "); log_write(nm); log_write("\n");
    }
    for (unsigned int i = 0; i < on && i < 16; i++) {
        uintptr_t cp = 0; if (!safe_read_bytes(oa + 8 * i, &cp, 8) || !cp) continue;
        char nm[56]; nm[0] = 0; if (g_gnameData && g_gnameNum > 1000) pc_obj_name_guarded(cp, g_gnameData, g_gnameNum, nm, 56);
        log_hex("[CMP] other comp i: ", (uintptr_t)i); log_hex("[CMP] other comp ptr: ", cp); log_write("[CMP] other comp name: "); log_write(nm); log_write("\n");
    }
    // comp157: field diff for matching component pairs (same index, same class name) -> tells what a new OLHero component lacks
    unsigned int nc = hn < on ? hn : on;
    for (unsigned int i = 0; i < nc && i < 40; i++) {
        uintptr_t hp = 0, op = 0;
        if (!safe_read_bytes(ha + 8 * i, &hp, 8) || !safe_read_bytes(oa + 8 * i, &op, 8) || !hp || !op) continue;
        char hnm[56], onm[56]; hnm[0] = 0; onm[0] = 0;
        if (g_gnameData && g_gnameNum > 1000) { pc_obj_name_guarded(hp, g_gnameData, g_gnameNum, hnm, 56); pc_obj_name_guarded(op, g_gnameData, g_gnameNum, onm, 56); }
        if (!hnm[0] || !pc_streq(hnm, onm)) continue;
        log_hex("[CD] comp i: ", (uintptr_t)i); log_write("[CD] comp name: "); log_write(hnm); log_write("\n");
        int m = 0, m2 = 0, m3 = 0;
        for (int off = 0; off < 0x600; off += 8) {
            uintptr_t a = 0, b = 0; if (!safe_read_bytes(hp + off, &a, 8) || !safe_read_bytes(op + off, &b, 8)) break;
            if (a && !b) { if (m < 24) { log_hex("[CD] hero-only ofs: ", (uintptr_t)off); log_hex("[CD] hero val: ", a); } m++; }
            else if (!a && b) { if (m2 < 8) { log_hex("[CD] other-only ofs: ", (uintptr_t)off); log_hex("[CD] other val: ", b); } m2++; }
            else if (a != b && a && b) { if (m3 < 12) { log_hex("[CD] diff ofs: ", (uintptr_t)off); log_hex("[CD] diff hero: ", a); log_hex("[CD] diff other: ", b); } m3++; }
        }
        log_hex("[CD] hero-only total: ", (uintptr_t)m); log_hex("[CD] other-only total: ", (uintptr_t)m2); log_hex("[CD] diff total: ", (uintptr_t)m3);
        if (g_cpMesh) { // copy hero-only 8-byte fields of this component (zero on the new one) from the hero component
            int copied = 0;
            for (int off = 0; off < 0x600; off += 8) {
                uintptr_t a = 0, b = 0;
                if (!safe_read_bytes(hp + off, &a, 8) || !safe_read_bytes(op + off, &b, 8)) break;
                if (a && !b && safe_write_bytes(op + off, &a, 8)) { copied++; log_hex("[CM] copied ofs: ", (uintptr_t)off); log_hex("[CM] val: ", a); }
            }
            log_hex("[CM] fields copied: ", (uintptr_t)copied);
        }
    }
}

static void pc_cmp(const char* s)
{
    uintptr_t other = 0;
    if (!pc_parse_num(s, 16, &other)) { log_write("[CMP] bad arg"); return; }
    pc_cmp_actor(other);
}

static void pc_scan(void)
{
    names2_load_globals();
    log_hex("[C] gobjNum: ", g_gobjNum);
    log_hex("[C] gnameNum: ", g_gnameNum);
    static const char* names[6] = { "OLHero", "OLPawn", "OLHeroCamera", "OLPlayerController", "OLCharacterProxy", "OLPawnJessica" };
    int total = 0;
    for (unsigned int i = 0; i < g_gobjNum; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        unsigned char b[20];
        if (!safe_read_bytes(obj + 0x40, b, 20)) continue;
        unsigned int own = *(unsigned int*)b;
        unsigned int idx = *(unsigned int*)(b + 0x10);
        if (idx == 0 || idx >= g_gnameNum) continue;
        char nm[64];
        if (fname_lookup(idx, nm, 64) < 4) continue;
        for (int k = 0; k < 6; k++) {
            if (str_eq(nm, names[k])) {
                log_hex("[C] M i: ", (uintptr_t)i);
                log_hex("[C] M obj: ", obj);
                log_hex("[C] M own: ", (uintptr_t)own);
                log_write(nm);
                total++;
                break;
            }
        }
    }
    log_hex("[C] scan matches: ", (uintptr_t)total);
}

int pc_obj_name_guarded(uintptr_t obj, uintptr_t nd, unsigned int nn, char* nm, int cap)
{
    unsigned char b[8];
    if (!safe_read_bytes(obj + 0x50, b, 8)) return 0;
    unsigned int idx = *(unsigned int*)b;
    if (idx == 0 || idx >= nn || !nd) return 0;
    uintptr_t ent = 0;
    if (!safe_read_bytes(nd + 8 * (uintptr_t)idx, &ent, 8)) return 0;
    if (ent < 0x10000ULL) return 0;
    unsigned char nb[56];
    if (!safe_read_bytes(ent + 0x14, nb, 56)) return 0;
    int n = 0;
    while (n < 55 && n < cap - 1) { unsigned char c = nb[n]; if (c == 0) break; if (c < 0x20 || c > 0x7E) return 0; nm[n] = (char)c; n++; }
    nm[n] = 0;
    return n;
}

static void pc_find_kw(const char* kw)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    log_hex("[C] find gobjNum: ", (uintptr_t)gn);
    log_write(kw);
    int total = 0, shown = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56];
        if (pc_obj_name_guarded(obj, nd, nn, nm, 56) < 3) continue;
        if (str_contains_ci(nm, kw)) {
            total++;
            if (shown < 80) {
                shown++;
                log_hex("[K] i: ", (uintptr_t)i);
                log_hex("[K] obj: ", obj);
                log_write(nm);
            }
        }
    }
    log_hex("[C] find matches: ", (uintptr_t)total);
}

static void pc_sweep_kw(const char* kw)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    log_hex("[C] sweep gobjNum: ", (uintptr_t)gn);
    log_write(kw);
    int total = 0, shown = 0;
    for (unsigned int i = gn; i > 0; i--) { // newest (live) objects first
        unsigned int ii = i - 1;
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)ii, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56];
        if (pc_obj_name_guarded(obj, nd, nn, nm, 56) < 3) continue;
        if (!str_contains_ci(nm, kw)) continue;
        total++;
        if (shown >= 40) continue;
        float loc[3];
        if (!safe_read_bytes(obj + 0x88, loc, 12)) continue;
        int ok = 1;
        for (int k = 0; k < 3; k++) if (!(loc[k] > -1.0e6f && loc[k] < 1.0e6f)) ok = 0;
        if (!ok) continue;
        if (loc[0] == 0.0f && loc[1] == 0.0f && loc[2] == 0.0f) continue; // skip class defaults / objects without a location
        shown++;
        log_hex("[W] i: ", (uintptr_t)ii);
        log_hex("[W] obj: ", obj);
        log_hex("[W] x*100: ", (uintptr_t)(long)(loc[0] * 100.0f));
        log_hex("[W] y*100: ", (uintptr_t)(long)(loc[1] * 100.0f));
        log_hex("[W] z*100: ", (uintptr_t)(long)(loc[2] * 100.0f));
        log_write(nm);
    }
    log_hex("[C] sweep matches: ", (uintptr_t)total);
    log_hex("[C] sweep with loc: ", (uintptr_t)shown);
}

int safe_write_bytes(uintptr_t addr, const void* src, size_t len);

char* pd_str(char* p, const char* s) { while (*s) *p++ = *s++; return p; }
char* pd_int(char* p, long v)
{
    char t[16]; int n = 0; unsigned long u;
    if (v < 0) { *p++ = '-'; u = (unsigned long)(-v); } else u = (unsigned long)v;
    if (!u) t[n++] = '0';
    while (u) { t[n++] = (char)('0' + (u % 10)); u /= 10; }
    while (n) *p++ = t[--n];
    return p;
}
char* pd_hex(char* p, uintptr_t v)
{
    char t[20]; int n = 0; if (!v) t[n++] = '0';
    while (v) { int d = (int)(v & 15); t[n++] = (char)(d < 10 ? '0' + d : 'A' + d - 10); v >>= 4; }
    while (n) *p++ = t[--n];
    return p;
}

static void pc_doors_kw(const char* label)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    int n = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        if (!samp_name_guarded(obj, "OLDoor", nd, nn)) continue;
        unsigned char buf[0x18];
        if (!safe_read_bytes(obj + 0x88, buf, 0x18)) continue;
        float x, y, z; int pit, yaw, rol;
        memcpy(&x, buf, 4); memcpy(&y, buf + 4, 4); memcpy(&z, buf + 8, 4);
        memcpy(&pit, buf + 12, 4); memcpy(&yaw, buf + 16, 4); memcpy(&rol, buf + 20, 4);
        if (x == 0.0f && y == 0.0f && z == 0.0f) continue;
        char line[220]; char* p = line;
        p = pd_str(p, "[D] "); p = pd_str(p, label); p = pd_str(p, " i="); p = pd_int(p, (long)i);
        p = pd_str(p, " obj="); p = pd_hex(p, obj);
        p = pd_str(p, " x="); p = pd_int(p, (long)(x * 100.0f));
        p = pd_str(p, " y="); p = pd_int(p, (long)(y * 100.0f));
        p = pd_str(p, " z="); p = pd_int(p, (long)(z * 100.0f));
        p = pd_str(p, " yaw="); p = pd_int(p, (long)yaw);
        p = pd_str(p, " pit="); p = pd_int(p, (long)pit);
        p = pd_str(p, " rol="); p = pd_int(p, (long)rol);
        *p = 0; log_write(line);
        n++;
    }
    char line[96]; char* p = line;
    p = pd_str(p, "[D] "); p = pd_str(p, label); p = pd_str(p, " count="); p = pd_int(p, (long)n); *p = 0;
    log_write(line);
}

// doorc=<label>: for every OLDoor with a location log the actor loc/yaw and, for each of its
// components, the component pointer/name and its LocalToWorld translation (+0x220) + row0 (m0, m1).
static void pc_doorc_kw(const char* label)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    int ndoors = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        if (!samp_name_guarded(obj, "OLDoor", nd, nn)) continue;
        unsigned char buf[0x18];
        if (!safe_read_bytes(obj + 0x88, buf, 0x18)) continue;
        float x, y, z; int pit, yaw, rol;
        memcpy(&x, buf, 4); memcpy(&y, buf + 4, 4); memcpy(&z, buf + 8, 4);
        memcpy(&pit, buf + 12, 4); memcpy(&yaw, buf + 16, 4); memcpy(&rol, buf + 20, 4);
        if (x == 0.0f && y == 0.0f && z == 0.0f) continue;
        char line[200]; char* p = line;
        p = pd_str(p, "[E] "); p = pd_str(p, label); p = pd_str(p, " obj=0x"); p = pd_hex(p, obj);
        p = pd_str(p, " i="); p = pd_int(p, (long)i);
        p = pd_str(p, " ax="); p = pd_int(p, (long)(x * 100.0f));
        p = pd_str(p, " ay="); p = pd_int(p, (long)(y * 100.0f));
        p = pd_str(p, " az="); p = pd_int(p, (long)(z * 100.0f));
        p = pd_str(p, " ayaw="); p = pd_int(p, (long)yaw);
        *p = 0; log_write(line);
        ndoors++;
        uintptr_t arr = 0;
        if (!safe_read_bytes(obj + 0x68, &arr, 8) || arr < 0x10000ULL) continue;
        for (int k = 0; k < 8; k++) {
            uintptr_t cp = 0;
            if (!safe_read_bytes(arr + 8 * (uintptr_t)k, &cp, 8)) break;
            char nm[56]; nm[0] = 0;
            if (!(cp >= 0x10000ULL && pc_obj_name_guarded(cp, nd, nn, nm, 56) > 0)) continue;
            unsigned char cb[0x48];
            if (!safe_read_bytes(cp + 0x1F0, cb, 0x40)) continue;
            float m[16]; memcpy(m, cb, 64);
            char line2[280]; char* q = line2;
            q = pd_str(q, "[E] "); q = pd_str(q, label); q = pd_str(q, " obj=0x"); q = pd_hex(q, obj);
            q = pd_str(q, " k="); q = pd_int(q, (long)k);
            q = pd_str(q, " c=0x"); q = pd_hex(q, cp);
            q = pd_str(q, " name="); q = pd_str(q, nm);
            q = pd_str(q, " cx="); q = pd_int(q, (long)(m[12] * 100.0f));
            q = pd_str(q, " cy="); q = pd_int(q, (long)(m[13] * 100.0f));
            q = pd_str(q, " cz="); q = pd_int(q, (long)(m[14] * 100.0f));
            q = pd_str(q, " m0="); q = pd_int(q, (long)(m[0] * 1000.0f));
            q = pd_str(q, " m1="); q = pd_int(q, (long)(m[1] * 1000.0f));
            *q = 0; log_write(line2);
        }
    }
    char line[80]; char* p = line;
    p = pd_str(p, "[E] "); p = pd_str(p, label); p = pd_str(p, " count="); p = pd_int(p, (long)ndoors); *p = 0;
    log_write(line);
}

// box=<label>:x0,y0,z0,x1,y1,z1 (cm*100) -> list every named object whose +0x88 floats are inside the box
static void pc_box_kw(const char* s)
{
    char label[16]; int k = 0; while (s[k] && s[k] != ':' && k < 15) { label[k] = s[k]; k++; } label[k] = 0;
    const char* p = s + k; if (*p == ':') p++;
    int v[6]; int n = 0;
    while (*p && n < 6) {
        int neg = 0;
        if (*p == ',') p++;
        if (*p == '-') { neg = 1; p++; }
        uintptr_t x = 0; if (!pc_parse_num(p, 10, &x)) break;
        v[n++] = neg ? -(int)x : (int)x;
        while (*p >= '0' && *p <= '9') p++;
    }
    log_hex("[B] fields: ", (uintptr_t)n);
    if (n < 6) return;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    int cnt = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        float loc[3];
        if (!safe_read_bytes(obj + 0x88, loc, 12)) continue;
        if (!(loc[0] >= (float)v[0] / 100.0f && loc[0] <= (float)v[3] / 100.0f && loc[1] >= (float)v[1] / 100.0f && loc[1] <= (float)v[4] / 100.0f && loc[2] >= (float)v[2] / 100.0f && loc[2] <= (float)v[5] / 100.0f)) continue;
        char nm[56]; nm[0] = 0;
        if (pc_obj_name_guarded(obj, nd, nn, nm, 56) <= 0) continue;
        cnt++;
        if (cnt > 250) continue;
        char line[170]; char* q = line;
        q = pd_str(q, "[B] "); q = pd_str(q, label); q = pd_str(q, " obj=0x"); q = pd_hex(q, obj);
        q = pd_str(q, " i="); q = pd_int(q, (long)i);
        q = pd_str(q, " x="); q = pd_int(q, (long)(loc[0] * 100.0f));
        q = pd_str(q, " y="); q = pd_int(q, (long)(loc[1] * 100.0f));
        q = pd_str(q, " z="); q = pd_int(q, (long)(loc[2] * 100.0f));
        q = pd_str(q, " name="); q = pd_str(q, nm);
        *q = 0; log_write(line);
    }
    char line[80]; char* q = line;
    q = pd_str(q, "[B] "); q = pd_str(q, label); q = pd_str(q, " count="); q = pd_int(q, (long)cnt); *q = 0; log_write(line);
}

static void pc_put(const char* s)
{
    uintptr_t obj = 0, v = 0;
    if (!pc_parse_num(s, 16, &obj)) return;
    int vals[4]; int n = 0; int neg = 0;
    while (*s && n < 4) {
        if (*s == ',') { s++; neg = 0;
            if (*s == '-') { neg = 1; s++; }
            v = 0; if (!pc_parse_num(s, 10, &v)) break;
            vals[n++] = neg ? -(int)v : (int)v;
            while (*s >= '0' && *s <= '9') s++;
        } else s++;
    }
    log_hex("[C] put obj: ", obj);
    log_hex("[C] put count: ", (uintptr_t)n);
    if (n < 3 || !obj) return;
    float loc[3]; loc[0] = (float)vals[0] / 100.0f; loc[1] = (float)vals[1] / 100.0f; loc[2] = (float)vals[2] / 100.0f;
    int w1 = safe_write_bytes(obj + 0x88, loc, 12);
    int w2 = 0;
    if (n >= 4) { int rot[2]; rot[0] = 0; rot[1] = (int)((float)vals[3] * 182.04445f); w2 = safe_write_bytes(obj + 0x94, rot, 8); }
    log_hex("[C] put wrote loc/rot: ", (uintptr_t)(w1 * 2 + w2));
}

static int pc_next_field(const char** ps, int hexmode, int* out)
{
    const char* s = *ps; int neg = 0; uintptr_t v = 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s != ',') return 0;
    s++; while (*s == ' ' || *s == '\t') s++;
    if (*s == '-') { neg = 1; s++; }
    if (!pc_parse_num(s, hexmode ? 16 : 10, &v)) return 0; // FIX: hexmode was passed as base (1/0)
    *out = neg ? -(int)v : (int)v;
    if (hexmode) { while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++; }
    else { while (*s >= '0' && *s <= '9') s++; }
    *ps = s;
    return 1;
}

// putf=0xOBJ,0xOFF,dx,dy,dz  -> 3 floats (x/100) at obj+off
static void pc_putf(const char* s)
{
    uintptr_t obj = 0; int off = 0, a = 0, b = 0, c = 0;
    if (!pc_parse_num(s, 16, &obj)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (!pc_next_field(&s, 1, &off)) return;
    if (!pc_next_field(&s, 0, &a)) return;
    if (!pc_next_field(&s, 0, &b)) return;
    if (!pc_next_field(&s, 0, &c)) return;
    float loc[3]; loc[0] = (float)a / 100.0f; loc[1] = (float)b / 100.0f; loc[2] = (float)c / 100.0f;
    int w = obj ? safe_write_bytes(obj + (uintptr_t)off, loc, 12) : 0;
    log_hex("[C] putf wrote: ", (uintptr_t)w);
    log_hex("[C] putf x*100: ", (uintptr_t)(long)a);
    log_hex("[C] putf off: ", (uintptr_t)off);
}

// puti=0xOBJ,0xOFF,value -> int32 at obj+off
static void pc_puti(const char* s)
{
    uintptr_t obj = 0; int off = 0, val = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2; // comp85: accept the documented puti=0xOBJ form
    if (!pc_parse_num(s, 16, &obj)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (!pc_next_field(&s, 1, &off)) return;
    if (!pc_next_field(&s, 0, &val)) return;
    int w = obj ? safe_write_bytes(obj + (uintptr_t)off, &val, 4) : 0;
    log_hex("[C] puti wrote: ", (uintptr_t)w);
}

// arr=0xADDR,n  -> read n pointers at ADDR, log each with its UObject name (FName at +0x50)
static void pc_arr(const char* s)
{
    uintptr_t addr = 0; int n = 0;
    if (!pc_parse_num(s, 16, &addr)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (!pc_next_field(&s, 0, &n)) return;
    names2_load_globals();
    uintptr_t nd = g_gnameData; unsigned int nn = g_gnameNum;
    log_hex("[A] addr: ", addr); log_hex("[A] n: ", (uintptr_t)n);
    for (int k = 0; k < n && k < 64; k++) {
        uintptr_t p = 0;
        if (!safe_read_bytes(addr + 8 * (uintptr_t)k, &p, 8)) break;
        char nm[56]; nm[0] = 0; int isobj = 0;
        if (p >= 0x10000ULL && nd && nn && pc_obj_name_guarded(p, nd, nn, nm, 56) > 0) isobj = 1;
        char line[160]; char* q = line;
        q = pd_str(q, "[A] "); q = pd_int(q, (long)k); q = pd_str(q, " ptr=0x"); q = pd_hex(q, p);
        q = pd_str(q, " obj="); q = pd_int(q, (long)isobj); q = pd_str(q, " name="); q = isobj ? pd_str(q, nm) : pd_str(q, "?");
        *q = 0; log_write(line);
    }
}

// name=0xADDR -> log the UObject name at this pointer
static void pc_name_at(const char* s)
{
    uintptr_t p = 0;
    if (!pc_parse_num(s, 16, &p)) return;
    names2_load_globals();
    char nm[56]; nm[0] = 0; int isobj = 0;
    if (p >= 0x10000ULL && g_gnameData && g_gnameNum && pc_obj_name_guarded(p, g_gnameData, g_gnameNum, nm, 56) > 0) isobj = 1;
    char line[128]; char* q = line;
    q = pd_str(q, "[N] ptr=0x"); q = pd_hex(q, p); q = pd_str(q, isobj ? " name=" : " noname="); q = pd_str(q, isobj ? nm : "?");
    *q = 0; log_write(line);
}

// fns=<name>: list GObjects with this exact name; log pointers +0x48/+0x58/+0x60 by name and
// dwords +0xC0..+0xF4 (FunctionFlags is at +0xD8 per the ProcessEvent hook note).
static void pc_fns_kw(const char* name)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    int cnt = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56]; nm[0] = 0;
        if (pc_obj_name_guarded(obj, nd, nn, nm, 56) <= 0) continue;
        if (!str_eq(nm, name)) continue;
        cnt++;
        char line[240]; char* q = line;
        q = pd_str(q, "[F] "); q = pd_str(q, name); q = pd_str(q, " i="); q = pd_int(q, (long)i);
        q = pd_str(q, " obj=0x"); q = pd_hex(q, obj);
        { uintptr_t offs[3] = {0x48, 0x58, 0x60}; const char* tags[3] = {" p48=", " p58=", " p60="};
          for (int k = 0; k < 3; k++) { uintptr_t p = 0; q = pd_str(q, tags[k]);
            if (safe_read_bytes(obj + offs[k], &p, 8) && p >= 0x10000ULL) { char pn[48]; pn[0] = 0; if (pc_obj_name_guarded(p, nd, nn, pn, 48) > 0) q = pd_str(q, pn); else { q = pd_str(q, "0x"); q = pd_hex(q, p); } } else q = pd_str(q, "-"); } }
        *q = 0; log_write(line);
        unsigned char fb[0x38];
        if (safe_read_bytes(obj + 0xC0, fb, 0x38)) {
            char l2[200]; char* r = l2;
            r = pd_str(r, "[F] "); r = pd_str(r, name); r = pd_str(r, " obj=0x"); r = pd_hex(r, obj); r = pd_str(r, " dC0:");
            for (int k = 0; k < 0x38; k += 4) { unsigned int v = 0; memcpy(&v, fb + k, 4); r = pd_str(r, " "); r = pd_hex(r, v); }
            *r = 0; log_write(l2);
        }
    }
    char line[80]; char* q = line;
    q = pd_str(q, "[F] "); q = pd_str(q, name); q = pd_str(q, " count="); q = pd_int(q, (long)cnt); *q = 0; log_write(q - (q - line));
}

volatile int g_gtPeReq = 0; volatile uintptr_t g_gtPeObj = 0, g_gtPeFunc = 0; volatile int g_gtPeIdx = 1; volatile int g_gtPeUseParms = 1;
volatile uintptr_t g_gtPeArg = 0; // comp183: useParms==2 -> parms[0..7] = this pointer
// comp183 (approach A): queue of ProcessEvent calls made on the game thread (one per Hook_ProcessEvent).
static uintptr_t g_cqObj[32], g_cqFn[32], g_cqArg[32]; static volatile int g_cqN = 0, g_cqI = 0;
// comp213: puppet v3 globals (probe parser ~2717, Hook_ProcessEvent, relay loop)
static volatile int g_pupForce = 0; static volatile float g_pupForcePos[3] = {0.0f, 0.0f, 0.0f}; static volatile float g_pupForceYaw = 0.0f;
static volatile unsigned long g_pupSpawnFails = 0, g_pupLastSpawnTry = 0, g_pupRemoteAt = 0;
static volatile int g_pupMeshCopyReq = 0, g_pupFucReq = 0, g_pupHideReq = -1, g_pupHidden = 0;
static volatile uintptr_t g_pupFucFn = 0, g_pupFucActor = 0, g_pupHideFn = 0;
// comp215: puppet light + anim probes
static volatile int g_pupLeOff = -1, g_pupLeMode = 0; static volatile uintptr_t g_pupLeHero = 0, g_pupLeOwn = 0, g_pupPComp = 0;
static volatile int g_pupAnimOn = 11, g_pupAnimMode = 11, g_pupAnimReq = 0, g_pupAnimInited = 0; static volatile unsigned long g_pupAnimTicks = 0; // comp323: keyed pose library drive (mode 11) is ON by default on BOTH sides: the peer body is posed on the host window AND on the client window; probe anim=N still overrides (anim=0 off)
static volatile int g_pupLe3Req = 0; // comp217: init the puppet's DynamicLightEnvironmentComponent (vtable+0x290) on the game thread
static volatile int g_pupLvReq = 0; // comp228: log the puppet light env vtable entries (RVAs)
static volatile int g_pupLwReq = 0; // comp236: light block fill attempt (LE scene register 0x1AC000 + fill 0x1AB8C0)
static volatile int g_pupLhReq = 0; // comp238: compare hero LE light block with puppet LE (lh=1)
static volatile int g_pupLhcReq = 0; // comp240: hero LE vs puppet LE full compare (gates, +0x98, +0xB0 list, lights, block)
static volatile int g_pupLwaReq = 0; // comp240: set puppet actor +0xF0 bit0, call 0x3C4A90 directly, log block
static volatile int g_pupLwmReq = 0; // comp241: LE scene-list membership + LE vt+0x280 + actor vt+0x6B0 (0x3C3AB0) engine update
static volatile int g_pupLwlReq = 0; // comp242: find the primitive's light-env link (scan comps/actors for LE pointer); mode 2 writes it
static volatile int g_pupTplOn = 0; // comp243: spawn the puppet with the nearest lit level SkeletalMeshActor as SpawnActor template (6th arg) so it inherits the lit actor's components/setup
static volatile int g_pupLsReq = 0; // comp245: list level SkeletalMeshActor instances near the hero (GObjects idx, loc, dist, mesh name)
static volatile int g_pupIsReq = -1; // comp245: select the template/swap target actor by GObjects index
static volatile int g_pupSwpReq = 0; // comp245: swap-in-place test: hero mesh + hero AnimTreeInstance on the selected level actor's mesh comp
static uintptr_t g_pupTplSel = 0; // comp245: explicit template / swap target actor
static uintptr_t g_pupSwapComp = 0, g_pupSwapActor = 0; // comp245: the swapped level actor's mesh comp (anim=9 ticks/renders it)
static volatile int g_pupSwapTicks = 0;
static volatile int g_pupLuReq = 0; // comp231: call the light env update (vt+0x5B)
static volatile int g_pupLuCont = 0; // comp232: call the light env update every 33 ms
static volatile int g_pupIsz = 0x600; // comp233: AnimTreeInstance copy size (bytes), probe isz=
static volatile int g_pupZc = 0; // comp237: zc=1 -> after the head copy zero the tree's child-tick list (+0x128/+0x130) so the tick does not re-tick the hero's anim nodes (double tick crashed the script VM rva 0xDE803 in two-instance)
static volatile uintptr_t g_pupOwnInst = 0; // comp255: the puppet's own AnimTreeInstance (saved at anim init, before anim=9 swaps comp+0x290 to the hero tree)
// comp260: pose cache drive (anim=10, two-speed approximation). Walk/idle pose frames are captured from the LOCAL hero bone arrays (+0x318/+0x328);
// the receiver writes the frame picked by the peer's reported speed into the puppet's own arrays every anim tick (after tick, before render).
#define PUP_POSE_FRAMES 32
#define PUP_POSE_BONES 96
static unsigned char g_poseIdle[PUP_POSE_BONES * 32], g_poseIdle2[PUP_POSE_BONES * 32];
static unsigned char g_poseWalk[PUP_POSE_FRAMES][PUP_POSE_BONES * 32], g_poseWalk2[PUP_POSE_FRAMES][PUP_POSE_BONES * 32];
static volatile int g_poseHaveIdle = 0, g_poseWalkN = 0;
static volatile float g_localSpeed = 0.0f, g_remoteSpeed = 0.0f; // cm/s, smoothed (sender -> st.vel[0]; receiver -> g_remoteSpeed)
static volatile float g_bodyEyeH = 0.0f, g_bodyVz = 0.0f, g_bodyAlt = 0.0f; static volatile int g_bodyCrouch = 0, g_bodyAir = 0; static volatile unsigned long g_bodyLandUntil = 0; // comp274: local hero body state (eye height = camera z - pawn z, vertical speed, height over ground) -> pose family
static float g_pupMvSm = 0.0f, g_pupWalkPh = 0.0f; static volatile int g_pupMvOn = 0;
static float pose_sqrt(float v) { if (v <= 0.0f) return 0.0f; float x = v; for (int i = 0; i < 24; i++) x = 0.5f * (x + v / x); return x; }
// comp267: keyed pose library (anim=11). Real pose frames of the LOCAL hero per family: 0 idle (8-frame slow ring), 1 walk (32), 2 run (32),
// 3 crouch (16), 4 air (16). Captured from the hero bone arrays (+0x318/+0x328) by state, saved to ol2_pose_lib.bin next to the game exe and loaded
// at start so the receiver never needs the local player to walk/run/crouch/jump first. The sender sends family + its own gait phase (CoopPlayerState
// animFam/animPhase); the receiver writes library[fam][phase * n] into the puppet's own arrays every anim tick.
#define PL_FAM 8 // 0 idle(8) 1 walk(32) 2 run(32) 3 crouch idle(16) 4 air/jump rise(16) 5 crouch walk(32) 6 landing(16) 7 spare(16)
#define PL_MAXFR 32
#define PL_BONES 96
static unsigned char g_plPose[PL_FAM][PL_MAXFR][PL_BONES * 32], g_plPose2[PL_FAM][PL_MAXFR][PL_BONES * 32];
static volatile int g_plN[PL_FAM]; static int g_plCapI[PL_FAM], g_plBonesFam[PL_FAM], g_plFromFile[PL_FAM], g_plCurFam = -1, g_plDirty = 0, g_plLoaded = 0, g_plLayout = 0; // comp309: ver 7 = ONE bone layout per library (g_plLayout)
static int g_plIdleKeep = 0; // comp324: idle ring option (probe plidle=N): 0 = rotate the idle ring in place (old, default), 1 = keep a complete idle ring loaded from the file, 2 = keep the file idle ring until the local hero leaves idle once
static volatile int g_remoteFam = 0; static volatile float g_remotePhase = 0.0f; static float g_plPhase = 0.0f; static int g_plRecvFam = 0;
#define EV_PEND_MAX 64 // comp325: was 8; the cave-load burst had 45 kind-2 latches (hand320)
static CoopWorldEvent g_evPendQ[EV_PEND_MAX]; static int g_evPendN = 0; static volatile int g_stallReq = 0; // comp267: relay robustness (queued events while 0 players, forced stall probe)
static volatile int g_pupTreeDump = 0; // comp255: pt=N -> dump the hero tree and the puppet's own tree (nodes, seq pointers, timers) N times, 400 ms apart
static volatile uintptr_t g_pupMeshHc = 0; // comp233: hero comp the puppet mesh was copied from (client re-take refresh)
static volatile int g_pupWpReq = 0, g_pupPdOn = 0; // comp218: WPaw component swap (off for good, comp219); hero comp 0x300..0x380 diff log
static volatile int g_pupLdReq = 0, g_pupLcReq = 0; // comp219: compare a lit level SkeletalMeshActor with the puppet (ld= log, lc= copy lighting fields)
static unsigned int pd_arr_sum(uintptr_t a, unsigned int n) { unsigned int s = 0; if (!a || n == 0 || n > 512) return 0; for (unsigned int k = 0; k < n; k++) { unsigned int w = 0; if (!safe_read_bytes(a + 32 * (uintptr_t)k, &w, 4)) break; s += w; } return s; } // comp221: pose-array checksum
static volatile uintptr_t g_pupActor = 0; // comp218: declared early (used by the wp= block in Hook_ProcessEvent)
static uintptr_t pc_find_ufn(const char* nmWant, const char* outerWant)
{
    names2_load_globals(); uintptr_t fn = 0;
    for (unsigned int i = 0; i < g_gobjNum && !fn; i++) {
        uintptr_t fo = 0; if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &fo, 8) || fo < 0x10000ULL) continue;
        char nm[56], cl[56]; nm[0] = 0; cl[0] = 0;
        if (pc_obj_name_guarded(fo, g_gnameData, g_gnameNum, nm, 56) <= 0) continue;
        if (!str_eq(nm, nmWant)) continue;
        uintptr_t oc = 0;
        if (!safe_read_bytes(fo + 0x58, &oc, 8) || pc_obj_name_guarded(oc, g_gnameData, g_gnameNum, cl, 56) <= 0) continue;
        if (!str_eq(cl, "Function")) continue;
        if (!safe_read_bytes(fo + 0x48, &oc, 8) || pc_obj_name_guarded(oc, g_gnameData, g_gnameNum, cl, 56) <= 0) continue;
        if (str_eq(cl, outerWant)) fn = fo;
    }
    return fn;
}
static void pc_dump_ufn(const char* tag, uintptr_t fn)
{
    log_hex(tag, fn);
    if (!fn) return;
    unsigned char hb[64]; memset(hb, 0, 64);
    if (safe_read_bytes(fn + 0xA0, hb, 64)) log_hex_bytes("[UFN] fn+A0: ", hb, 64);
    names2_load_globals();
    int cnt = 0;
    for (unsigned int i = 0; i < g_gobjNum; i++) {
        uintptr_t o = 0; if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &o, 8) || o < 0x10000ULL) continue;
        uintptr_t ou = 0; if (!safe_read_bytes(o + 0x48, &ou, 8) || ou != fn) continue;
        char nm[56], cl[56]; nm[0] = 0; cl[0] = 0;
        pc_obj_name_guarded(o, g_gnameData, g_gnameNum, nm, 56);
        if (!safe_read_bytes(o + 0x58, &ou, 8) || pc_obj_name_guarded(ou, g_gnameData, g_gnameNum, cl, 56) <= 0) continue;
        char line[160]; char* q = line; q = pd_str(q, "[UFN] parm "); q = pd_str(q, cl); q = pd_str(q, " "); q = pd_str(q, nm); *q = 0; log_write(line);
        unsigned char pb[0x20]; if (safe_read_bytes(o + 0x40, pb, 0x20)) log_hex_bytes("[UFN] p40: ", pb, 0x20);
        cnt++;
    }
    log_hex("[UFN] parm count: ", (uintptr_t)cnt);
}
// att=<actorHex>,<mode>: mode 0 dump AttachComponent params only; 1 = SkeletalMeshComponent.AttachComponent(comp, clone); 2 = Actor.AttachComponent(actor, comp)
static void pc_att(const char* s)
{
    const char* p = s; if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    uintptr_t actor = 0; if (!pc_parse_num(p, 16, &actor) || actor < 0x10000ULL) { log_write("[ATT] bad actor\n"); return; }
    int mode = 1; while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) p++;
    if (*p == ',') { p++; uintptr_t m = 0; pc_parse_num(p, 10, &m); mode = (int)m; }
    names2_load_globals();
    uintptr_t fnS = pc_find_ufn("AttachComponent", "SkeletalMeshComponent");
    uintptr_t fnA = pc_find_ufn("AttachComponent", "Actor");
    pc_dump_ufn("[ATT] fnS: ", fnS); pc_dump_ufn("[ATT] fnA: ", fnA);
    if (mode == 0) { log_write("[ATT] dump only\n"); return; }
    uintptr_t oa = 0; unsigned int on = 0;
    if (!safe_read_bytes(actor + 0x68, &oa, 8) || !safe_read_bytes(actor + 0x70, &on, 4) || !oa || on > 0x100) { log_write("[ATT] no comps\n"); return; }
    g_cqN = 0; g_cqI = 0;
    for (unsigned int i = 0; i < on && g_cqN < 30; i++) {
        uintptr_t cp = 0; if (!safe_read_bytes(oa + 8 * (uintptr_t)i, &cp, 8) || cp < 0x10000ULL) continue;
        uintptr_t cc = 0; char cn[56]; cn[0] = 0;
        if (!safe_read_bytes(cp + 0x58, &cc, 8) || pc_obj_name_guarded(cc, g_gnameData, g_gnameNum, cn, 56) <= 0) continue;
        if (!str_contains_ci(cn, "SkeletalMeshComponent")) continue;
        log_hex("[ATT] comp: ", cp);
        if (mode == 1) { g_cqObj[g_cqN] = cp; g_cqFn[g_cqN] = fnS; g_cqArg[g_cqN] = actor; g_cqN++; }
        else { g_cqObj[g_cqN] = actor; g_cqFn[g_cqN] = fnA; g_cqArg[g_cqN] = cp; g_cqN++; }
    }
    log_hex("[ATT] mode: ", (uintptr_t)mode); log_hex("[ATT] queued: ", (uintptr_t)g_cqN);
}
// flx=<actorHex>: comp186: the template-0 clone has F0 bit 0x10 (bHidden) set and F4 bit 0x800 clear; the live hero has them the other way round.
static void pc_flx(const char* s)
{
    const char* p = s; if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    uintptr_t actor = 0; if (!pc_parse_num(p, 16, &actor) || actor < 0x10000ULL) { log_write("[FLX] bad actor\n"); return; }
    unsigned int f0 = 0, f4 = 0;
    if (!safe_read_bytes(actor + 0xF0, &f0, 4) || !safe_read_bytes(actor + 0xF4, &f4, 4)) { log_write("[FLX] read fail\n"); return; }
    log_hex("[FLX] F0 before: ", f0); log_hex("[FLX] F4 before: ", f4);
    unsigned int n0 = f0 & ~0x10u; unsigned int n4 = f4 | 0x800u;
    int w0 = safe_write_bytes(actor + 0xF0, &n0, 4); int w4 = safe_write_bytes(actor + 0xF4, &n4, 4);
    log_hex("[FLX] F0 after: ", n0); log_hex("[FLX] F4 after: ", n4); log_hex("[FLX] write ok: ", (uintptr_t)((w0 && w4) ? 1 : 0));
}
// comp194: fast camera/follow trace ([CF] every g_cfPeriod ms until g_cfUntil) and the camfix probe cfx=<yaw*100>,<pitch*100>,<mode>
// mode 0 = write the hero rotator ints at +0x94 (pitch,yaw,roll); mode 1 = write the camera floats at cam+0x7C (yaw,pitch,roll deg);
// mode 2 = both. No SetRotation native, no game-thread call.
static unsigned long g_cfPeriod = 0, g_cfUntil = 0;
static long cfx_int(const char** pp) { const char* p = *pp; int neg = 0; while (*p == ' ') p++; if (*p == '-') { neg = 1; p++; } long v = 0; while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; } if (*p == ',') p++; *pp = p; return neg ? -v : v; }
static void pc_cft(const char* s)
{
    const char* p = s; long ms = cfx_int(&p), sec = 60;
    if (*p) sec = cfx_int(&p);
    if (ms <= 0) { g_cfPeriod = 0; log_write("[CF] off\n"); return; }
    g_cfPeriod = (unsigned long)ms; g_cfUntil = GetTickCount() + (unsigned long)sec * 1000UL; log_hex("[CF] period ms: ", (uintptr_t)ms); log_hex("[CF] until ms: ", g_cfUntil);
}
static void pc_cfx(const char* s)
{
    const char* p = s; long y100 = cfx_int(&p), p100 = cfx_int(&p), mode = 0; if (*p) mode = cfx_int(&p);
    uintptr_t hero = g_sampHero, cam = g_sampCam;
    int hr[3] = {0,0,0}; float cf[3] = {0,0,0};
    log_hex("[FIX] mode: ", (uintptr_t)mode); log_hex("[FIX] yaw*100: ", (uintptr_t)y100); log_hex("[FIX] pitch*100: ", (uintptr_t)p100);
    log_hex("[FIX] hero: ", hero); log_hex("[FIX] cam: ", cam);
    if (hero && safe_read_bytes(hero + 0x94, hr, 12)) { log_hex("[FIX] hero pitch before: ", (uintptr_t)(long)hr[0]); log_hex("[FIX] hero yaw before: ", (uintptr_t)(long)hr[1]); }
    if (cam && safe_read_bytes(cam + 0x7C, cf, 12)) { log_hex("[FIX] cam yaw before*100: ", (uintptr_t)(long)(cf[0] * 100.0f)); log_hex("[FIX] cam pitch before*100: ", (uintptr_t)(long)(cf[1] * 100.0f)); }
    if (hero && (mode == 0 || mode == 2)) { int nr[3]; nr[0] = (int)p100; nr[1] = (int)y100; nr[2] = 0; int w = safe_write_bytes(hero + 0x94, nr, 12); log_hex("[FIX] hero rot write ok: ", (uintptr_t)(w ? 1 : 0)); }
    if (cam && (mode == 1 || mode == 2)) { float nf[3]; nf[0] = (float)y100 / 100.0f; nf[1] = (float)p100 / 100.0f; nf[2] = 0.0f; int w = safe_write_bytes(cam + 0x7C, nf, 12); log_hex("[FIX] cam rot write ok: ", (uintptr_t)(w ? 1 : 0)); }
}
// comp199: load-view fix. OLHeroCameraTick 0xF05820 is the only writer of the camera pose (cam+0x70..+0x84: pos,
// yaw, pitch, roll in degrees) and runs each frame from 0xECEAC0 (0xECEB09); 0xECEAC0 then copies the pose to
// hero+0x7E74/+0x7E80. It derives the pose from the mesh head bone each frame, so a one-shot write is lost.
// We hook 0xF05820 (steal 35 bytes = 10 whole instructions, resume at 0xF05843), call the original, then write the
// view angles while the override is active. view=<yaw*100>,<pitch*100>[,<ms>] sets it; view=0,0,0 clears it.
// Auto at load: when the sampled hero stands at the corridor spawn, hero rotator +0x94 is zeroed (yaw 0) and the
// override holds yaw 0 / pitch -0.5 deg until mouse movement (Hook_DiGetDeviceState kind 2) or 30 s.
typedef void (__fastcall *fn_CamTick)(void* cam, float dt);
static fn_CamTick g_origCamTick = NULL;
static volatile int g_viewState = 0; // comp206: 0 off, 1 hold (no timeout), 2 smooth release ramp (350 ms)
static volatile uintptr_t g_viewPawn = 0; // comp210: hero the hold was applied to (once per hero; never re-armed after a release)
static volatile float g_viewYaw = 0.0f, g_viewPitch = 0.0f; static volatile unsigned long g_viewSetAt = 0, g_viewT0 = 0;
static volatile unsigned long g_viewCount = 0;
static void view_release(void) { if (g_viewState == 1) { g_viewT0 = GetTickCount(); g_viewState = 2; log_write("[VIEW] release ramp start"); } }
static void ia_yaw_game_step(void); // comp330: client door yaw apply on the game thread (one per frame)
static void __fastcall Hook_CamTick(void* cam, float dt)
{
    if (g_origCamTick) g_origCamTick(cam, dt);
    ia_yaw_game_step(); // comp330: door yaw sync on the game thread; runs outside ProcessEvent and outside 0x56BA50
    if (!cam) return;
    int st = g_viewState;
    if (st == 1) {
        // comp210: hold YAW and PITCH only. Roll (cam+0x84) is NEVER written: the peek/lean tilt (bone roll - hero+0x78C4)
        // and the lean position offset (cam+0x70..+0x78) must pass through (Q/E peek was broken by forcing roll 0).
        float v[2]; v[0] = g_viewYaw; v[1] = g_viewPitch;
        safe_write_bytes((uintptr_t)cam + 0x7C, v, 4);
        safe_write_bytes((uintptr_t)cam + 0x80, v + 1, 4);
        g_viewCount++;
    } else if (st == 2) {
        float b[2]; if (!safe_read_bytes((uintptr_t)cam + 0x7C, b, 8)) return;
        unsigned long el = GetTickCount() - g_viewT0; float a = el >= 350UL ? 1.0f : (float)el / 350.0f; float w = 1.0f - a;
        float v[2]; v[0] = b[0] + (g_viewYaw - b[0]) * w; v[1] = b[1] + (g_viewPitch - b[1]) * w;
        safe_write_bytes((uintptr_t)cam + 0x7C, v, 4);
        safe_write_bytes((uintptr_t)cam + 0x80, v + 1, 4);
        if (el >= 350UL) { g_viewState = 0; log_write("[VIEW] release done"); }
    }
}
static void install_cam_hook(void)
{
    if (g_origCamTick || !g_imageBase) return;
    BYTE* target = (BYTE*)(g_imageBase + 0xF05820);
    static const BYTE want[6] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58 };
    for (int i = 0; i < 6; i++) if (target[i] != want[i]) { log_write("[VIEW] prologue mismatch, hook skipped"); return; }
    BYTE* tr = (BYTE*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { log_write("[VIEW] trampoline alloc failed"); return; }
    const int stolen = 35;
    for (int i = 0; i < stolen; i++) tr[i] = target[i];
    tr[stolen] = 0xFF; tr[stolen + 1] = 0x25; tr[stolen + 2] = 0x00; tr[stolen + 3] = 0x00; tr[stolen + 4] = 0x00; tr[stolen + 5] = 0x00;
    *(uintptr_t*)(&tr[stolen + 6]) = (uintptr_t)(target + stolen);
    g_origCamTick = (fn_CamTick)tr;
    DWORD oldProtect = 0;
    if (VirtualProtect(target, stolen, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        target[0] = 0xFF; target[1] = 0x25; target[2] = 0x00; target[3] = 0x00; target[4] = 0x00; target[5] = 0x00;
        *(uintptr_t*)(&target[6]) = (uintptr_t)&Hook_CamTick;
        for (int i = 14; i < stolen; i++) target[i] = 0x90;
        VirtualProtect(target, stolen, oldProtect, &oldProtect);
        log_write("[VIEW] camera tick hook installed at RVA 0xF05820 (stolen 35)");
    } else { log_write("[VIEW] VirtualProtect failed"); g_origCamTick = NULL; }
}
static volatile unsigned long g_vwExtra = 0; // comp212: vw=<sec> forces the [VW] 100 ms log for N seconds
static int vw_key_down(int vk); // comp212: real Windows async key state (g_realGetAsyncKeyState, defined after Hook_GetAsyncKeyState)
static void pc_vw(const char* s) { const char* p = s; long sec = cfx_int(&p); g_vwExtra = GetTickCount() + (unsigned long)(sec > 0 ? sec : 1) * 1000UL; log_hex("[VW] force sec: ", (uintptr_t)sec); }
static void pc_view(const char* s)
{
    const char* p = s; long y = cfx_int(&p), pi = cfx_int(&p), ms = 900000; if (*p) ms = cfx_int(&p);
    if (y == 0 && pi == 0 && ms == 0) { g_viewState = 0; log_write("[VIEW] off"); return; }
    g_viewYaw = (float)y / 100.0f; g_viewPitch = (float)pi / 100.0f; g_viewState = 1; g_viewSetAt = GetTickCount(); (void)ms;
    log_hex("[VIEW] on yaw*100: ", (uintptr_t)y); log_hex("[VIEW] pitch*100: ", (uintptr_t)pi); log_hex("[VIEW] ms: ", (uintptr_t)ms);
    log_hex("[VIEW] hook: ", (uintptr_t)(g_origCamTick ? 1 : 0)); log_hex("[VIEW] count: ", (uintptr_t)g_viewCount);
}
// ini=<cloneHex>,<heroHex>: comp189: call OLHero init RVA 0xEE9250 (vtable slot +0xA88, the function the script
// exec thunk 0x404C12E0 calls) on the clone, on the game thread; log, then restore [ctrl+0xC38] = live hero.
static volatile int g_iniReq = 0; static uintptr_t g_iniClone = 0, g_iniHero = 0;
static void pc_ini(const char* s)
{
    const char* p = s; if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    uintptr_t clone = 0; if (!pc_parse_num(p, 16, &clone) || clone < 0x10000ULL) { log_write("[INI] bad clone\n"); return; }
    while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) p++;
    if (*p != ',') { log_write("[INI] bad comma\n"); return; }
    p++; if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    uintptr_t hero = 0; if (!pc_parse_num(p, 16, &hero) || hero < 0x10000ULL) { log_write("[INI] bad hero\n"); return; }
    names2_load_globals();
    { uintptr_t ctrl = 0; if (safe_read_bytes(g_imageBase + 0x219FF58, &ctrl, 8) && ctrl > 0x10000ULL) {
        uintptr_t cur = 0; safe_read_bytes(ctrl + 0xC38, &cur, 8);
        log_hex("[INI] ctrl: ", ctrl); log_hex("[INI] ctrl+C38 before: ", cur); } }
    { uintptr_t f = 0; unsigned long long b18 = 0; const int offs[7] = { 0x44C, 0x673C, 0x66BC, 0x66A4, 0x6680, 0x7DFC, 0x6688 };
      for (int i = 0; i < 7; i++) { if (safe_read_bytes(clone + (uintptr_t)offs[i], &f, 8)) { log_hex("[INI] clone field ofs: ", (uintptr_t)offs[i]); log_hex("[INI] clone field val: ", f); } }
      if (safe_read_bytes(clone + 0x18, &b18, 8)) log_hex("[INI] clone+18: ", (uintptr_t)b18); }
    g_iniClone = clone; g_iniHero = hero; g_iniReq = 1;
    log_hex("[INI] queued clone: ", clone); log_hex("[INI] hero: ", hero);
}
// cdp=<cloneHex>[,<heroHex>]: comp193: dump the clone at this moment (class, loc, flags, level actor array
// membership, the 3 SkeletalMeshComponents: +0x88, world pos, render fields + [val] vtable, hero comps for
// comparison) and the full 8-byte diff of clone comp7 vs hero comp7 (all offsets 0..0x600).
static void pc_cdp(const char* s)
{
    const char* p = s; if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    uintptr_t clone = 0; if (!pc_parse_num(p, 16, &clone) || clone < 0x10000ULL) { log_write("[CDP] bad clone\n"); return; }
    while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) p++;
    uintptr_t hero = 0;
    if (*p == ',') { p++; if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2; pc_parse_num(p, 16, &hero); }
    names2_load_globals();
    { float l[3]; uintptr_t cls = 0; char cn[56]; cn[0] = 0;
      if (safe_read_bytes(clone + 0x58, &cls, 8)) pc_obj_name_guarded(cls, g_gnameData, g_gnameNum, cn, 56);
      log_hex("[CDP] clone: ", clone); log_write("[CDP] class: "); log_write(cn); log_write("\n");
      if (safe_read_bytes(clone + 0x88, l, 12)) { log_hex("[CDP] x*100: ", (uintptr_t)(long)(l[0] * 100.0f)); log_hex("[CDP] y*100: ", (uintptr_t)(long)(l[1] * 100.0f)); log_hex("[CDP] z*100: ", (uintptr_t)(long)(l[2] * 100.0f)); }
      unsigned int f0 = 0, f4 = 0; if (safe_read_bytes(clone + 0xF0, &f0, 4)) log_hex("[CDP] F0: ", f0); if (safe_read_bytes(clone + 0xF4, &f4, 4)) log_hex("[CDP] F4: ", f4);
    }
    { uintptr_t world = 0, level = 0; unsigned int cnt = 0; uintptr_t arr = 0; int found = -1;
      if (safe_read_bytes(g_imageBase + 0x219C390, &world, 8) && world > 0x10000ULL && safe_read_bytes(world + 0x98, &level, 8) && level > 0x10000ULL) {
        safe_read_bytes(level + 0x68, &arr, 8); safe_read_bytes(level + 0x70, &cnt, 4);
        log_hex("[CDP] level: ", level); log_hex("[CDP] level actors count: ", (uintptr_t)cnt);
        if (arr && cnt < 100000) for (unsigned int i = 0; i < cnt; i++) { uintptr_t a = 0; if (safe_read_bytes(arr + 8 * (uintptr_t)i, &a, 8) && a == clone) { found = (int)i; break; } }
        log_hex("[CDP] clone in level actors idx: ", (uintptr_t)(long)found);
      } else log_write("[CDP] level unreadable\n");
    }
    const int offs[12] = { 0x278, 0x288, 0x290, 0x2F8, 0x37C, 0x45C, 0x464, 0xB0, 0x318, 0x320, 0x4D0, 0x50C };
    uintptr_t c7 = 0, h7 = 0;
    uintptr_t who[2]; who[0] = clone; who[1] = hero;
    for (int w = 0; w < 2; w++) {
        if (!who[w]) continue;
        uintptr_t oa = 0; unsigned int on = 0;
        if (!safe_read_bytes(who[w] + 0x68, &oa, 8) || !safe_read_bytes(who[w] + 0x70, &on, 4) || !oa || on > 0x200) continue;
        int k = 0;
        for (unsigned int i = 0; i < on && k < 8; i++) {
            uintptr_t cp = 0; if (!safe_read_bytes(oa + 8 * (uintptr_t)i, &cp, 8) || cp < 0x10000ULL) continue;
            uintptr_t cc = 0; char cn[56]; cn[0] = 0;
            if (!safe_read_bytes(cp + 0x58, &cc, 8) || pc_obj_name_guarded(cc, g_gnameData, g_gnameNum, cn, 56) <= 0) continue;
            if (!str_contains_ci(cn, "SkeletalMeshComponent")) continue;
            log_hex(w == 0 ? "[CDP] clone comp: " : "[CDP] hero comp: ", cp);
            unsigned char b88 = 0; if (safe_read_bytes(cp + 0x88, &b88, 1)) log_hex("[CDP]  comp+88: ", (uintptr_t)b88);
            { float l[3]; if (safe_read_bytes(cp + 0x94, l, 12)) { log_hex("[CDP]  comp x*100: ", (uintptr_t)(long)(l[0] * 100.0f)); log_hex("[CDP]  comp y*100: ", (uintptr_t)(long)(l[1] * 100.0f)); log_hex("[CDP]  comp z*100: ", (uintptr_t)(long)(l[2] * 100.0f)); } }
            for (int j = 0; j < 12; j++) { uintptr_t v = 0; if (safe_read_bytes(cp + (uintptr_t)offs[j], &v, 8)) { log_hex("[CDP]  ofs: ", (uintptr_t)offs[j]); log_hex("[CDP]  val: ", v); if (v > 0x10000ULL) { uintptr_t vt = 0; if (safe_read_bytes(v, &vt, 8)) log_hex("[CDP]   [val]: ", vt); } } }
            if (w == 0 && k == 0) c7 = cp; if (w == 1 && k == 0) h7 = cp;
            k++;
        }
    }
    if (c7 && h7) {
        int n = 0;
        for (int off = 0; off < 0x600; off += 8) {
            uintptr_t a = 0, b = 0; if (!safe_read_bytes(c7 + (uintptr_t)off, &a, 8) || !safe_read_bytes(h7 + (uintptr_t)off, &b, 8)) break;
            if (a != b) { if (n < 110) { log_hex("[CDD] ofs: ", (uintptr_t)off); log_hex("[CDD] clone: ", a); log_hex("[CDD] hero: ", b); } n++; }
        }
        log_hex("[CDD] diff count: ", (uintptr_t)n);
    }
}
// gvt=<actorHex>[,<mode>]: comp186: call the engine's own component register virtual [comp->vtable+0x290](comp)
// (the loop at RVA 0x569F25 in SpawnActor: for each component with byte [comp+0x88]&1 -> [vtable+0x290]).
// mode 0 = just log [comp+0x88] and call; mode 1 = set bit 0 of [comp+0x88] first.
static volatile int g_gvtReq = 0, g_gvtN = 0, g_gvtI = 0, g_gvtMode = 0; static uintptr_t g_gvtComps[8];
static void pc_gvt(const char* s)
{
    const char* p = s; if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    uintptr_t actor = 0; if (!pc_parse_num(p, 16, &actor) || actor < 0x10000ULL) { log_write("[GVT] bad actor\n"); return; }
    int mode = 0; while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) p++;
    if (*p == ',') { p++; uintptr_t m = 0; pc_parse_num(p, 10, &m); mode = (int)m; }
    names2_load_globals();
    { uintptr_t world = 0; if (safe_read_bytes(g_imageBase + 0x219C390, &world, 8) && world > 0x10000ULL) { unsigned int w88 = 0; safe_read_bytes(world + 0x88, &w88, 4); log_hex("[GVT] world+88: ", w88); } }
    uintptr_t oa = 0; unsigned int on = 0;
    if (!safe_read_bytes(actor + 0x68, &oa, 8) || !safe_read_bytes(actor + 0x70, &on, 4) || !oa || on > 0x100) { log_write("[GVT] no comps\n"); return; }
    g_gvtN = 0; g_gvtI = 0; g_gvtMode = mode;
    for (unsigned int i = 0; i < on && g_gvtN < 8; i++) {
        uintptr_t cp = 0; if (!safe_read_bytes(oa + 8 * (uintptr_t)i, &cp, 8) || cp < 0x10000ULL) continue;
        uintptr_t cc = 0; char cn[56]; cn[0] = 0;
        if (!safe_read_bytes(cp + 0x58, &cc, 8) || pc_obj_name_guarded(cc, g_gnameData, g_gnameNum, cn, 56) <= 0) continue;
        if (!str_contains_ci(cn, "SkeletalMeshComponent")) continue;
        log_hex("[GVT] comp: ", cp);
        unsigned char b88 = 0; safe_read_bytes(cp + 0x88, &b88, 1); log_hex("[GVT] comp+88: ", (uintptr_t)b88);
        if (mode == 1) { unsigned char nb = b88 | 1; safe_write_bytes(cp + 0x88, &nb, 1); log_hex("[GVT] comp+88 set: ", (uintptr_t)nb); }
        g_gvtComps[g_gvtN++] = cp;
    }
    log_hex("[GVT] n: ", (uintptr_t)g_gvtN); log_hex("[GVT] mode: ", (uintptr_t)mode);
    g_gvtReq = g_gvtN ? 1 : 0;
}
// pef=OBJ,FN (hex, optional 0x): queue ProcessEvent(OBJ, FN) with zeroed parms on the game thread (Hook_ProcessEvent).
static void pc_pef(const char* s)
{
    uintptr_t obj = 0, fn = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj)) { log_write("[PF] bad obj\n"); return; }
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (*s != ',') { log_write("[PF] bad comma\n"); return; }
    s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &fn)) { log_write("[PF] bad fn\n"); return; }
    g_gtPeObj = obj; g_gtPeFunc = fn; g_gtPeUseParms = 0; g_gtPeReq = 1;
    log_hex("[PF] queued obj: ", obj); log_hex("[PF] queued fn: ", fn);
}
static volatile int g_gwOn = 0; static volatile int g_gwCount = 0; static volatile int g_gwTotal = 0; static volatile int g_gwStrict = 0;
// walk=0xOBJ: list every named UObject pointer found in the first 0x2000 bytes of OBJ (8-byte slots).
static void pc_walk(const char* s)
{
    uintptr_t obj = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj) || obj < 0x10000ULL) { log_write("[WK] bad obj\n"); return; }
    names2_load_globals();
    uintptr_t nd = g_gnameData; unsigned int nn = g_gnameNum;
    int cnt = 0;
    for (uintptr_t off = 0; off < 0x2000; off += 8) {
        uintptr_t p = 0;
        if (!safe_read_bytes(obj + off, &p, 8)) continue;
        if (p < 0x10000ULL) continue;
        if (p >= 0x7FF000000000ULL) continue;
        char nm[56]; nm[0] = 0;
        if (pc_obj_name_guarded(p, nd, nn, nm, 56) <= 0) continue;
        char cl[56]; cl[0] = 0;
        uintptr_t cp = 0;
        if (safe_read_bytes(p + 0x58, &cp, 8) && cp >= 0x10000ULL) pc_obj_name_guarded(cp, nd, nn, cl, 56);
        char line[220]; char* q = line;
        q = pd_str(q, "[WK] off=0x"); q = pd_hex(q, off); q = pd_str(q, " ptr=0x"); q = pd_hex(q, p);
        q = pd_str(q, " name="); q = pd_str(q, nm); q = pd_str(q, " class="); q = pd_str(q, cl); *q = 0; log_write(line);
        if (++cnt >= 150) break;
    }
    log_hex("[WK] count: ", (uintptr_t)cnt);
}
// cow=<class name substring>: list GObjects whose class name (+0x58) contains substr: index, obj, name, class.
static void pc_cow(const char* s)
{
    char want[40]; int k = 0;
    while (s[k] && s[k] != '\n' && s[k] != '\r' && s[k] != ',' && s[k] != ' ' && k < 39) { want[k] = s[k]; k++; }
    want[k] = 0;
    if (!k) { log_write("[CO] bad\n"); return; }
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    int cnt = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0; if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        uintptr_t cls = 0;
        if (!safe_read_bytes(obj + 0x58, &cls, 8) || cls < 0x10000ULL) continue;
        char cn[56]; cn[0] = 0;
        if (pc_obj_name_guarded(cls, nd, nn, cn, 56) <= 0) continue;
        if (!str_contains_ci(cn, want)) continue;
        char nm[56]; nm[0] = 0; pc_obj_name_guarded(obj, nd, nn, nm, 56);
        char line[220]; char* q = line;
        q = pd_str(q, "[CO] i="); q = pd_int(q, (long)i);
        q = pd_str(q, " obj=0x"); q = pd_hex(q, obj);
        q = pd_str(q, " name="); q = pd_str(q, nm);
        q = pd_str(q, " class="); q = pd_str(q, cn); *q = 0; log_write(line);
        if (++cnt >= 80) { log_write("[CO] cap 80\n"); break; }
    }
    log_hex("[CO] count: ", (uintptr_t)cnt);
}
// cfn=<class name substring>: list UFunction objects (class name "Function") whose outer class matches.
static void pc_cfn(const char* s)
{
    char want[40]; int k = 0;
    while (s[k] && s[k] != '\n' && s[k] != '\r' && k < 39) { want[k] = s[k]; k++; }
    want[k] = 0;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    int cnt = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0; if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        uintptr_t cls = 0, outer = 0;
        if (!safe_read_bytes(obj + 0x58, &cls, 8) || cls < 0x10000ULL) continue;
        char cn[56]; cn[0] = 0;
        if (pc_obj_name_guarded(cls, nd, nn, cn, 56) <= 0) continue;
        if (!str_eq(cn, "Function")) continue;
        if (!safe_read_bytes(obj + 0x48, &outer, 8) || outer < 0x10000ULL) continue;
        char on[56]; on[0] = 0;
        if (pc_obj_name_guarded(outer, nd, nn, on, 56) <= 0) continue;
        if (!str_contains_ci(on, want)) continue;
        char nm[56]; nm[0] = 0; pc_obj_name_guarded(obj, nd, nn, nm, 56);
        char line[220]; char* q = line;
        q = pd_str(q, "[CF] outer="); q = pd_str(q, on); q = pd_str(q, " fn="); q = pd_str(q, nm);
        q = pd_str(q, " obj=0x"); q = pd_hex(q, obj); q = pd_str(q, " i="); q = pd_int(q, (long)i);
        *q = 0; log_write(line);
        cnt++;
    }
    log_hex("[CF] count: ", (uintptr_t)cnt);
}
// pe=OBJ,FN,OFF,a,b,c (OBJ/FN/OFF plain hex, a/b/c signed decimal = cm*100 floats):
// calls g_originalProcessEvent(OBJ, FN, parms, res) with parms = 64 zero bytes, 3 floats at OFF.
// ProcessEvent watch on one object: pew=0xOBJ logs each function called on it (first 100); per=N queues
// a game-thread replay of captured call N with a zeroed parms buffer (same call form as pe=).
static volatile uintptr_t g_peWatch[6]; static volatile int g_peWatchCount = 0;
static uintptr_t g_peCalls[16][2]; static int g_peCallN = 0;
static void pc_com(const char* s)
{
    uintptr_t obj = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj) || obj < 0x10000ULL) return;
    names2_load_globals();
    uintptr_t arr = 0;
    if (!safe_read_bytes(obj + 0x68, &arr, 8) || arr < 0x10000ULL) { log_write("[CM] no array\n"); return; }
    log_hex("[CM] obj: ", obj); log_hex("[CM] arr: ", arr);
    for (int k = 0; k < 8; k++) {
        uintptr_t p = 0; if (!safe_read_bytes(arr + 8 * (uintptr_t)k, &p, 8)) break;
        char nm[56]; nm[0] = 0;
        if (p >= 0x10000ULL && g_gnameData && g_gnameNum > 1000) pc_obj_name_guarded(p, g_gnameData, g_gnameNum, nm, 56);
        log_hex("[CM] entry: ", (uintptr_t)k); log_hex("[CM] ptr: ", p);
        log_write("[CM] name: "); log_write(nm); log_write("\n");
    }
}
static unsigned char g_peParms[16][96]; // FFrame copy of call n (as passed to ProcessEvent)
static void pc_per(const char* s)
{
    while (*s == '=' || *s == ' ') s++;
    uintptr_t n = 0; int k = 0;
    if (*s < '1' || *s > '9') { log_write("[PE] bad args"); return; }
    while (*s >= '0' && *s <= '9') { n = n * 10 + (uintptr_t)(*s - '0'); s++; k++; }
    if (!k || (int)n > g_peCallN) { log_hex("[PE] n out of range: ", n); return; }
    g_gtPeObj = g_peCalls[n - 1][0]; g_gtPeFunc = g_peCalls[n - 1][1]; g_gtPeIdx = (int)n; g_gtPeReq = 1;
    g_gtPeUseParms = 1;
    log_hex("[PE] queued replay n: ", n); log_hex("[PE] obj: ", g_gtPeObj); log_hex("[PE] func: ", g_gtPeFunc);
}
// nm=0xADDR: raw header dwords + name + class + outer of any UObject-like pointer (diagnose name read).
static void pc_nm(const char* s)
{
    uintptr_t obj = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj) || obj < 0x10000ULL) return;
    names2_load_globals();
    unsigned int q[3] = {0, 0, 0};
    safe_read_bytes(obj + 0x50, q, 12);
    log_hex("[NM] obj: ", obj);
    log_hex("[NM] +50: ", q[0]); log_hex("[NM] +54: ", q[1]); log_hex("[NM] +58 low: ", q[2]);
    log_hex("[NM] gnameData: ", g_gnameData); log_hex("[NM] gnameNum: ", (uintptr_t)g_gnameNum);
    char nm[56]; nm[0] = 0;
    int r = pc_obj_name_guarded(obj, g_gnameData, g_gnameNum, nm, 56);
    log_hex("[NM] name result: ", (uintptr_t)r);
    log_write("[NM] name: "); log_write(nm); log_write("\n");
    log_hex_bytes("[NM] nmhex: ", nm, 12);
    { char fn2[56]; fn2[0] = 0; int r3 = fname_lookup(q[0], fn2, 56); log_hex("[NM] fname_lookup result: ", (uintptr_t)r3); log_hex_bytes("[NM] fname hex: ", fn2, 12); }
    uintptr_t cls = 0;
    if (safe_read_bytes(obj + 0x58, &cls, 8) && cls >= 0x30000ULL) {
        char cn[56]; cn[0] = 0;
        int r2 = pc_obj_name_guarded(cls, g_gnameData, g_gnameNum, cn, 56);
        log_hex("[NM] class ptr: ", cls); log_hex("[NM] class result: ", (uintptr_t)r2);
        log_write("[NM] class: "); log_write(cn); log_write("\n");
    }
    uintptr_t outer = 0;
    if (safe_read_bytes(obj + 0x48, &outer, 8) && outer >= 0x30000ULL) {
        char on[56]; on[0] = 0; pc_obj_name_guarded(outer, g_gnameData, g_gnameNum, on, 56);
        log_hex("[NM] outer ptr: ", outer); log_write("[NM] outer: "); log_write(on); log_write("\n");
    }
}
static void pc_pe(const char* s, int ints)
{
    uintptr_t obj = 0, fn = 0, offv = 0; int a = 0, b = 0, c = 0, neg = 0;
    if (!pc_parse_num(s, 16, &obj)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (*s != ',') return; s++;
    if (!pc_parse_num(s, 16, &fn)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (*s != ',') return; s++;
    if (!pc_parse_num(s, 16, &offv)) return;
    int vals[3]; int n = 0;
    while (*s && n < 3) {
        if (*s == ',') { s++; neg = 0; if (*s == '-') { neg = 1; s++; }
            uintptr_t v = 0; if (!pc_parse_num(s, 10, &v)) break; vals[n++] = neg ? -(int)v : (int)v;
            while (*s >= '0' && *s <= '9') s++;
        } else s++;
    }
    log_hex("[P] obj: ", obj); log_hex("[P] fn: ", fn); log_hex("[P] off: ", offv); log_hex("[P] n: ", (uintptr_t)n);
    if (!obj || !fn || !g_originalProcessEvent || n < 3 || offv > 48) { log_write("[P] bad args"); return; }
    names2_load_globals();
    char fnm[56]; fnm[0] = 0;
    if (pc_obj_name_guarded(fn, g_gnameData, g_gnameNum, fnm, 56) <= 0) { log_write("[P] fn has no name - not calling"); return; }
    log_write(fnm);
    char onm[56]; onm[0] = 0;
    if (pc_obj_name_guarded(obj, g_gnameData, g_gnameNum, onm, 56) > 0) log_write(onm);
    unsigned char parms[64]; memset(parms, 0, sizeof(parms));
    float v[3]; v[0] = (float)vals[0] / 100.0f; v[1] = (float)vals[1] / 100.0f; v[2] = (float)vals[2] / 100.0f;
    if (ints) memcpy(parms + offv, vals, 12); else memcpy(parms + offv, v, 12);
    unsigned char res[16]; memset(res, 0, sizeof(res));
    g_originalProcessEvent((void*)obj, (void*)fn, parms, res);
    unsigned int r0 = 0, r1 = 0; memcpy(&r0, res, 4); memcpy(&r1, res + 4, 4);
    log_hex("[P] res0: ", (uintptr_t)r0); log_hex("[P] res1: ", (uintptr_t)r1);
    { unsigned int p0 = 0, p12 = 0; memcpy(&p0, parms, 4); memcpy(&p12, parms + 12, 4);
      log_hex("[P] post0: ", (uintptr_t)p0); log_hex("[P] post12: ", (uintptr_t)p12); }
    log_write("[P] call returned");
}

// loc=0xOBJ: log actor +0x88 floats (x*100) and yaw at +0x98.
static void pc_loc_one(uintptr_t obj)
{
    if (!obj) return;
    unsigned char b[24];
    if (!safe_read_bytes(obj + 0x88, b, 24)) { log_hex("[L] unreadable: ", obj); return; }
    float x = 0, y = 0, z = 0; memcpy(&x, b, 4); memcpy(&y, b + 4, 4); memcpy(&z, b + 8, 4);
    int yaw = 0; memcpy(&yaw, b + 0x10, 4);
    char line[160]; char* q = line;
    q = pd_str(q, "[L] A obj=0x"); q = pd_hex(q, obj);
    q = pd_str(q, " x="); q = pd_int(q, (long)(int)(x * 100.0f));
    q = pd_str(q, " y="); q = pd_int(q, (long)(int)(y * 100.0f));
    q = pd_str(q, " z="); q = pd_int(q, (long)(int)(z * 100.0f));
    q = pd_str(q, " yaw="); q = pd_int(q, (long)yaw);
    *q = 0; log_write(line);
}
static void pc_loc_kw(const char* s)
{
    uintptr_t obj = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj)) { log_write("[L] bad parse"); return; }
    pc_loc_one(obj);
}

// Game-thread spawn request (set by spn=, executed inside Hook_ProcessEvent).
static volatile int g_muteCl = 0; // comp163: mutecl=1 -> after the spawn, swallow every ProcessEvent on the new actor (test: is the clone's tick the camera hijack / crash source)
static volatile uintptr_t g_muteActor = 0; static volatile unsigned long g_muteCount = 0;
static volatile int g_gtSpawnReq = 0;
static volatile uintptr_t g_gtSpawnActor = 0;
static volatile uintptr_t g_gtSpawnTpl = 0;
static volatile unsigned long g_syncEv[4] = {0, 0, 0, 0}; // world events received: 0 doors, 1 items, 2 checkpoint, 3 trigger
static volatile uintptr_t g_gtSpawnWorld = 0, g_gtSpawnCls = 0, g_gtSpawnInst11C = 0;
static float g_gtSpawnLoc[3]; static int g_gtSpawnRot[3];
// mv=0xOBJ,x*100,y*100,z*100: call the engine's own SetLocation implementation directly.
// AActor::execSetLocation RVA 0x4DDCC0 (FUNC_NATIVE 267, UFunction+0xF8) builds an FVector from
// Stack.Code and calls RVA 0x56B540(rcx=[RVA 0x219C390], rdx=actor, r8=&FVector, r9=0, 0, 0).
// The function checks actor flags (+0xF0 bit 0 / +0xF4 0x200000 = static), compares loc, moves.
// comp74: pc_mv (probe thread) posts a request; gt_mv_exec() runs the engine call on the game thread.
static volatile int g_gtMvReq = 0, g_gtMvDone = 0;
static volatile int g_gtMvRes = -1;
static volatile uintptr_t g_gtMvObj = 0;
static volatile float g_gtMvLoc[3] = { 0.0f, 0.0f, 0.0f };
static void gt_mv_exec(void)
{
    uintptr_t obj = g_gtMvObj; float v[3];
    v[0] = g_gtMvLoc[0]; v[1] = g_gtMvLoc[1]; v[2] = g_gtMvLoc[2];
    g_gtMvReq = 0;
    int r = -1; uintptr_t world = 0;
    if (g_imageBase && safe_read_bytes(g_imageBase + 0x219C390, &world, 8) && world >= 0x10000ULL) {
        typedef int (__fastcall *fn_move)(void* w, void* actor, float* loc, int a4, int a5, int a6);
        fn_move f = (fn_move)(g_imageBase + 0x56B540);
        r = f((void*)world, (void*)obj, v, 0, 0, 0);
    }
    g_gtMvRes = r; g_gtMvDone = 1;
}
static void pc_mv(const char* s)
{
    uintptr_t obj = 0; int vals[3]; int n = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    while (*s && n < 3) {
        if (*s == ',') { s++; int neg = 0; if (*s == '-') { neg = 1; s++; }
            uintptr_t v = 0; if (!pc_parse_num(s, 10, &v)) break; vals[n++] = neg ? -(int)v : (int)v;
            while (*s >= '0' && *s <= '9') s++;
        } else s++;
    }
    log_hex("[M] obj: ", obj); log_hex("[M] n: ", (uintptr_t)n);
    if (!obj || n < 3 || !g_imageBase) { log_write("[M] bad args"); return; }
    names2_load_globals();
    if (!samp_name_guarded(obj, "OLHero", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(obj, "StaticMeshActor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(obj, "SkeletalMeshActor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(obj, "OLDoor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(obj, "InterpActor", g_gnameData, g_gnameNum)) { log_write("[M] name check failed - not calling"); return; }
    uintptr_t world = 0;
    if (!safe_read_bytes(g_imageBase + 0x219C390, &world, 8) || world < 0x10000ULL) { log_write("[M] world ptr unreadable"); return; }
    log_hex("[M] world: ", world);
    float v[3]; v[0] = (float)vals[0] / 100.0f; v[1] = (float)vals[1] / 100.0f; v[2] = (float)vals[2] / 100.0f;
    // comp74: the SetLocation call now runs on the GAME THREAD (Hook_ProcessEvent). Calling it from
    // this probe thread ran the Touch/Kismet handling in parallel with the game tick (comp72: the
    // door chain stopped after Trigger.Touch and the main thread froze; the AISpawn chain spawned
    // an enemy from the wrong thread).
    g_gtMvObj = obj; g_gtMvLoc[0] = v[0]; g_gtMvLoc[1] = v[1]; g_gtMvLoc[2] = v[2];
    g_gtMvDone = 0; g_gtMvRes = -1; g_gtMvReq = 1;
    for (int w = 0; w < 400 && !g_gtMvDone; w++) Sleep(1);
    if (!g_gtMvDone) { g_gtMvReq = 0; log_write("[M] game thread timeout"); return; }
    log_hex("[M] result: ", (uintptr_t)g_gtMvRes);
}

// sr=0xOBJ,pitch,yaw,roll: call AActor's inner SetRotation: RVA 0x56BA50(rcx=world, rdx=actor, r8=&zero12, r9=&rotator{pitch,yaw,roll ints})
// (from AActor::execSetRotation RVA 0x4DDD70 disasm: r8 = 3 zero floats, r9 = Rotator copy).
static void pc_sr(const char* s)
{
    uintptr_t obj = 0; int vals[3]; int n = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    while (*s && n < 3) {
        if (*s == ',') { s++; int neg = 0; if (*s == '-') { neg = 1; s++; }
            uintptr_t v = 0; if (!pc_parse_num(s, 10, &v)) break; vals[n++] = neg ? -(int)v : (int)v;
            while (*s >= '0' && *s <= '9') s++;
        } else s++;
    }
    log_hex("[SR] obj: ", obj); log_hex("[SR] n: ", (uintptr_t)n);
    if (!obj || n < 3 || !g_imageBase) { log_write("[SR] bad args"); return; }
    names2_load_globals();
    if (!samp_name_guarded(obj, "InterpActor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(obj, "OLHero", g_gnameData, g_gnameNum)) { log_write("[SR] name check failed - not calling"); return; }
    uintptr_t world = 0;
    if (!safe_read_bytes(g_imageBase + 0x219C390, &world, 8) || world < 0x10000ULL) { log_write("[SR] world ptr unreadable"); return; }
    int z[3]; z[0] = 0; z[1] = 0; z[2] = 0;
    int rot[3]; rot[0] = vals[0]; rot[1] = vals[1]; rot[2] = vals[2];
    // execSetRotation passes arg5 = 0 and arg6 = &struct{zeros, float 1.0 at +0x28} (comp57: a 4-arg call crashed).
    unsigned char outb[96]; memset(outb, 0, sizeof(outb));
    { float one = 1.0f; memcpy(outb + 0x28, &one, 4); }
    typedef int (__fastcall *fn_rot)(void* w, void* actor, int* z, int* rot, int a5, void* a6);
    fn_rot f = (fn_rot)(g_imageBase + 0x56BA50);
    int r = f((void*)world, (void*)obj, z, rot, 0, outb);
    log_hex("[SR] result: ", (uintptr_t)r);
}

// fl=0xOBJ: log the actor flag dwords +0xE0..+0x104 (hidden / visibility / static bits).
static void pc_fl(const char* s)
{
    uintptr_t obj = 0;
    if (!pc_parse_num(s, 16, &obj) || obj < 0x10000ULL) return;
    log_hex("[FL] obj: ", obj);
    { uintptr_t p = 0; if (safe_read_bytes(obj + 0x68, &p, 8)) log_hex("[FL] +68: ", p); if (safe_read_bytes(obj + 0x78, &p, 8)) log_hex("[FL] +78: ", p); }
    unsigned int offs[10] = {0xE0, 0xE4, 0xE8, 0xEC, 0xF0, 0xF4, 0xF8, 0xFC, 0x100, 0x104};
    for (int k = 0; k < 10; k++) { unsigned int v = 0; if (safe_read_bytes(obj + offs[k], &v, 4)) log_hex("[FL] val: ", ((unsigned long long)offs[k] << 32) | v); }
}
static void pc_ev(const char* s);
// df=0xOBJ: log the OLDoor candidate state dwords (the 17 bytes that changed in the comp27 door-open diff).
static void pc_df(const char* s)
{
    uintptr_t obj = 0;
    if (!pc_parse_num(s, 16, &obj) || obj < 0x10000ULL) return;
    unsigned int offs[7] = {0x134, 0xA58, 0xA78, 0xD8C, 0xD94, 0xD9C, 0xE58};
    char line[240]; char* q = line;
    q = pd_str(q, "[DF] obj=0x"); q = pd_hex(q, obj);
    for (int k = 0; k < 7; k++) { unsigned int v = 0; if (safe_read_bytes(obj + offs[k], &v, 4)) { q = pd_str(q, " "); q = pd_int(q, (long)offs[k]); q = pd_str(q, "="); q = pd_hex(q, v); } }
    *q = 0; log_write(line);
}
// spn=0xINST,x*100,y*100,z*100,yaw[,tpl=0xTPL]: spawn a new actor of INST's class with the engine spawn fn.
// Actor::execSpawn RVA 0x6A6DA0 (UFunction Spawn +0xF8) steps class/owner/tag/loc/rot and calls
// RVA 0x569510(rcx=world, rdx=class, r8=0, r9=&loc, [rsp+20]=&rot, [rsp+28..50]=0).
// The class pointer of an actor instance is at +0x58 (verified with UFunction dump: +0x48 outer,
// +0x58 class). INST is a live actor instance whose class name is checked before the call.
static void pc_spn(const char* s)
{
    uintptr_t inst = 0; int vals[4]; int n = 0;
    if (!pc_parse_num(s, 16, &inst)) return;
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    while (*s && n < 4) {
        if (*s == ',') { s++; int neg = 0; if (*s == '-') { neg = 1; s++; }
            uintptr_t v = 0; if (!pc_parse_num(s, 10, &v)) break; vals[n++] = neg ? -(int)v : (int)v;
            while (*s >= '0' && *s <= '9') s++;
        } else s++;
    }
    log_hex("[S] inst: ", inst); log_hex("[S] n: ", (uintptr_t)n);
    if (!inst || n < 4 || !g_imageBase) { log_write("[S] bad args"); return; }
    names2_load_globals();
    if (!samp_name_guarded(inst, "SkeletalMeshActor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(inst, "StaticMeshActor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(inst, "OLHero", g_gnameData, g_gnameNum)) {
        // comp209: the supplied instance is stale (e.g. the hero before a take-over): fall back to the controlled pawn [ctrl+0xC38]
        uintptr_t ctrl2 = 0, pawn2 = 0;
        if (safe_read_bytes(g_imageBase + 0x219FF58, &ctrl2, 8) && ctrl2 > 0x10000ULL && safe_read_bytes(ctrl2 + 0xC38, &pawn2, 8) && pawn2 > 0x10000ULL &&
            samp_name_guarded(pawn2, "OLHero", g_gnameData, g_gnameNum)) {
            log_hex("[S] inst stale, using ctrl+C38 pawn: ", pawn2); inst = pawn2;
        } else { log_write("[S] inst name check failed and no live pawn - not calling"); return; }
    }
    uintptr_t cls = 0;
    if (!safe_read_bytes(inst + 0x58, &cls, 8) || cls < 0x10000ULL) { log_write("[S] class ptr unreadable"); return; }
    if (!samp_name_guarded(cls, "SkeletalMeshActor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(cls, "StaticMeshActor", g_gnameData, g_gnameNum) &&
        !samp_name_guarded(cls, "OLHero", g_gnameData, g_gnameNum)) { log_write("[S] class name check failed - not calling"); return; }
    log_hex("[S] class: ", cls);
    { unsigned int cf = 0; if (safe_read_bytes(cls + 0x12C, &cf, 4)) log_hex("[S] class flags: ", cf); }
    uintptr_t world = 0;
    if (!safe_read_bytes(g_imageBase + 0x219C390, &world, 8) || world < 0x10000ULL) { log_write("[S] world ptr unreadable"); return; }
    float loc[3]; loc[0] = (float)vals[0] / 100.0f; loc[1] = (float)vals[1] / 100.0f; loc[2] = (float)vals[1] * 0.0f + (float)vals[2] / 100.0f;
    int rot[3]; rot[0] = 0; rot[1] = vals[3]; rot[2] = 0;
    uintptr_t f11c = 0; safe_read_bytes(inst + 0x11C, &f11c, 8);
    log_hex("[S] inst+11C: ", f11c);
    uintptr_t tpl = 0; { int ti = 0; if (pc_find(s, "tpl=0x", &ti)) pc_parse_num(s + ti, 16, &tpl); }
    log_hex("[S] template: ", tpl);
    if (g_spnOver11C) { f11c = g_spn11C; log_hex("[S] arg10 override: ", f11c); }
    // Queue the spawn for the game thread: Hook_ProcessEvent runs the call inside the engine tick.
    g_gtSpawnWorld = world; g_gtSpawnCls = cls; g_gtSpawnInst11C = f11c; g_gtSpawnTpl = tpl;
    memcpy(g_gtSpawnLoc, loc, 12); memcpy(g_gtSpawnRot, rot, 12);
    g_gtSpawnReq = 1;
    log_write("[S] queued for game thread");
}

// iar=1 / iar=0: auto-record InterpActor transforms every console tick (250 ms).
// First tick logs all instances ([IA] k= i= obj= name=); later ticks log only changed ones:
// [IA] t=<ms since arm> k=<k> l=<x*100,y*100,z*100> r=<pitch,yaw,roll>. Loc at +0x88 (3 floats), rotation ints +0x94/+0x98/+0x9C.
static volatile int g_iarOn = 0; static int g_iarN = 0; static uintptr_t g_iarObj[96];
static int g_iarPrevLoc[96][3]; static int g_iarPrevRot[96][3]; static int g_iarHave = 0; static int g_iarTicks = 0; static int g_iarLogs = 0;
static void iar_start(void)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    g_iarN = 0; g_iarHave = 0; g_iarTicks = 0; g_iarLogs = 0;
    for (unsigned int i = 0; i < gn && g_iarN < 96; i++) {
        uintptr_t obj = 0; if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        uintptr_t cls = 0; if (!safe_read_bytes(obj + 0x58, &cls, 8) || cls < 0x10000ULL) continue;
        char cn[56]; cn[0] = 0;
        if (pc_obj_name_guarded(cls, nd, nn, cn, 56) <= 0) continue;
        if (!str_eq(cn, "InterpActor")) continue;
        char nm[56]; nm[0] = 0; pc_obj_name_guarded(obj, nd, nn, nm, 56);
        if (str_contains_ci(nm, "Default__")) continue;
        g_iarObj[g_iarN] = obj;
        char line[160]; char* q = line;
        q = pd_str(q, "[IA] k="); q = pd_int(q, (long)g_iarN); q = pd_str(q, " i="); q = pd_int(q, (long)i);
        q = pd_str(q, " obj=0x"); q = pd_hex(q, obj); q = pd_str(q, " name="); q = pd_str(q, nm); *q = 0; log_write(line);
        g_iarN++;
    }
    log_hex("[IA] count: ", (uintptr_t)g_iarN);
    g_iarOn = 1;
}
static void iar_tick(void)
{
    if (!g_iarOn) return;
    g_iarTicks++;
    int ms = g_iarTicks * 250;
    for (int k = 0; k < g_iarN; k++) {
        unsigned char b[24];
        if (!safe_read_bytes(g_iarObj[k] + 0x88, b, 24)) continue;
        float x = 0, y = 0, z = 0; memcpy(&x, b, 4); memcpy(&y, b + 4, 4); memcpy(&z, b + 8, 4);
        int loc[3], rot[3];
        loc[0] = (int)(x * 100.0f); loc[1] = (int)(y * 100.0f); loc[2] = (int)(z * 100.0f);
        memcpy(&rot[0], b + 0x0C, 4); memcpy(&rot[1], b + 0x10, 4); memcpy(&rot[2], b + 0x14, 4);
        int ch = !g_iarHave || loc[0] != g_iarPrevLoc[k][0] || loc[1] != g_iarPrevLoc[k][1] || loc[2] != g_iarPrevLoc[k][2]
               || rot[0] != g_iarPrevRot[k][0] || rot[1] != g_iarPrevRot[k][1] || rot[2] != g_iarPrevRot[k][2];
        if (!ch) continue;
        memcpy(g_iarPrevLoc[k], loc, 12); memcpy(g_iarPrevRot[k], rot, 12);
        if (g_iarLogs >= 1200) continue;
        g_iarLogs++;
        char line[220]; char* q = line;
        q = pd_str(q, "[IA] t="); q = pd_int(q, (long)ms); q = pd_str(q, " k="); q = pd_int(q, (long)k);
        q = pd_str(q, " l="); q = pd_int(q, (long)loc[0]); q = pd_str(q, ","); q = pd_int(q, (long)loc[1]); q = pd_str(q, ","); q = pd_int(q, (long)loc[2]);
        q = pd_str(q, " r="); q = pd_int(q, (long)rot[0]); q = pd_str(q, ","); q = pd_int(q, (long)rot[1]); q = pd_str(q, ","); q = pd_int(q, (long)rot[2]);
        *q = 0; log_write(line);
    }
    g_iarHave = 1;
}

static int g_evModuleOn = 1; // OL2COOP_EVENTS_OFF=1 -> coop_events module off (A/B test, comp69)
// Story gate (kind 3): host holds the story until all connected players are close (sgate=<cm>).
static long g_gateR100 = 0;            // radius in x*100 units (cm * 100); 0 = off
static volatile int g_gatePend = 0;    // a story ProcessEvent was blocked on the host, wait for replay
static volatile uintptr_t g_gatePendObj = 0, g_gatePendFunc = 0;
static int g_gateBlockLog = 0;
static unsigned char g_gateParms[96];  // comp78: parms of a blocked Trigger.Touch call (replayed with it)
static volatile int g_gatePendParms = 0;
static int g_coopRole;                // defined in the co-op runtime section below (tentative decl for the hook)
static volatile int g_localPosValid;  // idem
static int gate_locked(void);
static long long gate_peer_dist(long* which);
static int gate_is_trigger_touch(void* pObject, void* pFunction);
static void gate_console(const char* buf);
static int g_gateMatForce = 0; // probe mathold=1: hold even without a locked gate (comp85 tests)
static int g_gateMatMode = 4;  // 0: +0x254 PlayRate 0, 1: +0x250 play flag 0, 2: both, 3: Position pin, 4: off (default)
static int g_gatePauseEnable = 1; // comp92: pause the host world only while a story gate waits; probe gpause=0/1
static int g_gatePaused = 0;
static HANDLE g_gateGThr = 0;
static DWORD g_gateGThrId = 0;
static unsigned long g_gatePauseStart = 0; // comp92: when the current pause began
static int g_gatePauseDone = 0;            // comp92: pause cap reached for this hold (no second pause)
static unsigned long g_gatePauseCap = 30000; // comp92: max pause ms, then resume with the event still held
static void gate_mat_tick(void* pObject); // comp85: native matinee hold (PlayRate 0 while locked)
static void gate_mat_poll(void);
static void gate_mat_console(const char* buf);

// mem=0xADDR,n : hex dump n bytes (<=256) at ADDR; per 16-byte line also the qwords that fall
// inside the exe image, logged as RVA (comp84: find the native Func pointer in a UFunction object).
static void pc_mem(const char* s)
{
    uintptr_t addr = 0; int n = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &addr)) { log_write("[M] bad addr"); return; }
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (!pc_next_field(&s, 0, &n)) n = 64;
    if (n <= 0 || n > 1024) n = 64;
    unsigned char b[1024]; memset(b, 0, sizeof(b));
    int ok = safe_read_bytes(addr, b, (size_t)n);
    log_hex("[M] addr: ", addr); log_hex("[M] n: ", (uintptr_t)n); log_hex("[M] ok: ", (uintptr_t)ok);
    if (!ok) return;
    for (int k = 0; k < n; k += 16) {
        int len = (n - k < 16) ? (n - k) : 16;
        log_hex_bytes("[M] d:", b + k, len);
        char line[160]; char* q = line; q = pd_str(q, "[M] rva:");
        for (int j = 0; j + 8 <= len; j += 8) {
            uintptr_t v = 0; memcpy(&v, b + k + j, 8);
            if (g_imageBase && v >= g_imageBase && v < g_imageBase + 0x4000000ULL) { q = pd_str(q, " 0x"); q = pd_hex(q, v - g_imageBase); }
            else q = pd_str(q, " -");
        }
        *q = 0; log_write(line);
    }
}
// xrva=0xRVA,n : hex dump n bytes (<=512) at imageBase+RVA (comp84: code bytes to disassemble)
static void pc_xrva(const char* s)
{
    uintptr_t rva = 0; int n = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &rva)) { log_write("[X] bad rva"); return; }
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (!pc_next_field(&s, 0, &n)) n = 128;
    if (n <= 0 || n > 512) n = 128;
    if (!g_imageBase) { log_write("[X] no image base"); return; }
    unsigned char b[512]; memset(b, 0, sizeof(b));
    if (!safe_read_bytes(g_imageBase + rva, b, (size_t)n)) { log_write("[X] unreadable"); return; }
    log_hex("[X] rva: ", rva); log_hex("[X] n: ", (uintptr_t)n);
    for (int k = 0; k < n; k += 32) log_hex_bytes("[X] b:", b + k, (n - k < 32) ? (n - k) : 32);
}
// samp=<ms> : comp84. Sample the game thread instruction pointer (SuspendThread/GetThreadContext)
// for <ms> milliseconds and log the hottest RIP buckets inside the exe (0x100 aligned RVAs).
// Used to find the native tick function of an actor that advances without ProcessEvent calls
// (MatineeActor while the door matinee plays).
static volatile unsigned long g_gameTid = 0;
static void pc_samp(const char* s)
{
    uintptr_t ms = 0;
    if (!pc_parse_num(s, 10, &ms)) return;
    if (ms == 0 || ms > 60000) ms = 5000;
    if (!g_gameTid) { log_write("[SP] no game tid"); return; }
    HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, (DWORD)g_gameTid);
    if (!th) { log_write("[SP] OpenThread failed"); return; }
    // CONTEXT (AMD64): 0x4D0 bytes, ContextFlags at +0x30, Rip at +0xF8 (winnt.h layout).
    static union { unsigned char raw[0x4D0 + 16]; unsigned long long align; } ctx;
    static struct { uintptr_t rva; unsigned int cnt; } hist[1024];
    int hn = 0; unsigned int total = 0, inExe = 0;
    unsigned long t0 = GetTickCount();
    unsigned int iter = 0;
    while (GetTickCount() - t0 < (unsigned long)ms) {
        if (SuspendThread(th) == (DWORD)-1) break;
        memset(&ctx, 0, sizeof(ctx)); *(unsigned long*)(ctx.raw + 0x30) = 0x00100001UL; // CONTEXT_CONTROL
        BOOL ok = GetThreadContext(th, ctx.raw);
        ResumeThread(th);
        iter++;
        if (!ok) continue;
        total++;
        uintptr_t rip = (uintptr_t)(*(unsigned long long*)(ctx.raw + 0xF8));
        if (rip >= g_imageBase && rip < g_imageEnd) {
            inExe++;
            uintptr_t bucket = (rip - g_imageBase) & ~(uintptr_t)0xFF;
            int k = 0; for (; k < hn; k++) if (hist[k].rva == bucket) { hist[k].cnt++; break; }
            if (k == hn && hn < 1024) { hist[hn].rva = bucket; hist[hn].cnt = 1; hn++; }
        }
        if ((iter & 31) == 0) Sleep(0);
    }
    CloseHandle(th);
    log_hex("[SP] ms: ", ms); log_hex("[SP] loops: ", (uintptr_t)iter);
    log_hex("[SP] samples: ", (uintptr_t)total); log_hex("[SP] in exe: ", (uintptr_t)inExe); log_hex("[SP] buckets: ", (uintptr_t)hn);
    for (int j = 0; j < 64 && j < hn; j++) {
        int best = -1; int bc = -1;
        for (int k = 0; k < hn; k++) if ((int)hist[k].cnt > bc) { bc = (int)hist[k].cnt; best = k; }
        if (best < 0 || bc <= 0) break;
        log_hex("[SP] hot rva: ", hist[best].rva); log_hex("[SP] hot count: ", (uintptr_t)hist[best].cnt);
        hist[best].cnt = 0xFFFFFFFFu; // mark used
    }
}
static volatile int g_hdLeft = 0; static volatile unsigned long g_hdAt = 0; // comp264: hd=N -> N state dumps (500 ms apart) of hero actor + hero comp, changed qwords only
static void hd_dump(int seq)
{
    uintptr_t h = g_sampHero, c = 0;
    log_hex("[HD] ---- dump: ", (uintptr_t)seq);
    if (!h) { log_write("[HD] no hero\n"); return; }
    safe_read_bytes(h + 0x44C, &c, 8);
    log_hex("[HD] actor: ", h); log_hex("[HD] comp: ", c);
    static unsigned char prev[0x600], prevA[0x140]; static int have = 0;
    unsigned char cur[0x600], cura[0x140];
    if (c && safe_read_bytes(c, cur, sizeof(cur))) {
        for (int off = 0; off < 0x600; off += 8) {
            uintptr_t v = 0, pv = 0;
            for (int k = 0; k < 8; k++) { v |= (uintptr_t)cur[off + k] << (8 * k); if (have) pv |= (uintptr_t)prev[off + k] << (8 * k); }
            if (!have || v != pv) { log_hex("[HD] C off: ", (uintptr_t)off); log_hex("[HD] C val: ", v); }
        }
        memcpy(prev, cur, sizeof(cur));
    }
    if (safe_read_bytes(h + 0x80, cura, sizeof(cura))) {
        for (int off = 0; off < 0x140; off += 8) {
            uintptr_t v = 0, pv = 0;
            for (int k = 0; k < 8; k++) { v |= (uintptr_t)cura[off + k] << (8 * k); if (have) pv |= (uintptr_t)prevA[off + k] << (8 * k); }
            if (!have || v != pv) { log_hex("[HD] A off: ", (uintptr_t)(0x80 + off)); log_hex("[HD] A val: ", v); }
        }
        memcpy(prevA, cura, sizeof(cura));
    }
    have = 1;
}
static void pc_gwt(void);
static void probe_console(void)
{
    names2_load_globals();
    log_hex("[C] console start gobjNum: ", g_gobjNum);
    log_hex("[C] image base: ", g_imageBase);
    uintptr_t target = 0;
    unsigned long lastHash = 0; int lastInit = 0;
    char buf[256];
    for (int tick = 0; tick < 4000; tick++) {
        Sleep(250);
        if (g_iarOn) iar_tick();
        if (g_hdLeft > 0) { unsigned long hn2 = GetTickCount(); if (g_hdAt == 0 || hn2 - g_hdAt >= 500) { g_hdAt = hn2; g_hdLeft--; hd_dump(g_hdLeft); } }
        if (!pn_read_cmd(buf, 256)) continue;
        unsigned long h = 2166136261UL;
        for (int i = 0; buf[i]; i++) { h ^= (unsigned char)buf[i]; h *= 16777619UL; }
        if (lastInit && h == lastHash) continue;
        lastHash = h; lastInit = 1;
        { int pat = 0; uintptr_t x = 0;
          if (pc_find(buf, "dbgdi=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_dbgNoDI = x ? 1 : 0; log_hex("[DBG] noDI: ", (uintptr_t)g_dbgNoDI); }
          if (pc_find(buf, "dbgiat=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_dbgNoIAT = x ? 1 : 0; log_hex("[DBG] noIAT: ", (uintptr_t)g_dbgNoIAT); }
          if (pc_find(buf, "dbglabel=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_dbgNoLabel = x ? 1 : 0; log_hex("[DBG] noLabel: ", (uintptr_t)g_dbgNoLabel); }
          if (pc_find(buf, "dbgpe=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_dbgNoPE = x ? 1 : 0; log_hex("[DBG] noPE: ", (uintptr_t)g_dbgNoPE); }
          if (pc_find(buf, "dbggate=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_dbgNoGate = x ? 1 : 0; log_hex("[DBG] noGate: ", (uintptr_t)g_dbgNoGate); }
          if (pc_find(buf, "sa7=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_spnA7 = (int)x; log_hex("[S] arg7: ", x); }
          if (pc_find(buf, "sa8=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_spnA8 = (int)x; log_hex("[S] arg8: ", x); }
          if (pc_find(buf, "sa9=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_spnA9 = (int)x; log_hex("[S] arg9: ", x); }
          if (pc_find(buf, "s11c=", &pat)) { const char* p2 = buf + pat; if (p2[0] == '0' && p2[1] == 'x') p2 += 2; if (pc_parse_num(p2, 16, &x)) { g_spn11C = x; g_spnOver11C = 1; log_hex("[S] arg10 override: ", x); } }
          if (pc_find(buf, "le=", &pat) && pc_parse_num(buf + pat, 10, &x)) { // comp215: puppet comp lightenv field: 1 = hero's ptr, 2 = puppet's own comp[0], 0 = zero
            g_pupLeMode = (int)x;
            if (g_pupLeMode == 3) { g_pupLe3Req = 1; log_write("[LE] comp0 init queued\n"); }
            else if (g_pupPComp && g_pupLeOff >= 0) {
              uintptr_t v = g_pupLeMode == 1 ? g_pupLeHero : (g_pupLeMode == 2 ? g_pupLeOwn : 0);
              int w = safe_write_bytes(g_pupPComp + (uintptr_t)g_pupLeOff, &v, 8); g_pupFucReq = 1;
              log_hex("[LE] mode: ", (uintptr_t)g_pupLeMode); log_hex("[LE] write val: ", v); log_hex("[LE] write ok: ", (uintptr_t)w);
            } else { log_hex("[LE] no field/pcomp ofs: ", (uintptr_t)g_pupLeOff); }
          }
          if (pc_find(buf, "wp=", &pat)) { log_write("[WP] disabled (comp219): the component-class swap crashed\n"); } // comp219: wp= never sets the request flag again
          if (pc_find(buf, "ld=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLdReq = (int)x; log_hex("[LD] req: ", x); }
          if (pc_find(buf, "isz=", &pat) && pc_parse_num(buf + pat, 16, &x)) { if (x >= 0x40 && x <= 0x600) g_pupIsz = (int)x; log_hex("[PC] isz: ", (uintptr_t)g_pupIsz); } // comp233
          if (pc_find(buf, "zc=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupZc = (int)x; log_hex("[PC] zc: ", x); } // comp237
          if (pc_find(buf, "lu=", &pat) && pc_parse_num(buf + pat, 10, &x)) { if (x >= 2) { g_pupLuCont = 1; log_write("[LU] continuous on\n"); } else if (x == 0) { g_pupLuCont = 0; log_write("[LU] continuous off\n"); } else { g_pupLuReq = 1; log_hex("[LU] req: ", x); } } // comp231/232: light env update attempt (1 = once, 2 = every 33 ms)
          if (pc_find(buf, "lv=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLvReq = (int)x; log_hex("[LV] req: ", x); } // comp228: light env vtable dump
          if (pc_find(buf, "lw=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLwReq = (int)x; log_hex("[LW] req: ", x); } // comp236: light block fill attempt
          if (pc_find(buf, "lh=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLhReq = (int)x; log_hex("[LH] req: ", x); } // comp238: hero/puppet LE block compare
          if (pc_find(buf, "lhc=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLhcReq = (int)x; log_hex("[LHC] req: ", x); } // comp240: full LE compare
          if (pc_find(buf, "lwa=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLwaReq = (int)x; log_hex("[LWA] req: ", x); } // comp240: actor +0xF0 bit0 + 0x3C4A90 call
          if (pc_find(buf, "lwm=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLwmReq = (int)x; log_hex("[LWM] req: ", x); } // comp241: scene list + engine LE update
          if (pc_find(buf, "lwl=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLwlReq = (int)x; log_hex("[LWL] req: ", x); } // comp242: primitive light-env link scan/write
          if (pc_find(buf, "tpl=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupTplOn = (int)x; log_hex("[TPL] req: ", x); } // comp243: template spawn on/off
          if (pc_find(buf, "ls=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLsReq = (int)x; log_hex("[LS] req: ", x); } // comp245: list level SkeletalMeshActors near the hero
          if (pc_find(buf, "is=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupIsReq = (int)x; log_hex("[IS] req: ", x); } // comp245: select target actor by GObjects index
          if (pc_find(buf, "swp=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupSwpReq = (int)x; log_hex("[SWP] req: ", x); } // comp245: swap hero mesh onto the selected level actor in place
          if (pc_find(buf, "pt=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupTreeDump = (int)x; log_hex("[PT] req: ", x); } // comp255
          if (pc_find(buf, "stall=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_stallReq = (int)x; g_hdAt = 0; log_hex("[STALL] req: ", x); } // comp267: forced relay-thread stall probe (ms)
          if (pc_find(buf, "hd=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_hdLeft = (int)x; g_hdAt = 0; log_hex("[HD] req: ", x); } // comp264: AnimTreeInstance node dump (N times, 400 ms apart)
          if (pc_find(buf, "lc=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupLcReq = 0; log_write("[LC] disabled (comp227): no light-env field copies\n"); } // comp227: disabled for good
          if (pc_find(buf, "pd=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_pupPdOn = (int)x; log_hex("[PD] on: ", x); }
          if (pc_find(buf, "anim=", &pat) && pc_parse_num(buf + pat, 10, &x)) { // comp215: puppet anim: 0 off, 1 tick 0x735730(dt)+render 0x7288E0, 2 game wrapper 0x741CB0
            g_pupAnimOn = (int)x; g_pupAnimReq = 0;
            if (g_pupAnimOn) { g_pupAnimMode = (int)x; g_pupAnimInited = 0; g_pupAnimTicks = 0; } // comp225: reset tick count so the [PC] checksum logs print
            log_hex("[ANI] mode: ", (uintptr_t)g_pupAnimOn);
          }
          if (pc_find(buf, "pupoff=", &pat)) { // comp213: solo puppet test: place the puppet at hero + (dx,dy,dz) cm, yaw deg; 0,0,0,0 clears
            const char* p2 = buf + pat; long dx = cfx_int(&p2), dy = cfx_int(&p2), dz = cfx_int(&p2), yw = cfx_int(&p2);
            if (dx == 0 && dy == 0 && dz == 0) { g_pupForce = 0; log_write("[PUP] force off\n"); }
            else if (g_sampHero) {
                float hl[3];
                if (safe_read_bytes(g_sampHero + 0x88, hl, 12)) {
                    g_pupForcePos[0] = hl[0] + (float)dx; g_pupForcePos[1] = hl[1] + (float)dy; g_pupForcePos[2] = hl[2] + (float)dz; g_pupForceYaw = (float)yw;
                    g_pupForce = 1; g_pupSpawnFails = 0; g_pupLastSpawnTry = 0;
                    log_hex("[PUP] force x*100: ", (uintptr_t)(long)(g_pupForcePos[0] * 100.0f)); log_hex("[PUP] force y*100: ", (uintptr_t)(long)(g_pupForcePos[1] * 100.0f)); log_hex("[PUP] force z*100: ", (uintptr_t)(long)(g_pupForcePos[2] * 100.0f));
                }
            } else log_write("[PUP] force: no hero\n");
          }
          if (pc_find(buf, "cmp=", &pat)) pc_cmp(buf + pat);
          if (pc_find(buf, "copymiss=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_cmpCopyMiss = x ? 1 : 0; log_hex("[DBG] copymiss: ", (uintptr_t)g_cmpCopyMiss); }
          if (pc_find(buf, "cpmesh=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_cpMesh = x ? 1 : 0; log_hex("[DBG] cpmesh: ", (uintptr_t)g_cpMesh); }
          if (pc_find(buf, "meshscan=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_meshScan = x ? 1 : 0; log_hex("[DBG] meshscan: ", (uintptr_t)g_meshScan); }
          if (pc_find(buf, "mutecl=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_muteCl = x ? 1 : 0; log_hex("[DBG] mutecl: ", (uintptr_t)g_muteCl); }
          if (pc_find(buf, "cpms=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_cpMs = (int)x; log_hex("[DBG] cpms: ", (uintptr_t)g_cpMs); }
          if (pc_find(buf, "cmpall=", &pat) && pc_parse_num(buf + pat, 10, &x)) { g_cmpAll = x ? 1 : 0; log_hex("[DBG] cmpall: ", (uintptr_t)g_cmpAll); }
          if (pc_find(buf, "des=", &pat) || pc_find(buf, "pbn=", &pat)) { // comp176/178: queue ProcessEvent(obj, Actor.Destroy | Actor.PostBeginPlay) on the game thread
            int wantPbn = (buf[pat - 4] == 'p' && buf[pat - 3] == 'b' && buf[pat - 2] == 'n');
            const char* ps = buf + pat; if (ps[0] == '0' && (ps[1] == 'x' || ps[1] == 'X')) ps += 2;
            uintptr_t t2 = 0; if (pc_parse_num(ps, 16, &t2) && t2 > 0x10000ULL) {
              names2_load_globals(); uintptr_t fn2 = 0;
              const char* wantFn = wantPbn ? "PostBeginPlay" : "Destroy";
              for (unsigned int i = 0; i < g_gobjNum && !fn2; i++) {
                uintptr_t fo = 0; if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &fo, 8) || fo < 0x10000ULL) continue;
                char nm2[56], cl2[56]; nm2[0] = 0; cl2[0] = 0;
                if (pc_obj_name_guarded(fo, g_gnameData, g_gnameNum, nm2, 56) <= 0) continue;
                if (!str_eq(nm2, wantFn)) continue;
                uintptr_t oc = 0;
                if (!safe_read_bytes(fo + 0x58, &oc, 8) || pc_obj_name_guarded(oc, g_gnameData, g_gnameNum, cl2, 56) <= 0) continue;
                if (!str_eq(cl2, "Function")) continue;
                if (!safe_read_bytes(fo + 0x48, &oc, 8) || pc_obj_name_guarded(oc, g_gnameData, g_gnameNum, cl2, 56) <= 0) continue;
                if (str_eq(cl2, "Actor")) fn2 = fo;
              }
              if (fn2) { g_gtPeObj = t2; g_gtPeFunc = fn2; g_gtPeIdx = 0; g_gtPeUseParms = 0; g_gtPeReq = 1; log_hex(wantPbn ? "[PBN] queued obj: " : "[DES] queued obj: ", t2); log_hex("[DES] fn: ", fn2); }
              else log_hex("[DES] no such function, obj: ", t2);
            } else log_write("[DES] bad obj\n");
          }
          if (pc_find(buf, "att=", &pat)) pc_att(buf + pat);
          if (pc_find(buf, "flx=", &pat)) pc_flx(buf + pat);
          if (pc_find(buf, "gvt=", &pat)) pc_gvt(buf + pat);
          if (pc_find(buf, "ini=", &pat)) pc_ini(buf + pat);
          if (pc_find(buf, "cdp=", &pat)) pc_cdp(buf + pat);
          if (pc_find(buf, "cp1=", &pat)) {
            const char* p2 = buf + pat; g_cp1N = 0;
            while (*p2 && g_cp1N < 8) {
              if (p2[0] == '0' && p2[1] == 'x') p2 += 2;
              uintptr_t v = 0; if (!pc_parse_num(p2, 16, &v)) break;
              while ((*p2 >= '0' && *p2 <= '9') || (*p2 >= 'a' && *p2 <= 'f') || (*p2 >= 'A' && *p2 <= 'F')) p2++;
              if (*p2 == ',' || *p2 == ' ') { g_cp1[g_cp1N++] = (int)v; p2++; }
              else if (*p2 == 0 || *p2 == '\n' || *p2 == '\r') { g_cp1[g_cp1N++] = (int)v; break; }
              else break; // comp177: stop at a non-separator (e.g. "cmpall=1" after the number was parsed as hex)
            }
            log_hex("[DBG] cp1 n: ", (uintptr_t)g_cp1N);
          }
        }
        if (pc_find(buf, "scan", NULL)) pc_scan();
        int at = 0; uintptr_t v = 0;
        { int fat = 0; if (pc_find(buf, "find=", &fat)) { char kw[40]; int k = 0; while (buf[fat + k] && buf[fat + k] != '\n' && buf[fat + k] != '\r' && k < 39) { kw[k] = buf[fat + k]; k++; } kw[k] = 0; if (k) pc_find_kw(kw); } }
        { int sat = 0; if (pc_find(buf, "sweep=", &sat)) { char kw[40]; int k = 0; while (buf[sat + k] && buf[sat + k] != '\n' && buf[sat + k] != '\r' && k < 39) { kw[k] = buf[sat + k]; k++; } kw[k] = 0; if (k) pc_sweep_kw(kw); } }
        { int pat = 0; if (pc_find(buf, "arr=0x", &pat)) pc_arr(buf + pat); }
        { int pat = 0; if (pc_find(buf, "mem=0x", &pat)) pc_mem(buf + pat); }
        { int pat = 0; if (pc_find(buf, "xrva=0x", &pat)) pc_xrva(buf + pat); }
        { int pat = 0; if (pc_find(buf, "samp=", &pat)) pc_samp(buf + pat); }
        { int pat = 0; if (pc_find(buf, "name=0x", &pat)) pc_name_at(buf + pat); }
        { int pat = 0; if (pc_find(buf, "put=0x", &pat)) pc_put(buf + pat); }
        { int pat = 0; if (pc_find(buf, "putf=0x", &pat)) pc_putf(buf + pat); }
        { int pat = 0; if (pc_find(buf, "puti=0x", &pat)) pc_puti(buf + pat); }
        { int dat = 0; if (pc_find(buf, "doors=", &dat)) { char kw[24]; int k = 0; while (buf[dat + k] && buf[dat + k] != '\n' && buf[dat + k] != '\r' && k < 23) { kw[k] = buf[dat + k]; k++; } kw[k] = 0; if (k) pc_doors_kw(kw); } }
        { int dat = 0; if (pc_find(buf, "doorc=", &dat)) { char kw[24]; int k = 0; while (buf[dat + k] && buf[dat + k] != '\n' && buf[dat + k] != '\r' && k < 23) { kw[k] = buf[dat + k]; k++; } kw[k] = 0; if (k) pc_doorc_kw(kw); } }
        { int dat = 0; if (pc_find(buf, "box=", &dat)) { char kw[96]; int k = 0; while (buf[dat + k] && buf[dat + k] != '\n' && buf[dat + k] != '\r' && k < 95) { kw[k] = buf[dat + k]; k++; } kw[k] = 0; if (k) pc_box_kw(kw); } }
        { int dat = 0; if (pc_find(buf, "fns=", &dat)) { char kw[40]; int k = 0; while (buf[dat + k] && buf[dat + k] != '\n' && buf[dat + k] != '\r' && k < 39) { kw[k] = buf[dat + k]; k++; } kw[k] = 0; if (k) pc_fns_kw(kw); } }
        { int pat = 0; if (pc_find(buf, "com=", &pat)) pc_com(buf + pat); }
        { int pat = 0; if (pc_find(buf, "cfn=", &pat)) pc_cfn(buf + pat); }
        { int pat = 0; if (pc_find(buf, "pef=", &pat)) pc_pef(buf + pat); }
        { int pat = 0; if (pc_find(buf, "walk=0x", &pat)) pc_walk(buf + pat); }
        { int pat = 0; if (pc_find(buf, "cow=", &pat)) pc_cow(buf + pat); }
        { int pat = 0; if (pc_find(buf, "gwp=", &pat)) { uintptr_t v = 0; if (pc_parse_num(buf + pat, 10, &v) && v) pc_gwt(); } }
        { int pat = 0; if (pc_find(buf, "gw=", &pat)) { uintptr_t v = 0; if (pc_parse_num(buf + pat, 10, &v)) { if (v) { g_gwOn = 1; g_gwStrict = (v >= 2) ? 1 : 0; g_gwCount = 0; g_gwTotal = 0; log_hex("[GW] on strict: ", (uintptr_t)g_gwStrict); } else { g_gwOn = 0; log_hex("[GW] off total: ", (uintptr_t)g_gwTotal); log_hex("[GW] off logged: ", (uintptr_t)g_gwCount); } } } }
        { int pat = 0; if (pc_find(buf, "iar=", &pat)) { uintptr_t v = 0; if (pc_parse_num(buf + pat, 10, &v)) { if (v) { log_write("[IA] start"); iar_start(); } else { g_iarOn = 0; log_hex("[IA] off ticks: ", (uintptr_t)g_iarTicks); log_hex("[IA] off logs: ", (uintptr_t)g_iarLogs); } } } }
        { int pat = 0; if (pc_find(buf, "nm=", &pat)) pc_nm(buf + pat); }
        { int pat = 0; if (pc_find(buf, "pew=0x", &pat)) { uintptr_t o = 0; if (pc_parse_num(buf + pat, 16, &o) && o > 0x10000ULL) { g_peWatch[0] = o; g_peWatchCount = 0; g_peCallN = 0; log_hex("[PW] watch obj: ", o); } } }
        { int pat = 0; if (pc_find(buf, "pew2=0x", &pat)) { uintptr_t o = 0; if (pc_parse_num(buf + pat, 16, &o) && o > 0x10000ULL) { g_peWatch[1] = o; log_hex("[PW] watch2 obj: ", o); } } }
        { int pat = 0; if (pc_find(buf, "pew3=0x", &pat)) { uintptr_t o = 0; if (pc_parse_num(buf + pat, 16, &o) && o > 0x10000ULL) { g_peWatch[2] = o; log_hex("[PW] watch3 obj: ", o); } } }
        { int pat = 0; if (pc_find(buf, "per", &pat)) pc_per(buf + pat); }
        { int pat = 0; if (pc_find(buf, "pe=", &pat)) pc_pe(buf + pat, 0); }
        { int pat = 0; if (pc_find(buf, "pi=", &pat)) pc_pe(buf + pat, 1); }
        { int pat = 0; if (pc_find(buf, "mv=", &pat)) pc_mv(buf + pat); }
        { int pat = 0; if (pc_find(buf, "fflag=", &pat)) { uintptr_t v = 0; if (pc_parse_num(buf + pat, 10, &v)) { g_forceFlag = (v >= 255) ? -1 : (int)v; log_hex("[FF] flag force: ", v); } } }
        { int pat = 0; if (pc_find(buf, "ffam=", &pat)) { uintptr_t v = 0; if (pc_parse_num(buf + pat, 10, &v)) { g_forceFam = (v >= 255) ? -1 : (int)v; log_hex("[FF] fam force: ", v); } } }
        { int pat = 0; if (pc_find(buf, "plidle=", &pat)) { uintptr_t v = 0; if (pc_parse_num(buf + pat, 10, &v)) { g_plIdleKeep = (int)v; log_hex("[PL] idle ring keep: ", v); } } } // comp324: plidle=0 rotate (default), 1 keep the file idle ring, 2 keep it until the local hero moves once
        { int pat = 0; if (pc_find(buf, "sr=", &pat)) pc_sr(buf + pat); }
        { int pat = 0; if (pc_find(buf, "cft=", &pat)) pc_cft(buf + pat); }
        { int pat = 0; if (pc_find(buf, "cfx=", &pat)) pc_cfx(buf + pat); }
        { int pat = 0; if (pc_find(buf, "view=", &pat)) pc_view(buf + pat); }
        { int pat = 0; if (pc_find(buf, "vw=", &pat)) pc_vw(buf + pat); }
        { int pat = 0; if (pc_find(buf, "spn=", &pat)) pc_spn(buf + pat); }
        { int pat = 0; if (pc_find(buf, "fl=0x", &pat)) pc_fl(buf + pat); }
        { int pat = 0; if (pc_find(buf, "df=0x", &pat)) pc_df(buf + pat); }
        { int pat = 0; if (pc_find(buf, "ev=", &pat)) pc_ev(buf + pat); }
        if (g_evModuleOn) coop_events_console(buf);
        gate_console(buf);
        { int dat = 0; if (pc_find(buf, "loc=", &dat)) { char kw[40]; int k = 0; while (buf[dat + k] && buf[dat + k] != '\n' && buf[dat + k] != '\r' && k < 39) { kw[k] = buf[dat + k]; k++; } kw[k] = 0; if (k) pc_loc_kw(kw); } }
        if (pc_find(buf, "use=0x", &at) && pc_parse_num(buf + at, 16, &v)) {
            target = v;
            log_hex("[C] use target: ", target);
        }
        if (pc_find(buf, "snap=", &at) && pc_parse_num(buf + at, 10, &v) && v > 0) {
            log_hex("[C] snap: ", (uintptr_t)v);
            log_hex("[C] target: ", target);
            if (target) {
                for (int off = 0; off < 0x2000; off += 256) {
                    unsigned char ch[256];
                    if (!safe_read_bytes(target + (uintptr_t)off, ch, 256)) memset(ch, 0, 256);
                    log_hex_bytes("[C] D:", ch, 256);
                }
            }
            log_write("[C] done");
        }
    }
    log_write("[C] console end");
}

static DWORD WINAPI probe_thread(LPVOID param)
{
    log_write("[PROBE] ==== runtime probe begin (worker thread) ====");
    probe_dump_hot();
    if (param == (LPVOID)12) {
        probe_console();
        log_write("[PROBE] ==== console probe done ====");
        return 0;
    }
    if (param == (LPVOID)11) {
        probe_snap_cmd();
        log_write("[PROBE] ==== snap probe done ====");
        return 0;
    }
    if (param == (LPVOID)10) {
        probe_watch_hero(100);
        log_write("[PROBE] ==== watch probe done ====");
        return 0;
    }
    if (param == (LPVOID)9) {
        probe_hero_diff();
        log_write("[PROBE] ==== hero diff probe done ====");
        return 0;
    }
    if (param == (LPVOID)8) {
        probe_hero_objects();
        log_write("[PROBE] ==== hero probe done ====");
        return 0;
    }
    if (param == (LPVOID)6) {
        probe_names3();
        log_write("[PROBE] ==== names3 probe done ====");
        return 0;
    }
    if (param == (LPVOID)7) {
        probe_names2();
        log_write("[PROBE] ==== names2 probe done ====");
        return 0;
    }
    if (param == (LPVOID)5) {
        probe_names2();
        log_write("[PROBE] ==== names2 probe done ====");
        return 0;
    }
    if (param == (LPVOID)4) {
        probe_names();
        log_write("[PROBE] ==== names probe done ====");
        return 0;
    }
    if (param == (LPVOID)3) {
        probe_globals_deep();
        log_write("[PROBE] ==== globals probe done ====");
        return 0;
    }
    if (param == (LPVOID)2) {
        probe_find_global_arrays();
        log_write("[PROBE] ==== tarray probe done ====");
        return 0;
    }
    probe_scan_object_arrays();
    log_write("[PROBE] ==== hot+array probe done ====");
    if (param == (LPVOID)1) return 0;
    log_hex("[PROBE] known object count: ", (uintptr_t)g_knownObjectCount);
    log_hex("[PROBE] known function count: ", (uintptr_t)g_knownFuncCount);
    log_hex("[PROBE] image base: ", g_imageBase);
    log_hex("[PROBE] image end:  ", g_imageEnd);
    log_hex("[PROBE] first object: ", (uintptr_t)g_knownObjects[0]);
    log_hex("[PROBE] first function: ", (uintptr_t)g_knownFuncs[0]);
    if (g_knownObjectCount > 0)
        log_hex_bytes("[PROBE] first object 128 bytes: ", (const void*)g_knownObjects[0], 128);
    if (g_knownFuncCount > 0)
        log_hex_bytes("[PROBE] first function 128 bytes: ", (const void*)g_knownFuncs[0], 128);
    if (g_knownObjectCount > 0) probe_dump_pointers("[PROBE] object ptr dump: ", g_knownObjects[0]);
    if (g_knownFuncCount > 0) probe_dump_pointers("[PROBE] function ptr dump: ", g_knownFuncs[0]);

    // Locate the object array by scanning for known UObject pointers.
    {
        static uintptr_t hits[1024];
        static uintptr_t analyzed[64];
        int analyzedCount = 0;
        for (int i = 0; i < g_knownObjectCount && i < 3 && g_gobjectsCount == 0; i++) {
            int hn = scan_memory_for_u64(g_knownObjects[i], hits, 1024);
            log_hex("[PROBE] object pointer hit count: ", (uintptr_t)hn);
            for (int h = 0; h < hn; h++) {
                int dup = 0;
                for (int a = 0; a < analyzedCount; a++) {
                    uintptr_t d = hits[h] > analyzed[a] ? hits[h] - analyzed[a] : analyzed[a] - hits[h];
                    if (d < 0x4000) { dup = 1; break; }
                }
                if (dup) continue;
                if (analyzedCount < 64) analyzed[analyzedCount++] = hits[h];
                log_hex("[PROBE]   hit: ", hits[h]);
                probe_analyze_array(hits[h]);
                if (g_gobjectsCount >= 10000) break;
            }
        }
    }
    log_hex("[PROBE] GObjects data: ", g_gobjectsData);
    log_hex("[PROBE] GObjects count: ", g_gobjectsCount);

    probe_find_gnames();
    log_write("[PROBE] ==== runtime probe end ====");
    return 0;
}

// Global burst watch on ProcessEvent (probe gw=1 / gw=0): while on, counts every call and logs the
// calls whose object name, class name or function name contains a keyword (Door/Open/Seq/Matinee/Anim/
// Play/Trigger/Touch/Volume/Interp). Capped at 4000 lines.
static const char* g_gwKw[10] = { "Door", "Open", "Seq", "Matinee", "Anim", "Play", "Trigger", "Touch", "Volume", "Interp" };
// Saved parms of Trigger::Touch calls seen by gw_note (up to 8): [GWP] dump with gwp=1.
static uintptr_t g_gwTouchObj[8], g_gwTouchFn[8]; static unsigned char g_gwTouchParms[8][64]; static int g_gwTouchN = 0;
static void pc_gwt(void)
{
    names2_load_globals();
    log_hex("[GWP] touch count: ", (uintptr_t)g_gwTouchN);
    for (int k = 0; k < g_gwTouchN; k++) {
        log_hex("[GWP] obj: ", g_gwTouchObj[k]);
        log_hex("[GWP] fn: ", g_gwTouchFn[k]);
        log_hex_bytes("[GWP] P:", g_gwTouchParms[k], 64);
        for (int j = 0; j < 2; j++) {
            uintptr_t p = 0; memcpy(&p, g_gwTouchParms[k] + 8 * j, 8);
            char onm[56]; onm[0] = 0;
            if (p > 0x10000ULL) pc_obj_name_guarded(p, g_gnameData, g_gnameNum, onm, 56);
            char line[200]; char* q = line;
            q = pd_str(q, "[GWP] p"); q = pd_int(q, (long)j); q = pd_str(q, "=0x"); q = pd_hex(q, p);
            q = pd_str(q, " name="); q = pd_str(q, onm); *q = 0; log_write(line);
        }
    }
}
static void gw_note(void* pObject, void* pFunction, void* pParms)
{
    g_gwTotal++;
    if (!(g_gnameData && g_gnameNum > 1000)) return;
    char on[56]; on[0] = 0; pc_obj_name_guarded((uintptr_t)pObject, g_gnameData, g_gnameNum, on, 56);
    char cn[56]; cn[0] = 0;
    uintptr_t cp = 0;
    if (safe_read_bytes((uintptr_t)pObject + 0x58, &cp, 8) && cp >= 0x10000ULL) pc_obj_name_guarded(cp, g_gnameData, g_gnameNum, cn, 56);
    char fn[56]; fn[0] = 0; pc_obj_name_guarded((uintptr_t)pFunction, g_gnameData, g_gnameNum, fn, 56);
    if (str_eq(fn, "Touch") && str_eq(cn, "Trigger") && g_gwTouchN < 8) {
        g_gwTouchObj[g_gwTouchN] = (uintptr_t)pObject; g_gwTouchFn[g_gwTouchN] = (uintptr_t)pFunction;
        memset(g_gwTouchParms[g_gwTouchN], 0, 64);
        if (pParms) memcpy(g_gwTouchParms[g_gwTouchN], pParms, 64);
        g_gwTouchN++;
    }
    if (str_eq(fn, "Tick")) return; // comp62: pickup factories Tick every frame and filled the 4000 cap
    if (g_gwCount >= 4000) return;
    int match = 0;
    if (g_gwStrict) {
        static const char* kw2[13] = { "Door", "Seq", "Matinee", "Trigger", "Volume", "Interp", "Checkpoint", "Pickup", "Story", "Item", "Collectible", "Battery", "Bandage" };
        for (int k = 0; k < 13; k++) {
            if (str_contains_ci(on, kw2[k]) || str_contains_ci(cn, kw2[k]) || str_contains_ci(fn, kw2[k])) { match = 1; break; }
        }
    } else {
        for (int k = 0; k < 10; k++) {
            if (str_contains_ci(on, g_gwKw[k]) || str_contains_ci(cn, g_gwKw[k]) || str_contains_ci(fn, g_gwKw[k])) { match = 1; break; }
        }
    }
    if (!match) return;
    g_gwCount++;
    char line[260]; char* q = line;
    q = pd_str(q, "[GW] n="); q = pd_int(q, (long)g_gwCount);
    q = pd_str(q, " obj=0x"); q = pd_hex(q, (uintptr_t)pObject);
    q = pd_str(q, " on="); q = pd_str(q, on);
    q = pd_str(q, " oc="); q = pd_str(q, cn);
    q = pd_str(q, " fn="); q = pd_str(q, fn);
    q = pd_str(q, " f=0x"); q = pd_hex(q, (uintptr_t)pFunction);
    *q = 0; log_write(line);
}
static void pup_mode6_exec(uintptr_t hcomp) // comp228: copy hero AnimTreeInstance -> puppet tree instance, tick, copy arrays, render, log sums (kept out of Hook_ProcessEvent to keep its stack frame small)
{
    typedef void (__fastcall *fn_at)(void*, float, int); typedef void (__fastcall *fn_ai)(void*);
    uintptr_t hInst = 0, pInst = 0; int cp = 0;
    if (hcomp && safe_read_bytes(hcomp + 0x290, &hInst, 8) && safe_read_bytes(g_pupPComp + 0x290, &pInst, 8) && hInst && pInst && hInst != pInst) {
        { uintptr_t h128 = 0, h130 = 0, p128 = 0, p130 = 0; static int m6log = 0; safe_read_bytes(hInst + 0x128, &h128, 8); safe_read_bytes(hInst + 0x130, &h130, 8); safe_read_bytes(pInst + 0x128, &p128, 8); safe_read_bytes(pInst + 0x130, &p130, 8); if (m6log < 4) { m6log++; log_hex("[PC] m6 h128: ", h128); log_hex("[PC] m6 h130: ", h130); log_hex("[PC] m6 p128: ", p128); log_hex("[PC] m6 p130: ", p130); log_hex("[PC] m6 isz: ", (uintptr_t)g_pupIsz); } } // comp235: pre-copy child-list fields (the tick vt+0x2B8 reads +0x128/+0x130)
        static unsigned char tbuf[0x600]; size_t cpy = (size_t)g_pupIsz; if (cpy > sizeof(tbuf)) cpy = sizeof(tbuf); if (cpy < 0x40) cpy = 0x40;
        if (safe_read_bytes(hInst, tbuf, cpy) && safe_write_bytes(pInst, tbuf, cpy)) cp = 1; // comp233: copy size from probe isz= (default 0x600; smaller = no heap overflow)
    }
    if (g_pupZc && pInst) { uintptr_t zz = 0; safe_write_bytes(pInst + 0x128, &zz, 8); safe_write_bytes(pInst + 0x130, &zz, 8); } // comp237: empty child-tick list before the tick (no re-tick of the hero's nodes)
    ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1);
    uintptr_t hs = 0, ps = 0; unsigned int hn = 0, pn = 0;
    if (hcomp && safe_read_bytes(hcomp + 0x318, &hs, 8) && safe_read_bytes(hcomp + 0x320, &hn, 4) && safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && hs && ps && hn == pn && hn > 0 && hn < 512) memcpy((void*)ps, (void*)hs, (size_t)hn * 32);
    unsigned int sH = (hs && hn) ? pd_arr_sum(hs, hn) : 0, sP = (ps && pn) ? pd_arr_sum(ps, pn) : 0;
    ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
    unsigned int sR = (ps && pn) ? pd_arr_sum(ps, pn) : 0;
    g_pupAnimTicks++;
    if (g_pupAnimTicks <= 6 || (g_pupAnimTicks % 100) == 0) { log_hex("[PC] mode: 6 inst copied: ", (uintptr_t)cp); log_hex("[PC] zc: ", (uintptr_t)g_pupZc); log_hex("[PC] 318 hero: ", sH); log_hex("[PC] 318 pup after tick: ", sP); log_hex("[PC] 318 pup after render: ", sR); log_hex("[PC] ticks: ", (uintptr_t)g_pupAnimTicks); }
}
static void pup_lv_exec(void) // comp228: log the puppet light env vtable entries (RVAs)
{
    uintptr_t le = g_pupLeOwn, vt = 0, cls = 0;
    safe_read_bytes(le, &vt, 8); safe_read_bytes(le + 0x10, &cls, 8);
    log_hex("[LV] le: ", le); log_hex("[LV] vt: ", vt); log_hex("[LV] cls: ", cls);
    if (vt > 0x10000ULL) { int n = 0; for (int i = 0; i < 0x100; i++) { uintptr_t f = 0; if (!safe_read_bytes(vt + 8 * (uintptr_t)i, &f, 8)) break; if (f >= g_imageBase && f < g_imageBase + 0x2400000ULL) { n++; log_hex("[LV] idx: ", (uintptr_t)i); log_hex("[LV] rva: ", f - g_imageBase); } else if (n > 4 && f == 0) break; } log_hex("[LV] entries: ", (uintptr_t)n); }
}
static void pup_lu_exec(void) // comp231: light-env engine update attempt: call LE vtable idx 0x5B (RVA 0x1AC440, the enable check that leads to the real update 0x3C4A90) and log the gate bytes
{
    uintptr_t le = g_pupLeOwn; unsigned char b88 = 0, b90 = 0, b8a = 0; unsigned int glob = 0;
    safe_read_bytes(le + 0x88, &b88, 1); safe_read_bytes(le + 0x90, &b90, 1); safe_read_bytes(le + 0x89, &b8a, 1);
    log_hex("[LU] le+88: ", b88); log_hex("[LU] le+89: ", b8a); log_hex("[LU] le+90: ", b90);
    if (safe_read_bytes(g_imageBase + 0x207833C, &glob, 4)) log_hex("[LU] glob 207833C: ", glob);
    uintptr_t vt = 0, f5b = 0; safe_read_bytes(le, &vt, 8); if (vt > 0x10000ULL) safe_read_bytes(vt + 0x5B * 8, &f5b, 8);
    log_hex("[LU] vt+5B fn rva: ", f5b ? f5b - g_imageBase : 0);
    if (f5b > 0x10000ULL) { typedef void (__fastcall *fn_u)(void*); ((fn_u)f5b)((void*)le); log_write("[LU] vt+5B called\n"); }
    unsigned char a88 = 0, a90 = 0, a240 = 0; uintptr_t v240 = 0;
    safe_read_bytes(le + 0x88, &a88, 1); safe_read_bytes(le + 0x90, &a90, 1); safe_read_bytes(le + 0x240, &v240, 8);
    log_hex("[LU] after le+88: ", a88); log_hex("[LU] after le+90: ", a90); log_hex("[LU] after le+240: ", v240);
}
static void pup_mode8_exec(uintptr_t hcomp) // comp236: copy the hero AnimTreeInstance head (isz, default 0x138: vtable + pointers + +0x128/+0x130 child list) into the puppet's tree object and let the engine's own per-frame tick (0x72C105 -> 0x735730) tick it. NO manual tick call here: our extra tick outside the frame re-ticked the hero's nodes (the 0x3DDC50 child guard uses the frame tick id) and crashed the script VM (rva 0xDE803).
{
    typedef void (__fastcall *fn_ai)(void*);
    uintptr_t hInst = 0, pInst = 0; int cp = 0;
    if (hcomp && safe_read_bytes(hcomp + 0x290, &hInst, 8) && safe_read_bytes(g_pupPComp + 0x290, &pInst, 8) && hInst && pInst && hInst != pInst) {
        static unsigned char tbuf[0x600]; size_t cpy = (size_t)g_pupIsz; if (cpy > sizeof(tbuf)) cpy = sizeof(tbuf); if (cpy < 0x40) cpy = 0x40;
        if (safe_read_bytes(hInst, tbuf, cpy) && safe_write_bytes(pInst, tbuf, cpy)) cp = 1;
    }
    uintptr_t hs = 0, ps = 0; unsigned int hn = 0, pn = 0;
    if (hcomp && safe_read_bytes(hcomp + 0x318, &hs, 8) && safe_read_bytes(hcomp + 0x320, &hn, 4) && safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && hs && ps && hn == pn && hn > 0 && hn < 512) {
        unsigned int sH = pd_arr_sum(hs, hn), sP0 = pd_arr_sum(ps, pn);
        ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
        unsigned int sP1 = pd_arr_sum(ps, pn);
        g_pupAnimTicks++;
        if (g_pupAnimTicks <= 6 || (g_pupAnimTicks % 100) == 0) { log_hex("[PC] mode: 8 copied: ", (uintptr_t)cp); log_hex("[PC] okc: ", (uintptr_t)1); log_hex("[PC] 318 hero: ", sH); log_hex("[PC] 318 pup before render: ", sP0); log_hex("[PC] 318 pup after render: ", sP1); log_hex("[PC] ticks: ", (uintptr_t)g_pupAnimTicks); }
    } else { g_pupAnimTicks++; if (g_pupAnimTicks <= 6) { log_hex("[PC] mode: 8 copied: ", (uintptr_t)cp); log_hex("[PC] okc: ", (uintptr_t)0); log_hex("[PC] hn: ", hn); log_hex("[PC] pn: ", pn); } }
}
static void pup_mode9_exec(uintptr_t hcomp) // comp238: persistent tree attach: comp+0x290 = hero's AnimTreeInstance (no copy, no restore), tick 0x735730 on the puppet comp, render 0x7288E0 reads comp+0x290 too. Mode 7 restored the puppet tree before the render/engine tick, which is why it drew T-pose.
{
    typedef void (__fastcall *fn_at)(void*, float, int); typedef void (__fastcall *fn_ai)(void*);
    uintptr_t hInst = 0, pInst = 0; int sw = 0;
    if (!hcomp) { g_pupAnimTicks++; return; }
    if (!safe_read_bytes(hcomp + 0x290, &hInst, 8) || !hInst) { g_pupAnimTicks++; return; }
    if (safe_read_bytes(g_pupPComp + 0x290, &pInst, 8) && pInst != hInst) { if (safe_write_bytes(g_pupPComp + 0x290, &hInst, 8)) sw = 1; }
    ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1);
    uintptr_t hs = 0, ps = 0; unsigned int hn = 0, pn = 0;
    safe_read_bytes(hcomp + 0x318, &hs, 8); safe_read_bytes(hcomp + 0x320, &hn, 4); safe_read_bytes(g_pupPComp + 0x318, &ps, 8); safe_read_bytes(g_pupPComp + 0x320, &pn, 4);
    unsigned int sH = (hs && hn) ? pd_arr_sum(hs, hn) : 0, sP = (ps && pn) ? pd_arr_sum(ps, pn) : 0;
    ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
    unsigned int sR = (ps && pn) ? pd_arr_sum(ps, pn) : 0;
    g_pupAnimTicks++;
    if (g_pupAnimTicks <= 6 || (g_pupAnimTicks % 100) == 0) { log_hex("[PC] mode: 9 attached: ", (uintptr_t)sw); log_hex("[PC] okc: ", (uintptr_t)(hn == pn && hn > 0)); log_hex("[PC] bones: ", hn); log_hex("[PC] 318 hero: ", sH); log_hex("[PC] 318 pup after tick: ", sP); log_hex("[PC] 318 pup after render: ", sR); log_hex("[PC] ticks: ", (uintptr_t)g_pupAnimTicks); }
}
static int g_ptNodes = 0;
static int pl_fg_ours(void) // comp267: 1 when the foreground window belongs to this process (keys pressed for the other instance on one PC are ignored)
{
    static void* (WINAPI *pGfw)(void) = 0; static unsigned int (WINAPI *pGwtp)(void*, unsigned int*) = 0; static int ini = 0;
    if (!ini) { ini = 1; HMODULE u = GetModuleHandleA("user32.dll"); if (!u) u = LoadLibraryA("user32.dll"); if (u) { pGfw = (void* (WINAPI*)(void))GetProcAddress(u, "GetForegroundWindow"); pGwtp = (unsigned int (WINAPI*)(void*, unsigned int*))GetProcAddress(u, "GetWindowThreadProcessId"); } }
    if (!pGfw || !pGwtp) return 1;
    void* w = pGfw(); unsigned int pid = 0; if (w) pGwtp(w, &pid);
    return pid == GetCurrentProcessId();
}
static unsigned char g_injVk[256]; // comp267: forward (tentative) declaration of the injected-key table set by ol2_input.txt
static unsigned char g_injKeys[256]; // comp269: forward declaration of the injected DirectInput key table (DIK scan codes) set by ol2_input.txt
static int pl_local_family(float sp) // comp274/comp283: the local player's pose family from the hero BODY state, with hysteresis (see the state loop): 6 landing > 4 air/fall > 2 run > 1 walk > 0 idle. comp283: the hero body never crouches in the school (keys comp276 and the Duck exec comp281 leave the eye height at 141.5 cm), so the crouch families 3/5 are dropped (never selected, library n stays 0); the air family 4 is a real fall (no jump exists); run only by real speed (> 230 cm/s): Left Shift gave no faster gait at the school (156.8 vs 148.9 cm/s, comp276) so Shift no longer selects the run family either.
{
    int fam;
    if (g_bodyAir) fam = 4;
    else if (g_bodyLandUntil && (long)(GetTickCount() - g_bodyLandUntil) < 0) fam = 6;
    else if (g_bodyEyeH > 5.0f && g_bodyEyeH < 45.0f) fam = 5; // comp304: crawl (C hold, eyeH ~30.5 cm at the real control spot, cave start)
    else if (g_bodyCrouch) fam = 3;                            // comp304: crouch (LeftCtrl hold, eyeH ~60 cm there)
    else if (sp > 30.0f) fam = 1; // comp309: family 2 (run) dropped for good: no sprint gait exists in this game
    else fam = 0;
    return fam;
}
static void pl_path(char* out, int n) // comp267: <game dir>\ol2_pose_lib.bin
{
    GetModuleFileNameA(NULL, out, (DWORD)n);
    int l = 0; while (out[l]) l++;
    while (l > 0 && out[l - 1] != '\\' && out[l - 1] != '/') l--;
    const char* fn = "ol2_pose_lib.bin"; int k = 0; while (fn[k] && l + k + 1 < n) { out[l + k] = fn[k]; k++; }
    if (l + k < n) out[l + k] = 0;
}
static void pl_save(void) // comp267: write the library (magic, version, n per family, frames)
{
    char path[300]; pl_path(path, 300);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { log_write("[PL] save failed\n"); return; }
    DWORD wr = 0;
    WriteFile(h, "OLPL", 4, &wr, NULL);
    int ly = 0; for (int f = 0; f < PL_FAM; f++) { if (g_plN[f] > 0 && g_plBonesFam[f] > 0) { if (!ly) ly = g_plBonesFam[f]; else if (ly != g_plBonesFam[f]) ly = -1; } }
    g_plLayout = (ly > 0) ? ly : 0;
    int hdr[4]; hdr[0] = 7; hdr[1] = PL_BONES; hdr[2] = g_plLayout; hdr[3] = 0; WriteFile(h, hdr, sizeof(hdr), &wr, NULL); // comp309: ver 7 = single bone layout, layout stored in the header
    log_hex("[PL] saved layout bones: ", (uintptr_t)g_plLayout);
    int nn[PL_FAM]; for (int f = 0; f < PL_FAM; f++) nn[f] = g_plN[f];
    WriteFile(h, nn, sizeof(nn), &wr, NULL);
    WriteFile(h, g_plBonesFam, sizeof(g_plBonesFam), &wr, NULL);
    WriteFile(h, g_plPose, sizeof(g_plPose), &wr, NULL);
    WriteFile(h, g_plPose2, sizeof(g_plPose2), &wr, NULL);
    CloseHandle(h);
    log_hex("[PL] saved idle n: ", (uintptr_t)nn[0]); log_hex("[PL] saved walk n: ", (uintptr_t)nn[1]); log_hex("[PL] saved run n: ", (uintptr_t)nn[2]); log_hex("[PL] saved crouch n: ", (uintptr_t)nn[3]); log_hex("[PL] saved air n: ", (uintptr_t)nn[4]); log_hex("[PL] saved cwalk n: ", (uintptr_t)nn[5]); log_hex("[PL] saved landing n: ", (uintptr_t)nn[6]);
}
static void pl_load(void) // comp267: load the library saved by an earlier session (any instance on this machine)
{
    g_plLoaded = 1;
    char path[300]; pl_path(path, 300);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { log_write("[PL] load none (will capture from the local hero)\n"); return; }
    DWORD rd = 0; char mg[4]; int hdr[4] = {0, 0, 0, 0}; int nn[PL_FAM]; memset(nn, 0, sizeof(nn));
    int ok = ReadFile(h, mg, 4, &rd, NULL) && rd == 4 && mg[0] == 'O' && mg[1] == 'L' && mg[2] == 'P' && mg[3] == 'L'
        && ReadFile(h, hdr, sizeof(hdr), &rd, NULL) && rd == sizeof(hdr) && hdr[0] == 7 && hdr[1] == PL_BONES && hdr[2] > 0 && hdr[2] <= PL_BONES
        && ReadFile(h, nn, sizeof(nn), &rd, NULL) && rd == sizeof(nn) && ReadFile(h, g_plBonesFam, sizeof(g_plBonesFam), &rd, NULL) && rd == sizeof(g_plBonesFam);
    if (ok) ok = ReadFile(h, g_plPose, sizeof(g_plPose), &rd, NULL) && rd == sizeof(g_plPose) && ReadFile(h, g_plPose2, sizeof(g_plPose2), &rd, NULL) && rd == sizeof(g_plPose2);
    CloseHandle(h);
    if (!ok) { log_write("[PL] load bad file (ver != 7 or truncated): empty library\n"); g_plLayout = 0; return; }
    g_plLayout = hdr[2];
    nn[2] = 0; // comp309: run family dropped for good
    for (int f = 0; f < PL_FAM; f++) {
        if (nn[f] < 0 || nn[f] > PL_MAXFR) nn[f] = 0;
        if (nn[f] > 0 && g_plBonesFam[f] != g_plLayout) { log_hex("[PL] load drop family (other layout): ", (uintptr_t)f); nn[f] = 0; } // comp309: never load a ring of another bone count
        g_plN[f] = nn[f]; g_plFromFile[f] = (nn[f] > 0) ? 1 : 0;
    }
    log_hex("[PL] load ver 7 layout bones: ", (uintptr_t)g_plLayout);
    log_hex("[PL] load idle n: ", (uintptr_t)g_plN[0]); log_hex("[PL] load walk n: ", (uintptr_t)g_plN[1]); log_hex("[PL] load run n: ", (uintptr_t)g_plN[2]); log_hex("[PL] load crouch n: ", (uintptr_t)g_plN[3]); log_hex("[PL] load air n: ", (uintptr_t)g_plN[4]);
    log_hex("[PL] load cwalk n: ", (uintptr_t)g_plN[5]); log_hex("[PL] load land n: ", (uintptr_t)g_plN[6]);
}
static void pl_capture(uintptr_t hcomp) // comp267: capture the local hero's pose frames into the library per family (called on the game thread, ~30 Hz)
{
    if (!g_plLoaded) pl_load();
    if (!hcomp) return;
    uintptr_t hs = 0, hs2 = 0; unsigned int hn = 0, hn2 = 0;
    if (!safe_read_bytes(hcomp + 0x318, &hs, 8) || !safe_read_bytes(hcomp + 0x320, &hn, 4) || !hs || hn == 0 || hn > PL_BONES) return;
    if (!safe_read_bytes(hcomp + 0x328, &hs2, 8) || !safe_read_bytes(hcomp + 0x330, &hn2, 4) || !hs2 || hn2 != hn) return;
    { unsigned char sb0 = 0, sb1 = 0; if (g_sampHero && safe_read_bytes(g_sampHero + 0x7F0, &sb0, 1) && safe_read_bytes(g_sampHero + 0x7F1, &sb1, 1) && (sb0 == 9 || sb1 == 9)) return; } // comp323: the menu/tap/loading hero has +0x7F0 = 9 (comp309 tested +0x7F1, the wrong byte, so that guard never fired): do not capture menu frames
    { // comp323: arm the capture only when the hero is in-level at the cave start (state 0/1/0/0, xyz 680..735 / -8440..-8385 / 4485..4510): the loading hero, the tap screen and the load-transition air/landing at the menu height (z ~4472.8) never enter the library
        static int armed = 0;
        float lp[3] = {0.0f, 0.0f, 0.0f}; unsigned char s0 = 0, s1 = 0;
        int have = (g_sampHero && safe_read_bytes(g_sampHero + 0x88, lp, 12) && safe_read_bytes(g_sampHero + 0x7F0, &s0, 1) && safe_read_bytes(g_sampHero + 0x7F1, &s1, 1));
        if (!armed) {
            if (have && s0 == 0 && s1 == 1 && lp[0] > 680.0f && lp[0] < 735.0f && lp[1] > -8440.0f && lp[1] < -8385.0f && lp[2] > 4485.0f && lp[2] < 4510.0f) { armed = 1; log_write("[PL] armed in-level at cave start\n"); }
            else return;
        }
    }
    if (g_plLayout == 0) { g_plLayout = (int)hn; log_hex("[PL] layout set bones: ", hn); } // comp309: the whole library has ONE bone layout
    if ((int)hn != g_plLayout) { static int laySkip = 0; if ((laySkip++ % 90) == 0) { log_hex("[PL] layout skip hero bones: ", hn); log_hex("[PL] layout skip lib bones: ", (uintptr_t)g_plLayout); } return; } // never capture another bone layout
    float sp = g_localSpeed;
    int fam = pl_local_family(sp);
    { // comp323: skip the load-transition false air/landing at the menu spot (state 0/1/0/0, z ~4472.8 = below the cave floor 4485): a real fall is state 1/0/0/0, a real landing is at the shelf/floor (z < 4400)
        float lp2[3] = {0.0f, 0.0f, 0.0f}; unsigned char t0 = 0;
        if (g_sampHero && safe_read_bytes(g_sampHero + 0x88, lp2, 12) && safe_read_bytes(g_sampHero + 0x7F0, &t0, 1)) {
            int menuBox = (lp2[0] > 650.0f && lp2[0] < 770.0f && lp2[1] > -8460.0f && lp2[1] < -8370.0f && lp2[2] > 4455.0f && lp2[2] < 4488.0f);
            if ((fam == 4 && t0 == 0) || ((fam == 4 || fam == 6) && menuBox)) return;
        }
    }
    int sz = (fam == 0) ? 8 : (fam == 4) ? 16 : 32; // comp293: landing (6) now 32 frames, sampled every 2nd tick (15 Hz) -> covers the 1.5 s landing window
    if (fam != g_plCurFam) {
        if (g_plCurFam >= 0 && g_plDirty) { pl_save(); g_plDirty = 0; }
        if ((g_plCurFam == 4 || g_plCurFam == 6) && g_plN[g_plCurFam] > 0) { log_hex("[PL] cap partial fam: ", (uintptr_t)g_plCurFam); log_hex("[PL] cap partial n: ", (uintptr_t)g_plN[g_plCurFam]); log_hex("[PL] cap partial sum: ", pd_arr_sum(hs, hn)); }
        g_plCurFam = fam;
        if (g_plBonesFam[fam] != (int)hn) { g_plBonesFam[fam] = (int)hn; g_plCapI[fam] = 0; g_plN[fam] = 0; g_plFromFile[fam] = 0; log_hex("[PL] family bones: ", hn); }
        if (fam == 4 || fam == 6) { if (g_plFromFile[fam]) { g_plCapI[fam] = 0; g_plN[fam] = 0; } } // comp319: one-shot poses (air/fall, landing): reset only a ring that came from the file; a ring captured in this session keeps its frames (landing bounces no longer wipe it)
        else if (g_plN[fam] < sz) g_plCapI[fam] = 0; // incomplete ring: refill from the start; complete ring: keep rotating in place
        if (fam != 0) log_hex("[PL] family now: ", (uintptr_t)fam);
    }
    static int idleMoved = 0; if (fam != 0) idleMoved = 1; // comp324: mode 2 = keep the file idle ring until the local hero leaves idle once
    if (fam == 0 && g_plIdleKeep && g_plFromFile[0] && g_plN[0] >= 8 && (g_plIdleKeep == 1 || !idleMoved)) { static int keepLog = 0; if (!keepLog) { keepLog = 1; log_hex("[PL] idle ring kept from file, mode: ", (uintptr_t)g_plIdleKeep); } return; } // comp324: idle ring fallback: keep the complete idle ring loaded from the file instead of rotating the local capture into it
    g_plFromFile[fam] = 0;
    static int idleSub = 0; if (fam == 0) { idleSub++; if ((idleSub % 5) != 0) return; }
    static int landSub = 0; if (fam == 6) { landSub++; if ((landSub & 1) != 0) return; } // comp293: landing sampled every 2nd tick (15 Hz, 32 frames = 2.1 s)
    if ((fam == 4 || fam == 6) && g_plCapI[fam] >= sz) return; // one-shot: 16/32 frames per state session
    int idx = g_plCapI[fam] % sz;
    if (!safe_read_bytes(hs, g_plPose[fam][idx], (size_t)hn * 32) || !safe_read_bytes(hs2, g_plPose2[fam][idx], (size_t)hn * 32)) return;
    g_plCapI[fam]++;
    if (fam == 6) { log_hex("[PL] land i: ", (uintptr_t)g_plCapI[fam]); log_hex("[PL] land sum: ", pd_arr_sum(hs, hn)); } // comp293: per-frame landing pose sum (stance change check)
    if (g_plCapI[fam] <= sz && g_plN[fam] < g_plCapI[fam]) { g_plN[fam] = g_plCapI[fam]; g_plDirty = 1; }
    if (g_plCapI[fam] == sz && g_plN[fam] == sz && idx == sz - 1) { log_hex("[PL] cap fam: ", (uintptr_t)fam); log_hex("[PL] cap n: ", (uintptr_t)sz); log_hex("[PL] cap bones: ", hn); log_hex("[PL] cap sum: ", pd_arr_sum(hs, hn)); log_hex("[PL] cap speed x10: ", (uintptr_t)(long)(sp * 10.0f)); }
}
// comp328: STRICT remote-pose target rule. Vey saw the remote motion on the own hero on both windows
// (host hero = client's motion, client hero = host's motion). The remote pose drive may write ONLY the peer
// puppet: g_pupPComp, a SkeletalMeshComponent of g_pupActor. It must never write the own hero comp
// hcomp = [g_sampHero+0x44C], never the own hero actor g_sampHero, never the controlled pawn [ctrl+0xC38]
// (ctrl = [exe+0x219FF58]), and never an aliased bone array of the own hero comp.
static int samp_name_guarded(uintptr_t obj, const char* want, uintptr_t gnameData, unsigned int gnameNum);
static uintptr_t pup_ctrl_pawn(void)
{
    uintptr_t ctrl = 0, pawn = 0;
    if (g_imageBase && safe_read_bytes(g_imageBase + 0x219FF58, &ctrl, 8) && ctrl > 0x10000ULL) safe_read_bytes(ctrl + 0xC38, &pawn, 8);
    return pawn;
}
static int pup_comp_in_actor(uintptr_t actor, uintptr_t comp)
{
    uintptr_t oa = 0; unsigned int on = 0;
    if (!actor || !comp || !safe_read_bytes(actor + 0x68, &oa, 8) || !safe_read_bytes(actor + 0x70, &on, 4) || on == 0 || on >= 64) return 0;
    for (unsigned int i = 0; i < on; i++) { uintptr_t c = 0; if (safe_read_bytes(oa + 8 * (uintptr_t)i, &c, 8) && c == comp) return 1; }
    return 0;
}
// 0 = peer puppet ok; 2 no puppet comp; 3 target comp == own hero comp; 4 no puppet actor; 5 target actor == own hero object;
// 6 target actor == controlled pawn [ctrl+0xC38]; 7 actor is not a SkeletalMeshActor; 8 comp is not a component of the puppet actor
static int pup_target_code(uintptr_t hcomp)
{
    if (!g_pupPComp) return 2;
    if (hcomp && g_pupPComp == hcomp) return 3;
    if (!g_pupActor) return 4;
    if (g_pupActor == g_sampHero) return 5;
    { uintptr_t pawn = pup_ctrl_pawn(); if (pawn && g_pupActor == pawn) return 6; }
    if (g_gnameData && g_gnameNum > 1000 && !samp_name_guarded(g_pupActor, "SkeletalMeshActor", g_gnameData, g_gnameNum)) return 7;
    if (!pup_comp_in_actor(g_pupActor, g_pupPComp)) return 8;
    return 0;
}
static int pup_arrays_alias(uintptr_t hcomp) // 1 when the puppet bone arrays (+0x318 / +0x328) ARE the own hero comp's arrays
{
    uintptr_t ps = 0, hs = 0, ps2 = 0, hs2 = 0;
    if (!hcomp || !g_pupPComp) return 0;
    if (!safe_read_bytes(g_pupPComp + 0x318, &ps, 8) || !safe_read_bytes(hcomp + 0x318, &hs, 8) || !ps || !hs) return 0;
    if (ps == hs) return 1;
    if (safe_read_bytes(g_pupPComp + 0x328, &ps2, 8) && safe_read_bytes(hcomp + 0x328, &hs2, 8) && ps2 && hs2 && ps2 == hs2) return 1;
    return 0;
}
// comp329: render hook. hand329 bug: the peer puppet has no animation while its window is focused and shows
// the library idle ring when the window is unfocused. Cause: the game's own per-frame skeletal update of the
// puppet comp (component tick 0x72C1xx: 0x735730 then [comp vtable+0x280] = 0x7288E0; wrapper 0x741CB0 from
// 0x7227C0: 0x72B4D0, 0x735730, 0x734E40, 0x7288E0) runs after pup_mode11_exec while the world ticks and
// ticks the puppet's own (bare) AnimTreeInstance, then renders that pose over the copied library frame. With
// bPauseOnLossOfFocus=TRUE the engine update stops while the window is unfocused, so only then the mode11
// tick+copy+render pose shows. Fix: detour 0x7288E0; for the peer puppet only (same strict target rule as
// comp328) copy the last applied library frame into the puppet bone arrays right before the original render
// update, so every engine path renders the library frame while the game ticks.
typedef void (__fastcall *fn_pup_render)(void* comp);
static fn_pup_render g_origPupRender = NULL;
static volatile uintptr_t g_pupPoseSrc1 = 0, g_pupPoseSrc2 = 0; static volatile unsigned int g_pupPoseBytes = 0;
static volatile unsigned long g_pupRenderFix = 0, g_pupRenderHook = 0;
static void __fastcall Hook_PupRender(void* comp)
{
    if (g_pupAnimOn && g_pupAnimMode == 11 && g_pupPComp && comp && (uintptr_t)comp == g_pupPComp) {
        uintptr_t hcomp = 0;
        if (g_sampHero) safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8);
        if (hcomp && pup_target_code(hcomp) == 0 && !pup_arrays_alias(hcomp)) {
            uintptr_t ps = 0, ps2 = 0, s1 = g_pupPoseSrc1, s2 = g_pupPoseSrc2;
            unsigned int pn = 0, pn2 = 0, bytes = g_pupPoseBytes;
            if (s1 && s2 && bytes > 0 && bytes <= PL_BONES * 32
                && safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && ps && pn > 0
                && safe_read_bytes(g_pupPComp + 0x328, &ps2, 8) && safe_read_bytes(g_pupPComp + 0x330, &pn2, 4) && ps2 && pn2 == pn
                && (unsigned int)pn * 32 == bytes) {
                memcpy((void*)ps, (const void*)s1, (size_t)bytes);
                memcpy((void*)ps2, (const void*)s2, (size_t)bytes);
                g_pupRenderFix++;
            }
        }
    }
    if (g_origPupRender) g_origPupRender(comp);
}
static void install_pup_render_hook(void)
{
    if (g_origPupRender || !g_imageBase || g_vanilla) return;
    BYTE* target = (BYTE*)(g_imageBase + 0x7288E0);
    // prologue, whole instructions (19 bytes): mov rax,rsp (3); push rbp (1); push r12..r15 (8); lea rbp,[rax-398h] (7)
    static const BYTE want[19] = { 0x48,0x8B,0xC4, 0x55, 0x41,0x54, 0x41,0x55, 0x41,0x56, 0x41,0x57, 0x48,0x8D,0xA8,0x68,0xFC,0xFF,0xFF };
    for (int i = 0; i < 19; i++) if (target[i] != want[i]) { log_write("[PP] render hook prologue mismatch, skipped"); g_pupRenderHook = 2; log_hex("[PP] render hook: ", (uintptr_t)g_pupRenderHook); return; }
    BYTE* tr = (BYTE*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) { log_write("[PP] render hook trampoline alloc failed"); g_pupRenderHook = 3; log_hex("[PP] render hook: ", (uintptr_t)g_pupRenderHook); return; }
    const int stolen = 19;
    for (int i = 0; i < stolen; i++) tr[i] = target[i];
    tr[stolen] = 0xFF; tr[stolen + 1] = 0x25; tr[stolen + 2] = 0x00; tr[stolen + 3] = 0x00; tr[stolen + 4] = 0x00; tr[stolen + 5] = 0x00;
    *(uintptr_t*)(&tr[stolen + 6]) = (uintptr_t)(target + stolen);
    g_origPupRender = (fn_pup_render)tr;
    DWORD oldProtect = 0;
    if (VirtualProtect(target, stolen, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        target[0] = 0xFF; target[1] = 0x25; target[2] = 0x00; target[3] = 0x00; target[4] = 0x00; target[5] = 0x00;
        *(uintptr_t*)(&target[6]) = (uintptr_t)&Hook_PupRender;
        for (int i = 14; i < stolen; i++) target[i] = 0x90;
        VirtualProtect(target, stolen, oldProtect, &oldProtect);
        g_pupRenderHook = 1;
        log_write("[PP] render hook installed at RVA 0x7288E0 (stolen 19)");
    } else { log_write("[PP] render hook VirtualProtect failed"); g_origPupRender = NULL; g_pupRenderHook = 4; }
    log_hex("[PP] render hook: ", (uintptr_t)g_pupRenderHook);
}
static void pup_target_log(const char* why, uintptr_t hcomp, int code)
{
    uintptr_t pawn = pup_ctrl_pawn();
    log_hex(why, 1);
    log_hex("[PP] target comp: ", g_pupPComp);
    log_hex("[PP] target actor: ", g_pupActor);
    log_hex("[PP] target is own hero: ", (uintptr_t)((hcomp && g_pupPComp == hcomp) || (g_pupActor && g_sampHero && g_pupActor == g_sampHero) || (g_pupActor && pawn && g_pupActor == pawn) || code == 9));
    log_hex("[PP] target is puppet: ", (uintptr_t)(code == 0));
    log_hex("[PP] target code: ", (uintptr_t)code);
    log_hex("[PP] own hero comp: ", hcomp);
    log_hex("[PP] own hero actor: ", g_sampHero);
    log_hex("[PP] own pawn C38: ", pawn);
}
static void pup_mode11_exec(uintptr_t hcomp) // comp267: keyed pose library drive: family + phase from the peer's packet, frame = library[fam][phase * n], written after the tick, before the render
{
    typedef void (__fastcall *fn_at)(void*, float, int); typedef void (__fastcall *fn_ai)(void*);
    uintptr_t hInst = 0, pInst = 0; int sw = 0, treeOwn = 0;
    if (!hcomp) return;
    { // comp328: strict target rule at the apply point, BEFORE any tick or write
        int tok = pup_target_code(hcomp);
        int alias = tok ? 0 : pup_arrays_alias(hcomp);
        if (tok || alias) {
            static int blk = 0, blkLast = -1; static uintptr_t blkComp = 0, blkActor = 0;
            if (blk < 8 || blkLast != (tok ? tok : 9) || blkComp != g_pupPComp || blkActor != g_pupActor || (blk % 200) == 0) {
                blk++; blkLast = (tok ? tok : 9); blkComp = g_pupPComp; blkActor = g_pupActor;
                pup_target_log("[PP] BLOCKED own hero target: ", hcomp, tok ? tok : 9);
            }
            g_pupAnimTicks++; return;
        }
    }
    if (!safe_read_bytes(hcomp + 0x290, &hInst, 8) || !hInst) return;
    int fam0 = g_remoteFam; if (fam0 < 0 || fam0 >= PL_FAM) fam0 = 0; if (g_plN[fam0] <= 0) fam0 = 0;
    { // comp271: the puppet comp is a 75-bone hero comp until its mesh is set: do not run the anim tick or the pose call on it (the game crashes at rva 0x3D23E8); comp309: ring set must match the puppet bone count
        uintptr_t ps00 = 0; unsigned int pn00 = 0;
        if (g_plLayout <= 0 || g_plN[fam0] <= 0) return;
        if (!safe_read_bytes(g_pupPComp + 0x318, &ps00, 8) || !ps00 || !safe_read_bytes(g_pupPComp + 0x320, &pn00, 4)) return;
        if ((int)pn00 != g_plLayout) {
            static int layLog = 0; if ((layLog++ % 20) == 0) { log_hex("[PP] layout mismatch puppet bones: ", pn00); log_hex("[PP] layout mismatch lib bones: ", (uintptr_t)g_plLayout); }
            return;
        }
    }
    // comp328: tick the puppet's OWN AnimTreeInstance (g_pupOwnInst, built by 0x7281B0 at init), NEVER the own
    // hero's tree (hcomp+0x290). The old line `g_pupPComp+0x290 = hInst` made the puppet comp share the own
    // hero's AnimTreeInstance: the engine tick of the own hero comp and the remote drive then both evaluated
    // the same tree object (the own hero re-evaluated the tree the remote pose was driven from).
    {
        uintptr_t own = g_pupOwnInst;
        if (!own) { if (safe_read_bytes(g_pupPComp + 0x290, &pInst, 8) && pInst && pInst != hInst) own = pInst; }
        if (own && own != hInst) {
            if (safe_read_bytes(g_pupPComp + 0x290, &pInst, 8) && pInst != own) { if (safe_write_bytes(g_pupPComp + 0x290, &own, 8)) sw = 1; }
            treeOwn = 1;
        } else {
            static int noOwnLog = 0; if (noOwnLog < 4) { noOwnLog++; log_hex("[PP] tree own missing, tick tree kept: ", g_pupOwnInst); }
        }
    }
    ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1);
    int fam = g_remoteFam; if (fam < 0 || fam >= PL_FAM) fam = 0; if (g_plN[fam] <= 0) fam = 0;
    float sp = g_remoteSpeed;
    float rate = fam == 1 ? sp / 172.0f : fam == 2 ? sp / 235.0f : fam == 3 ? 0.12f : fam == 4 ? 1.25f : fam == 5 ? sp / 110.0f : fam == 6 ? 2.2f : 0.12f;
    float ph = g_plPhase; ph += 0.033f * rate;
    float tgt = g_remotePhase; float err = tgt - ph; if (err > 0.5f) err -= 1.0f; else if (err < -0.5f) err += 1.0f;
    ph += err * 0.35f;
    while (ph >= 1.0f) ph -= 1.0f; while (ph < 0.0f) ph += 1.0f;
    if (fam != g_plRecvFam) { ph = tgt; g_plRecvFam = fam; }
    g_plPhase = ph;
    int n = g_plN[fam]; int idx = 0, applied = 0; uintptr_t ps = 0, ps2 = 0; unsigned int pn = 0, pn2 = 0;
    if (n > 0 && safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && ps && pn > 0 && pn <= PL_BONES && g_plBonesFam[fam] == (int)pn
        && safe_read_bytes(g_pupPComp + 0x328, &ps2, 8) && safe_read_bytes(g_pupPComp + 0x330, &pn2, 4) && ps2 && pn2 == pn) {
        idx = (int)(ph * (float)n); if (idx < 0) idx = 0; if (idx >= n) idx = n - 1;
        memcpy((void*)ps, g_plPose[fam][idx], (size_t)pn * 32); memcpy((void*)ps2, g_plPose2[fam][idx], (size_t)pn * 32); applied = 1;
        g_pupPoseSrc1 = (uintptr_t)g_plPose[fam][idx]; g_pupPoseSrc2 = (uintptr_t)g_plPose2[fam][idx]; g_pupPoseBytes = (unsigned int)pn * 32; // comp329: render hook re-applies this frame before every engine render update
    }
    ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
    unsigned int sP = (ps && pn) ? pd_arr_sum(ps, pn) : 0;
    if (g_pupAnimTicks <= 6 || (g_pupAnimTicks % 10) == 0) {
        log_hex("[PP] mode: 11 sw: ", (uintptr_t)sw); log_hex("[PP] applied: ", (uintptr_t)applied); log_hex("[PP] family: ", (uintptr_t)fam); log_hex("[PP] frame: ", (uintptr_t)idx); log_hex("[PP] n: ", (uintptr_t)n);
        log_hex("[PP] phase x1000: ", (uintptr_t)(long)(ph * 1000.0f)); log_hex("[PP] speed x10: ", (uintptr_t)(long)(sp * 10.0f)); log_hex("[PP] pose sum: ", sP); log_hex("[PP] bones: ", pn);
        pup_target_log("[PP] apply target: ", hcomp, 0); // comp328: names the object per apply log block (own hero 0, puppet 1)
        log_hex("[PP] tree own: ", (uintptr_t)treeOwn);
        log_hex("[PP] render fix: ", g_pupRenderFix); // comp329: count of library frame re-applies by Hook_PupRender
    }
}
static void pup_pose_cap(uintptr_t hcomp) // comp260: capture the local hero's pose frame (idle when still, walk ring when moving)
{
    if (!hcomp) return;
    uintptr_t hs = 0, hs2 = 0; unsigned int hn = 0, hn2 = 0;
    if (!safe_read_bytes(hcomp + 0x318, &hs, 8) || !safe_read_bytes(hcomp + 0x320, &hn, 4) || !hs || hn == 0 || hn > PUP_POSE_BONES) return;
    if (!safe_read_bytes(hcomp + 0x328, &hs2, 8) || !safe_read_bytes(hcomp + 0x330, &hn2, 4) || !hs2 || hn2 != hn) return;
    float sp = g_localSpeed;
    if (sp > 30.0f) {
        int i = g_poseWalkN % PUP_POSE_FRAMES;
        if (safe_read_bytes(hs, g_poseWalk[i], (size_t)hn * 32) && safe_read_bytes(hs2, g_poseWalk2[i], (size_t)hn * 32)) {
            g_poseWalkN++;
            if (g_poseWalkN == PUP_POSE_FRAMES || g_poseWalkN == PUP_POSE_FRAMES * 2 || (g_poseWalkN % (PUP_POSE_FRAMES * 4)) == 0) {
                log_hex("[PP] cap walk n: ", (uintptr_t)g_poseWalkN); log_hex("[PP] cap walk bones: ", hn); log_hex("[PP] cap walk sum: ", pd_arr_sum(hs, hn)); log_hex("[PP] cap walk speed x10: ", (uintptr_t)(long)(sp * 10.0f));
            }
        }
    } else if (sp < 12.0f) {
        static int idleTick = 0; idleTick++;
        if (!g_poseHaveIdle || (idleTick % 20) == 0) {
            if (safe_read_bytes(hs, g_poseIdle, (size_t)hn * 32) && safe_read_bytes(hs2, g_poseIdle2, (size_t)hn * 32)) {
                if (!g_poseHaveIdle) { log_hex("[PP] cap idle bones: ", hn); log_hex("[PP] cap idle sum: ", pd_arr_sum(hs, hn)); }
                g_poseHaveIdle = 1;
            }
        }
    }
}
static void pup_mode10_exec(uintptr_t hcomp) // comp260: pose cache drive: tick with the local tree for consistent state, then write the cached frame (walk ring driven by the peer's speed, else idle frame), then render
{
    typedef void (__fastcall *fn_at)(void*, float, int); typedef void (__fastcall *fn_ai)(void*);
    uintptr_t hInst = 0, pInst = 0; int sw = 0;
    if (!hcomp) { return; }
    if (pup_target_code(hcomp) || pup_arrays_alias(hcomp)) return; // comp328: test mode (anim=10): same strict target rule, never the own hero
    if (!safe_read_bytes(hcomp + 0x290, &hInst, 8) || !hInst) { return; }
    if (safe_read_bytes(g_pupPComp + 0x290, &pInst, 8) && pInst != hInst) { if (safe_write_bytes(g_pupPComp + 0x290, &hInst, 8)) sw = 1; }
    ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1);
    float sp = g_remoteSpeed; float sNow = g_pupMvSm * 0.7f + sp * 0.3f; g_pupMvSm = sNow;
    if (!g_pupMvOn && sNow > 30.0f) g_pupMvOn = 1; else if (g_pupMvOn && sNow < 12.0f) g_pupMvOn = 0;
    uintptr_t ps = 0, ps2 = 0; unsigned int pn = 0, pn2 = 0;
    int applied = 0, fidx = 0, nW = g_poseWalkN;
    if (safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && ps && pn > 0 && pn <= PUP_POSE_BONES
        && safe_read_bytes(g_pupPComp + 0x328, &ps2, 8) && safe_read_bytes(g_pupPComp + 0x330, &pn2, 4) && ps2 && pn2 == pn) {
        if (g_pupMvOn && nW >= 8) {
            g_pupWalkPh += 0.033f * 30.0f * (sNow > 300.0f ? 1.3f : 1.0f);
            fidx = (int)g_pupWalkPh % nW; if (fidx < 0) fidx = 0;
            memcpy((void*)ps, g_poseWalk[fidx], (size_t)pn * 32); memcpy((void*)ps2, g_poseWalk2[fidx], (size_t)pn * 32); applied = 1;
        } else if (g_poseHaveIdle) {
            if (!g_pupMvOn && g_pupWalkPh > 6.0f) g_pupWalkPh = 0.0f;
            memcpy((void*)ps, g_poseIdle, (size_t)pn * 32); memcpy((void*)ps2, g_poseIdle2, (size_t)pn * 32); applied = 2;
        }
    }
    ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
    unsigned int sP = (ps && pn) ? pd_arr_sum(ps, pn) : 0;
    if (g_pupAnimTicks <= 6 || (g_pupAnimTicks % 10) == 0) {
        log_hex("[PP] mode: 10 sw: ", (uintptr_t)sw); log_hex("[PP] applied: ", (uintptr_t)applied); log_hex("[PP] moving: ", (uintptr_t)g_pupMvOn);
        log_hex("[PP] speed x10: ", (uintptr_t)(long)(sNow * 10.0f)); log_hex("[PP] frame: ", (uintptr_t)fidx); log_hex("[PP] walk n: ", (uintptr_t)nW); log_hex("[PP] bones: ", pn);
        log_hex("[PP] pose sum: ", sP); log_hex("[PP] ticks: ", (uintptr_t)g_pupAnimTicks);
    }
}
static void pup_tree_dump_rec(const char* tag, uintptr_t inst, int depth) // comp255: recursive AnimTreeInstance/node dump: vt, full bytes +0x08..+0x140, child-tick entries (+0x128/+0x130, 0x20 bytes), children
{
    if (!inst || depth > 12 || g_ptNodes >= 160) return; // comp265: deeper tree (was depth 6 / 40 nodes; the bound sequence leaves sit deeper)
    g_ptNodes++;
    uintptr_t vt = 0; safe_read_bytes(inst, &vt, 8);
    if (depth > 6) { // comp265: compact record for deep nodes: vt + AnimNodeSequence fields (seq name 0x128, AnimSet 0x144, seq idx 0x14C, time 0x150/0x154/0x158, blend 0x134/0x138)
        uintptr_t vr = (vt > g_imageBase && vt < g_imageBase + 0x2400000ULL) ? vt - g_imageBase : 0;
        uintptr_t f128 = 0, f144 = 0, f150 = 0, f8c = 0, f160 = 0; unsigned int f14c = 0, f154 = 0, f158 = 0, f134 = 0, f138 = 0;
        safe_read_bytes(inst + 0x128, &f128, 8); safe_read_bytes(inst + 0x144, &f144, 8); safe_read_bytes(inst + 0x14C, &f14c, 4); safe_read_bytes(inst + 0x150, &f150, 8);
        safe_read_bytes(inst + 0x8C, &f8c, 8); safe_read_bytes(inst + 0x154, &f154, 4); safe_read_bytes(inst + 0x158, &f158, 4); safe_read_bytes(inst + 0x134, &f134, 4); safe_read_bytes(inst + 0x138, &f138, 4); safe_read_bytes(inst + 0x160, &f160, 8);
        log_hex("[PT] deep depth: ", (uintptr_t)depth); log_hex("[PT] deep vt: ", vr); log_hex("[PT] deep 128: ", f128); log_hex("[PT] deep 144: ", f144);
        log_hex("[PT] deep 14c: ", f14c); log_hex("[PT] deep 150: ", f150); log_hex("[PT] deep 154: ", f154); log_hex("[PT] deep 158: ", f158);
        log_hex("[PT] deep 134: ", f134); log_hex("[PT] deep 138: ", f138); log_hex("[PT] deep 160: ", f160); log_hex("[PT] deep 8c: ", f8c);
        log_hex("[PT] deep tag: ", 0x64656570ULL);
    } else {
        log_hex(tag, inst); log_hex("[PT] depth: ", (uintptr_t)depth);
        log_hex("[PT] vt rva: ", (vt > g_imageBase && vt < g_imageBase + 0x2400000ULL) ? vt - g_imageBase : 0);
        for (int off = 0x8; off < 0x340; off += 8) { uintptr_t v = 0; if (!safe_read_bytes(inst + (uintptr_t)off, &v, 8)) break; log_hex("  q: ", v); }
    }
    if (vt > g_imageBase && vt - g_imageBase == 0x1A73FE0) { // comp257: leaf node (vt 0x1A73FE0): names of the sequence / anim-set pointers
        static const int lf[5] = { 0x128, 0x144, 0x148, 0x150, 0x58 };
        for (int k = 0; k < 5; k++) { uintptr_t p = 0; safe_read_bytes(inst + (uintptr_t)lf[k], &p, 8); char nm[56]; nm[0] = 0; int nr = 0;
            if (p > 0x10000ULL && g_gnameData && g_gnameNum > 1000) nr = pc_obj_name_guarded(p, g_gnameData, g_gnameNum, nm, 48);
            log_hex("[PT] leaf fld: ", (uintptr_t)lf[k]); log_hex("[PT] leaf ptr: ", p); log_hex("[PT] leaf nmr: ", (uintptr_t)nr);
            if (nr > 0) { int l = 0; while (l < 40 && nm[l]) l++; log_hex_bytes("[PT] leaf name: ", nm, l > 0 ? l : 8); } }
    }
    uintptr_t lp = 0; unsigned int n = 0; safe_read_bytes(inst + 0x128, &lp, 8); safe_read_bytes(inst + 0x130, &n, 4);
    log_hex("[PT] list n: ", (uintptr_t)n);
    if (lp > 0x10000ULL && lp < 0x800000000000ULL && n > 0 && n <= 16) {
        for (unsigned int i = 0; i < n; i++) {
            uintptr_t e = lp + (uintptr_t)i * 0x20, q0 = 0, q1 = 0, q2 = 0, q3 = 0;
            safe_read_bytes(e, &q0, 8); safe_read_bytes(e + 8, &q1, 8); safe_read_bytes(e + 0x10, &q2, 8); safe_read_bytes(e + 0x18, &q3, 8);
            log_hex("[PT] e q0: ", q0); log_hex("[PT] e q1: ", q1); log_hex("[PT] e q2: ", q2); log_hex("[PT] e q3: ", q3);
            if (q1 > 0x10000ULL) pup_tree_dump_rec("[PT] child: ", q1, depth + 1);
        }
    }
}
static void pup_tree_dump(int seq) // comp255
{
    uintptr_t hcomp = 0, hi = 0, hp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8);
    log_hex("[PT] ---- dump: ", (uintptr_t)seq);
    if (hcomp) { safe_read_bytes(hcomp + 0x288, &hp, 8); log_hex("[PT] H 288 tree asset: ", hp); safe_read_bytes(hcomp + 0x290, &hi, 8); }
    log_hex("[PT] H 290 inst: ", hi);
    g_ptNodes = 0;
    pup_tree_dump_rec("[PT] H root: ", hi, 0);
    if (seq == 1) { log_hex("[PT] O own inst: ", g_pupOwnInst); g_ptNodes = 0; pup_tree_dump_rec("[PT] O root: ", g_pupOwnInst, 0); }
    { // comp256: hero pose checksum + L1 distance to the first (idle) snapshot: tells whether the hero's own pose changes while walking
        static unsigned int ref[96 * 8]; static int refOk = 0;
        uintptr_t hs = 0; unsigned int hn = 0;
        if (hcomp && safe_read_bytes(hcomp + 0x318, &hs, 8) && safe_read_bytes(hcomp + 0x320, &hn, 4) && hs && hn > 0 && hn <= 96) {
            unsigned int nd = hn * 8; static unsigned int cur[96 * 8];
            if (!safe_read_bytes(hs, cur, nd * 4)) { log_write("[PT] hsum: unreadable\n"); return; }
            unsigned int s = 0; for (unsigned int k = 0; k < nd; k++) s += cur[k];
            log_hex("[PT] hsum: ", s);
            if (!refOk) { for (unsigned int k = 0; k < nd; k++) ref[k] = cur[k]; refOk = 1; log_write("[PT] ref set (idle)\n"); }
            else {
                unsigned long long l1 = 0; unsigned int maxb = 0, maxv = 0;
                for (unsigned int b = 0; b < hn; b++) { unsigned int bv = 0; for (unsigned int j = 0; j < 8; j++) { unsigned int d = cur[b * 8 + j] - ref[b * 8 + j]; if (cur[b * 8 + j] < ref[b * 8 + j]) d = ref[b * 8 + j] - cur[b * 8 + j]; bv += d; } l1 += bv; if (bv > maxv) { maxv = bv; maxb = b; } }
                log_hex("[PT] hl1e3: ", (uintptr_t)(l1 / 1000)); log_hex("[PT] hmaxbone: ", (uintptr_t)maxb); log_hex("[PT] hmaxv: ", (uintptr_t)(maxv / 1000));
            }
        }
    }
}
static uintptr_t pup2_find_lit_actor(void); // comp246b: forward decl (nearest level SkeletalMeshActor to the hero)
static int pup_is_mesh_comp(uintptr_t c) // comp245: comp object name starts with "SkeletalMeshComponent"
{
    char nm[56]; nm[0] = 0;
    if (!g_gnameData || g_gnameNum <= 1000) names2_load_globals();
    if (pc_obj_name_guarded(c, g_gnameData, g_gnameNum, nm, 56) <= 0) return 0;
    return (nm[0] == 'S' && nm[1] == 'k' && nm[2] == 'e' && nm[3] == 'l');
}
static uintptr_t pup_pick_mesh_comp(uintptr_t actor) // comp245: mesh comp of a level actor (name match, fallback comps[1])
{
    uintptr_t ca = 0, c1 = 0; unsigned int cn = 0;
    if (!safe_read_bytes(actor + 0x68, &ca, 8) || !safe_read_bytes(actor + 0x70, &cn, 4) || !ca || cn == 0 || cn > 16) return 0;
    for (unsigned int i = 0; i < cn; i++) { uintptr_t c = 0; if (safe_read_bytes(ca + 8 * (uintptr_t)i, &c, 8) && c > 0x10000ULL) { if (i == 1) c1 = c; if (pup_is_mesh_comp(c)) return c; } }
    return c1;
}
static void pup_ls_exec(void) // comp245: list level SkeletalMeshActor instances within 4000 units of the hero
{
    names2_load_globals(); if (!g_gobjData || !g_gnameData || g_gnameNum < 1000 || !g_sampHero) { log_write("[LS] no globals\n"); return; }
    float hl[3]; int hok = safe_read_bytes(g_sampHero + 0x88, hl, 12); int n = 0;
    for (unsigned int i = 0; i < g_gobjNum && n < 24; i++) {
        uintptr_t o = 0, c = 0, ca = 0; unsigned int cn = 0; float l[3];
        if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &o, 8) || o < 0x10000ULL || o == g_pupActor) continue;
        if (!samp_name_guarded(o, "SkeletalMeshActor", g_gnameData, g_gnameNum)) continue;
        if (!safe_read_bytes(o + 0x58, &c, 8) || c < 0x10000ULL || !samp_name_guarded(c, "SkeletalMeshActor", g_gnameData, g_gnameNum)) continue;
        if (!safe_read_bytes(o + 0x68, &ca, 8) || !safe_read_bytes(o + 0x70, &cn, 4) || cn < 2 || cn > 16) continue;
        if (!safe_read_bytes(o + 0x88, l, 12) || !(l[0] > -1.0e6f && l[0] < 1.0e6f)) continue;
        float d2 = 0; if (hok) { float dx = l[0] - hl[0], dy = l[1] - hl[1], dz = l[2] - hl[2]; d2 = dx * dx + dy * dy + dz * dz; }
        if (hok && d2 > 4000.0f * 4000.0f) continue;
        uintptr_t mc = pup_pick_mesh_comp(o), m = 0; safe_read_bytes(mc + 0x278, &m, 8);
        char nm[56]; nm[0] = 0; if (m > 0x10000ULL) pc_obj_name_guarded(m, g_gnameData, g_gnameNum, nm, 48);
        n++;
        log_hex("[LS] idx: ", (uintptr_t)i); log_hex("[LS] actor: ", o); log_hex("[LS] comps: ", cn); log_hex("[LS] meshcomp: ", mc);
        log_hex("[LS] lx*10: ", (uintptr_t)(long long)(l[0] * 10.0f)); log_hex("[LS] ly*10: ", (uintptr_t)(long long)(l[1] * 10.0f)); log_hex("[LS] lz*10: ", (uintptr_t)(long long)(l[2] * 10.0f));
        log_hex("[LS] dist2: ", (uintptr_t)(unsigned int)(hok ? d2 : 0.0f));
        { int nl = 0; while (nl < 40 && nm[nl]) nl++; log_hex_bytes("[LS] mesh name: ", nm, nl > 0 ? nl : 8); }
    }
    log_hex("[LS] count: ", (uintptr_t)n);
}
static void pup_is_exec(int idx) // comp245: select the template/swap target actor by GObjects index
{
    names2_load_globals(); uintptr_t o = 0; g_pupTplSel = 0;
    if (idx < 0 || !g_gobjData || (unsigned int)idx >= g_gobjNum || !safe_read_bytes(g_gobjData + 8 * (uintptr_t)idx, &o, 8) || o < 0x10000ULL) { log_write("[IS] bad index\n"); return; }
    if (!samp_name_guarded(o, "SkeletalMeshActor", g_gnameData, g_gnameNum)) { log_write("[IS] not SkeletalMeshActor\n"); return; }
    { uintptr_t mc = pup_pick_mesh_comp(o), m = 0; safe_read_bytes(mc + 0x278, &m, 8); char nm[56]; nm[0] = 0; if (m > 0x10000ULL) pc_obj_name_guarded(m, g_gnameData, g_gnameNum, nm, 48);
      log_hex("[IS] actor: ", o); log_hex("[IS] meshcomp: ", mc); log_hex("[IS] mesh: ", m); { int nl = 0; while (nl < 40 && nm[nl]) nl++; log_hex_bytes("[IS] mesh name: ", nm, nl > 0 ? nl : 8); } }
    if (o != g_pupActor) g_pupTplSel = o;
}
static void pup_swp_exec(void) // comp245: swap-in-place test: hero mesh + hero AnimTreeInstance on the selected level actor's mesh comp
{
    uintptr_t a = g_pupTplSel ? g_pupTplSel : pup2_find_lit_actor(), hcomp = 0; // comp246b: fallback to the nearest level SkeletalMeshActor
    if (!a) { log_write("[SWP] no target (use is=)\n"); return; }
    if (!safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8) || !hcomp) { log_write("[SWP] no hero comp\n"); return; }
    uintptr_t mc = pup_pick_mesh_comp(a), hm = 0, hInst = 0, om = 0, oInst = 0; unsigned int ob = 0;
    safe_read_bytes(hcomp + 0x278, &hm, 8); safe_read_bytes(hcomp + 0x290, &hInst, 8);
    safe_read_bytes(mc + 0x278, &om, 8); safe_read_bytes(mc + 0x290, &oInst, 8); safe_read_bytes(mc + 0x320, &ob, 4);
    log_hex("[SWP] actor: ", a); log_hex("[SWP] meshcomp: ", mc); log_hex("[SWP] old mesh: ", om); log_hex("[SWP] old bones: ", ob); log_hex("[SWP] old 290: ", oInst);
    log_hex("[SWP] hero mesh: ", hm); log_hex("[SWP] hero 290: ", hInst);
    if (!mc || !hm) { log_write("[SWP] missing comp/mesh\n"); return; }
    typedef void (__fastcall *fn_ms)(void*, void*, int);
    ((fn_ms)(g_imageBase + 0x7396E0))((void*)mc, (void*)hm, 1);
    { uintptr_t nm2 = 0; unsigned int nb = 0; safe_read_bytes(mc + 0x278, &nm2, 8); safe_read_bytes(mc + 0x320, &nb, 4); log_hex("[SWP] after setter mesh: ", nm2); log_hex("[SWP] after setter bones: ", nb); }
    if (hInst) safe_write_bytes(mc + 0x290, &hInst, 8);
    { uintptr_t v = 0; safe_read_bytes(mc + 0x290, &v, 8); log_hex("[SWP] after 290: ", v); }
    { float hl[3]; if (safe_read_bytes(g_sampHero + 0x88, hl, 12)) { // comp245: move the swapped actor to hero + (200,0,0), yaw 180 (the comp240/243 puppet spot)
        float nl[3]; nl[0] = hl[0] + 200.0f; nl[1] = hl[1]; nl[2] = hl[2]; int nrot[3]; nrot[0] = 0; nrot[1] = 32768; nrot[2] = 0;
        int w1 = safe_write_bytes(a + 0x88, nl, 12); int w2 = safe_write_bytes(a + 0x94, nrot, 12);
        log_hex("[SWP] move writes: ", (uintptr_t)(w1 * 10 + w2)); log_hex("[SWP] move x*100: ", (uintptr_t)(long)(nl[0] * 100.0f)); log_hex("[SWP] move y*100: ", (uintptr_t)(long)(nl[1] * 100.0f)); log_hex("[SWP] move z*100: ", (uintptr_t)(long)(nl[2] * 100.0f));
        if (!g_pupFucFn) g_pupFucFn = pc_find_ufn("ForceUpdateComponents", "Actor");
        g_pupFucActor = a; if (g_pupFucFn) g_pupFucReq = 1; log_hex("[SWP] fuc queued: ", (uintptr_t)g_pupFucReq); } }
    g_pupSwapComp = mc; g_pupSwapActor = a; g_pupSwapTicks = 0;
    log_hex("[SWP] swap armed comp: ", g_pupSwapComp);
}
static void pup_swap_step(uintptr_t hcomp) // comp245: anim=9 companion: tick + render the swapped level actor comp
{
    if (!g_pupSwapComp || !hcomp) return;
    typedef void (__fastcall *fn_at)(void*, float, int); typedef void (__fastcall *fn_ai)(void*);
    uintptr_t hInst = 0, sInst = 0; if (!safe_read_bytes(hcomp + 0x290, &hInst, 8) || !hInst) return;
    if (safe_read_bytes(g_pupSwapComp + 0x290, &sInst, 8) && sInst != hInst) safe_write_bytes(g_pupSwapComp + 0x290, &hInst, 8);
    ((fn_at)(g_imageBase + 0x735730))((void*)g_pupSwapComp, 0.033f, 1);
    uintptr_t hs = 0, ss = 0; unsigned int hn = 0, sn = 0;
    safe_read_bytes(hcomp + 0x318, &hs, 8); safe_read_bytes(hcomp + 0x320, &hn, 4); safe_read_bytes(g_pupSwapComp + 0x318, &ss, 8); safe_read_bytes(g_pupSwapComp + 0x320, &sn, 4);
    unsigned int sH = (hs && hn) ? pd_arr_sum(hs, hn) : 0, sS = (ss && sn) ? pd_arr_sum(ss, sn) : 0;
    ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupSwapComp);
    g_pupSwapTicks++;
    if (g_pupSwapTicks <= 6 || (g_pupSwapTicks % 100) == 0) { log_hex("[SWP] tick hero: ", sH); log_hex("[SWP] tick swap: ", sS); log_hex("[SWP] bones: ", sn); log_hex("[SWP] ticks: ", (uintptr_t)g_pupSwapTicks); }
}
static uintptr_t pup_find_hero_le(void) // comp240: the hero's light env = hero actor comp whose vtable equals the puppet LE vtable (the exe has only one LE vtable, so same class)
{
    uintptr_t p = g_pupLeOwn, pvt = 0, arr = 0; unsigned int n = 0;
    if (!p || !g_sampHero) return 0;
    if (!safe_read_bytes(p, &pvt, 8) || !safe_read_bytes(g_sampHero + 0x68, &arr, 8) || !safe_read_bytes(g_sampHero + 0x70, &n, 4) || !arr || n == 0 || n > 64) return 0;
    for (unsigned int i = 0; i < n; i++) { uintptr_t c = 0, vt = 0; if (safe_read_bytes(arr + (uintptr_t)i * 8, &c, 8) && c && safe_read_bytes(c, &vt, 8) && vt == pvt) return c; }
    return 0;
}
static void pup_lhc_exec(void) // comp240: hero LE vs puppet LE compare: gates, +0x98 handle, scene info +0xB0 list ptr/count, first light entries (active, +0x1B0, color bytes, direction), block +0x170/+0x200..+0x218, owner actor +0xF0/+0x18, actor vt+0x6B0 rva
{
    uintptr_t p = g_pupLeOwn, h = pup_find_hero_le();
    log_hex("[LHC] hero le: ", h); log_hex("[LHC] pup le: ", p);
    for (int k = 0; k < 2; k++) {
        uintptr_t le = k ? p : h; if (!le) continue;
        unsigned char b88 = 0, b90 = 0; uintptr_t sc = 0, own = 0, b0 = 0, a98 = 0;
        safe_read_bytes(le + 0x88, &b88, 1); safe_read_bytes(le + 0x90, &b90, 1);
        safe_read_bytes(le + 0x78, &sc, 8); safe_read_bytes(le + 0x80, &own, 8); safe_read_bytes(le + 0xB0, &b0, 8); safe_read_bytes(le + 0x98, &a98, 8);
        log_hex(k ? "[LHC] pup 88: " : "[LHC] hero 88: ", b88); log_hex(k ? "[LHC] pup 90: " : "[LHC] hero 90: ", b90);
        log_hex(k ? "[LHC] pup 78 scene: " : "[LHC] hero 78 scene: ", sc); log_hex(k ? "[LHC] pup 80 owner: " : "[LHC] hero 80 owner: ", own);
        log_hex(k ? "[LHC] pup 98: " : "[LHC] hero 98: ", a98); log_hex(k ? "[LHC] pup b0: " : "[LHC] hero b0: ", b0);
        if (own) { unsigned int f0 = 0; uintptr_t f18 = 0, vt = 0, m6b0 = 0; safe_read_bytes(own + 0xF0, &f0, 4); safe_read_bytes(own + 0x18, &f18, 8); safe_read_bytes(own, &vt, 8); if (vt > 0x10000ULL) safe_read_bytes(vt + 0x6B0, &m6b0, 8);
            log_hex(k ? "[LHC] pup actor+f0: " : "[LHC] hero actor+f0: ", f0); log_hex(k ? "[LHC] pup actor+18: " : "[LHC] hero actor+18: ", f18); log_hex(k ? "[LHC] pup actor vt+6B0 rva: " : "[LHC] hero actor vt+6B0 rva: ", (m6b0 > g_imageBase && m6b0 < g_imageBase + 0x2400000ULL) ? m6b0 - g_imageBase : 0); }
        if (b0) { uintptr_t lp = 0; unsigned int ln = 0; safe_read_bytes(b0 + 0x74, &lp, 8); safe_read_bytes(b0 + 0x7C, &ln, 4); log_hex(k ? "[LHC] pup list: " : "[LHC] hero list: ", lp); log_hex(k ? "[LHC] pup count: " : "[LHC] hero count: ", ln);
            if (lp && ln > 0 && ln < 32) { for (unsigned int i = 0; i < ln && i < 3; i++) { uintptr_t L = 0; if (safe_read_bytes(lp + (uintptr_t)i * 8, &L, 8) && L) { unsigned char f88 = 0, c14c = 0, c14d = 0, c14e = 0, c14f = 0; unsigned int f1b0 = 0; float dr[3];
                safe_read_bytes(L + 0x88, &f88, 1); safe_read_bytes(L + 0x1B0, &f1b0, 4); safe_read_bytes(L + 0x14C, &c14c, 1); safe_read_bytes(L + 0x14D, &c14d, 1); safe_read_bytes(L + 0x14E, &c14e, 1); safe_read_bytes(L + 0x14F, &c14f, 1); safe_read_bytes(L + 0xA8, dr, 12);
                log_hex(k ? "[LHC] pup L: " : "[LHC] hero L: ", L); log_hex(k ? "[LHC] pup L88: " : "[LHC] hero L88: ", f88); log_hex(k ? "[LHC] pup L1b0: " : "[LHC] hero L1b0: ", f1b0);
                log_hex(k ? "[LHC] pup L14c: " : "[LHC] hero L14c: ", (uintptr_t)((unsigned int)c14c | ((unsigned int)c14d << 8) | ((unsigned int)c14e << 16) | ((unsigned int)c14f << 24)));
                log_hex(k ? "[LHC] pup Ldir0*1000: " : "[LHC] hero Ldir0*1000: ", (uintptr_t)(long)(dr[0] * 1000.0f)); log_hex(k ? "[LHC] pup Ldir1*1000: " : "[LHC] hero Ldir1*1000: ", (uintptr_t)(long)(dr[1] * 1000.0f)); log_hex(k ? "[LHC] pup Ldir2*1000: " : "[LHC] hero Ldir2*1000: ", (uintptr_t)(long)(dr[2] * 1000.0f)); } } }
        }
        { uintptr_t v[8]; if (safe_read_bytes(le + 0x170, v, 64)) { for (int i = 0; i < 8; i++) log_hex(k ? "[LHC] pup 170: " : "[LHC] hero 170: ", v[i]); }
          uintptr_t w[5]; if (safe_read_bytes(le + 0x200, w, 40)) { for (int i = 0; i < 4; i++) log_hex(k ? "[LHC] pup 200+: " : "[LHC] hero 200+: ", w[i]); } }
    }
}
static void pup_lwl_exec(int mode) // comp242: find the link between a primitive comp / actor and its light env: scan hero comp, hero actor, puppet comp, puppet actor (first 0x800 bytes) for pointers to their LE. mode 2: write the puppet LE into the single matching field of the puppet comp (hero comp ofs) and puppet actor (hero actor ofs)
{
    uintptr_t p = g_pupLeOwn, h = pup_find_hero_le(); int hofs = -1, pofs = -1, haofs = -1, paofs = -1, hc = 0, hac = 0, pc = 0, pac = 0;
    if (!p) return; log_hex("[LWL] hero le: ", h); log_hex("[LWL] pup le: ", p); log_hex("[LWL] hero comp: ", g_pupMeshHc); log_hex("[LWL] pup comp: ", g_pupPComp);
    if (h && g_pupMeshHc) { for (int off = 0; off < 0x800; off += 8) { uintptr_t v = 0; if (safe_read_bytes(g_pupMeshHc + (uintptr_t)off, &v, 8) && v == h) { hc++; hofs = off; log_hex("[LWL] hero comp LE ofs: ", (uintptr_t)off); } } }
    if (h && g_sampHero) { for (int off = 0; off < 0x800; off += 8) { uintptr_t v = 0; if (safe_read_bytes(g_sampHero + (uintptr_t)off, &v, 8) && v == h) { hac++; haofs = off; log_hex("[LWL] hero actor LE ofs: ", (uintptr_t)off); } } }
    if (g_pupPComp) { for (int off = 0; off < 0x800; off += 8) { uintptr_t v = 0; if (safe_read_bytes(g_pupPComp + (uintptr_t)off, &v, 8) && v == p) { pc++; pofs = off; log_hex("[LWL] pup comp LE ofs: ", (uintptr_t)off); } } }
    if (g_pupActor) { for (int off = 0; off < 0x800; off += 8) { uintptr_t v = 0; if (safe_read_bytes(g_pupActor + (uintptr_t)off, &v, 8) && v == p) { pac++; paofs = off; log_hex("[LWL] pup actor LE ofs: ", (uintptr_t)off); } } }
    log_hex("[LWL] match counts hc/hac/pc/pac: ", (uintptr_t)(hc * 1000000 + hac * 10000 + pc * 100 + pac));
    if (mode == 2 && g_pupPComp) {
        if (hc == 1 && hofs >= 0) { uintptr_t v = 0; safe_read_bytes(g_pupPComp + (uintptr_t)hofs, &v, 8); log_hex("[LWL] pup comp val at hero LE ofs: ", v); int w = safe_write_bytes(g_pupPComp + (uintptr_t)hofs, &p, 8); log_hex("[LWL] wrote pup LE into pup comp: ", (uintptr_t)w); }
        if (hac == 1 && haofs >= 0 && g_pupActor) { uintptr_t v = 0; safe_read_bytes(g_pupActor + (uintptr_t)haofs, &v, 8); log_hex("[LWL] pup actor val at hero LE ofs: ", v); int w = safe_write_bytes(g_pupActor + (uintptr_t)haofs, &p, 8); log_hex("[LWL] wrote pup LE into pup actor: ", (uintptr_t)w); }
    }
}
static void pup_lwm_exec(void) // comp241: scene-list membership of puppet LE vs hero LE ([scene+0x2D4], count [scene+0x308]); then call LE vt+0x280 (0x1AC110, the update the actor component update calls) and actor vt+0x6B0 (0x3C3AB0, the actor component update routine, mode 0); log flags and block
{
    uintptr_t p = g_pupLeOwn, h = pup_find_hero_le(); if (!p) return;
    uintptr_t scenep = 0; unsigned char b88 = 0, b90 = 0; safe_read_bytes(p + 0x78, &scenep, 8); safe_read_bytes(p + 0x88, &b88, 1); safe_read_bytes(p + 0x90, &b90, 1);
    log_hex("[LWM] scene: ", scenep); log_hex("[LWM] pup 88/90: ", (uintptr_t)(b88 | ((unsigned int)b90 << 8)));
    if (scenep) { uintptr_t lp = 0; unsigned int n = 0; safe_read_bytes(scenep + 0x2D4, &lp, 8); safe_read_bytes(scenep + 0x308, &n, 4);
        log_hex("[LWM] scene LE list: ", lp); log_hex("[LWM] scene LE count: ", n);
        int pi = -1, hi = -1; if (lp && n > 0 && n < 512) { for (unsigned int i = 0; i < n; i++) { uintptr_t v = 0; if (safe_read_bytes(lp + (uintptr_t)i * 8, &v, 8)) { if (v == p) pi = (int)i; if (h && v == h) hi = (int)i; } } }
        log_hex("[LWM] pup idx: ", (uintptr_t)pi); log_hex("[LWM] hero idx: ", (uintptr_t)hi); }
    uintptr_t vt = 0, f280 = 0; safe_read_bytes(p, &vt, 8); if (vt > 0x10000ULL) safe_read_bytes(vt + 0x280, &f280, 8);
    log_hex("[LWM] vt+280 rva: ", (f280 > g_imageBase && f280 < g_imageBase + 0x2400000ULL) ? f280 - g_imageBase : 0);
    if (f280 > g_imageBase && f280 < g_imageBase + 0x2400000ULL) { typedef void (__fastcall *fn_u)(void*); ((fn_u)f280)((void*)p); log_write("[LWM] vt+280 called\n"); }
    { uintptr_t owner = 0; safe_read_bytes(p + 0x80, &owner, 8); if (owner) { uintptr_t avt = 0, m = 0; safe_read_bytes(owner, &avt, 8); if (avt > 0x10000ULL) safe_read_bytes(avt + 0x6B0, &m, 8);
        if (m > g_imageBase && m < g_imageBase + 0x2400000ULL) { typedef void (__fastcall *fn_a)(void*, int); ((fn_a)m)((void*)owner, 0); log_write("[LWM] actor vt+6B0(0) called\n"); } } }
    { uintptr_t v170 = 0, v200 = 0; unsigned char a88 = 0, a90 = 0; safe_read_bytes(p + 0x88, &a88, 1); safe_read_bytes(p + 0x90, &a90, 1); safe_read_bytes(p + 0x170, &v170, 8); safe_read_bytes(p + 0x200, &v200, 8);
      log_hex("[LWM] after 88/90: ", (uintptr_t)(a88 | ((unsigned int)a90 << 8))); log_hex("[LWM] 170: ", v170); log_hex("[LWM] 200: ", v200); }
}
static void pup_lwa_exec(void) // comp240: temporarily set puppet actor +0xF0 bit 0 (0x3C4A90 gate), call 0x3C4A90(le) directly, log +0x170 block and +0x200 block before/after; restores +0xF0
{
    uintptr_t le = g_pupLeOwn, owner = 0; unsigned int fl = 0; if (!le) return;
    if (!safe_read_bytes(le + 0x80, &owner, 8) || !owner) { log_write("[LWA] no owner\n"); return; }
    safe_read_bytes(owner + 0xF0, &fl, 4); log_hex("[LWA] actor+f0 before: ", fl);
    unsigned int nf = fl | 1u; int w = safe_write_bytes(owner + 0xF0, &nf, 4); log_hex("[LWA] actor+f0 write: ", (uintptr_t)w); log_hex("[LWA] actor+f0 after: ", nf);
    uintptr_t vt = 0, m = 0; safe_read_bytes(owner, &vt, 8); if (vt > 0x10000ULL) safe_read_bytes(vt + 0x6B0, &m, 8);
    log_hex("[LWA] actor vt+6B0 rva: ", (m > g_imageBase && m < g_imageBase + 0x2400000ULL) ? m - g_imageBase : 0);
    uintptr_t b170 = 0, b200 = 0; safe_read_bytes(le + 0x170, &b170, 8); safe_read_bytes(le + 0x200, &b200, 8);
    typedef void (__fastcall *fn_u)(void*); ((fn_u)(g_imageBase + 0x3C4A90))((void*)le); log_write("[LWA] 3C4A90 called\n");
    unsigned char a88 = 0; uintptr_t a170 = 0, a200 = 0, a208 = 0, a210 = 0, a218 = 0; safe_read_bytes(le + 0x88, &a88, 1);
    safe_read_bytes(le + 0x170, &a170, 8); safe_read_bytes(le + 0x200, &a200, 8); safe_read_bytes(le + 0x208, &a208, 8); safe_read_bytes(le + 0x210, &a210, 8); safe_read_bytes(le + 0x218, &a218, 8);
    log_hex("[LWA] le+88 after: ", a88); log_hex("[LWA] 170 before: ", b170); log_hex("[LWA] 170 after: ", a170); log_hex("[LWA] 200 before: ", b200);
    log_hex("[LWA] 200 after: ", a200); log_hex("[LWA] 208 after: ", a208); log_hex("[LWA] 210 after: ", a210); log_hex("[LWA] 218 after: ", a218);
    safe_write_bytes(owner + 0xF0, &fl, 4);
}
static void pup_lh_exec(void) // comp238: log the light block (+0x170..+0x220) of the hero LE and the puppet LE, plus owner actor flags (+0xF0, +0x18)
{
    uintptr_t h = g_pupLeHero, p = g_pupLeOwn;
    log_hex("[LH] hero le: ", h); log_hex("[LH] pup le: ", p);
    for (int k = 0; k < 2; k++) { uintptr_t le = k ? p : h; if (!le) continue; uintptr_t v[8]; if (safe_read_bytes(le + 0x170, v, 64)) { for (int i = 0; i < 8; i++) { log_hex(k ? "[LH] pup 170: " : "[LH] hero 170: ", v[i]); } } }
    for (int k = 0; k < 2; k++) { uintptr_t le = k ? p : h; if (!le) continue; uintptr_t a = 0; unsigned int f = 0; uintptr_t f18 = 0; safe_read_bytes(le + 0x80, &a, 8); if (a) { safe_read_bytes(a + 0xF0, &f, 4); safe_read_bytes(a + 0x18, &f18, 8); } log_hex(k ? "[LH] pup actor: " : "[LH] hero actor: ", a); log_hex(k ? "[LH] pup actor+f0: " : "[LH] hero actor+f0: ", f); log_hex(k ? "[LH] pup actor+18: " : "[LH] hero actor+18: ", f18); }
}
static void pup_lw_exec(void) // comp236: light block fill attempt: LE register (vt idx 0x4F = 0x1AC000 creates the light scene info at +0xB0 and its primitive list) then block fill (vt idx 0x05 = 0x1AB8C0 fills +0x170..+0x220 from the LE's own light primitives). No LE fields are copied.
{
    uintptr_t le = g_pupLeOwn; unsigned char b88 = 0, b90 = 0; unsigned int g1 = 0xDEADBEEF, g2 = 0xDEADBEEF;
    safe_read_bytes(le + 0x88, &b88, 1); safe_read_bytes(le + 0x90, &b90, 1);
    safe_read_bytes(g_imageBase + 0x207833C, &g1, 4); safe_read_bytes(g_imageBase + 0x2080C10, &g2, 4);
    log_hex("[LW] le+88: ", b88); log_hex("[LW] le+90: ", b90); log_hex("[LW] glob 207833C: ", g1); log_hex("[LW] glob 2080C10: ", g2);
    uintptr_t owner = 0, scene = 0, b0 = 0, a98 = 0;
    safe_read_bytes(le + 0x80, &owner, 8); safe_read_bytes(le + 0x78, &scene, 8); safe_read_bytes(le + 0xB0, &b0, 8); safe_read_bytes(le + 0x98, &a98, 8);
    log_hex("[LW] owner(80): ", owner); log_hex("[LW] scene(78): ", scene); log_hex("[LW] info(b0): ", b0); log_hex("[LW] le+98: ", a98);
    if (owner) { unsigned int fl = 0; uintptr_t f18 = 0; safe_read_bytes(owner + 0xF0, &fl, 4); safe_read_bytes(owner + 0x18, &f18, 8); log_hex("[LW] owner+f0: ", fl); log_hex("[LW] owner+18: ", f18); }
    uintptr_t vt = 0, f4f = 0, f05 = 0; safe_read_bytes(le, &vt, 8);
    if (vt > 0x10000ULL) { safe_read_bytes(vt + 0x4F * 8, &f4f, 8); safe_read_bytes(vt + 0x05 * 8, &f05, 8); }
    log_hex("[LW] vt+4F rva: ", f4f ? f4f - g_imageBase : 0); log_hex("[LW] vt+05 rva: ", f05 ? f05 - g_imageBase : 0);
    if (f4f > 0x10000ULL) { typedef void (__fastcall *fn_u)(void*); ((fn_u)f4f)((void*)le); log_write("[LW] vt+4F register called\n"); }
    safe_read_bytes(le + 0xB0, &b0, 8); log_hex("[LW] info(b0) after: ", b0);
    if (b0) { uintptr_t lp = 0; unsigned int ln = 0; safe_read_bytes(b0 + 0x74, &lp, 8); safe_read_bytes(b0 + 0x7C, &ln, 4); log_hex("[LW] info+74 list: ", lp); log_hex("[LW] info+7C count: ", ln); }
    if (f05 > 0x10000ULL) { typedef void (__fastcall *fn_u)(void*); ((fn_u)f05)((void*)le); log_write("[LW] vt+05 fill called\n"); }
    uintptr_t v170 = 0, v178 = 0, v180 = 0, v200 = 0, v208 = 0, v210 = 0, v218 = 0;
    safe_read_bytes(le + 0x170, &v170, 8); safe_read_bytes(le + 0x178, &v178, 8); safe_read_bytes(le + 0x180, &v180, 8);
    safe_read_bytes(le + 0x200, &v200, 8); safe_read_bytes(le + 0x208, &v208, 8); safe_read_bytes(le + 0x210, &v210, 8); safe_read_bytes(le + 0x218, &v218, 8);
    log_hex("[LW] 170: ", v170); log_hex("[LW] 178: ", v178); log_hex("[LW] 180: ", v180); log_hex("[LW] 200: ", v200); log_hex("[LW] 208: ", v208); log_hex("[LW] 210: ", v210); log_hex("[LW] 218: ", v218);
}
static void pup_mode7_exec(uintptr_t hcomp) // comp232: point comp+0x290 (AnimTreeInstance) at the hero's tree for the tick, restore, render; no object copy (0x600 copy crashed two-instance runs)
{
    typedef void (__fastcall *fn_at)(void*, float, int); typedef void (__fastcall *fn_ai)(void*);
    uintptr_t hInst = 0, pInst = 0; int sw = 0;
    if (hcomp && safe_read_bytes(hcomp + 0x290, &hInst, 8) && safe_read_bytes(g_pupPComp + 0x290, &pInst, 8) && hInst && pInst && hInst != pInst) { if (safe_write_bytes(g_pupPComp + 0x290, &hInst, 8)) sw = 1; }
    ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1);
    if (sw) safe_write_bytes(g_pupPComp + 0x290, &pInst, 8);
    uintptr_t hs = 0, ps = 0; unsigned int hn = 0, pn = 0;
    if (hcomp && safe_read_bytes(hcomp + 0x318, &hs, 8) && safe_read_bytes(hcomp + 0x320, &hn, 4) && safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && hs && ps && hn == pn && hn > 0 && hn < 512) memcpy((void*)ps, (void*)hs, (size_t)hn * 32);
    unsigned int sH = (hs && hn) ? pd_arr_sum(hs, hn) : 0, sP = (ps && pn) ? pd_arr_sum(ps, pn) : 0;
    ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
    g_pupAnimTicks++;
    if (g_pupAnimTicks <= 6 || (g_pupAnimTicks % 100) == 0) { log_hex("[PC] mode: 7 swapped: ", (uintptr_t)sw); log_hex("[PC] 318 hero: ", sH); log_hex("[PC] 318 pup after tick: ", sP); log_hex("[PC] ticks: ", (uintptr_t)g_pupAnimTicks); }
}
static void pup_refresh_exec(uintptr_t hc0) // comp235: client take-over: rebuild the puppet mesh/bones from the new hero comp. 0x7396E0(comp, mesh, 1) = mesh setter that reallocates the bone array (+0x318/+0x320); then clear +0x290 and let 0x7281B0 build a new AnimTreeInstance from the hero tree asset (0x7281B0 does nothing while +0x290 is set)
{
    uintptr_t hm = 0, pm = 0, ha = 0, pa = 0; unsigned int n318 = 0, n330 = 0, h320 = 0;
    typedef void (__fastcall *fn_ms)(void*, void*, int);
    if (!g_pupPComp || g_pupPComp == hc0) { log_hex("[PUP] refresh skip: target is hero comp: ", g_pupPComp); return; } // comp328: never refresh/pose the own hero comp
    if (g_pupOwnInst) { uintptr_t hInst0 = 0; if (safe_read_bytes(hc0 + 0x290, &hInst0, 8) && hInst0 && g_pupOwnInst == hInst0) { g_pupOwnInst = 0; log_write("[PUP] own inst equaled hero tree: dropped\n"); } } // comp328
    safe_read_bytes(hc0 + 0x278, &hm, 8); safe_read_bytes(g_pupPComp + 0x278, &pm, 8);
    safe_read_bytes(hc0 + 0x288, &ha, 8); safe_read_bytes(g_pupPComp + 0x288, &pa, 8);
    int ws = 0; if (ha && ha != pa) ws = safe_write_bytes(g_pupPComp + 0x288, &ha, 8);
    { uintptr_t hv = 0, pv = 0; if (safe_read_bytes(hc0 + 0x280, &hv, 8) && safe_read_bytes(g_pupPComp + 0x280, &pv, 8) && hv && hv != pv) safe_write_bytes(g_pupPComp + 0x280, &hv, 8); }
    int mr = 0; if (hm && hm != pm) { ((fn_ms)(g_imageBase + 0x7396E0))((void*)g_pupPComp, (void*)hm, 1); mr = 1; }
    safe_read_bytes(g_pupPComp + 0x320, &n318, 4); safe_read_bytes(g_pupPComp + 0x330, &n330, 4); safe_read_bytes(hc0 + 0x320, &h320, 4);
    log_hex("[PUP] hero comp changed, mesh setter 7396E0 called: ", (uintptr_t)mr); log_hex("[PUP] tree asset write: ", (uintptr_t)ws);
    log_hex("[PUP] +320 count after setter: ", n318); log_hex("[PUP] +330 count after setter: ", n330); log_hex("[PUP] hero +320 count: ", h320);
    uintptr_t z = 0; (void)z; log_hex("[PUP] tree kept (no re-init: 0x7281B0 -> 0x73BAB0 crashed rva 0xD7F234 after clear), tree asset: ", pa);
    g_pupMeshHc = hc0; g_pupAnimTicks = 0; g_pupFucReq = 1;
    log_hex("[PUP] new hero comp: ", hc0);
}
static void __fastcall Hook_ProcessEvent(void* pObject, void* pFunction, void* pParms, void* pResult)
{
    if (g_dbgNoPE) { g_processEventCount++; if (g_processEventCount == 100 || g_processEventCount == 1000 || (g_processEventCount % 10000) == 0) log_hex("[HOOK] ProcessEvent tick count: ", g_processEventCount); if (g_originalProcessEvent) g_originalProcessEvent(pObject, pFunction, pParms, pResult); return; }
    g_processEventCount++;
    if (g_muteActor && (uintptr_t)pObject == g_muteActor) {
        g_muteCount++;
        if (g_muteCount == 1) names2_load_globals();
        if (g_muteCount <= 12 && g_gnameData && g_gnameNum > 1000) {
            char fb[56]; fb[0] = 0; pc_obj_name_guarded((uintptr_t)pFunction, g_gnameData, g_gnameNum, fb, 56);
            log_hex("[MUTE] count: ", g_muteCount); log_write("[MUTE] fn: "); log_write(fb); log_write("\n");
        }
        return;
    }
    if (!g_origCamTick) ia_yaw_game_step(); // comp330: fallback when the camera tick hook is not installed
    if (!g_gameTid) g_gameTid = (unsigned long)GetCurrentThreadId(); // comp84: game thread id for samp=
    { static unsigned long plCapAt = 0; unsigned long cn = GetTickCount(); if (cn - plCapAt >= 33) { plCapAt = cn; if (g_imageBase && g_sampHero) { uintptr_t hcap = 0; if (safe_read_bytes(g_sampHero + 0x44C, &hcap, 8)) pl_capture(hcap); } } } // comp267: pose library capture (game thread, ~30 Hz)
    if (g_gtMvReq) gt_mv_exec(); // comp74: queued mv= (game thread, re-entrant safe: req is cleared first)
    // Story gate (comp77c/78): the trigger touch is the ROOT of the story chain (Trigger.Touch calls
    // TriggerEvent -> Kismet -> matinee). Blocking the watched Kismet handlers (SeqEvent_Touch.Activated,
    // OLSeqAct_TieWrap.Activated) did not stop the matinee (comp77c: native Kismet activation). So while a
    // connected player is far, hold the Trigger.Touch call itself and replay it (with its parms) when close.
    if (g_gateR100 > 0 && g_coopRole == 1 && g_localPosValid && gate_locked()) {
        int gb = gate_is_trigger_touch(pObject, pFunction); // 0 none, 1 hold+replay, 2 drop only
        if (gb) {
            if (gb == 1) {
                g_gatePendObj = (uintptr_t)pObject; g_gatePendFunc = (uintptr_t)pFunction; g_gatePend = 1;
                memset(g_gateParms, 0, sizeof(g_gateParms));
                if (pParms) memcpy(g_gateParms, pParms, sizeof(g_gateParms));
                g_gatePendParms = 1;
            }
            g_gateBlockLog++;
            if (g_gateBlockLog <= 40) {
                log_hex("[GATE] block trigger touch obj: ", (uintptr_t)pObject);
                log_hex("[GATE] block trigger touch fn: ", (uintptr_t)pFunction);
                log_hex("[GATE] hold trigger count: ", (uintptr_t)g_gateBlockLog);
                log_hex("[GATE] block mode: ", (uintptr_t)gb);
            }
            return;
        }
    }
    if (g_gateMatForce || (g_gateR100 > 0 && g_coopRole == 1 && g_localPosValid)) gate_mat_tick(pObject); // comp85: native matinee hold
    if (g_evModuleOn) {
        int evLatch = coop_events_on_process_event(pObject, pFunction);
        if (evLatch == 3 && gate_locked()) {
            // Story gate (comp70): a connected player is far away; the host's game must not advance
            // the story. Remember the call; the relay thread replays it when the gate opens.
            g_gatePendObj = (uintptr_t)pObject; g_gatePendFunc = (uintptr_t)pFunction; g_gatePend = 1;
            g_gateBlockLog++;
            if (g_gateBlockLog <= 20) {
                log_hex("[GATE] block story pe obj: ", (uintptr_t)pObject);
                log_hex("[GATE] block story pe fn: ", (uintptr_t)pFunction);
            }
            return;
        }
    }
    if (g_gwOn) { names2_load_globals(); gw_note(pObject, pFunction, pParms); }
    { int ws = 0;
      for (int w = 0; w < 6; w++) if (g_peWatch[w] && (uintptr_t)pObject == g_peWatch[w]) ws = w + 1;
      if (ws && g_peWatchCount < 160) {
        g_peWatchCount++;
        if (g_peCallN < 16) {
            g_peCalls[g_peCallN][0] = (uintptr_t)pObject; g_peCalls[g_peCallN][1] = (uintptr_t)pFunction;
            memset(g_peParms[g_peCallN], 0, 96);
            if (pParms) memcpy(g_peParms[g_peCallN], pParms, 96);
            g_peCallN++;
        }
        names2_load_globals();
        char fb[64]; fb[0] = 0;
        if (g_gnameData && g_gnameNum > 1000) pc_obj_name_guarded((uintptr_t)pFunction, g_gnameData, g_gnameNum, fb, 56);
        log_hex("[PW] count: ", (uintptr_t)g_peWatchCount);
        log_hex("[PW] slot: ", (uintptr_t)ws);
        log_hex("[PW] func obj: ", (uintptr_t)pFunction);
        log_write("[PW] func: "); log_write(fb); log_write("\n");
        log_hex_bytes("[PW] funcname hex: ", fb, 12);
        if (g_peWatchCount <= 16) { log_hex_bytes("[PW] parms: ", pParms, 80); log_hex_bytes("[PW] fhdr: ", pFunction, 96); }
      } }
    if (g_iniReq && g_imageBase) { // comp189: OLHero init 0xEE9250 on the clone (game thread), then restore ctrl+0xC38
        g_iniReq = 0;
        uintptr_t clone = g_iniClone, hero = g_iniHero, ctrl = 0, old = 0;
        if (safe_read_bytes(g_imageBase + 0x219FF58, &ctrl, 8) && ctrl > 0x10000ULL) safe_read_bytes(ctrl + 0xC38, &old, 8);
        uintptr_t camBefore = 0; safe_read_bytes(clone + 0x7DFC, &camBefore, 8);
        log_hex("[INI] call clone: ", clone); log_hex("[INI] clone+7DFC before: ", camBefore);
        typedef int (__fastcall *fn_ini)(void*);
        int r = ((fn_ini)(g_imageBase + 0xEE9250))((void*)clone);
        log_hex("[INI] ret: ", (uintptr_t)r);
        { uintptr_t cur = 0, camA = 0; if (ctrl) safe_read_bytes(ctrl + 0xC38, &cur, 8); safe_read_bytes(clone + 0x7DFC, &camA, 8);
          log_hex("[INI] ctrl+C38 after call: ", cur); log_hex("[INI] clone+7DFC after: ", camA);
          if (ctrl && cur != old && old > 0x10000ULL) { int w = safe_write_bytes(ctrl + 0xC38, &old, 8); log_hex("[INI] restore ctrl+C38 (saved old) ok: ", (uintptr_t)w); }
          { uintptr_t chk = 0; if (ctrl) safe_read_bytes(ctrl + 0xC38, &chk, 8); log_hex("[INI] ctrl+C38 now: ", chk); } }
    }
    if (g_gvtReq && g_gvtI < g_gvtN && g_imageBase) { // comp186: engine register call [comp->vtable+0x290](comp) on the game thread
        uintptr_t c = g_gvtComps[g_gvtI]; uintptr_t vt = 0, fn = 0;
        if (safe_read_bytes(c, &vt, 8) && vt > 0x10000ULL && safe_read_bytes(vt + 0x290, &fn, 8) && fn > 0x10000ULL) {
            log_hex("[GVT] call i: ", (uintptr_t)g_gvtI); log_hex("[GVT] comp: ", c); log_hex("[GVT] fn: ", fn); log_hex("[GVT] fn rva: ", fn - g_imageBase);
            typedef void (__fastcall *fn_gvt)(void*);
            ((fn_gvt)fn)((void*)c);
            log_write("[GVT] done\n");
        } else log_write("[GVT] no vtable/fn\n");
        g_gvtI++; if (g_gvtI >= g_gvtN) g_gvtReq = 0;
    }
    if (g_cqI < g_cqN && g_originalProcessEvent && !g_gtPeReq) { // comp183: play the queued attach calls one per ProcessEvent
        g_gtPeObj = g_cqObj[g_cqI]; g_gtPeFunc = g_cqFn[g_cqI]; g_gtPeArg = g_cqArg[g_cqI]; g_gtPeIdx = 0; g_gtPeUseParms = 2;
        log_hex("[ATT] call idx: ", (uintptr_t)g_cqI); log_hex("[ATT] call obj: ", g_gtPeObj); log_hex("[ATT] call fn: ", g_gtPeFunc); log_hex("[ATT] call arg: ", g_gtPeArg);
        g_cqI++; g_gtPeReq = 1;
    }
    if (g_pupIsReq >= 0 && g_imageBase) { int v = g_pupIsReq; g_pupIsReq = -1; pup_is_exec(v); }
    if (g_pupLsReq && g_imageBase) { g_pupLsReq = 0; pup_ls_exec(); }
    if (g_pupSwpReq && g_imageBase) { g_pupSwpReq = 0; pup_swp_exec(); } // comp247b: target = is= selection or nearest level SkeletalMeshActor
    if ((g_pupLdReq || g_pupLcReq) && g_pupActor && g_sampHero && g_imageBase) { // comp219: compare a lit level SkeletalMeshActor with the puppet (log diff; lc=1 copies lighting fields)
        int doCopy = 0; g_pupLcReq = 0; g_pupLdReq = 0; // comp227: copy disabled for good (comp221 pointer copy crashed the game) g_pupLcReq = 0;
        names2_load_globals();
        uintptr_t la = 0, lc0 = 0, lc1 = 0, lcomm = 0; float bestD = 1.0e30f; float hl[3]; int hok = safe_read_bytes(g_sampHero + 0x88, hl, 12);
        for (unsigned int i = 0; i < g_gobjNum; i++) {
            uintptr_t o = 0, c = 0, ca = 0; unsigned int cn = 0; float l[3];
            if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &o, 8) || o < 0x10000ULL || o == g_pupActor) continue;
            if (!samp_name_guarded(o, "SkeletalMeshActor", g_gnameData, g_gnameNum)) continue;
            if (!safe_read_bytes(o + 0x58, &c, 8) || c < 0x10000ULL || !samp_name_guarded(c, "SkeletalMeshActor", g_gnameData, g_gnameNum)) continue;
            if (!safe_read_bytes(o + 0x68, &ca, 8) || !safe_read_bytes(o + 0x70, &cn, 4) || cn < 2 || cn > 16) continue;
            if (!safe_read_bytes(o + 0x88, l, 12) || !(l[0] > -1.0e6f && l[0] < 1.0e6f)) continue;
            if (hok) { float dx = l[0] - hl[0], dy = l[1] - hl[1], dz = l[2] - hl[2]; float d = dx * dx + dy * dy + dz * dz; if (d < bestD) { bestD = d; la = o; } }
        }
        log_hex("[LD] lit actor: ", la);
        if (la) { safe_read_bytes(la + 0x68, &lcomm, 8); safe_read_bytes(lcomm, &lc0, 8); safe_read_bytes(lcomm + 8, &lc1, 8); log_hex("[LD] lit comp0: ", lc0); log_hex("[LD] lit comp1: ", lc1); }
        int link = -1, hlink = -1;
        if (lc1 && lc0) { for (int off = 0; off < 0x400; off += 8) { uintptr_t v = 0; safe_read_bytes(lc1 + (uintptr_t)off, &v, 8); if (v == lc0) { link = off; log_hex("[LD] lit comp1 == comp0 ofs: ", (uintptr_t)off); break; } } }
        { uintptr_t hc = 0, ha = 0, hc0 = 0; unsigned int hn = 0; if (safe_read_bytes(g_sampHero + 0x44C, &hc, 8) && safe_read_bytes(g_sampHero + 0x68, &ha, 8) && safe_read_bytes(g_sampHero + 0x70, &hn, 4) && hn > 0) { safe_read_bytes(ha, &hc0, 8); if (hc && hc0) for (int off = 0; off < 0x400; off += 8) { uintptr_t v = 0; safe_read_bytes(hc + (uintptr_t)off, &v, 8); if (v == hc0) { hlink = off; break; } } log_hex("[LD] hero comp1 == comp0 ofs: ", (uintptr_t)(hlink + 1)); log_hex("[LD] hero actor comp0: ", hc0); } }
        int n1 = 0, n0 = 0, na = 0;
        { uintptr_t l240 = 0, p240 = 0; char n1b[56]; n1b[0] = 0;
          safe_read_bytes(lc0 + 0x240, &l240, 8); safe_read_bytes(g_pupLeOwn + 0x240, &p240, 8);
          log_hex("[LD] le+240 lit == comp1: ", (uintptr_t)(l240 == lc1)); log_hex("[LD] le+240 pup == pcomp: ", (uintptr_t)(p240 == g_pupPComp)); log_hex("[LD] le+240 lit val: ", l240); log_hex("[LD] le+240 pup val: ", p240);
          names2_load_globals();
          if (l240 > 0x10000ULL && pc_obj_name_guarded(l240, g_gnameData, g_gnameNum, n1b, 48) > 0) { int nl = 0; while (nl < 40 && n1b[nl]) nl++; log_hex_bytes("[LD] le+240 lit name: ", n1b, nl > 0 ? nl : 8); }
          n1b[0] = 0; if (p240 > 0x10000ULL && pc_obj_name_guarded(p240, g_gnameData, g_gnameNum, n1b, 48) > 0) { int nl = 0; while (nl < 40 && n1b[nl]) nl++; log_hex_bytes("[LD] le+240 pup name: ", n1b, nl > 0 ? nl : 8); }
          { uintptr_t le = g_pupLeOwn; int nf = 0; for (int off = 0; off < 0x600; off += 8) { uintptr_t v = 0; if (!safe_read_bytes(g_pupPComp + (uintptr_t)off, &v, 8)) break; if (v == le) { nf++; log_hex("[LD] pcomp==le ofs: ", (uintptr_t)off); } } log_hex("[LD] pcomp==le count: ", (uintptr_t)nf); }
          { uintptr_t le = g_pupLeOwn; int nf = 0; unsigned char b88 = 0; safe_read_bytes(le + 0x88, &b88, 1); log_hex("[LD] pup le byte+88: ", b88); for (int off = 0; off < 0x100; off += 8) { uintptr_t v = 0; if (!safe_read_bytes(lc0 + (uintptr_t)off, &v, 8)) break; if (v == lc1) { nf++; log_hex("[LD] lit le==comp1 ofs: ", (uintptr_t)off); } } log_hex("[LD] lit le==comp1 count: ", (uintptr_t)nf); }
        }
        if (lc1 && g_pupPComp) { for (int off = 0; off < 0x300; off += 8) { uintptr_t a = 0, b = 0; safe_read_bytes(lc1 + (uintptr_t)off, &a, 8); safe_read_bytes(g_pupPComp + (uintptr_t)off, &b, 8); if (a == b) continue; if (a < 0x10000ULL && b < 0x10000ULL) continue; if (n1 < 400) { n1++; char nm[56]; nm[0] = 0; names2_load_globals(); pc_obj_name_guarded(a, g_gnameData, g_gnameNum, nm, 48); log_hex("[LD] m ofs: ", (uintptr_t)off); log_hex("[LD] lit val: ", a); log_hex("[LD] pup val: ", b); { int nl = 0; while (nl < 40 && nm[nl]) nl++; if (nl > 0) log_hex_bytes("[LD] lit target: ", nm, nl); } } } }
        { uintptr_t p0 = g_pupLeOwn; if (lc0 && p0) { for (int off = 0; off < 0x300; off += 8) { uintptr_t a = 0, b = 0; safe_read_bytes(lc0 + (uintptr_t)off, &a, 8); safe_read_bytes(p0 + (uintptr_t)off, &b, 8); if (a == b) continue; if (a < 0x10000ULL && b < 0x10000ULL) continue; if (n0 < 400) { char nm[56]; nm[0] = 0; names2_load_globals(); pc_obj_name_guarded(a, g_gnameData, g_gnameNum, nm, 48); n0++; log_hex("[LD] le ofs: ", (uintptr_t)off); log_hex("[LD] lit val: ", a); log_hex("[LD] pup val: ", b); { int nl = 0; while (nl < 40 && nm[nl]) nl++; if (nl > 0) log_hex_bytes("[LD] le target: ", nm, nl); } } } } }
        if (la) { for (int off = 0; off < 0xE0; off += 8) { uintptr_t a = 0, b = 0; safe_read_bytes(la + (uintptr_t)off, &a, 8); safe_read_bytes(g_pupActor + (uintptr_t)off, &b, 8); if (a == b) continue; if (a < 0x10000ULL && b < 0x10000ULL) continue; if (na < 120) { na++; log_hex("[LD] a ofs: ", (uintptr_t)off); log_hex("[LD] lit val: ", a); log_hex("[LD] pup val: ", b); } } }
        log_hex("[LD] diff counts m/le/a: ", (uintptr_t)(n1 * 10000 + n0 * 100 + na));
        if (doCopy && lc1 && g_pupPComp) {
            int w = 0; uintptr_t v0 = g_pupLeOwn; uintptr_t dst = g_pupPComp; int loff = link >= 0 ? link : hlink;
            if (loff >= 0 && v0) { if (safe_write_bytes(dst + (uintptr_t)loff, &v0, 8)) { w++; log_hex("[LC] link ofs set to own comp0: ", (uintptr_t)loff); } }
            { uintptr_t a = 0; if (safe_read_bytes(lc1 + 0x18, &a, 8)) { if (safe_write_bytes(dst + 0x18, &a, 8)) { w++; log_hex("[LC] mesh +0x18 flags: ", a); } } }
            for (int off = 0x1F0; off < 0x268; off += 8) { uintptr_t a = 0, b = 0; safe_read_bytes(lc1 + (uintptr_t)off, &a, 8); safe_read_bytes(dst + (uintptr_t)off, &b, 8); if (a != b && a >= 0x10000ULL) { if (safe_write_bytes(dst + (uintptr_t)off, &a, 8)) { w++; log_hex("[LC] copied m ofs: ", (uintptr_t)off); log_hex("[LC] val: ", a); } } }
            if (lc0 && v0) { // comp223: copy only the light-value fields of the light env (0x108 + 0x170..0x220 float block); comp221 copied every differing field incl. pointers and crashed (rva 0x3C4A90, rcx = copied +0x230)
                for (int off = 0x170; off < 0x220; off += 8) { uintptr_t a = 0, b = 0; safe_read_bytes(lc0 + (uintptr_t)off, &a, 8); safe_read_bytes(v0 + (uintptr_t)off, &b, 8); if (a != b) { if (safe_write_bytes(v0 + (uintptr_t)off, &a, 8)) { w++; log_hex("[LC] copied le vals ofs: ", (uintptr_t)off); log_hex("[LC] val: ", a); } } }
                { uintptr_t a = 0, b = 0; safe_read_bytes(lc0 + 0x108, &a, 8); safe_read_bytes(v0 + 0x108, &b, 8); if (a != b) { if (safe_write_bytes(v0 + 0x108, &a, 8)) { w++; log_hex("[LC] copied le 0x108: ", a); } } }
            }
            log_hex("[LC] writes: ", (uintptr_t)w);
            g_pupFucReq = 1;
        }
    }
    if (0 && g_pupWpReq && g_pupActor && g_sampHero && g_imageBase) { // comp219: DISABLED for good (crashed on init vt+0x290); the probe parser no longer sets the flag
        g_pupWpReq = 0;
        uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8);
        uintptr_t hcls = 0, oa = 0; unsigned int on = 0; uintptr_t oldc = 0;
        if (hcomp) safe_read_bytes(hcomp + 0x58, &hcls, 8);
        if (safe_read_bytes(g_pupActor + 0x68, &oa, 8) && safe_read_bytes(g_pupActor + 0x70, &on, 4) && oa && on > 1) safe_read_bytes(oa + 8, &oldc, 8);
        names2_load_globals(); char cnm[56]; cnm[0] = 0; if (hcls) pc_ptr_class_name(hcomp, cnm, 56);
        { int nl = 0; while (nl < 48 && cnm[nl]) nl++; log_hex("[WP] hero class: ", hcls); log_hex_bytes("[WP] hero class name: ", cnm, nl > 0 ? nl : 8); names2_load_globals(); pc_obj_name_guarded(hcls, g_gnameData, g_gnameNum, cnm, 48); nl = 0; while (nl < 40 && cnm[nl]) nl++; log_hex_bytes("[WP] hero class own name: ", cnm, nl > 0 ? nl : 8); }
        log_hex("[WP] old comp1: ", oldc); log_hex("[WP] hero comp: ", hcomp);
        if (hcls && hcomp) {
            typedef void* (__fastcall *fn_co)(void* cls, void* outer, void* name, uintptr_t r9, void* tpl, uintptr_t g, uintptr_t a, uintptr_t b);
            uintptr_t g6 = 0; safe_read_bytes(g_imageBase + 0x2088CB8, &g6, 8);
            void* nc = ((fn_co)(g_imageBase + 0xD8B90))((void*)hcls, (void*)g_pupActor, 0, 0x100000000ULL, 0, g6, 0, 0); // comp219: RVA 0xD8B90 (the 0x1400D8B90 value in the helper note was a VA)
            uintptr_t n = (uintptr_t)nc;
            log_hex("[WP] new comp: ", n);
            if (n > 0x10000ULL) {
                uintptr_t vt = 0, f290 = 0; safe_read_bytes(n, &vt, 8); if (vt > 0x10000ULL) safe_read_bytes(vt + 0x290, &f290, 8);
                log_hex("[WP] new vtable: ", vt); log_hex("[WP] new vt+290 rva: ", f290 ? f290 - g_imageBase : 0);
                uintptr_t v278 = 0, v288 = 0; safe_read_bytes(hcomp + 0x278, &v278, 8); safe_read_bytes(hcomp + 0x288, &v288, 8);
                int w1 = v278 ? safe_write_bytes(n + 0x278, &v278, 8) : 0; int w2 = v288 ? safe_write_bytes(n + 0x288, &v288, 8) : 0;
                log_hex("[WP] mesh write: ", (uintptr_t)w1); log_hex("[WP] animtree write: ", (uintptr_t)w2);
                if (f290 > 0x10000ULL) { typedef void (__fastcall *fn_i)(void*); ((fn_i)f290)(nc); log_write("[WP] init vt+290 called\n"); }
                if (oa && on > 1) { int w3 = safe_write_bytes(oa + 8, &n, 8); log_hex("[WP] swapped comp1 ok: ", (uintptr_t)w3); }
                g_pupPComp = n; g_pupAnimInited = 0;
                g_pupFucActor = g_pupActor; g_pupFucReq = 1;
            }
        }
    }
    if (g_pupLe3Req && g_pupLeOwn && !g_gtPeReq) { // comp217: init the puppet's DynamicLightEnvironmentComponent on the game thread
        g_pupLe3Req = 0;
        uintptr_t vt0 = 0, f0 = 0; safe_read_bytes(g_pupLeOwn, &vt0, 8); if (vt0 > 0x10000ULL) safe_read_bytes(vt0 + 0x290, &f0, 8);
        log_hex("[LE] comp0 vt+290 fn: ", f0);
        if (f0 > 0x10000ULL) { typedef void (__fastcall *fn_i)(void*); ((fn_i)f0)((void*)g_pupLeOwn); log_write("[LE] comp0 init called\n"); }
        { unsigned char b88 = 0; safe_read_bytes(g_pupLeOwn + 0x88, &b88, 1); log_hex("[LE] comp0 byte+88 after: ", b88); }
        g_pupFucReq = 1;
    }
    if (g_pupLuCont && g_pupLeOwn && g_imageBase) { static unsigned long luAt = 0; unsigned long luNow = GetTickCount(); if (luAt == 0 || luNow - luAt >= 33) { luAt = luNow; typedef void (__fastcall *fn_u)(void*); ((fn_u)(g_imageBase + 0x1AC440))((void*)g_pupLeOwn); static int luN = 0; if (luN < 3) { luN++; uintptr_t v240 = 0, v170 = 0, v178 = 0; safe_read_bytes(g_pupLeOwn + 0x240, &v240, 8); safe_read_bytes(g_pupLeOwn + 0x170, &v170, 8); safe_read_bytes(g_pupLeOwn + 0x178, &v178, 8); log_hex("[LU] cont 240: ", v240); log_hex("[LU] cont 170: ", v170); log_hex("[LU] cont 178: ", v178); } } }
    if (g_pupLuReq && g_pupLeOwn && g_imageBase) { g_pupLuReq = 0; pup_lu_exec(); }
    if (g_pupLvReq && g_pupLeOwn && g_imageBase) { g_pupLvReq = 0; pup_lv_exec(); }
    if (g_pupLwReq && g_pupLeOwn && g_imageBase) { g_pupLwReq = 0; pup_lw_exec(); }
    if (g_pupLhReq && g_pupLeOwn && g_imageBase) { g_pupLhReq = 0; pup_lh_exec(); }
    if (g_pupLhcReq && g_pupLeOwn && g_imageBase) { g_pupLhcReq = 0; pup_lhc_exec(); }
    if (g_pupLwaReq && g_pupLeOwn && g_imageBase) { g_pupLwaReq = 0; pup_lwa_exec(); }
    if (g_pupLwmReq && g_pupLeOwn && g_imageBase) { g_pupLwmReq = 0; pup_lwm_exec(); }
    if (g_pupLwlReq && g_pupLeOwn && g_imageBase) { int m = g_pupLwlReq; g_pupLwlReq = 0; pup_lwl_exec(m); }
    if (g_pupAnimOn && !g_pupPComp && g_pupSwapComp) { static unsigned long swAt = 0; unsigned long swNow = GetTickCount(); if (swAt == 0 || swNow - swAt >= 33) { swAt = swNow; g_pupAnimReq = 1; } } // comp246b: swap-only runs never reach the network-thread anim request (it needs g_pupActor)
    if (g_pupAnimOn && (g_pupPComp || g_pupSwapComp) && g_imageBase) { // comp215: puppet anim tree init + tick on the game thread (comp245: or the swap test comp)
        { // comp233: hero comp differs from the one the puppet mesh was copied from (client level take-over): refresh mesh refs and re-init the anim tree (needed also when anim starts AFTER the take-over)
          uintptr_t hc0 = 0;
          if (g_sampHero) safe_read_bytes(g_sampHero + 0x44C, &hc0, 8);
          if (hc0 && hc0 != g_pupMeshHc && g_pupPComp) { pup_refresh_exec(hc0); } // comp235: mesh setter 0x7396E0 + tree reset (was: direct +0x278 copy, left 75-bone arrays)
        }
        if (!g_pupAnimInited && g_pupPComp) {
            g_pupAnimInited = 1;
            typedef void (__fastcall *fn_ai)(void*);
            uintptr_t pre290 = 0, hcI = 0, hInstI = 0;
            safe_read_bytes(g_pupPComp + 0x290, &pre290, 8);
            if (g_sampHero) safe_read_bytes(g_sampHero + 0x44C, &hcI, 8);
            if (hcI) safe_read_bytes(hcI + 0x290, &hInstI, 8);
            if (pre290 && pre290 != hInstI) g_pupOwnInst = pre290; // comp328: own tree already present (not the hero's)
            ((fn_ai)(g_imageBase + 0x7281B0))((void*)g_pupPComp);
            uintptr_t a290 = 0, a318 = 0, a328 = 0; unsigned int n320 = 0, n330 = 0; unsigned char f88 = 0;
            safe_read_bytes(g_pupPComp + 0x290, &a290, 8);
            if (a290 && a290 != hInstI) g_pupOwnInst = a290; // comp328: a fresh own tree (only when it is not the hero's tree); comp255
            safe_read_bytes(g_pupPComp + 0x318, &a318, 8); safe_read_bytes(g_pupPComp + 0x328, &a328, 8); // comp328: was on the comment line (never ran)
            safe_read_bytes(g_pupPComp + 0x320, &n320, 4); safe_read_bytes(g_pupPComp + 0x330, &n330, 4); safe_read_bytes(g_pupPComp + 0x88, &f88, 1);
            log_hex("[ANI] init 7281B0 done, +290 inst: ", a290); log_hex("[ANI] own inst: ", g_pupOwnInst); log_hex("[ANI] hero inst: ", hInstI); log_hex("[ANI] +318 ptr: ", a318); log_hex("[ANI] +320 count: ", n320); log_hex("[ANI] +328 ptr: ", a328); log_hex("[ANI] +330 count: ", n330); log_hex("[ANI] byte+88: ", f88);
        }
        if (g_pupTreeDump > 0) { static unsigned long ptAt = 0; unsigned long ptNow = GetTickCount(); if (ptAt == 0 || ptNow - ptAt >= 400) { ptAt = ptNow; int sq = g_pupTreeDump; g_pupTreeDump--; pup_tree_dump(sq); } } // comp255
        if (g_pupAnimReq) {
            g_pupAnimReq = 0;
            { uintptr_t hcap = 0; if (g_sampHero) safe_read_bytes(g_sampHero + 0x44C, &hcap, 8); if (g_pupAnimMode == 10) pup_pose_cap(hcap); } // comp260: pose frame capture (anim=10 only; comp267 library capture runs in the ProcessEvent hook)
            typedef void (__fastcall *fn_ai)(void*);
            if (g_pupAnimMode == 3) { // comp217: pose copy from the hero comp (+0x318/+0x328 arrays, count +0x320/+0x330), then render update 0x7288E0
                uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8);
                unsigned int hn = 0, pn = 0; uintptr_t hs = 0, ps = 0, hs2 = 0, ps2 = 0;
                if (hcomp && safe_read_bytes(hcomp + 0x318, &hs, 8) && safe_read_bytes(hcomp + 0x320, &hn, 4) && safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && hs && ps && hn == pn && hn > 0 && hn < 512) {
                    memcpy((void*)ps, (void*)hs, (size_t)hn * 32);
                    if (safe_read_bytes(hcomp + 0x328, &hs2, 8) && safe_read_bytes(g_pupPComp + 0x328, &ps2, 8) && hs2 && ps2) memcpy((void*)ps2, (void*)hs2, (size_t)hn * 32);
                    ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
                    g_pupAnimTicks++;
                    if (g_pupAnimTicks <= 3 || (g_pupAnimTicks % 100) == 0) { int eq = 0; if (safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && ps) eq = memcmp((void*)ps, (void*)hs, 16) == 0; log_hex("[PC] bones: ", hn); log_hex("[PC] match: ", (uintptr_t)eq); log_hex("[PC] ticks: ", (uintptr_t)g_pupAnimTicks); }
                } else { if (g_pupAnimTicks < 3) { log_hex("[PC] no copy hn: ", hn); log_hex("[PC] pn: ", pn); } g_pupAnimTicks++; }
            }
            else if (g_pupAnimMode == 4 || g_pupAnimMode == 5) { // comp224: copy the hero bone arrays into the puppet's own arrays every frame; checksums after copy, after tick, after render
                typedef void (__fastcall *fn_at)(void*, float, int);
                uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8);
                uintptr_t hs = 0, ps = 0, hs2 = 0, ps2 = 0; unsigned int hn = 0, pn = 0; int okc = 0;
                if (hcomp && safe_read_bytes(hcomp + 0x318, &hs, 8) && safe_read_bytes(hcomp + 0x320, &hn, 4) && safe_read_bytes(g_pupPComp + 0x318, &ps, 8) && safe_read_bytes(g_pupPComp + 0x320, &pn, 4) && hs && ps && hn == pn && hn > 0 && hn < 512
                    && safe_read_bytes(hcomp + 0x328, &hs2, 8) && safe_read_bytes(g_pupPComp + 0x328, &ps2, 8) && hs2 && ps2) okc = 1;
                if (g_pupAnimMode == 5) { ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1); } // mode 5: tick first
            if (g_pupAnimMode == 4 || g_pupAnimMode == 5) { /* keep */ }
                if (okc) { memcpy((void*)ps, (void*)hs, (size_t)hn * 32); memcpy((void*)ps2, (void*)hs2, (size_t)hn * 32); }
                unsigned int sH1 = okc ? pd_arr_sum(hs, hn) : 0, sA1 = okc ? pd_arr_sum(ps, pn) : 0, sB1 = 0, sC1 = 0, sH2 = okc ? pd_arr_sum(hs2, hn) : 0, sA2 = 0, sB2 = 0, sC2 = 0;
                if (okc) sA2 = pd_arr_sum(ps2, pn);
                if (g_pupAnimMode == 4) { ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1); } // mode 4: tick after the copy
                if (okc) { sB1 = pd_arr_sum(ps, pn); sB2 = pd_arr_sum(ps2, pn); }
                ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp);
                if (okc) { sC1 = pd_arr_sum(ps, pn); sC2 = pd_arr_sum(ps2, pn); }
                g_pupAnimTicks++;
                if (g_pupAnimTicks <= 6 || (g_pupAnimTicks % 100) == 0) {
                    log_hex("[PC] mode: ", (uintptr_t)g_pupAnimMode); log_hex("[PC] okc: ", (uintptr_t)okc); log_hex("[PC] bones: ", hn);
                    log_hex("[PC] a318 hero: ", sH1); log_hex("[PC] a318 copy: ", sA1); log_hex("[PC] a318 tick: ", sB1); log_hex("[PC] a318 render: ", sC1);
                    log_hex("[PC] a328 hero: ", sH2); log_hex("[PC] a328 copy: ", sA2); log_hex("[PC] a328 tick: ", sB2); log_hex("[PC] a328 render: ", sC2);
                    log_hex("[PC] ticks: ", (uintptr_t)g_pupAnimTicks);
                }
            }
            else if (g_pupAnimMode == 6) { uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8); pup_mode6_exec(hcomp); }
            else if (g_pupAnimMode == 7) { uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8); pup_mode7_exec(hcomp); }
            else if (g_pupAnimMode == 8) { uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8); pup_mode8_exec(hcomp); }
            else if (g_pupAnimMode == 9) { uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8); if (g_pupPComp) pup_mode9_exec(hcomp); if (g_pupSwapComp) pup_swap_step(hcomp); }
            else if (g_pupAnimMode == 10) { uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8); if (g_pupPComp) pup_mode10_exec(hcomp); if (g_pupSwapComp) pup_swap_step(hcomp); }
            else if (g_pupAnimMode == 11) { uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8); if (g_pupPComp) pup_mode11_exec(hcomp); if (g_pupSwapComp) pup_swap_step(hcomp); }
            else if (g_pupAnimMode == 2) { ((fn_ai)(g_imageBase + 0x741CB0))((void*)g_pupPComp); }
            else { typedef void (__fastcall *fn_at)(void*, float, int); ((fn_at)(g_imageBase + 0x735730))((void*)g_pupPComp, 0.033f, 1); ((fn_ai)(g_imageBase + 0x7288E0))((void*)g_pupPComp); }
            g_pupAnimTicks++;
            if (g_pupAnimTicks <= 3 || (g_pupAnimTicks % 100) == 0) log_hex("[ANI] ticks: ", (uintptr_t)g_pupAnimTicks);
        }
    }
    if (g_pupHideReq >= 0 && !g_gtPeReq && g_pupHideFn && g_pupFucActor) { // comp213: SetHidden(0/1) on the puppet, one per ProcessEvent
        int h = g_pupHideReq; g_pupHideReq = -1;
        g_gtPeObj = g_pupFucActor; g_gtPeFunc = g_pupHideFn; g_gtPeArg = (uintptr_t)h; g_gtPeIdx = 0; g_gtPeUseParms = 2; g_gtPeReq = 1;
    }
    if (g_pupFucReq && !g_gtPeReq && g_pupFucFn && g_pupFucActor) { // comp213: ForceUpdateComponents(bTransformOnly=1) on the puppet
        g_pupFucReq = 0;
        g_gtPeObj = g_pupFucActor; g_gtPeFunc = g_pupFucFn; g_gtPeIdx = 0; g_gtPeUseParms = 3; g_gtPeReq = 1;
    }
    if (g_gtPeReq && g_originalProcessEvent) {
        g_gtPeReq = 0;
        static unsigned char parms[160]; memset(parms, 0, sizeof(parms));
        if (g_gtPeUseParms == 2) { uintptr_t a0 = g_gtPeArg; memcpy(parms, &a0, 8); }
        else if (g_gtPeUseParms == 3) { int one = 1; memcpy(parms + 4, &one, 4); } // comp213: ForceUpdateComponents(bTransformOnly=1); zeroed parms crash (BioShock notes)
        else if (g_gtPeUseParms) memcpy(parms, g_peParms[(g_gtPeIdx > 0 ? g_gtPeIdx - 1 : 0) & 15], 96);
        unsigned char res[16]; memset(res, 0, sizeof(res));
        log_hex("[PE] replay obj: ", g_gtPeObj); log_hex("[PE] replay func: ", g_gtPeFunc);
        log_hex("[PE] use parms: ", (uintptr_t)g_gtPeUseParms);
        log_hex_bytes("[PE] parms: ", parms, 64);
        g_originalProcessEvent((void*)g_gtPeObj, (void*)g_gtPeFunc, parms, res);
        log_hex_bytes("[PE] res: ", res, 16);
        log_write("[PE] replay done\n");
        if (g_evModuleOn) coop_events_replay_done(); // comp325: log-only world-result sum for the last kind 2/3 event resolved
    }
    if (g_gtSpawnReq && g_imageBase) {
        g_gtSpawnReq = 0;
        typedef void* (__fastcall *fn_spawn2)(void* w, void* c, void* r8, void* l, void* r, uintptr_t a, uintptr_t b, uintptr_t c2, uintptr_t d, uintptr_t e, uintptr_t f);
        fn_spawn2 f = (fn_spawn2)(g_imageBase + 0x569510);
        // arg7 ([rsp+38] at call) = bNoCollisionFail: 1 skips the collision test at the spawn spot.
        // comp153: arg7/arg8/arg9 and arg10 can be overridden with probe commands sa7= sa8= sa9= s11c=.
        unsigned long spnT0 = GetTickCount();
        log_hex("[GT] spawn req tick: ", (uintptr_t)spnT0);
        // comp214: the SkeletalMeshActor CDO has bStatic/bNoDelete (0xF0 bits 0/2) -> SpawnActor rejects it ("class %s has bStatic or bNoDelete")
        uintptr_t pupCdo = 0; unsigned int pupF0 = 0;
        if (g_pupMeshCopyReq) {
            typedef void* (__fastcall *fn_cdo)(void* cls, int);
            pupCdo = (uintptr_t)((fn_cdo)(g_imageBase + 0x56020))((void*)g_gtSpawnCls, 0);
            if (pupCdo > 0x10000ULL && safe_read_bytes(pupCdo + 0xF0, &pupF0, 4)) {
                log_hex("[GT] CDO: ", pupCdo); log_hex("[GT] CDO F0 before: ", pupF0);
                if (pupF0 & 5u) { unsigned int nf = pupF0 & ~5u; safe_write_bytes(pupCdo + 0xF0, &nf, 4); }
            }
        }
        uintptr_t tplA = g_gtSpawnTpl; unsigned int tplF0 = 0; int tplClr = 0; // comp243: template actor must not look bStatic/bNoDelete to SpawnActor
        if (pupCdo > 0x10000ULL && tplA > 0x10000ULL && safe_read_bytes(tplA + 0xF0, &tplF0, 4)) {
            log_hex("[TPL] spawn template: ", tplA); log_hex("[TPL] template F0: ", tplF0);
            if (tplF0 & 5u) { unsigned int nf = tplF0 & ~5u; if (safe_write_bytes(tplA + 0xF0, &nf, 4)) tplClr = 1; }
        }
        void* actor = f((void*)g_gtSpawnWorld, (void*)g_gtSpawnCls, 0, g_gtSpawnLoc, g_gtSpawnRot, g_gtSpawnTpl, (uintptr_t)g_spnA7, (uintptr_t)g_spnA8, (uintptr_t)g_spnA9, g_gtSpawnInst11C, 0);
        if (tplClr) safe_write_bytes(tplA + 0xF0, &tplF0, 4);
        g_gtSpawnTpl = 0;
        if (pupCdo > 0x10000ULL && (pupF0 & 5u)) { safe_write_bytes(pupCdo + 0xF0, &pupF0, 4); log_hex("[GT] CDO F0 restored: ", pupF0); }
        log_hex("[GT] spawn call ms: ", (uintptr_t)(GetTickCount() - spnT0));
        g_vehSpawnActor = (uintptr_t)actor;
        log_hex("[GT] spawn actor: ", (uintptr_t)actor);
        if (actor && (uintptr_t)actor >= 0x10000ULL) {
            g_gtSpawnActor = (uintptr_t)actor;
            char nb2[56]; nb2[0] = 0;
            if (g_gnameData && g_gnameNum > 1000 && pc_obj_name_guarded((uintptr_t)actor, g_gnameData, g_gnameNum, nb2, 56) > 0) { log_write("[GT] name: "); log_write(nb2); log_write("\n"); }
            { uintptr_t cp2 = 0; char cb2[56]; cb2[0] = 0;
              if (g_gnameData && g_gnameNum > 1000 && safe_read_bytes((uintptr_t)actor + 0x58, &cp2, 8) && pc_obj_name_guarded(cp2, g_gnameData, g_gnameNum, cb2, 56) > 0) { log_write("[GT] class: "); log_write(cb2); log_write("\n"); } }
            { float l3[3]; if (safe_read_bytes((uintptr_t)actor + 0x88, l3, 12)) { log_hex("[GT] loc x*100: ", (uintptr_t)(long)(l3[0] * 100.0f)); log_hex("[GT] loc y*100: ", (uintptr_t)(long)(l3[1] * 100.0f)); log_hex("[GT] loc z*100: ", (uintptr_t)(long)(l3[2] * 100.0f)); } }
            { unsigned int on = 0; uintptr_t oa = 0; if (safe_read_bytes((uintptr_t)actor + 0x68, &oa, 8) && safe_read_bytes((uintptr_t)actor + 0x70, &on, 4)) { log_hex("[GT] comps ptr: ", oa); log_hex("[GT] comps count: ", on); } }
            unsigned int f0 = 0, f4 = 0;
            if (safe_read_bytes((uintptr_t)actor + 0xF0, &f0, 4)) log_hex("[GT] flags F0: ", f0);
            if (safe_read_bytes((uintptr_t)actor + 0xF4, &f4, 4)) log_hex("[GT] flags F4: ", f4);
            if (g_pupMeshCopyReq) { // comp213: give the puppet the hero's SkeletalMesh + AnimTree + PhysicsAsset, then show + update it
                g_pupMeshCopyReq = 0;
                names2_load_globals();
                uintptr_t hcomp = 0; safe_read_bytes(g_sampHero + 0x44C, &hcomp, 8);
                g_pupMeshHc = hcomp;
                log_hex("[PUP] hero comp: ", hcomp);
                uintptr_t pcomp = 0, pcompB = 0, pcomp0 = 0, oa = 0; unsigned int on = 0;
                if (safe_read_bytes((uintptr_t)actor + 0x68, &oa, 8) && safe_read_bytes((uintptr_t)actor + 0x70, &on, 4) && on > 0 && on < 64) {
                    for (unsigned int ci = 0; ci < on; ci++) {
                        uintptr_t c = 0; char cn[56]; cn[0] = 0;
                        if (!safe_read_bytes(oa + 8 * (uintptr_t)ci, &c, 8) || c < 0x10000ULL) continue;
                        pc_ptr_class_name(c, cn, 56);
                        log_hex("[PUP] comp idx: ", (uintptr_t)ci); log_hex("[PUP] comp ptr: ", c);
                        { int nl = 0; while (nl < 48 && cn[nl]) nl++; log_hex_bytes("[PUP] comp name: ", cn, nl > 0 ? nl : 8); } // comp215: names as hex (log_write of names prints empty)
                        if (str_eq(cn, "SkeletalMeshComponent")) pcomp = c;
                        if (ci == 0) pcomp0 = c;
                        if (ci == 1) pcompB = c;
                    }
                }
                if (!pcomp) pcomp = pcompB; // comp215 fallback: comps[1] is the mesh on a stock SkeletalMeshActor
                if (pcomp && pcomp == hcomp) { log_hex("[PUP] reject comp: own hero comp: ", pcomp); pcomp = 0; } // comp328: target must never be the own hero comp
                if (pcomp && !pup_comp_in_actor((uintptr_t)actor, pcomp)) { log_hex("[PUP] reject comp: not in puppet actor: ", pcomp); pcomp = 0; }
                g_pupPComp = pcomp; g_pupOwnInst = 0; g_pupAnimInited = 0; // comp328: new target -> capture its own tree at init
                log_hex("[PUP] target comp: ", pcomp); log_hex("[PUP] target actor: ", (uintptr_t)actor);
                log_hex("[PUP] target is own hero: ", (uintptr_t)(pcomp && (pcomp == hcomp || (uintptr_t)actor == g_sampHero || (uintptr_t)actor == pup_ctrl_pawn())));
                log_hex("[PUP] target is puppet: ", (uintptr_t)(pcomp != 0 && (uintptr_t)actor != g_sampHero && (uintptr_t)actor != pup_ctrl_pawn()));
                if (g_pupTplOn == 1 && hcomp && pcomp) { // comp243: a template-spawned comp carries the template mesh's bone arrays: use the engine mesh setter 0x7396E0(comp, heroMesh, 1) to rebuild them for the hero mesh. tpl=2: keep the template mesh (control test)
                    uintptr_t hm = 0; if (safe_read_bytes(hcomp + 0x278, &hm, 8) && hm) { typedef void (__fastcall *fn_ms)(void*, void*, int); ((fn_ms)(g_imageBase + 0x7396E0))((void*)pcomp, (void*)hm, 1); log_hex("[TPL] mesh setter called, hero mesh: ", hm); }
                }
                if (hcomp && pcomp && g_pupTplOn != 2) {
                    for (int k = 0; k < 3; k++) {
                        int off = 0x278 + 8 * k; uintptr_t v = 0, oldv = 0; char vc[56]; vc[0] = 0;
                        if (!safe_read_bytes(hcomp + (uintptr_t)off, &v, 8)) continue;
                        safe_read_bytes(pcomp + (uintptr_t)off, &oldv, 8);
                        if (v) pc_ptr_class_name(v, vc, 56);
                        int w = v ? safe_write_bytes(pcomp + (uintptr_t)off, &v, 8) : 0;
                        log_hex("[PUP] mesh ofs: ", (uintptr_t)off); log_hex("[PUP] hero val: ", v); log_write("[PUP] val class: "); log_write(vc); log_write("\n");
                        log_hex("[PUP] old val: ", oldv); log_hex("[PUP] write ok: ", (uintptr_t)w);
                    }
                } else { log_hex("[PUP] no mesh comp pcomp: ", pcomp); }
                g_pupLeOwn = pcomp0; // comp215: puppet's own comp[0] (DynamicLightEnvironmentComponent)
                if (pcomp0) { unsigned char b88 = 0; uintptr_t vt0 = 0, f290 = 0; safe_read_bytes(pcomp0 + 0x88, &b88, 1); safe_read_bytes(pcomp0, &vt0, 8); if (vt0 > 0x10000ULL) safe_read_bytes(vt0 + 0x290, &f290, 8); log_hex("[LE] comp0 byte+88: ", b88); log_hex("[LE] comp0 vt+290 rva: ", f290 ? f290 - g_imageBase : 0); }
                if (hcomp && pcomp) { // comp215: hero comp fields whose target object the puppet comp lacks (find the LightEnvironment link)
                    int nle = 0;
                    for (int off = 0; off < 0x600; off += 8) {
                        uintptr_t hv = 0, pv = 0; char nm[56]; nm[0] = 0;
                        if (!safe_read_bytes(hcomp + (uintptr_t)off, &hv, 8) || !safe_read_bytes(pcomp + (uintptr_t)off, &pv, 8)) continue;
                        if (!hv || pv == hv || hv < 0x10000ULL) continue;
                        names2_load_globals();
                        if (pc_obj_name_guarded(hv, g_gnameData, g_gnameNum, nm, 56) <= 0) continue;
                        int isLe = 0; { for (int q = 0; nm[q]; q++) { if (nm[q] == 'L' && nm[q + 1] == 'i' && nm[q + 2] == 'g' && nm[q + 3] == 'h') isLe = 1; if (nm[q] == 'E' && nm[q + 1] == 'n' && nm[q + 2] == 'v') isLe = 1; } }
                        if (isLe && g_pupLeOff < 0) { g_pupLeOff = off; g_pupLeHero = hv; log_hex("[LE] lightenv field ofs: ", (uintptr_t)off); log_hex("[LE] lightenv hero val: ", hv); }
                        if (isLe || nle < 24) { if (!isLe) nle++; log_hex("[LE] hero-only ofs: ", (uintptr_t)off); log_hex("[LE] hero val: ", hv); log_hex("[LE] puppet val: ", pv); { int nl = 0; while (nl < 48 && nm[nl]) nl++; log_hex_bytes("[LE] target name: ", nm, nl > 0 ? nl : 8); } }
                    }
                    log_hex("[LE] scan done, field ofs: ", (uintptr_t)g_pupLeOff);
                }
                g_pupHideFn = pc_find_ufn("SetHidden", "Actor"); g_pupFucFn = pc_find_ufn("ForceUpdateComponents", "Actor");
                log_hex("[PUP] SetHidden fn: ", g_pupHideFn); log_hex("[PUP] ForceUpdateComponents fn: ", g_pupFucFn);
                g_pupFucActor = (uintptr_t)actor; g_pupHideReq = 0; g_pupFucReq = 1;
            }
            if (g_cmpAll || g_cp1N) { pc_cmp_actor((uintptr_t)actor); } // comp153/156: fields/components that are null on the new actor but set on the live hero (cmpall=1 keeps it on)
            if (g_cmpCopyMiss && g_sampHero) { // comp155: copy hero-only fields (zero on the new actor) from the live hero
                int copied = 0, logged = 0;
                for (int off = 0; off < 0x8000; off += 8) {
                    uintptr_t a = 0, b = 0;
                    if (!safe_read_bytes(g_sampHero + off, &a, 8) || !safe_read_bytes((uintptr_t)actor + off, &b, 8)) break;
                    if (a && !b && safe_write_bytes((uintptr_t)actor + off, &a, 8)) {
                        copied++;
                        if (logged < 48) { logged++; log_hex("[CP] copied ofs: ", (uintptr_t)off); log_hex("[CP] val: ", a); }
                    }
                }
                log_hex("[CP] fields copied: ", (uintptr_t)copied);
            }
            if ((g_meshScan || g_cpMs) && g_sampHero) { pc_mesh_scan((uintptr_t)actor); }
            if (g_cp1N && g_sampHero) { // comp156: targeted copy (8 bytes each) from the live hero
                for (int i = 0; i < g_cp1N; i++) {
                    int off = g_cp1[i]; uintptr_t a = 0;
                    if (safe_read_bytes(g_sampHero + (uintptr_t)off, &a, 8)) {
                        int ok = safe_write_bytes((uintptr_t)actor + (uintptr_t)off, &a, 8);
                        names2_load_globals(); char cnc[56]; pc_ptr_class_name(a, cnc, 56);
                        log_hex("[CP1] ofs: ", (uintptr_t)off); log_hex("[CP1] hero val: ", a); log_hex("[CP1] write ok: ", (uintptr_t)ok); log_write("[CP1] val class: "); log_write(cnc); log_write("\n");
                    }
                }
            }
            if (g_muteCl) { g_muteActor = (uintptr_t)actor; g_muteCount = 0; log_hex("[MUTE] actor: ", g_muteActor); }
        }
    }
    if (g_probeStartTick != 0) hot_record(pObject, pFunction);
    if (g_processEventCount < 200) probe_remember(pObject, pFunction);
    if ((g_processEventCount & 0x3FF) == 0) {
        static int msInit = 0; static unsigned long msAt = 0;
        if (!msInit) {
            msInit = 1;
            char buf[32];
            DWORD n = GetEnvironmentVariableA("OL2COOP_PROBE_MS", buf, 31);
            if (n > 0 && n < 31) {
                buf[n] = 0; unsigned long v = 0;
                for (DWORD i = 0; i < n; i++) { if (buf[i] >= '0' && buf[i] <= '9') v = v * 10 + (unsigned long)(buf[i] - '0'); else break; }
                msAt = v;
            }
            g_probeStartTick = GetTickCount();
            if (g_probeStartTick == 0) g_probeStartTick = 1;
            if (msAt == 0) msAt = 0xFFFFFFFFUL; // disabled unless env set
        }
        if (g_probeStartTick != 1 && msAt != 0xFFFFFFFFUL && (GetTickCount() - g_probeStartTick) >= msAt) {
            msAt = 0xFFFFFFFFUL;
            CreateThread(NULL, 0, probe_thread, (LPVOID)12, 0, NULL);
        }
    }
    if (g_processEventCount == 1) {
        log_write("[HOOK] *** FIRST ProcessEvent call intercepted successfully! ***");
        log_hex("[HOOK] Target Object: ", (uintptr_t)pObject);
        log_hex("[HOOK] Target Function: ", (uintptr_t)pFunction);
        log_hex_bytes("[HOOK] Object header (first 32 bytes): ", pObject, 32);
        log_hex_bytes("[HOOK] Function header (first 32 bytes): ", pFunction, 32);
    } else if (g_processEventCount == 100 || g_processEventCount == 1000 || (g_processEventCount % 10000) == 0) {
        log_hex("[HOOK] ProcessEvent tick count: ", g_processEventCount);
    }

    static unsigned long probeAt = 0;
    static int probeInit = 0;
    if (!probeInit) {
        probeInit = 1;
        char buf[32];
        DWORD n = GetEnvironmentVariableA("OL2COOP_PROBE_AT", buf, 31);
        if (n > 0 && n < 31) {
            buf[n] = 0;
            unsigned long v = 0;
            for (DWORD i = 0; i < n; i++) {
                if (buf[i] >= '0' && buf[i] <= '9') v = v * 10 + (unsigned long)(buf[i] - '0');
                else break;
            }
            probeAt = v;
        }
    }
    if (probeAt && g_processEventCount == probeAt && g_knownObjectCount > 0) {
        CreateThread(NULL, 0, probe_thread, NULL, 0, NULL);
    }

    if (g_originalProcessEvent) {
        g_originalProcessEvent(pObject, pFunction, pParms, pResult);
    }
}

// Function to install hook at target RVA 0x76FB0
static void InstallProcessEventHook(HMODULE hExe)
{
    g_hExe = hExe;
    g_imageBase = (uintptr_t)hExe;
    if (g_vanilla) return;
    if (!(g_hooks & 1)) return;
    {
        // SizeOfImage from the PE optional header.
        DWORD peOff = *(DWORD*)((BYTE*)hExe + 0x3C);
        DWORD optSize = *(WORD*)((BYTE*)hExe + peOff + 20);
        DWORD sizeOfImage = *(DWORD*)((BYTE*)hExe + peOff + 24 + 56);
        (void)optSize;
        g_imageEnd = g_imageBase + sizeOfImage;
    }
    BYTE* target = (BYTE*)hExe + PROCESS_EVENT_RVA;
    log_hex("[HOOK] Target function address: ", (uintptr_t)target);

    // Verify prologue bytes: 40 55 41 54 41 55 (push rbp; push r12; push r13)
    if (target[0] != 0x40 || target[1] != 0x55 || target[2] != 0x41 || target[3] != 0x54 ||
        target[4] != 0x41 || target[5] != 0x55) {
        log_write("[HOOK ERROR] Target prologue bytes mismatch! Refusing to hook.");
        return;
    }
    log_write("[HOOK] Prologue bytes verified: 40 55 41 54 41 55 (UE3 ProcessEvent at RVA 0x76FB0).");

    // Allocate trampoline buffer (64-bit absolute jmp with FF 25 [rip+0]).
    g_trampoline = (BYTE*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!g_trampoline) {
        log_write("[HOOK ERROR] VirtualAlloc for trampoline failed.");
        return;
    }

    // Target overwritten instructions at 0x76FB0 (whole instructions, 22 bytes):
    // 40 55                push rbp (2)
    // 41 54                push r12 (2)
    // 41 55                push r13 (2)
    // 41 56                push r14 (2)
    // 41 57                push r15 (2)
    // 48 81 EC C0 00 00 00 sub rsp, 0C0h (7)
    // 48 8D 6C 24 30       lea rbp, [rsp+30h] (5)
    // Total stolen: 22 bytes, resumes at target + 22 (0x76FC6).
    const int stolen = 22;
    for (int i = 0; i < stolen; i++) {
        g_trampoline[i] = target[i];
    }
    uintptr_t resumeAddr = (uintptr_t)(target + stolen);
    g_trampoline[stolen] = 0xFF; // jmp [rip+0]
    g_trampoline[stolen + 1] = 0x25;
    g_trampoline[stolen + 2] = 0x00;
    g_trampoline[stolen + 3] = 0x00;
    g_trampoline[stolen + 4] = 0x00;
    g_trampoline[stolen + 5] = 0x00;
    *(uintptr_t*)(&g_trampoline[stolen + 6]) = resumeAddr;

    g_originalProcessEvent = (fn_ProcessEvent)g_trampoline;

    // Patch target with 14-byte jump to Hook_ProcessEvent, NOP the rest.
    DWORD oldProtect = 0;
    if (VirtualProtect(target, stolen, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        target[0] = 0xFF; // jmp [rip+0]
        target[1] = 0x25;
        target[2] = 0x00;
        target[3] = 0x00;
        target[4] = 0x00;
        target[5] = 0x00;
        *(uintptr_t*)(&target[6]) = (uintptr_t)&Hook_ProcessEvent;
        for (int i = 14; i < stolen; i++) target[i] = 0x90;

        VirtualProtect(target, stolen, oldProtect, &oldProtect);
        log_write("[HOOK SUCCESS] ProcessEvent hooked at RVA 0x76FB0 with 14-byte 64-bit absolute jump!");
    } else {
        log_write("[HOOK ERROR] VirtualProtect on target failed.");
    }
}

static void InstallKeyStateHook(HMODULE hExe);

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
    InstallKeyStateHook(hExe);
    if (g_vanilla) log_write("[VANILLA] hooks bypassed (comp139: no PE hook, no IAT hooks, no DI patch)");
    return 0;
}

// ================= In-process DirectInput input injection (test bot channel) =================
// The game reads keyboard/mouse through DirectInput8. Tests drive menus and movement by
// writing a small control file next to this DLL: <instance>\Binaries\Win64\ol2_input.txt
//   keys=1C,11     DIK scan codes held down (1C=Enter, 11=W, 1E=A, 1F=S, 20=D, 39=Space, 01=Esc)
//   mouse=dx,dy,btn  relative mouse move (applied once, button 0/1 held)
// The file is polled every 25 ms; a changed mouse line adds dx/dy once.

typedef HRESULT (__fastcall *fn_DI_CreateDevice)(void* self, const void* rguid, void** ppDevice, void* punkOuter);
typedef HRESULT (__fastcall *fn_DI_GetDeviceState)(void* self, unsigned long cbData, void* lpvData);
typedef HRESULT (__fastcall *fn_DI_GetDeviceData)(void* self, unsigned long cbObjectData, void* rgdod, unsigned long* pdwInOut, unsigned long flags);
typedef HRESULT (__fastcall *fn_DI_SetDataFormat)(void* self, const void* lpdf);
typedef HRESULT (__fastcall *fn_DI_Poll)(void* self);
typedef HRESULT (__fastcall *fn_DI_Acquire)(void* self);

static char g_inputPath[260] = "ol2_input.txt";
static unsigned char g_injKeys[256]; // DIK scan codes for DirectInput keyboard
static unsigned char g_injVk[256];   // virtual-key codes for GetKeyState
static volatile int g_csBlockInput = 0; // comp327: client cutscene input block (own keys/mouse zeroed)
static int g_useCursor = 0;          // virtual cursor active (cursor=x,y seen)
static long g_cursorX = 0, g_cursorY = 0;

// Synthetic DirectInput mouse event queue (for games that poll GetDeviceData).
struct MouseEv { unsigned long ofs; unsigned long data; };
static struct MouseEv g_mq[64];
static int g_mqHead = 0, g_mqTail = 0;
static unsigned long g_mqSeq = 0;

static void mq_push(unsigned long ofs, unsigned long data)
{
    int next = (g_mqTail + 1) & 63;
    if (next == g_mqHead) return; // full
    g_mq[g_mqTail].ofs = ofs;
    g_mq[g_mqTail].data = data;
    g_mqTail = next;
}

static int mq_pop(struct MouseEv* out)
{
    if (g_mqHead == g_mqTail) return 0;
    *out = g_mq[g_mqHead];
    g_mqHead = (g_mqHead + 1) & 63;
    return 1;
}
static long g_pendingDx = 0, g_pendingDy = 0;
static int g_injMouseBtn = 0;
static int g_inputLog = 0;
static unsigned long g_inputLastRead = 0;
static unsigned long g_inputLastHash = 0;
static int g_inputHashInit = 0;

struct DiDeviceInfo {
    void* dev;
    void* origGetState;
    void* origGetData;
    void* origSetFormat;
    void* origAcquire;
    int kind; // 0 unknown, 1 keyboard, 2 mouse
    int logged;
};
// comp135: the game creates 20 DirectInput devices at startup (keyboard, mouse, 14 joystick
// slots, ...); the old table held only 16, so devices 17-20 got E_ACCESSDENIED from our hooks
// after a focus change (the game re-acquires every device) and the game hung. Keep 256 entries
// and always call the real device function, even for an unknown device pointer.
#define DI_MAX_DEVICES 256
static struct DiDeviceInfo g_diDevices[DI_MAX_DEVICES];
static int g_diDeviceCount = 0;
static void* g_origDiCreateDevice = NULL;
static int g_diObjectPatched = 0;
// Real device vtable functions (shared vtable, saved before patching); used for untracked devices.
static void* g_diOrigGetState = NULL;
static void* g_diOrigGetData = NULL;
static void* g_diOrigSetFormat = NULL;
static void* g_diOrigAcquire = NULL;

static struct DiDeviceInfo* di_find(void* dev)
{
    for (int i = 0; i < g_diDeviceCount; i++) {
        if (g_diDevices[i].dev == dev) return &g_diDevices[i];
    }
    return NULL;
}

static int str_starts_ci(const char* s, const char* prefix)
{
    while (*prefix) {
        char a = *s++, b = *prefix++;
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if (a != b) return 0;
    }
    return 1;
}

static void input_parse(const char* buf, int len)
{
    int i = 0;
    while (i < len) {
        while (i < len && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == '\r' || buf[i] == '\n')) i++;
        if (i >= len) break;
        if (str_starts_ci(buf + i, "vk=")) {
            for (int k = 0; k < 256; k++) g_injVk[k] = 0;
            i += 3;
            while (i < len && buf[i] != '\n' && buf[i] != '\r') {
                while (i < len && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == ',')) i++;
                if (i >= len || buf[i] == '\n' || buf[i] == '\r') break;
                int v = 0, digits = 0;
                while (i < len) {
                    char c = buf[i]; int d = -1;
                    if (c >= '0' && c <= '9') d = c - '0';
                    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                    else break;
                    v = v * 16 + d; digits++; i++;
                }
                if (digits > 0) g_injVk[(unsigned char)v] = 1;
                if (i < len && buf[i] != ',' && buf[i] != ' ' && buf[i] != '\t') break;
            }
        } else if (str_starts_ci(buf + i, "keys=")) {
            for (int k = 0; k < 256; k++) g_injKeys[k] = 0;
            i += 5;
            while (i < len && buf[i] != '\n' && buf[i] != '\r') {
                while (i < len && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == ',')) i++;
                if (i >= len || buf[i] == '\n' || buf[i] == '\r') break;
                int v = 0, digits = 0;
                while (i < len) {
                    char c = buf[i]; int d = -1;
                    if (c >= '0' && c <= '9') d = c - '0';
                    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
                    else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
                    else break;
                    v = v * 16 + d; digits++; i++;
                }
                if (digits > 0) g_injKeys[(unsigned char)v] = 1;
                if (i < len && buf[i] != ',' && buf[i] != ' ' && buf[i] != '\t') break;
            }
        } else if (str_starts_ci(buf + i, "cursor=")) {
            i += 7;
            long vals[2] = {0, 0};
            for (int n = 0; n < 2; n++) {
                while (i < len && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == ',')) i++;
                int neg = 0;
                if (i < len && buf[i] == '-') { neg = 1; i++; }
                long v = 0; int digits = 0;
                while (i < len && buf[i] >= '0' && buf[i] <= '9') { v = v * 10 + (buf[i] - '0'); i++; digits++; }
                if (digits) vals[n] = neg ? -v : v;
            }
            g_cursorX = vals[0];
            g_cursorY = vals[1];
            g_useCursor = 1;
        } else if (str_starts_ci(buf + i, "mouse=")) {
            i += 6;
            long vals[3] = {0, 0, 0};
            for (int n = 0; n < 3; n++) {
                while (i < len && (buf[i] == ' ' || buf[i] == '\t' || buf[i] == ',')) i++;
                int neg = 0;
                if (i < len && buf[i] == '-') { neg = 1; i++; }
                long v = 0; int digits = 0;
                while (i < len && buf[i] >= '0' && buf[i] <= '9') { v = v * 10 + (buf[i] - '0'); i++; digits++; }
                if (digits) vals[n] = neg ? -v : v;
            }
            g_pendingDx += vals[0];
            g_pendingDy += vals[1];
            if (g_viewState == 1 && GetTickCount() - g_viewSetAt > 100 && (vals[0] || vals[1])) { view_release(); log_write("[VIEW] released by mouse= input"); }
            int newBtn = vals[2] ? 1 : 0;
            if (vals[0]) mq_push(0, (unsigned long)(long)vals[0]); // DIMOFS_X
            if (vals[1]) mq_push(4, (unsigned long)(long)vals[1]); // DIMOFS_Y
            if (newBtn != g_injMouseBtn) {
                mq_push(12, newBtn ? 0x80UL : 0x00UL); // DIMOFS_BUTTON0 down/up
                g_injMouseBtn = newBtn;
            }
        }
        // skip to next line
        while (i < len && buf[i] != '\n') i++;
        i++;
    }
}

static void input_reload(void)
{
    unsigned long now = GetTickCount();
    if (g_inputLastRead != 0 && (now - g_inputLastRead) < 25) return;
    g_inputLastRead = now ? now : 1;
    HANDLE h = CreateFileA(g_inputPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[512];
    DWORD got = 0;
    if (ReadFile(h, buf, sizeof(buf), &got, NULL) && got > 0) {
        unsigned long hash = 2166136261UL;
        for (DWORD j = 0; j < got; j++) { hash ^= (unsigned char)buf[j]; hash *= 16777619UL; }
        hash ^= got;
        if (!g_inputHashInit || hash != g_inputLastHash) {
            g_inputHashInit = 1;
            g_inputLastHash = hash;
            input_parse(buf, (int)got);
        }
    }
    CloseHandle(h);
}

static HRESULT __fastcall Hook_DiGetDeviceState(void* self, unsigned long cbData, void* lpvData)
{
    struct DiDeviceInfo* d = di_find(self);
    fn_DI_GetDeviceState orig = d ? (fn_DI_GetDeviceState)d->origGetState : (fn_DI_GetDeviceState)g_diOrigGetState;
    if (!orig) return (HRESULT)0x80070005L;
    if (g_dbgNoDI) return orig(self, cbData, lpvData);
    HRESULT hr = orig(self, cbData, lpvData);
    if (hr == 0 && lpvData && g_csBlockInput && d) { // comp327: client cutscene: no keyboard / mouse state for the game
        if (d->kind == 1 && cbData >= 256) memset(lpvData, 0, 256);
        else if (d->kind == 2 && cbData >= 16) memset(lpvData, 0, 16);
    }
    if (hr == 0 && lpvData) {
        input_reload();
        // comp210: any key release on the real keyboard state (256-byte device state): W/A/S/D, Q/E peek (DIK 0x10/0x12) or any key
        if (cbData >= 256 && g_viewState == 1 && GetTickCount() - g_viewSetAt > 400) {
            unsigned char* kbr = (unsigned char*)lpvData;
            int anyk = 0; for (int ki = 0; ki < 256; ki++) if (kbr[ki] & 0x80) { anyk = 1; break; }
            if (anyk) { view_release(); log_write("[VIEW] released by key (device state)"); }
        }
        if (!d) return hr; // untracked device: real state only, no injection
        if (d->kind == 1 && cbData >= 256) {
            unsigned char* kb = (unsigned char*)lpvData;
            for (int i = 0; i < 256; i++) if (g_injKeys[i]) kb[i] = 0x80;
        } else if (d->kind == 2 && cbData >= 16) {
            long* xy = (long*)lpvData;
            if (g_pendingDx || g_pendingDy) { xy[0] += g_pendingDx; xy[1] += g_pendingDy; g_pendingDx = g_pendingDy = 0; }
            if (g_injMouseBtn) lpvData ? (((unsigned char*)lpvData)[12] |= 0x80) : 0;
            if ((xy[0] || xy[1]) && g_viewState == 1 && GetTickCount() - g_viewSetAt > 400) { view_release(); log_write("[VIEW] released by mouse state"); }
        }
        if (!d->logged && g_inputLog) {
            d->logged = 1;
            log_hex("[DI] GetDeviceState ok kind: ", (uintptr_t)d->kind);
            log_hex("[DI] GetDeviceState cbData: ", (uintptr_t)cbData);
        }
    }
    return hr;
}

static unsigned long g_dataLogs = 0;
static unsigned long g_dataCalls = 0;

static HRESULT __fastcall Hook_DiGetDeviceData(void* self, unsigned long cbObjectData, void* rgdod, unsigned long* pdwInOut, unsigned long flags)
{
    struct DiDeviceInfo* d = di_find(self);
    fn_DI_GetDeviceData orig = d ? (fn_DI_GetDeviceData)d->origGetData : (fn_DI_GetDeviceData)g_diOrigGetData;
    if (!orig) return (HRESULT)0x80070005L;
    unsigned long cap = pdwInOut ? *pdwInOut : 0;
    g_dataCalls++;
    if (g_dbgNoDI) return orig(self, cbObjectData, rgdod, pdwInOut, flags);
    HRESULT hr = orig(self, cbObjectData, rgdod, pdwInOut, flags);
    if (hr == 0 && g_csBlockInput && d && pdwInOut && (d->kind == 1 || d->kind == 2)) { *pdwInOut = 0; return hr; } // comp327: client cutscene input block
    // comp206: real input release on the buffered device events returned by orig [0, origN): mouse X/Y (dwOfs 0/4, dwData != 0)
    // or walk keys W/A/S/D (dwOfs 0x11/0x1E/0x1F/0x20, dwData & 0x80).
    if (hr == 0 && rgdod && pdwInOut && cbObjectData >= 24 && g_viewState == 1 && GetTickCount() - g_viewSetAt > 400) {
        unsigned long on0 = *pdwInOut;
        unsigned char* b0 = (unsigned char*)rgdod;
        for (unsigned long i = 0; i < on0; i++) {
            unsigned char* src0 = b0 + (size_t)i * cbObjectData;
            unsigned long ofs = *(unsigned long*)(src0 + 0); long dv = (long)*(int*)(src0 + 4);
            if ((ofs == 0 || ofs == 4) && dv != 0 && dv > -3000 && dv < 3000) { view_release(); log_write("[VIEW] released by real mouse (GetDeviceData)"); break; }
            if (ofs < 0x100 && (dv & 0x80)) { view_release(); log_write("[VIEW] released by key (GetDeviceData)"); break; }
            if (ofs >= 12 && ofs <= 15 && (dv & 0x80)) { view_release(); log_write("[VIEW] released by mouse button (GetDeviceData)"); break; }
        }
    }
    // comp135: DIDEVICEOBJECTDATA is 24 bytes on x64 (uAppData at +16); require 24 before writing it.
    if (hr == 0 && d && d->kind == 2 && rgdod && pdwInOut && cbObjectData >= 24) {
        input_reload();
        unsigned long n = *pdwInOut;
        unsigned long origN = n;

        unsigned char* buf = (unsigned char*)rgdod;
        struct MouseEv e;
        while (n < cap && mq_pop(&e)) {
            unsigned char* dst = buf + (size_t)n * cbObjectData;
            *(unsigned long*)(dst + 0) = e.ofs;
            *(unsigned long*)(dst + 4) = e.data;
            *(unsigned long*)(dst + 8) = GetTickCount();
            *(unsigned long*)(dst + 12) = ++g_mqSeq;
            *(unsigned long long*)(dst + 16) = 0;
            n++;
        }
        if (n != origN) {
            *pdwInOut = n;
            if (g_dataLogs < 20 && g_inputLog) {
                g_dataLogs++;
                log_hex("[DI] injected mouse events: ", (uintptr_t)(n - origN));
            }
        }
    }
    return hr;
}

static HRESULT __fastcall Hook_DiSetDataFormat(void* self, const void* lpdf)
{
    struct DiDeviceInfo* d = di_find(self);
    fn_DI_SetDataFormat orig = d ? (fn_DI_SetDataFormat)d->origSetFormat : (fn_DI_SetDataFormat)g_diOrigSetFormat;
    if (!orig) return (HRESULT)0x80070005L;
    if (g_dbgNoDI) return orig(self, lpdf);
    if (lpdf && d) {
        unsigned long dataSize = *(const unsigned long*)((const unsigned char*)lpdf + 12);
        if (dataSize == 256) d->kind = 1;       // keyboard state array
        else if (dataSize == 16) d->kind = 2;   // DIMOUSESTATE
        log_hex("[DI] SetDataFormat dataSize: ", (uintptr_t)dataSize);
        log_hex("[DI] device kind set to: ", (uintptr_t)d->kind);
    }
    return orig(self, lpdf);
}

static HRESULT __fastcall Hook_DiGetDeviceState(void* self, unsigned long cbData, void* lpvData);
static HRESULT __fastcall Hook_DiGetDeviceData(void* self, unsigned long cbObjectData, void* rgdod, unsigned long* pdwInOut, unsigned long flags);
static HRESULT __fastcall Hook_DiSetDataFormat(void* self, const void* lpdf);
static HRESULT __fastcall Hook_DiAcquireDummy(void* self);

static HRESULT __fastcall Hook_DiCreateDevice(void* self, const void* rguid, void** ppDevice, void* punkOuter)
{
    fn_DI_CreateDevice orig = (fn_DI_CreateDevice)g_origDiCreateDevice;
    log_hex("[DI] CreateDevice this: ", (uintptr_t)self);
    if (rguid) log_hex_bytes("[DI] CreateDevice guid: ", rguid, 16);
    HRESULT hr = orig(self, rguid, ppDevice, punkOuter);
    log_hex("[DI] CreateDevice hr: ", (uintptr_t)hr);
    if (hr == 0 && ppDevice && *ppDevice) {
        void* dev = *ppDevice;
        log_hex("[DI] device ptr: ", (uintptr_t)dev);
        void** ovt = *(void***)dev;
        struct DiDeviceInfo* existing = di_find(dev);
        if (existing) { existing->kind = 0; existing->logged = 0; }
        else {
            // Patch the real device vtable in place (swapping the object's vptr makes
            // dinput8's CreateDevice reject later calls with E_INVALIDARG).
            DWORD oldProt = 0;
            if (VirtualProtect(ovt, 12 * 8, PAGE_EXECUTE_READWRITE, &oldProt)) {
                struct DiDeviceInfo* d = NULL;
                if (g_diDeviceCount < DI_MAX_DEVICES) { d = &g_diDevices[g_diDeviceCount++]; d->dev = dev; d->kind = 0; d->logged = 0; }
                // Only install our hooks if this vtable was not patched already.
                if (ovt[9] != (void*)&Hook_DiGetDeviceState) {
                    g_diOrigGetState = ovt[9];
                    g_diOrigGetData = ovt[10];
                    g_diOrigSetFormat = ovt[11];
                    g_diOrigAcquire = ovt[7];
                    ovt[7] = (void*)&Hook_DiAcquireDummy;
                    ovt[9] = (void*)&Hook_DiGetDeviceState;
                    ovt[10] = (void*)&Hook_DiGetDeviceData;
                    ovt[11] = (void*)&Hook_DiSetDataFormat;
                }
                if (d) {
                    d->origGetState = g_diOrigGetState;
                    d->origGetData = g_diOrigGetData;
                    d->origSetFormat = g_diOrigSetFormat;
                    d->origAcquire = g_diOrigAcquire;
                }
                VirtualProtect(ovt, 12 * 8, oldProt, &oldProt);
                if (!d) log_hex("[DI] device table full, untracked ptr: ", (uintptr_t)dev);
            }
        }
    }
    return hr;
}

static HRESULT __fastcall Hook_DiAcquireDummy(void* self)
{
    struct DiDeviceInfo* d = di_find(self);
    fn_DI_Acquire orig = d ? (fn_DI_Acquire)d->origAcquire : (fn_DI_Acquire)g_diOrigAcquire;
    if (!orig) return (HRESULT)0x80070005L;
    if (g_dbgNoDI) return orig(self);
    HRESULT hr = orig(self);
    // comp135: the game retries Acquire every frame while a device is unacquired (240 calls/s x 4
    // devices); log only the first calls and each change of hr, so the log does not grow 100 KB/s.
    static unsigned long acqCount = 0, acqLog = 0;
    static HRESULT acqLast = (HRESULT)1;
    acqCount++;
    if (acqLog < 12 || (hr != acqLast && acqLog < 96)) {
        acqLog++;
        log_hex("[DI] Acquire hr: ", (uintptr_t)hr);
    }
    acqLast = hr;
    return hr;
}

static void PatchDirectInputObject(void* diObj)
{
    if (!diObj || g_diObjectPatched) return;
    void** ovt = *(void***)diObj;
    DWORD oldProt = 0;
    if (!VirtualProtect(&ovt[3], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProt)) {
        log_write("[DI] VirtualProtect on IDirectInput8 vtable failed.");
        return;
    }
    g_origDiCreateDevice = ovt[3];
    ovt[3] = (void*)&Hook_DiCreateDevice;
    VirtualProtect(&ovt[3], sizeof(void*), oldProt, &oldProt);
    g_diObjectPatched = 1;
    log_hex("[DI] IDirectInput8 CreateDevice hooked, orig: ", (uintptr_t)g_origDiCreateDevice);
}

// ================= GetKeyState IAT hook (keyboard for UE3 menus/gameplay) =================
typedef short (WINAPI *fn_GetKeyState)(int vKey);
typedef short (WINAPI *fn_GetAsyncKeyState)(int vKey);
static fn_GetKeyState g_realGetKeyState = NULL;
static fn_GetAsyncKeyState g_realGetAsyncKeyState = NULL;
static volatile unsigned long g_keyStateCalls = 0;
static unsigned char g_keyHist[256];
static unsigned long g_keyInjLogs = 0;

static short WINAPI Hook_GetKeyState(int vKey)
{
    short r = 0;
    if (g_realGetKeyState) r = g_realGetKeyState(vKey);
    if (g_csBlockInput) return 0; // comp327: client cutscene input block
    if (g_dbgNoIAT) return r;
    input_reload();
    int vk = vKey & 0xFF;
    g_keyStateCalls++;
    if (!g_keyHist[vk]) {
        g_keyHist[vk] = 1;
        if (g_inputLog) log_hex("[KEY] first GetKeyState vk: ", (uintptr_t)vk);
    }
    if (g_injVk[vk]) {
        r = (short)(r | (short)0x8001);
        if (g_keyInjLogs < 8 && g_inputLog) {
            g_keyInjLogs++;
            log_hex("[KEY] injected vk: ", (uintptr_t)vk);
            log_hex("[KEY] injected result: ", (uintptr_t)(unsigned short)r);
        }
    }
    return r;
}

static short WINAPI Hook_GetAsyncKeyState(int vKey)
{
    short r = 0;
    if (g_realGetAsyncKeyState) r = g_realGetAsyncKeyState(vKey);
    if (g_csBlockInput) return 0; // comp327: client cutscene input block
    if (g_dbgNoIAT) return r;
    input_reload();
    int vk = vKey & 0xFF;
    if (g_injVk[vk]) r = (short)(r | (short)0x8001);
    return r;
}

static int vw_key_down(int vk)
{
    short r = 0;
    if (g_realGetAsyncKeyState) r = g_realGetAsyncKeyState(vk);
    else { HMODULE u = GetModuleHandleA("user32.dll"); if (u) { fn_GetAsyncKeyState f = (fn_GetAsyncKeyState)GetProcAddress(u, "GetAsyncKeyState"); if (f) r = f(vk); } }
    return (r & 0x8000) ? 1 : 0;
}
static int name_eq_ci(const char* a, const char* b)
{
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return *a == *b;
}

typedef int (WINAPI *fn_GetCursorPos)(void* lpPoint);
typedef int (WINAPI *fn_SetCursorPos)(int x, int y);
static fn_GetCursorPos g_realGetCursorPos = NULL;
static fn_SetCursorPos g_realSetCursorPos = NULL;
static unsigned long g_cursorLogs = 0;

static int WINAPI Hook_GetCursorPos(void* lpPoint)
{
    int r = g_realGetCursorPos ? g_realGetCursorPos(lpPoint) : 0;
    if (g_dbgNoIAT) return r;
    input_reload();
    if (g_useCursor && lpPoint) {
        ((long*)lpPoint)[0] = g_cursorX;
        ((long*)lpPoint)[1] = g_cursorY;
        if (g_cursorLogs < 4 && g_inputLog) {
            g_cursorLogs++;
            log_hex("[CUR] GetCursorPos faked x: ", (uintptr_t)g_cursorX);
            log_hex("[CUR] GetCursorPos faked y: ", (uintptr_t)g_cursorY);
        }
        return 1;
    }
    return r;
}

static int WINAPI Hook_SetCursorPos(int x, int y)
{
    if (g_dbgNoIAT) return g_realSetCursorPos ? g_realSetCursorPos(x, y) : 0;
    input_reload();
    if (g_useCursor) return 1;
    return g_realSetCursorPos ? g_realSetCursorPos(x, y) : 0;
}

typedef int (WINAPI *fn_GetCursorInfo)(void* pci);
static fn_GetCursorInfo g_realGetCursorInfo = NULL;
static unsigned long g_cursorInfoLogs = 0;

static int WINAPI Hook_GetCursorInfo(void* pci)
{
    int r = g_realGetCursorInfo ? g_realGetCursorInfo(pci) : 0;
    if (g_dbgNoIAT) return r;
    input_reload();
    if (g_useCursor && pci) {
        ((long*)pci)[2] = g_cursorX; // CURSORINFO.ptScreenPos.x at offset 8
        ((long*)pci)[3] = g_cursorY; // ptScreenPos.y at offset 12
        if (g_cursorInfoLogs < 4 && g_inputLog) {
            g_cursorInfoLogs++;
            log_hex("[CUR] GetCursorInfo faked x: ", (uintptr_t)g_cursorX);
            log_hex("[CUR] GetCursorInfo faked y: ", (uintptr_t)g_cursorY);
        }
    }
    return r;
}

static int name_prefix_ci(const char* a, const char* prefix)
{
    while (*prefix) {
        char x = *a++, y = *prefix++;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return 1;
}

static int name_contains_ci(const char* a, const char* needle)
{
    for (; *a; a++) {
        if (name_prefix_ci(a, needle)) return 1;
    }
    return 0;
}

struct MyImportByName { unsigned short Hint; char Name[1]; };
struct MyImportDesc {
    unsigned long OriginalFirstThunk;
    unsigned long TimeDateStamp;
    unsigned long ForwarderChain;
    unsigned long Name;
    unsigned long FirstThunk;
};

static void InstallKeyStateHook(HMODULE hExe)
{
    if (g_vanilla) return;
    if (!(g_hooks & 2)) return;
    unsigned char* base = (unsigned char*)hExe;
    unsigned long e_lfanew = *(unsigned long*)(base + 0x3C);
    unsigned char* pe = base + e_lfanew;
    if (*(unsigned long*)pe != 0x00004550UL) {
        log_write("[KEY] Bad PE header, GetKeyState hook skipped.");
        return;
    }
    unsigned short magic = *(unsigned short*)(pe + 24);
    unsigned char* opt = pe + 24;
    unsigned long importRva = 0;
    if (magic == 0x20B) importRva = *(unsigned long*)(opt + 112 + 8);
    else importRva = *(unsigned long*)(opt + 96 + 8);
    if (!importRva) {
        log_write("[KEY] No import directory.");
        return;
    }
    struct MyImportDesc* desc = (struct MyImportDesc*)(base + importRva);
    int patched = 0;
    for (; desc->Name != 0; desc++) {
        const char* dllName = (const char*)(base + desc->Name);
        if (!name_contains_ci(dllName, "user32")) continue;
        unsigned long origRva = desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
        unsigned long long* names = (unsigned long long*)(base + origRva);
        unsigned long long* iat = (unsigned long long*)(base + desc->FirstThunk);
        for (int idx = 0; names[idx] != 0; idx++) {
            if (names[idx] & 0x8000000000000000ULL) continue;
            struct MyImportByName* ibn = (struct MyImportByName*)(base + (names[idx] & 0x7FFFFFFF));
            void* repl = NULL;
            if (name_eq_ci(ibn->Name, "GetKeyState") && !g_realGetKeyState) {
                g_realGetKeyState = (fn_GetKeyState)iat[idx];
                repl = (void*)&Hook_GetKeyState;
            } else if (name_eq_ci(ibn->Name, "GetAsyncKeyState") && !g_realGetAsyncKeyState) {
                g_realGetAsyncKeyState = (fn_GetAsyncKeyState)iat[idx];
                repl = (void*)&Hook_GetAsyncKeyState;
            } else if (name_eq_ci(ibn->Name, "GetCursorPos") && !g_realGetCursorPos) {
                g_realGetCursorPos = (fn_GetCursorPos)iat[idx];
                repl = (void*)&Hook_GetCursorPos;
            } else if (name_eq_ci(ibn->Name, "SetCursorPos") && !g_realSetCursorPos) {
                g_realSetCursorPos = (fn_SetCursorPos)iat[idx];
                repl = (void*)&Hook_SetCursorPos;
            } else if (name_eq_ci(ibn->Name, "GetCursorInfo") && !g_realGetCursorInfo) {
                g_realGetCursorInfo = (fn_GetCursorInfo)iat[idx];
                repl = (void*)&Hook_GetCursorInfo;
            }
            if (repl) {
                DWORD oldProt = 0;
                if (VirtualProtect(&iat[idx], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProt)) {
                    iat[idx] = (unsigned long long)repl;
                    VirtualProtect(&iat[idx], sizeof(void*), oldProt, &oldProt);
                    patched++;
                    log_write("[IAT] hooked: ");
                    log_hex("[IAT] name: ", (uintptr_t)ibn->Name);
                }
            }
        }
    }
    log_hex("[KEY] GetKeyState IAT patches: ", (uintptr_t)patched);
}

// ================= Co-op runtime: UDP relay thread (host / client over IP) =================
static CoopRelay g_relay;
static int g_coopRole = 0; // 0 solo, 1 host, 2 client
static volatile int g_coopJoined = 0;
static CoopPlayerState g_remoteStates[COOP_MAX_PLAYERS];
static volatile int g_remoteStateSeen[COOP_MAX_PLAYERS];
static volatile unsigned long g_coopRxStates = 0;
static volatile unsigned long g_coopTxStates = 0;
static volatile unsigned long g_coopRxPackets = 0;
static volatile unsigned long g_coopRemoteLogs = 0;
static float g_localPos[3] = {0.0f, 0.0f, 0.0f};
static float g_localYaw = 0.0f, g_localPitch = 0.0f, g_localBodyYaw = 0.0f;
static volatile int g_localPosValid = 0;
static unsigned long g_coopStartTick = 0;
// ev=kind,actorId,arg0,arg1,extra*100: send one CoopWorldEvent (kind 0 doors, 1 items, 2 checkpoint, 3 trigger).
static void pc_ev(const char* s)
{
    int v[5]; int n = 0;
    while (*s && n < 5) {
        if (*s == ',' || *s == ' ') { s++; continue; }
        int neg = 0; if (*s == '-') { neg = 1; s++; }
        uintptr_t x = 0; if (!pc_parse_num(s, 10, &x)) break;
        v[n++] = neg ? -(int)x : (int)x;
        while (*s >= '0' && *s <= '9') s++;
    }
    if (n < 3) { log_write("[EV] bad args"); return; }
    CoopWorldEvent ev; memset(&ev, 0, sizeof(ev));
    ev.kind = (unsigned char)v[0]; ev.actorId = (unsigned char)v[1]; ev.arg0 = (unsigned char)v[2];
    ev.arg1 = (unsigned char)(n > 3 ? v[3] : 0); ev.extra = (float)(n > 4 ? v[4] : 0) / 100.0f;
    int r = coop_relay_send_event(&g_relay, &ev);
    log_hex("[EV] send result: ", (uintptr_t)r);
}

static unsigned int parse_ipv4_net(const char* s)
{
    unsigned int parts[4] = {0, 0, 0, 0};
    int idx = 0;
    while (*s && idx < 4) {
        unsigned int v = 0; int digits = 0;
        while (*s >= '0' && *s <= '9') { v = v * 10 + (unsigned int)(*s - '0'); s++; digits++; }
        if (!digits) break;
        parts[idx++] = v & 0xFF;
        if (*s == '.') s++; else break;
    }
    if (idx < 4) return 0;
    return parts[0] | (parts[1] << 8) | (parts[2] << 16) | (parts[3] << 24);
}

// ---- State sync: doors. Door open changes OLDoor+0xA58 (comp27 diff: 0x1E2C -> 0x261A on the locker).
// The host polls that dword in the OLDoor-with-location list (same order as doors=); on change it sends
// a WORLD_EVENT (kind 0, actorId = door index, arg0 = 1, extra = new dword bits). The client writes the
// dword into its door with the same index.
static int samp_name_guarded(uintptr_t obj, const char* want, uintptr_t gnameData, unsigned int gnameNum);
static uintptr_t g_syncDoors[160];
static unsigned int g_syncDoorVal[160];
static int g_syncDoorCount = -1;
static int sync_list_doors(void)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    int n = 0;
    for (unsigned int i = 0; i < gn && n < 160; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        if (!samp_name_guarded(obj, "OLDoor", nd, nn)) continue;
        float l[3];
        if (!safe_read_bytes(obj + 0x88, l, 12)) continue;
        if (!(l[0] > -1.0e6f && l[0] < 1.0e6f && l[2] > -1.0e6f && l[2] < 1.0e6f)) continue;
        g_syncDoors[n++] = obj;
    }
    return n;
}
// ---- Door transform sync (comp55): the locker door leaf is an InterpActor moved by a matinee (rotation Yaw
// closed -16384 -> open 27639, Location constant). Door id = order index k of InterpActor instances
// (class name InterpActor, no Default__, GObjects order; identical order at school on both instances).
// Host polls yaw (+0x98) of every instance every 300 ms; on change sends WORLD_EVENT kind 0 arg0=2
// actorId=k extra=yaw degrees. Client finds its InterpActor with the same k and sets rotation (0x56BA50).
static uintptr_t g_iaSyncObjs[64];
static int g_iaSyncYaw[64]; static int g_iaSyncCount = -1; static unsigned int g_iaSyncGn = 0; static unsigned long g_iaSyncLogs = 0; // comp325: remember the GObjects count of the last scan
static uintptr_t g_iaSyncGd = 0; static volatile unsigned long g_iaSyncGen = 0; // comp331: GObjects data pointer + object list generation
static int ia_sync_list(void)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    int n = 0;
    for (unsigned int i = 0; i < gn && n < 64; i++) {
        uintptr_t obj = 0; if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        uintptr_t cls = 0; if (!safe_read_bytes(obj + 0x58, &cls, 8) || cls < 0x10000ULL) continue;
        char cn[56]; cn[0] = 0;
        if (pc_obj_name_guarded(cls, nd, nn, cn, 56) <= 0) continue;
        if (!str_eq(cn, "InterpActor")) continue;
        char nm[56]; nm[0] = 0; pc_obj_name_guarded(obj, nd, nn, nm, 56);
        if (str_contains_ci(nm, "Default__")) continue;
        int y = 0; if (!safe_read_bytes(obj + 0x98, &y, 4)) y = 0;
        g_iaSyncObjs[n] = obj; g_iaSyncYaw[n] = y; n++;
    }
    g_iaSyncGd = gd; g_iaSyncGen++; // comp331: new object list generation; queued yaw items of the old list are dropped
    return n;
}
static int g_iaSyncHeld = 0; static unsigned long g_iaSyncHoldLogs = 0, g_iaSyncBulkLogs = 0; // comp330: cutscene hold + bulk resync
static void ia_sync_poll(void)
{
    // comp325: retry bug fix. An empty scan (n == 0) left g_iaSyncCount = -1, so every 300 ms poll ran a full
    // GObjects scan (hand320 host 18:33:04-30: ~2 s per poll). Rescan only when the list was never built or
    // GObjects changed (level stream/load swaps the object array). Same object ids and send behavior.
    names2_load_globals(); // comp331: refresh g_gobjData/g_gobjNum before the rescan test
    if (g_iaSyncCount < 0 || g_iaSyncGn != g_gobjNum || g_iaSyncGd != g_gobjData) {
        int n = ia_sync_list();
        g_iaSyncGn = g_gobjNum;
        g_iaSyncCount = (n > 0) ? n : 0;
        if (n > 0) log_hex("[SYNC] ia list count: ", (uintptr_t)n);
    }
    if (g_iaSyncCount <= 0) return;
    // comp330: hand331 client crash 0x56D5E4. At the new-game cutscene every InterpActor yaw changed at once
    // (60 sends in 2 s, 25 applies on the client -> 0x56BA50 list pop crash). Hold during a host cutscene;
    // after a cutscene or a bulk change (> 4 yaws in one poll) rebase the baseline silently; send at most 2 per poll.
    if (g_evModuleOn && coop_events_cutscene_active()) {
        g_iaSyncHeld = 1;
        if (g_iaSyncHoldLogs < 4) { g_iaSyncHoldLogs++; log_write("[SYNC] ia hold (cutscene)\n"); }
        return;
    }
    if (g_iaSyncHeld) {
        int dropped = 0;
        g_iaSyncHeld = 0;
        for (int k = 0; k < g_iaSyncCount; k++) {
            int y = 0; if (!safe_read_bytes(g_iaSyncObjs[k] + 0x98, &y, 4)) continue;
            if (y != g_iaSyncYaw[k]) dropped++;
            g_iaSyncYaw[k] = y;
        }
        log_hex("[SYNC] ia resync after cutscene, changes skipped: ", (uintptr_t)dropped);
        return;
    }
    int chg = 0;
    for (int k = 0; k < g_iaSyncCount; k++) {
        int y = 0; if (!safe_read_bytes(g_iaSyncObjs[k] + 0x98, &y, 4)) continue;
        if (y != g_iaSyncYaw[k]) chg++;
    }
    if (chg == 0) return;
    if (chg > 4) {
        for (int k = 0; k < g_iaSyncCount; k++) {
            int y = 0; if (safe_read_bytes(g_iaSyncObjs[k] + 0x98, &y, 4)) g_iaSyncYaw[k] = y;
        }
        if (g_iaSyncBulkLogs < 8) { g_iaSyncBulkLogs++; log_hex("[SYNC] ia bulk resync, changes skipped: ", (uintptr_t)chg); }
        return;
    }
    int sent = 0;
    for (int k = 0; k < g_iaSyncCount; k++) {
        int y = 0; if (!safe_read_bytes(g_iaSyncObjs[k] + 0x98, &y, 4)) continue;
        if (y == g_iaSyncYaw[k]) continue;
        g_iaSyncYaw[k] = y;
        CoopWorldEvent ev; memset(&ev, 0, sizeof(ev));
        ev.kind = 0; ev.actorId = (unsigned char)k; ev.arg0 = 2; ev.arg1 = 0;
        ev.extra = (float)y * (360.0f / 65536.0f);
        int r = coop_relay_send_event(&g_relay, &ev);
        if (g_iaSyncLogs < 60) {
            g_iaSyncLogs++;
            log_hex("[SYNC] host ia change k: ", (uintptr_t)k);
            log_hex("[SYNC] host ia yaw: ", (uintptr_t)(long)y);
            log_hex("[SYNC] host ia send result: ", (uintptr_t)r);
        }
        sent++;
        if (sent >= 2) break; // comp330: at most 2 door yaw events per 300 ms poll
    }
}
static void ia_apply_yaw(uintptr_t ia, int yaw)
{
    uintptr_t world = 0;
    if (!g_imageBase || !safe_read_bytes(g_imageBase + 0x219C390, &world, 8) || world < 0x10000ULL) return;
    int z[3]; z[0] = 0; z[1] = 0; z[2] = 0;
    int rot[3]; rot[0] = 0; rot[1] = yaw; rot[2] = 0;
    unsigned char outb[96]; memset(outb, 0, sizeof(outb));
    { float one = 1.0f; memcpy(outb + 0x28, &one, 4); }
    typedef int (__fastcall *fn_rot)(void* w, void* actor, int* z, int* rot, int a5, void* a6);
    int r = ((fn_rot)(g_imageBase + 0x56BA50))((void*)world, (void*)ia, z, rot, 0, outb);
    log_hex("[SYNC] apply ia yaw: ", (uintptr_t)(long)yaw);
    log_hex("[SYNC] apply ia result: ", (uintptr_t)r);
}
// comp330: client door yaw apply queue. hand331 crash: 25 kind 0 arg0=2 events arrived in one burst from the
// host at the new-game cutscene and ia_apply_yaw called 0x56BA50 on the relay thread 25 times; the 25th call
// crashed at RVA 0x56D5E4 (AActor move/rotate list pop, rcx=0; NOTES sec 71: 0x56BA50 is not re-entrant).
// Now the relay thread only queues {actor, yaw}; Hook_CamTick (game thread, every frame, outside ProcessEvent
// and outside 0x56BA50) applies at most one per frame, skips a yaw the actor already has, and the Busy guard
// stops a second 0x56BA50 inside one call.
// comp331: hand332 client R6025 pure virtual call (16:54:11). The client applied a queued k=9 door yaw
// right after the cave start streamed out; the cached InterpActor was dying/destroyed, its vptr was
// the base-class vtable 0x1419E02C0 (vtable+0x268 is 0), and 0x56BA50's `call qword ptr [rax+268h]`
// at 0x56C5C8 jumped to 0. Check a live InterpActor before any 0x56BA50 call: FName + class name
// "InterpActor", vptr in the game image .rdata, and vtable+0x268 a real .text code pointer.
static int ia_actor_live(uintptr_t obj)
{
    if (!g_imageBase || obj < 0x10000ULL || (obj & 7)) return 0;
    names2_load_globals();
    if (!g_gnameData || g_gnameNum <= 1000) return 0;
    if (!samp_name_guarded(obj, "InterpActor", g_gnameData, g_gnameNum)) return 0;
    uintptr_t cls = 0; char cn[56]; cn[0] = 0;
    if (!safe_read_bytes(obj + 0x58, &cls, 8) || cls < 0x10000ULL) return 0;
    if (pc_obj_name_guarded(cls, g_gnameData, g_gnameNum, cn, 56) <= 0 || !str_eq(cn, "InterpActor")) return 0;
    uintptr_t vt = 0, fn = 0;
    if (!safe_read_bytes(obj, &vt, 8)) return 0;
    // Outlast2.exe tested build 2601375: .rdata RVA 0x1731000..0x1F7CD4B, .text RVA 0x1000..0x17309AF.
    if (vt < g_imageBase + 0x1731000ULL || vt >= g_imageBase + 0x1F7CD4BULL || (vt & 7)) return 0;
    if (!safe_read_bytes(vt + 0x268, &fn, 8)) return 0;
    if (fn < g_imageBase + 0x1000ULL || fn >= g_imageBase + 0x17309AFULL) return 0;
    return 1;
}
typedef struct { uintptr_t obj; int yaw; int k; unsigned long gen; } IaYawItem;
static IaYawItem g_iaYawQ[64];
static volatile unsigned long g_iaYawHead = 0, g_iaYawTail = 0; // head: game thread, tail: relay thread
static volatile int g_iaYawBusy = 0;
static volatile unsigned long g_iaYawDone = 0, g_iaYawSame = 0, g_iaYawStale = 0, g_iaYawFull = 0, g_iaYawDead = 0;
static void ia_yaw_enqueue(uintptr_t obj, int yaw, int idx, unsigned long gen)
{
    if (!obj) return;
    unsigned long t = g_iaYawTail;
    if (t - g_iaYawHead >= 64) {
        g_iaYawFull++;
        if (g_iaYawFull <= 4) log_hex("[SYNC] ia queue full, drop k: ", (uintptr_t)idx);
        return;
    }
    g_iaYawQ[t & 63].obj = obj; g_iaYawQ[t & 63].yaw = yaw; g_iaYawQ[t & 63].k = idx; g_iaYawQ[t & 63].gen = gen;
    g_iaYawTail = t + 1;
}
static void ia_yaw_game_step(void)
{
    if (g_iaYawBusy || g_iaYawHead == g_iaYawTail || !g_imageBase) return;
    if (g_evModuleOn && coop_events_cutscene_active()) return; // wait while a cutscene plays (stale entries are skipped below)
    unsigned long h = g_iaYawHead;
    uintptr_t obj = g_iaYawQ[h & 63].obj; int yaw = g_iaYawQ[h & 63].yaw; int idx = g_iaYawQ[h & 63].k; unsigned long gen = g_iaYawQ[h & 63].gen;
    g_iaYawHead = h + 1;
    if (!obj || obj < 0x10000ULL || gen != g_iaSyncGen) {
        g_iaYawStale++;
        if (g_iaYawStale <= 4) log_hex("[SYNC] ia skip stale k: ", (uintptr_t)idx);
        return;
    }
    if (!ia_actor_live(obj)) { // comp331: dead/partial actor after a level or stream change; never call 0x56BA50 on it
        g_iaYawDead++;
        if (g_iaYawDead <= 8) log_hex("[SYNC] ia skip dead k: ", (uintptr_t)idx);
        return;
    }
    int cur = 0;
    if (safe_read_bytes(obj + 0x98, &cur, 4) && cur == yaw) { g_iaYawSame++; return; }
    g_iaYawBusy = 1;
    log_hex("[SYNC] apply ia k: ", (uintptr_t)idx);
    ia_apply_yaw(obj, yaw);
    g_iaYawBusy = 0;
    g_iaYawDone++;
}

// comp327: client cutscene helpers called from coop_events.c.
int coop_gt_cs_input(int on)
{
    if (on && g_coopRole != 2) return 0; // client only
    g_csBlockInput = on ? 1 : 0;
    if (on) { g_viewState = 0; g_pendingDx = 0; g_pendingDy = 0; }
    log_write(on ? "[CS] input block on\n" : "[CS] input block off\n");
    return g_csBlockInput;
}
int coop_gt_hero_move(float x, float y, float z)
{
    if (g_gtMvReq || !g_sampHero || !g_imageBase) return 0;
    g_gtMvObj = g_sampHero; g_gtMvLoc[0] = x; g_gtMvLoc[1] = y; g_gtMvLoc[2] = z;
    g_gtMvDone = 0; g_gtMvRes = -1; g_gtMvReq = 1;
    return 1;
}
int coop_gt_hero_rot(float yawDeg)
{
    if (!g_sampHero) return 0;
    int r[3]; r[0] = 0; r[1] = (int)(yawDeg * (65536.0f / 360.0f) + (yawDeg >= 0.0f ? 0.5f : -0.5f)); r[2] = 0;
    return safe_write_bytes((uintptr_t)g_sampHero + 0x94, r, 12);
}
int coop_gt_set_hidden(uintptr_t obj, int hidden)
{
    if (!obj || g_gtPeReq) return 0;
    if (!g_pupHideFn) g_pupHideFn = pc_find_ufn("SetHidden", "Actor");
    if (!g_pupHideFn) return 0;
    g_gtPeObj = obj; g_gtPeFunc = g_pupHideFn; g_gtPeArg = (uintptr_t)(hidden ? 1 : 0); g_gtPeIdx = 0; g_gtPeUseParms = 2; g_gtPeReq = 1;
    return 1;
}
int coop_gt_force_input(uintptr_t obj, const char* cls, int inputIdx)
{
    if (!obj || g_gtPeReq || inputIdx < 0) return 0;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t fo = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &fo, 8) || fo < 0x10000ULL) continue;
        char nm[56]; nm[0] = 0;
        if (pc_obj_name_guarded(fo, nd, nn, nm, 56) <= 0 || !str_eq(nm, "ForceActivateInput")) continue;
        uintptr_t fcp = 0; char fcl[56]; fcl[0] = 0;
        if (!safe_read_bytes(fo + 0x58, &fcp, 8) || fcp < 0x10000ULL || pc_obj_name_guarded(fcp, nd, nn, fcl, 56) <= 0 || !str_eq(fcl, "Function")) continue;
        uintptr_t outer = 0; char on[56]; on[0] = 0;
        if (!safe_read_bytes(fo + 0x48, &outer, 8) || outer < 0x10000ULL || pc_obj_name_guarded(outer, nd, nn, on, 56) <= 0) continue;
        if (!str_eq(on, cls) && !str_eq(on, "SequenceOp")) continue;
        g_gtPeObj = obj; g_gtPeFunc = fo; g_gtPeArg = (uintptr_t)inputIdx; g_gtPeIdx = 0; g_gtPeUseParms = 2; g_gtPeReq = 1;
        log_hex("[CS] force input obj: ", obj);
        log_hex("[CS] force input idx: ", (uintptr_t)inputIdx);
        return 1;
    }
    log_hex("[CS] force input fn not found: ", obj);
    return 0;
}

static void coop_sink(void* user, const void* packet, int packet_len, const CoopNetAddress* from, int slot)
{
    (void)user; (void)from;
    if (!packet || packet_len < (int)sizeof(CoopPacketHeader)) return;
    const CoopPacketHeader* hdr = (const CoopPacketHeader*)packet;
    g_coopRxPackets++;
    if (hdr->type == COOP_PKT_PLAYER_STATE && packet_len == (int)sizeof(CoopPlayerState)) {
        const CoopPlayerState* st = (const CoopPlayerState*)packet;
        int s = (slot >= 0) ? slot : (int)(st->slot & 7);
        if (s < 0 || s >= COOP_MAX_PLAYERS) s = 0;
        g_remoteStates[s] = *st;
        g_remoteStateSeen[s] = 1;
        { float rsp = st->vel[0]; if (!(rsp > 0.0f && rsp < 2000.0f)) rsp = 0.0f; g_remoteSpeed = g_remoteSpeed * 0.5f + rsp * 0.5f; } // comp260: peer speed for the pose drive
        { int rf = (int)st->animFam; if (rf < 0 || rf >= PL_FAM) rf = 0; float rp = st->animPhase; if (!(rp >= 0.0f && rp < 1.0f)) rp = 0.0f;
          // comp294: also take the family from the peer's reported flags (crouch / crawl / sprint), so a crouched or crawling peer shows that pose even when animFam lags behind.
          if (st->flags & COOP_FLAG_PRONE) rf = 5; // crawl
          else if (st->flags & COOP_FLAG_CROUCH) rf = (rf == 1 || rf == 5) ? 5 : 3; // crouch walk when moving, else crouch idle
          if (rf == 2) rf = 1; // comp309: family 2 (run) dropped for good; an old peer sending 2 is shown walking
          // comp277/comp283: peer pose family + gait phase from the sender's reported state. Receiver hysteresis: air (4) is taken at once;
          // every other family change must be reported by 2 packets in a row (a single-packet flicker is ignored).
          static int rfCand = -1, rfCandN = 0;
          if (rf == g_remoteFam) { rfCand = -1; rfCandN = 0; g_remotePhase = rp; }
          else { if (rf == rfCand) rfCandN++; else { rfCand = rf; rfCandN = 1; }
                 if (rf == 4 || rfCandN >= 2) { g_remoteFam = rf; g_remotePhase = rp; rfCand = -1; rfCandN = 0; } } }
        { static int rxLog = -1; if (g_remoteFam != rxLog) { rxLog = g_remoteFam; log_hex("[RX] remote fam: ", (uintptr_t)g_remoteFam); log_hex("[RX] remote flags: ", (uintptr_t)st->flags); log_hex("[RX] remote animFam: ", (uintptr_t)st->animFam); } } // comp300: log the family the receiver selected
        g_coopRxStates++;
        if (g_coopRole == 2) g_coopJoined = 1;
        if (g_coopRemoteLogs < 6) {
            g_coopRemoteLogs++;
            log_hex("[COOP] RX remote state slot: ", (uintptr_t)s);
            log_hex("[COOP] RX remote pos.x*100: ", (uintptr_t)(long)(st->pos[0] * 100.0f));
            log_hex("[COOP] RX remote pos.y*100: ", (uintptr_t)(long)(st->pos[1] * 100.0f));
            log_hex("[COOP] RX remote pos.z*100: ", (uintptr_t)(long)(st->pos[2] * 100.0f));
            log_hex("[COOP] RX remote seq: ", (uintptr_t)st->hdr.seq);
        }
    } else if (hdr->type == COOP_PKT_WORLD_EVENT && packet_len == (int)sizeof(CoopWorldEvent)) {
        const CoopWorldEvent* ev = (const CoopWorldEvent*)packet;
        int k = (int)ev->kind; if (k >= 0 && k < 4) g_syncEv[k]++;
        log_hex("[SYNC] got event kind: ", (uintptr_t)ev->kind);
        log_hex("[SYNC] got event actorId: ", (uintptr_t)ev->actorId);
        log_hex("[SYNC] got event arg0: ", (uintptr_t)ev->arg0);
        log_hex("[SYNC] got event arg1: ", (uintptr_t)ev->arg1);
        log_hex("[SYNC] got event extra*100: ", (uintptr_t)(long)(ev->extra * 100.0f));
        if (ev->name[0]) { log_hex("[SYNC] got event serial: ", (uintptr_t)ev->arg1); log_write("[SYNC] got event name: "); log_write(ev->name); log_write("\n"); } // comp326
        if (ev->kind == 0 && ev->arg0 == 1) {
            // comp325: OLDoor +0xA58 is a ticking counter (comp29/comp33), not a door flag, and a raw write
            // does not render (comp57). The host poll stays disabled (if (0 && ...) in the runtime loop).
            // Reject stray/probe arg0=1 events instead of writing an arbitrary dword into a door.
            log_hex("[SYNC] ignore door dword event idx: ", (uintptr_t)ev->actorId);
        }
        if (ev->kind == 0 && ev->arg0 == 2) {
            // comp325: rescan when the list was never built, was empty, or GObjects changed.
            // comp331: also rescan when the GObjects data pointer changed; ia_sync_list bumps the list
            // generation so queued yaw items that point into the old object list are dropped.
            names2_load_globals();
            if (g_iaSyncCount <= 0 || g_iaSyncGn != g_gobjNum || g_iaSyncGd != g_gobjData) {
                int n = ia_sync_list();
                g_iaSyncGn = g_gobjNum;
                g_iaSyncCount = (n > 0) ? n : 0;
                if (n > 0) log_hex("[SYNC] ia list count: ", (uintptr_t)n);
            }
            int idx = (int)ev->actorId;
            if (idx >= 0 && idx < g_iaSyncCount && ia_actor_live(g_iaSyncObjs[idx])) {
                float d = ev->extra; int yaw = (int)(d * (65536.0f / 360.0f) + (d >= 0 ? 0.5f : -0.5f));
                g_iaSyncYaw[idx] = yaw;
                ia_yaw_enqueue(g_iaSyncObjs[idx], yaw, idx, g_iaSyncGen); // comp330/331: applied on the game thread after a live actor check
            } else log_hex("[SYNC] apply ia bad idx: ", (uintptr_t)idx);
        }
        if (ev->kind >= 1 && ev->kind <= 3 && g_evModuleOn) { g_wdStage = 12; coop_events_apply(ev); g_wdStage = 1; } // comp325: watchdog stage marker (event apply scans)
    } else if (hdr->type == COOP_PKT_CUTSCENE && packet_len == (int)sizeof(CoopCutscene)) {
        // comp327: client cutscene start (host -> client). Client plays its own Kismet cutscene.
        if (g_coopRole == 2 && g_evModuleOn) coop_events_cutscene_recv((const CoopCutscene*)packet);
    } else if (hdr->type == COOP_PKT_EVENT_ACK && packet_len == (int)sizeof(CoopEventAck)) {
        if (g_coopRole == 1) {
            // comp326: client confirm for kind 2/3 (0 NOT_READY, 1 QUEUED, 2 APPLIED, 3 FAILED).
            const CoopEventAck* a = (const CoopEventAck*)packet;
            log_hex("[SYNC] got ack kind: ", (uintptr_t)a->kind);
            log_hex("[SYNC] got ack result: ", (uintptr_t)a->result);
            if (g_evModuleOn) coop_events_host_acked(a);
        }
    } else if (hdr->type == COOP_PKT_JOIN && g_coopRole == 1) {
        log_hex("[COOP] host got JOIN new slot: ", (uintptr_t)slot);
        // comp81: a client joined; send the taken-item list (items taken before it connected).
        if (g_evModuleOn) coop_events_request_resend();
    }
}

// comp327: host send helper. Kind 4 goes out as COOP_PKT_CUTSCENE (reliable); other kinds as world events.
static int send_wev(const CoopWorldEvent* wev, unsigned long now)
{
    if (wev->kind == COOP_EV_CUTSCENE) {
        CoopCutscene cs; memset(&cs, 0, sizeof(cs));
        unsigned long dur = coop_events_cutscene_dur(wev->name);
        cs.phase = 1; cs.flags = 1; cs.serial = wev->arg1; cs.cutIdx = 0;
        cs.nameHash = (unsigned int)wev->extra; cs.durMs = (float)dur;
        cs.hx = g_localPos[0]; cs.hy = g_localPos[1]; cs.hz = g_localPos[2]; cs.hyaw = g_localBodyYaw;
        { int n = 0; while (wev->name[n] && n < 47) { cs.name[n] = wev->name[n]; n++; } cs.name[n] = 0; }
        int r = coop_relay_send_cutscene(&g_relay, &cs);
        log_write("[CS] host send name: "); log_write(wev->name); log_write("\n");
        log_hex("[CS] host send serial: ", (uintptr_t)wev->arg1);
        log_hex("[CS] host send dur_ms: ", (uintptr_t)dur);
        log_hex("[CS] host send result: ", (uintptr_t)r);
        if (r == 0) coop_events_cutscene_host_sent(wev->name, wev->arg1, now, dur);
        return r;
    }
    return coop_relay_send_event(&g_relay, wev);
}

// ---- Hero sampler: real OLHero position + OLHeroCamera view angles -> g_localPos* ----
// Offsets verified live in the school scene (probe P, 2026-12-19): OLHero object +0x88 = FVector Location;
// OLHeroCamera object +0x68 = owner OLHero pointer, +0x7C = yaw (deg), +0x80 = pitch (deg).
static volatile uintptr_t g_sampHero = 0, g_sampCam = 0; // also tentative-declared above (comp153)
static volatile unsigned long g_sampScans = 0, g_sampValid = 0, g_sampLastScan = 0;

// Guarded name check: every read goes through safe_read_bytes, because the engine reallocates
// GNames/GObjects during startup and level swaps (an unguarded fname_lookup crashed at DLL+0x3919).
static int samp_name_guarded(uintptr_t obj, const char* want, uintptr_t gnameData, unsigned int gnameNum)
{
    unsigned char b[8];
    if (!safe_read_bytes(obj + 0x50, b, 8)) return 0;
    unsigned int idx = *(unsigned int*)b;
    if (idx == 0 || idx >= gnameNum || !gnameData) return 0;
    uintptr_t ent = 0;
    if (!safe_read_bytes(gnameData + 8 * (uintptr_t)idx, &ent, 8)) return 0;
    if (ent < 0x10000ULL) return 0;
    unsigned char nb[56];
    if (!safe_read_bytes(ent + 0x14, nb, 56)) return 0;
    char nm[56]; int n = 0;
    while (n < 55) { unsigned char c = nb[n]; if (c == 0) break; if (c < 0x20 || c > 0x7E) return 0; nm[n] = (char)c; n++; }
    nm[n] = 0;
    if (n < 4) return 0;
    return str_eq(nm, want);
}

static void samp_rescan(void)
{
    names2_load_globals();
    g_sampScans++;
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) { log_hex("[HERO] scan skipped (tables not ready) gobjNum: ", (uintptr_t)gn); return; }
    uintptr_t hero = 0;
    uintptr_t cams[8]; int ncam = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        if (samp_name_guarded(obj, "OLHero", nd, nn)) { hero = obj; continue; }
        if (samp_name_guarded(obj, "OLHeroCamera", nd, nn)) {
            if (ncam < 8) cams[ncam++] = obj;
            else { for (int k = 0; k < 7; k++) cams[k] = cams[k + 1]; cams[7] = obj; }
        }
    }
    uintptr_t cam = 0;
    for (int k = ncam - 1; k >= 0 && hero; k--) {
        uintptr_t owner = 0;
        if (safe_read_bytes(cams[k] + 0x68, &owner, 8) && owner == hero) { cam = cams[k]; break; }
    }
    g_sampHero = hero; g_sampCam = cam;
    log_hex("[HERO] scan hero: ", hero);
    log_hex("[HERO] scan cam: ", cam);
}

static DWORD WINAPI HeroSamplerThread(LPVOID param)
{
    (void)param;
    while (!g_imageBase) Sleep(100); // set by ModWorkerThread ~800 ms after attach; the globals are not valid before it
    names2_load_globals();
    install_cam_hook();
    install_pup_render_hook(); // comp329: re-apply the mode 11 library frame before the engine render update 0x7288E0
    for (;;) {
        Sleep(100);
        if (g_processEventCount < 100) continue; // engine still starting
        if (!g_gobjData || !g_gnameData || g_gnameNum < 1000) { names2_load_globals(); continue; }
        // comp206: take-over guard. [ctrl+0xC38] is written only inside OLHero init 0xEE9250 (script call). Every change of
        // the controlled hero or of its camera actor [pawn+0x7DFC] is logged ([TAKE]); on a new OLHero the rotator is
        // zeroed (yaw 0) and the load view fix (yaw 0 / pitch -0.5) is applied right away; the pawn is the hero authority.
        {
            static uintptr_t tkPawn = 0, tkCam = 0; static int tkInit = 0;
            uintptr_t ctrl = 0, pawn = 0, camA = 0;
            if (g_imageBase && safe_read_bytes(g_imageBase + 0x219FF58, &ctrl, 8) && ctrl > 0x10000ULL && safe_read_bytes(ctrl + 0xC38, &pawn, 8) && pawn > 0x10000ULL) {
                safe_read_bytes(pawn + 0x7DFC, &camA, 8);
                if (!tkInit) { tkInit = 1; tkPawn = pawn; tkCam = camA; }
                else if (pawn != tkPawn || camA != tkCam) {
                    log_hex("[TAKE] pawn now: ", pawn); log_hex("[TAKE] pawn old: ", tkPawn); log_hex("[TAKE] cam now: ", camA); log_hex("[TAKE] cam old: ", tkCam);
                    int pawnChanged = (pawn != tkPawn);
                    tkPawn = pawn; tkCam = camA;
                    if (samp_name_guarded(pawn, "OLHero", g_gnameData, g_gnameNum)) {
                        g_sampHero = pawn; if (camA) g_sampCam = camA;
                        log_hex("[HERO] scan hero: ", pawn); log_hex("[HERO] scan cam: ", camA); // comp209: keep the [HERO] scan lines fresh for scripts after a take-over
                        // comp210: re-apply the hold only when the HERO changed. A camera-actor-only change (e.g. a lean/peek
                        // swapping the camera) must NOT re-arm the hold.
                        if (pawnChanged) {
                            int z[3] = { 0, 0, 0 }; int w = safe_write_bytes(pawn + 0x94, z, 12);
                            g_viewYaw = 0.0f; g_viewPitch = -0.5f; g_viewState = 1; g_viewSetAt = GetTickCount(); g_viewPawn = pawn;
                            log_hex("[TAKE] fix applied, new hero rot zeroed ok: ", (uintptr_t)(w ? 1 : 0));
                        }
                    }
                }
            }
        }
        uintptr_t hero = g_sampHero, cam = g_sampCam;
        if (!hero || !cam || !samp_name_guarded(hero, "OLHero", g_gnameData, g_gnameNum) || !samp_name_guarded(cam, "OLHeroCamera", g_gnameData, g_gnameNum)) {
            g_sampHero = 0; g_sampCam = 0;
            unsigned long now = GetTickCount();
            if (g_sampLastScan == 0 || now - g_sampLastScan >= 1000) { g_sampLastScan = now; samp_rescan(); }
            continue;
        }
        float loc[3], ang[2];
        if (!safe_read_bytes(hero + 0x88, loc, 12)) continue;
        if (!safe_read_bytes(cam + 0x7C, ang, 8)) continue;
        int ok = 1;
        for (int k = 0; k < 3; k++) if (!(loc[k] > -1.0e7f && loc[k] < 1.0e7f)) ok = 0;
        if (!(ang[0] > -1.0e6f && ang[0] < 1.0e6f && ang[1] > -1000.0f && ang[1] < 1000.0f)) ok = 0;
        if (!ok) continue;
        g_localPos[0] = loc[0]; g_localPos[1] = loc[1]; g_localPos[2] = loc[2];
        g_localYaw = ang[0]; g_localPitch = ang[1];
        { int rot[3]; if (safe_read_bytes(hero + 0x94, rot, 12) && rot[1] > -200000 && rot[1] < 200000) g_localBodyYaw = (float)rot[1] * (360.0f / 65536.0f); }
        // comp199: auto load-view fix at the school corridor spawn: zero the hero rotator (yaw 0), hold yaw 0 / pitch -0.5
        {
            // comp210: hold applied ONCE per hero at the corridor spawn (g_viewPawn); never re-armed after a release for the same hero
            if (loc[0] > -1867.0f && loc[0] < -1827.0f && loc[1] > -5.0f && loc[1] < 35.0f && g_viewPawn != hero) { // loc is in world units (m)
                g_viewPawn = hero;
                int z[3] = { 0, 0, 0 }; int w = safe_write_bytes(hero + 0x94, z, 12);
                g_viewYaw = 0.0f; g_viewPitch = -0.5f; g_viewState = 1; g_viewSetAt = GetTickCount();
                log_hex("[VIEW] auto at load, hero rot zeroed ok: ", (uintptr_t)(w ? 1 : 0)); log_hex("[VIEW] hero: ", hero);
            }
        }
        // comp210: release the hold when a peek/lean is active: Q/E (DIK 0x10/0x12, OLA_LeanLeft/Right) -> OLHero lean 0xED8750
        // (called from 0xED9620 in the hero tick) -> hero+0x78C0 (lateral lean offset) and hero+0x78C4 (tilt amount, float; subtracted from the roll in 0xF07C30)
        if (g_viewState == 1 && GetTickCount() - g_viewSetAt > 400) {
            float lean[2] = { 0.0f, 0.0f };
            if (safe_read_bytes(hero + 0x78C0, lean, 8) && (lean[0] > 0.001f || lean[0] < -0.001f || lean[1] > 0.001f || lean[1] < -0.001f)) {
                view_release(); log_write("[VIEW] released by lean/peek (hero+0x78C0/0x78C4)");
            }
        }
        // comp211: [VW] log every 100 ms while the hold is active and for 2 s after the release: state, hero lean values
        // (hero+0x78C0 lateral, hero+0x78C4 tilt), camera pose yaw/pitch/roll (+0x7C/+0x80/+0x84). Proves what Q/E do.
        // comp212: release on real keys via the Windows async key state (the game's key path does not pass our DI hooks):
        // W 0x57, A 0x41, S 0x53, D 0x44, Q 0x51 (lean left), E 0x45 (lean right)
        if (g_viewState == 1 && GetTickCount() - g_viewSetAt > 400) {
            // comp217: only keys sent to THIS game window count (on one PC a key pressed in the other instance is in the global key state too)
            static void* (WINAPI *pGfw)(void) = 0; static unsigned int (WINAPI *pGwtp)(void*, unsigned int*) = 0; static int fgInit = 0;
            if (!fgInit) { fgInit = 1; HMODULE ufg = GetModuleHandleA("user32.dll"); if (!ufg) ufg = LoadLibraryA("user32.dll"); if (ufg) { pGfw = (void* (WINAPI*)(void))GetProcAddress(ufg, "GetForegroundWindow"); pGwtp = (unsigned int (WINAPI*)(void*, unsigned int*))GetProcAddress(ufg, "GetWindowThreadProcessId"); } }
            int fgOurs = 1;
            if (pGfw && pGwtp) { fgOurs = 0; void* fgw = pGfw(); unsigned int fpid = 0; if (fgw) { pGwtp(fgw, &fpid); fgOurs = (fpid == GetCurrentProcessId()); } }
            if (fgOurs) {
                const int vks[6] = { 0x57, 0x41, 0x53, 0x44, 0x51, 0x45 };
                for (int vi = 0; vi < 6; vi++) if (vw_key_down(vks[vi])) { view_release(); log_hex("[VIEW] released by async key vk: ", (uintptr_t)vks[vi]); break; }
            }
        }
        {
            static unsigned long vwUntil = 0;
            if (g_viewState != 0) vwUntil = GetTickCount() + 2000UL;
            if (GetTickCount() < g_vwExtra) vwUntil = g_vwExtra;
            if (GetTickCount() < vwUntil && hero && cam) {
                log_hex("[VW] vkQ: ", (uintptr_t)vw_key_down(0x51)); log_hex("[VW] vkE: ", (uintptr_t)vw_key_down(0x45));
                float lean[2] = { 0.0f, 0.0f }; float cr[3] = { 0.0f, 0.0f, 0.0f };
                safe_read_bytes(hero + 0x78C0, lean, 8);
                safe_read_bytes(cam + 0x7C, cr, 12);
                log_hex("[VW] state: ", (uintptr_t)g_viewState); log_hex("[VW] lean78C0*100: ", (uintptr_t)(long)(lean[0] * 100.0f)); log_hex("[VW] tilt78C4*100: ", (uintptr_t)(long)(lean[1] * 100.0f));
                log_hex("[VW] cam yaw*100: ", (uintptr_t)(long)(cr[0] * 100.0f)); log_hex("[VW] cam pitch*100: ", (uintptr_t)(long)(cr[1] * 100.0f)); log_hex("[VW] cam roll*100: ", (uintptr_t)(long)(cr[2] * 100.0f));
                unsigned char st3[4] = { 0, 0, 0, 0 }; float cv[2] = { 0.0f, 0.0f };
                safe_read_bytes(hero + 0x7F0, st3, 4); safe_read_bytes(hero + 0x907C, cv, 4); safe_read_bytes(hero + 0x9094, cv + 1, 4);
                log_hex("[VW] st7F0: ", st3[0]); log_hex("[VW] st7F1: ", st3[1]); log_hex("[VW] st7F2: ", st3[2]);
                log_hex("[VW] cv907C*100: ", (uintptr_t)(long)(cv[0] * 100.0f)); log_hex("[VW] cv9094*100: ", (uintptr_t)(long)(cv[1] * 100.0f));
            }
        }
        // comp206: release the view hold when the hero actually moves (any walk input path): > 0.2 m between samples
        {
            static float lx = 0.0f, ly = 0.0f, lz = 0.0f; static int have = 0, mvCnt = 0;
            if (g_viewState == 1 && GetTickCount() - g_viewSetAt > 1500) {
                if (have) {
                    float dx = loc[0] - lx, dy = loc[1] - ly, dz = loc[2] - lz;
                    if (dx * dx + dy * dy + dz * dz > 0.0009f) mvCnt++; else mvCnt = 0;
                    if (mvCnt >= 4) { view_release(); log_write("[VIEW] released by walk (sustained hero move)"); mvCnt = 0; }
                }
                have = 1; lx = loc[0]; ly = loc[1]; lz = loc[2];
            } else { have = 0; mvCnt = 0; }
        }
        if (!g_localPosValid) {
            log_write("[HERO] sampler live");
            log_hex("[HERO] hero obj: ", hero);
            log_hex("[HERO] cam obj: ", cam);
        }
        g_localPosValid = 1;
        g_sampValid++;
    }
}

// ================= Story gate helpers (comp70) =================
// Radius setting: probe file command `sgate=<cm>` (0 = off). Distance is measured on the synced
// positions (x*100 units): local position vs every seen remote player slot. The host holds
// kind 3 (story) events and blocks the matching ProcessEvent call while a connected player
// (coop_relay_player_count > 0) is farther than the radius.
static int g_gateLockLog = 0; // 0 unknown, 1 open, 2 locked
static int g_gateHeld = 0;
static CoopWorldEvent g_gateHeldEv;
static unsigned long g_gateHeldAt = 0;
static int g_gateHeld2 = 0; // comp94: held checkpoint event (kind 2), sent when the gate opens, never pauses the host
static CoopWorldEvent g_gateHeldEv2;
void gate_console(const char* buf)
{
    int at = 0;
    gate_mat_console(buf); // comp85: mathold= / matmode= / matstat
    if (pc_find(buf, "sgate=", &at)) {
        uintptr_t v = 0;
        if (pc_parse_num(buf + at, 10, &v)) {
            g_gateR100 = (long)(v * 100);
            log_hex("[GATE] radius cm: ", (uintptr_t)v);
            g_gateLockLog = 0;
        } else log_write("[GATE] bad radius");
    }
}
// Use 64-bit math: on Windows long is 32-bit and dx*dx overflows past ~460 units (comp77 bug:
// a 3.3 m distance printed as far dist cm 0xA3D70A).
static long long gate_isqrt(long long x)
{
    long long r = 0, bit = 1;
    while (bit < (1LL << 30) && bit * bit <= x) bit <<= 1;
    for (bit >>= 1; bit; bit >>= 1) { if ((r + bit) * (r + bit) <= x) r += bit; }
    return r;
}
static long long gate_peer_dist(long* which)
{
    int any = 0; long long far2 = 0; long slot = -1;
    long long lx = (long long)(g_localPos[0] * 100.0f), ly = (long long)(g_localPos[1] * 100.0f), lz = (long long)(g_localPos[2] * 100.0f);
    for (int s = 0; s < COOP_MAX_PLAYERS; s++) {
        if (!g_remoteStateSeen[s]) continue;
        long long dx = (long long)(g_remoteStates[s].pos[0] * 100.0f) - lx;
        long long dy = (long long)(g_remoteStates[s].pos[1] * 100.0f) - ly;
        long long dz = (long long)(g_remoteStates[s].pos[2] * 100.0f) - lz;
        long long d2 = dx * dx + dy * dy + dz * dz;
        any = 1;
        if (d2 >= far2) { far2 = d2; slot = s; }
    }
    if (which) *which = slot;
    if (!any) return -1;
    return gate_isqrt(far2);
}
static int gate_is_trigger_touch(void* pObject, void* pFunction)
{
    if (!pObject || !pFunction) return 0;
    if (!(g_gnameData && g_gnameNum > 1000)) return 0;
    uintptr_t cp = 0;
    if (!safe_read_bytes((uintptr_t)pObject + 0x58, &cp, 8) || cp < 0x10000ULL) return 0;
    char cn[56]; cn[0] = 0;
    if (pc_obj_name_guarded(cp, g_gnameData, g_gnameNum, cn, 56) <= 0) return 0;
    if (!str_eq(cn, "Trigger") && !str_eq(cn, "SeqAct_Interp") && !str_eq(cn, "MatineeActor") && !str_eq(cn, "InterpActor")) return 0;
    char fn[56]; fn[0] = 0;
    if (pc_obj_name_guarded((uintptr_t)pFunction, g_gnameData, g_gnameNum, fn, 56) <= 0) return 0;
    if (str_eq(cn, "Trigger")) return str_eq(fn, "Touch") ? 1 : 0;
    // comp89d: the door InterpActor gets ProcessEvent "InterpolationStarted" at the moment the door
    // starts to move (pw watch: 2 calls at the start, 1 at the end). Hold that call while locked and
    // replay it (with parms) when the gate opens; the InterpActor then starts its interpolation.
    if (str_eq(cn, "InterpActor")) return str_eq(fn, "InterpolationStarted") ? 1 : 0;
    // Blocked Trigger.Touch / SeqEvent_Touch.Activated / TieWrap.Activated / SeqAct_Interp.Activated did
    // NOT stop the door matinee (comp77c/d/e): it starts natively right after the touch, before
    // SeqAct_Interp.Activated. So also drop MatineeActor.Update while locked (mode 2, no replay:
    // the native tick calls Update again once the gate is open).
    if (str_eq(cn, "SeqAct_Interp")) return str_eq(fn, "Activated") ? 1 : 0;
    return str_eq(fn, "Update") ? 2 : 0;
}
// ================= Native matinee hold (comp85) =================
// The door matinee does not start by a script call: the MatineeActor/InterpActor stream in and the
// matinee plays from native code (comp77c/f: InterpolationStarted fires even when Trigger.Touch and
// SeqAct_Interp.Activated are blocked). comp84e/85: MatineeActor +0x254 = PlayRate (float), +0x258 =
// Position (float seconds), +0x250 = play flag. While the gate is locked the host writes PlayRate 0
// on every live MatineeActor so its time does not advance; when the client is close the saved rate
// is written back and the matinee plays on. The host keeps ticking (not paused): only this actor's
// matinee time is held.
#define GATE_MAT_MAX 8
static uintptr_t g_gateMatObj[GATE_MAT_MAX];
static uintptr_t g_gateMatCls[GATE_MAT_MAX];
static float g_gateMatRate[GATE_MAT_MAX];
static int g_gateMatFrozen[GATE_MAT_MAX];
static int g_gateMatN = 0;
static int g_gateMatLog = 0;
static uintptr_t g_gateMatCp = 0;
static int g_gateMatCpIsMat = 0;
static int gate_mat_alive(int i)
{
    // the actor may have been freed by a checkpoint reload: verify its class pointer before a write
    uintptr_t cp = 0;
    if (!g_gateMatObj[i]) return 0;
    if (!safe_read_bytes(g_gateMatObj[i] + 0x58, &cp, 8) || cp != g_gateMatCls[i]) {
        g_gateMatObj[i] = 0; g_gateMatFrozen[i] = 0;
        return 0;
    }
    return 1;
}
static int gate_mat_is_locked(void) { return (g_gateMatForce || gate_locked()) ? 1 : 0; }
// Mode 3 (comp88): hold the time value itself. The matinee tick ignores PlayRate (+0x254) and the
// play flag (+0x250) (comp85c/87), but it advances Position (+0x258) every frame. A 1 kHz writer
// thread writes the saved Position back, so the time stays where it was; the release stops the
// writer and the matinee plays on from the saved Position.
static float g_gateMatPos[GATE_MAT_MAX];
static int g_gateMatThr = 0;
static DWORD WINAPI gate_mat_hold_thread(LPVOID p)
{
    (void)p;
    for (;;) {
        int any = 0;
        for (int i = 0; i < g_gateMatN; i++) {
            if (g_gateMatMode != 3 || !g_gateMatFrozen[i] || !gate_mat_alive(i)) continue;
            float v = g_gateMatPos[i];
            if (safe_write_bytes(g_gateMatObj[i] + 0x258, &v, 4)) any = 1;
        }
        if (!any) Sleep(2); else Sleep(0);
    }
    return 0;
}
// Fallback (comp90), made small (comp92): the host world is paused ONLY while a story gate is
// waiting (a story event is held or a trigger call was blocked: g_gateHeld / g_gatePend) AND a
// peer is outside the radius. Free walking is never paused (no pause on distance alone). The game
// thread is suspended and resumed when all peers are inside the radius; the relay thread keeps
// running (it polls the distance). Cap: after g_gatePauseCap ms (30 s) the world resumes with the
// event still held, so a peer that never arrives cannot lock the host forever.
static void gate_pause_poll(void)
{
    if (g_dbgNoGate) return;
    if (g_coopRole != 1 || !g_gatePauseEnable || g_gateR100 <= 0 || !g_localPosValid) return;
    unsigned long now = GetTickCount();
    int waiting = (g_gateHeld || g_gatePend);
    if (!waiting) g_gatePauseDone = 0;
    int want = waiting && !g_gatePauseDone && gate_locked();
    if (g_gatePaused && want && (now - g_gatePauseStart) >= g_gatePauseCap) {
        // cap reached: resume, keep the event held, do not pause again for this hold
        ResumeThread(g_gateGThr);
        g_gatePaused = 0;
        g_gatePauseDone = 1;
        log_hex("[GATE] host world resume (pause cap ms): ", (uintptr_t)(now - g_gatePauseStart));
        log_write("[GATE] host world cap: event stays held\n");
        return;
    }
    if (want && !g_gatePaused) {
        if (!g_gameTid) return;
        if (!g_gateGThr || g_gateGThrId != g_gameTid) { g_gateGThr = OpenThread(THREAD_SUSPEND_RESUME, 0, g_gameTid); g_gateGThrId = g_gameTid; }
        if (!g_gateGThr) return;
        if (SuspendThread(g_gateGThr) != (DWORD)-1) {
            g_gatePaused = 1; g_gatePauseStart = now;
            log_write("[GATE] host world pause (game thread suspended)\n");
            log_hex("[GATE] gate wait held: ", (uintptr_t)(g_gateHeld ? 1 : 0));
            log_hex("[GATE] gate wait pend: ", (uintptr_t)(g_gatePend ? 1 : 0));
        }
    } else if (!want && g_gatePaused) {
        ResumeThread(g_gateGThr);
        g_gatePaused = 0;
        log_hex("[GATE] host world resume (game thread resumed) ms: ", (uintptr_t)(now - g_gatePauseStart));
    }
}
// comp92b: the relay loop can stall a few seconds (event module work: the comp92b run showed a 4 s
// stall, so the pause came 4 s late and the matinee had already started). This small thread polls
// the pause condition every 2 ms so the game thread is suspended right after the trigger block.
static DWORD WINAPI gate_pause_thread(LPVOID p)
{
    (void)p;
    for (;;) {
        Sleep(2);
        if (g_coopRole == 1 && g_gateR100 > 0) gate_pause_poll();
    }
    return 0;
}
static void gate_mat_freeze(void)
{
    if (g_gateMatMode == 4) return;
    for (int i = 0; i < g_gateMatN; i++) {
        if (g_gateMatFrozen[i] || !gate_mat_alive(i)) continue;
        if (g_gateMatMode == 3) {
            float pos = 0;
            if (!safe_read_bytes(g_gateMatObj[i] + 0x258, &pos, 4)) continue;
            g_gateMatPos[i] = pos;
            if (!g_gateMatThr) { g_gateMatThr = 1; CreateThread(NULL, 0, gate_mat_hold_thread, NULL, 0, NULL); }
        } else {
            int ok = 1;
            if (g_gateMatMode != 0) { int zero = 0; ok = safe_write_bytes(g_gateMatObj[i] + 0x250, &zero, 4); } // play flag off
            if (g_gateMatMode != 1) { float zero = 0.0f; safe_write_bytes(g_gateMatObj[i] + 0x254, &zero, 4); }   // PlayRate 0
            if (!ok) continue;
        }
        g_gateMatFrozen[i] = 1;
        if (g_gateMatLog < 20) { g_gateMatLog++; log_hex("[GATE] matinee hold obj: ", g_gateMatObj[i]); }
    }
}
static void gate_mat_release(void)
{
    for (int i = 0; i < g_gateMatN; i++) {
        if (!g_gateMatFrozen[i] || !gate_mat_alive(i)) { g_gateMatFrozen[i] = 0; continue; }
        if (g_gateMatMode == 3) {
            g_gateMatFrozen[i] = 0;
            float pos = 0;
            safe_read_bytes(g_gateMatObj[i] + 0x258, &pos, 4);
            log_hex("[GATE] matinee release obj: ", g_gateMatObj[i]);
            log_hex("[GATE] matinee release pos*1000: ", (uintptr_t)(long)(pos * 1000.0f));
            continue;
        }
        int ok = 1;
        if (g_gateMatMode != 0) { int one = 1; ok = safe_write_bytes(g_gateMatObj[i] + 0x250, &one, 4); }      // play flag on
        if (g_gateMatMode != 1) { float r = g_gateMatRate[i]; safe_write_bytes(g_gateMatObj[i] + 0x254, &r, 4); }
        if (!ok) continue;
        g_gateMatFrozen[i] = 0;
        if (g_gateMatLog < 40) { g_gateMatLog++; log_hex("[GATE] matinee release obj: ", g_gateMatObj[i]); }
    }
}
static int gate_mat_any_frozen(void)
{
    for (int i = 0; i < g_gateMatN; i++) if (g_gateMatFrozen[i]) return 1;
    return 0;
}
// 300 ms host poll (and every host ProcessEvent): freeze while locked, release when open.
static void gate_mat_poll(void)
{
    if (g_dbgNoGate) return;
    if (!(g_gateMatForce || (g_gateR100 > 0 && g_coopRole == 1 && g_localPosValid))) return;
    if (gate_mat_is_locked()) {
        // freeze any known matinee that is still playing (started after the gate closed)
        for (int i = 0; i < g_gateMatN; i++) {
            unsigned int fl = 0;
            if (g_gateMatFrozen[i] || !gate_mat_alive(i)) continue;
            if (safe_read_bytes(g_gateMatObj[i] + 0x250, &fl, 4) && (fl & 1)) gate_mat_freeze();
        }
    } else if (gate_mat_any_frozen()) gate_mat_release();
}
// Register a new MatineeActor object (host, sgate on); freeze it at once when the gate is locked.
static void gate_mat_tick(void* pObject)
{
    uintptr_t obj = (uintptr_t)pObject;
    if (obj < 0x10000ULL) return;
    gate_mat_poll();
    for (int i = 0; i < g_gateMatN; i++) if (g_gateMatObj[i] == obj) return;
    uintptr_t cp = 0;
    if (!safe_read_bytes(obj + 0x58, &cp, 8) || cp < 0x10000ULL) return;
    if (cp != g_gateMatCp) {
        int isMat = 0;
        names2_load_globals();
        char cn[56]; cn[0] = 0;
        if (g_gnameData && g_gnameNum > 1000 && pc_obj_name_guarded(cp, g_gnameData, g_gnameNum, cn, 56) > 0) isMat = str_eq(cn, "MatineeActor");
        g_gateMatCp = cp; g_gateMatCpIsMat = isMat;
    }
    if (!g_gateMatCpIsMat) return;
    if (g_gateMatN >= GATE_MAT_MAX) return;
    float r = 0;
    if (!safe_read_bytes(obj + 0x254, &r, 4)) return;
    g_gateMatObj[g_gateMatN] = obj; g_gateMatCls[g_gateMatN] = cp; g_gateMatRate[g_gateMatN] = r; g_gateMatFrozen[g_gateMatN] = 0; g_gateMatN++;
    // comp89: when a pew watch is armed (probe test), also watch the matinee actor's calls in slot 4
    if (g_peWatch[0] && !g_peWatch[3]) g_peWatch[3] = obj;
    log_hex("[GATE] matinee seen obj: ", obj);
    log_hex("[GATE] matinee rate*1000: ", (uintptr_t)(long)(r * 1000.0f));
    if (g_gateMatMode != 4 && gate_mat_is_locked()) gate_mat_freeze();
}
// Probe commands for the matinee hold tests (comp85/87/88): mathold=<0|1>, matmode=<0|1|2|3>, matstat.
static void gate_mat_console(const char* buf)
{
    int at = 0;
    if (pc_find(buf, "mathold=", &at)) {
        uintptr_t v = 0;
        if (pc_parse_num(buf + at, 10, &v)) { g_gateMatForce = v ? 1 : 0; log_hex("[GATE] mathold: ", (uintptr_t)g_gateMatForce); }
    }
    if (pc_find(buf, "matmode=", &at)) {
        uintptr_t v = 0;
        if (pc_parse_num(buf + at, 10, &v)) { g_gateMatMode = (int)v; log_hex("[GATE] matmode: ", (uintptr_t)g_gateMatMode); }
    }
    if (pc_find(buf, "gpause=", &at)) {
        uintptr_t v = 0;
        if (pc_parse_num(buf + at, 10, &v)) { g_gatePauseEnable = v ? 1 : 0; log_hex("[GATE] gpause: ", (uintptr_t)g_gatePauseEnable); }
    }
    if (pc_find(buf, "gcap=", &at)) {
        uintptr_t v = 0;
        if (pc_parse_num(buf + at, 10, &v)) { g_gatePauseCap = (unsigned long)v; log_hex("[GATE] gcap ms: ", (uintptr_t)g_gatePauseCap); }
    }
    if (pc_find(buf, "matstat", &at)) {
        log_hex("[GATE] mat n: ", (uintptr_t)g_gateMatN);
        for (int i = 0; i < g_gateMatN; i++) {
            unsigned int fl = 0; float r = 0, pos = 0;
            safe_read_bytes(g_gateMatObj[i] + 0x250, &fl, 4);
            safe_read_bytes(g_gateMatObj[i] + 0x254, &r, 4);
            safe_read_bytes(g_gateMatObj[i] + 0x258, &pos, 4);
            log_hex("[GATE] mat obj: ", g_gateMatObj[i]);
            log_hex("[GATE] mat frozen: ", (uintptr_t)g_gateMatFrozen[i]);
            log_hex("[GATE] mat flag: ", (uintptr_t)fl);
            log_hex("[GATE] mat rate*1000: ", (uintptr_t)(long)(r * 1000.0f));
            log_hex("[GATE] mat pos*1000: ", (uintptr_t)(long)(pos * 1000.0f));
        }
    }
}
static int gate_locked(void)
{
    if (g_gateR100 <= 0) return 0;
    if (g_coopRole != 1) return 0; // host only
    if (!g_localPosValid) return 0;
    // comp94: at the main menu the hero sits at (0, -5, 1985) game units (= x*100 0, -500, 198500, see
    // AutoMenuThread; the first try compared the x*100 values and missed). With sgate set in coop.ini the
    // gate was armed there and blocked/paused the menu matinee while the client was far.
    if (g_localPos[0] > -1.0f && g_localPos[0] < 1.0f && g_localPos[1] > -6.0f && g_localPos[1] < -4.0f &&
        g_localPos[2] > 1984.0f && g_localPos[2] < 1986.0f) return 0;
    int peers = coop_relay_player_count(&g_relay);
    if (peers <= 0) return 0;      // nobody connected: no hold
    long which = -1;
    long long d = gate_peer_dist(&which);
    if (d < 0) return 0;           // connected but no position yet
    int locked = (d > g_gateR100) ? 1 : 0;
    int st = locked ? 2 : 1;
    if (st != g_gateLockLog) {
        g_gateLockLog = st;
        log_hex("[GATE] lock state: ", (uintptr_t)st);
        log_hex("[GATE] far peer slot: ", (uintptr_t)(which < 0 ? 0 : which));
        log_hex("[GATE] far dist cm: ", (uintptr_t)(d / 100));
        log_hex("[GATE] radius cm: ", (uintptr_t)(g_gateR100 / 100));
        log_hex("[GATE] peers: ", (uintptr_t)peers);
    }
    return locked;
}

// ================= Auto menu bot (comp70+): clicks past logos and menu on its own =================
// Env OL2COOP_AUTO_MENU=1. Works in two steps:
//  1) wait for the menu state (hero sampler valid at the menu hero position 0,-500,198500), then
//     wait for the MAIN menu: the game resizes its window from the launch size (-ResX/-ResY) to the
//     saved profile size when the startup logos end (fallback: 16 s after the menu state). No blind
//     waiting: no click before that.
//  2) click the menu by the old proven recipe: fake cursor position (GetCursorPos hook) + a real
//     mouse button on the game window (SendInput, only when our own window is foreground; brief
//     focus grab if needed). Click points are fractions of the client rect (per 10000) re-read
//     before every click, so a moved or resized window is fine. Retry rounds until the school
//     start shows up in the hero position.
static const int g_amFrac[4][2] = { { 5422, 5270 }, { 4208, 4509 }, { 4998, 7709 }, { 4998, 7709 } };
static int g_amIdx = 0, g_amRounds = 0, g_amMenuLogged = 0, g_amSchoolLogged = 0, g_amClicks = 0, g_amSkipDone = 0;
static unsigned long g_amStart = 0, g_amLastClick = 0, g_amMenuSince = 0;
static long g_amLaunchW = 0, g_amLaunchH = 0;
typedef long long (WINAPI *fn_amEnum)(void*, long long);
typedef struct { long left, top, right, bottom; } AMRECT;
typedef struct { unsigned long type; unsigned long pad; long dx; long dy; unsigned long mouseData; unsigned long dwFlags; unsigned long time; unsigned long pad2; unsigned long long extra; } AMINPUT;
static void* (WINAPI *pamEnumWindows)(fn_amEnum, long long) = 0;
static DWORD (WINAPI *pamGetPid)(void*, DWORD*) = 0;
static BOOL (WINAPI *pamIsVis)(void*) = 0;
static BOOL (WINAPI *pamGetRect)(void*, void*) = 0;
static BOOL (WINAPI *pamGetClientRect)(void*, void*) = 0;
static BOOL (WINAPI *pamClientToScreen)(void*, long*) = 0;
static void* (WINAPI *pamGetForeground)(void) = 0;
static BOOL (WINAPI *pamSetForeground)(void*) = 0;
static unsigned int (WINAPI *pamSendInput)(unsigned int, void*, int) = 0;
static int (WINAPI *pamGetSysMetrics)(int) = 0;
static void* g_amBest = 0;
static long g_amBestArea = 0;
static long long WINAPI am_enum_proc(void* h, long long l)
{
    DWORD pid = 0;
    (void)l;
    if (!pamGetPid || !pamIsVis || !pamGetRect) return 1;
    pamGetPid(h, &pid);
    if (pid == GetCurrentProcessId() && pamIsVis(h)) {
        AMRECT r;
        if (pamGetRect(h, &r)) {
            long a = (long)(r.right - r.left) * (long)(r.bottom - r.top);
            if (a > g_amBestArea) { g_amBestArea = a; g_amBest = h; }
        }
    }
    return 1;
}
static void am_find_window(void)
{
    g_amBest = 0; g_amBestArea = 0;
    if (pamEnumWindows) pamEnumWindows(am_enum_proc, 0);
}
static void am_client_size(long* w, long* h)
{
    AMRECT cr; cr.left = 0; cr.top = 0; cr.right = 0; cr.bottom = 0;
    *w = 0; *h = 0;
    am_find_window();
    if (!g_amBest || !pamGetClientRect) return;
    if (pamGetClientRect(g_amBest, &cr)) { *w = cr.right - cr.left; *h = cr.bottom - cr.top; }
}
static int am_send_click(long sx, long sy)
{
    if (!pamSendInput || !pamGetSysMetrics) return 0;
    // virtual desktop (both monitors): SM_XVIRTUALSCREEN 76, SM_YVIRTUALSCREEN 77, SM_CXVIRTUALSCREEN 78, SM_CYVIRTUALSCREEN 79
    long vx = pamGetSysMetrics(76), vy = pamGetSysMetrics(77), vw = pamGetSysMetrics(78), vh = pamGetSysMetrics(79);
    if (vw <= 1 || vh <= 1) return 0;
    long ax = (long)(((sx - vx) * 65535) / (vw - 1)), ay = (long)(((sy - vy) * 65535) / (vh - 1));
    AMINPUT in[2];
    memset(&in, 0, sizeof(in));
    in[0].type = 0; in[0].dx = ax; in[0].dy = ay; in[0].dwFlags = 0x0001UL | 0x8000UL | 0x4000UL; // MOVE | ABSOLUTE | VIRTUALDESK
    in[1].type = 0; in[1].dx = ax; in[1].dy = ay; in[1].dwFlags = 0x0002UL | 0x8000UL | 0x4000UL; // LEFTDOWN
    unsigned int r1 = pamSendInput(2, in, (int)sizeof(AMINPUT));
    Sleep(70);
    AMINPUT up;
    memset(&up, 0, sizeof(up));
    up.type = 0; up.dx = in[0].dx; up.dy = in[0].dy; up.dwFlags = 0x0004UL | 0x8000UL | 0x4000UL; // LEFTUP
    pamSendInput(1, &up, (int)sizeof(AMINPUT));
    return r1 == 2 ? 1 : 0;
}
static int am_click_frac(int fxi, int fyi);
static int am_click(int idx)
{
    am_find_window();
    if (!g_amBest) { log_write("[AM] no game window yet"); return 0; }
    AMRECT cr; cr.left = 0; cr.top = 0; cr.right = 0; cr.bottom = 0;
    if (!pamGetClientRect || !pamGetClientRect(g_amBest, &cr)) return 0;
    long w = cr.right - cr.left, h = cr.bottom - cr.top;
    if (w <= 0 || h <= 0) return 0;
    return am_click_frac(g_amFrac[idx][0], g_amFrac[idx][1]);
}
static int am_click_frac(int fxi, int fyi)
{
    am_find_window();
    if (!g_amBest) return 0;
    AMRECT cr; cr.left = 0; cr.top = 0; cr.right = 0; cr.bottom = 0;
    if (!pamGetClientRect || !pamGetClientRect(g_amBest, &cr)) return 0;
    long w = cr.right - cr.left, h = cr.bottom - cr.top;
    if (w <= 0 || h <= 0) return 0;
    long cx = ((long)fxi * w + 5000) / 10000;
    long cy = ((long)fyi * h + 5000) / 10000;
    long pt[2]; pt[0] = 0; pt[1] = 0;
    if (!pamClientToScreen || !pamClientToScreen(g_amBest, pt)) return 0;
    long sx = pt[0] + cx, sy = pt[1] + cy;
    g_cursorX = sx; g_cursorY = sy; g_useCursor = 1; // fake cursor for the game's GetCursorPos
    void* fg = pamGetForeground ? pamGetForeground() : g_amBest;
    if (fg != g_amBest) {
        log_write("[AM] focus grab");
        if (pamSetForeground) pamSetForeground(g_amBest);
        Sleep(150);
        fg = pamGetForeground ? pamGetForeground() : g_amBest;
        if (fg != g_amBest) { log_write("[AM] focus busy, click skipped"); return 0; }
    }
    mq_push(12, 0x80UL); // DIMOFS_BUTTON0 down (old drive shape)
    g_injMouseBtn = 1;
    int ok = am_send_click(sx, sy);
    mq_push(12, 0);
    g_injMouseBtn = 0;
    g_amClicks++;
    log_hex("[AM] click n: ", (uintptr_t)g_amClicks);
    log_hex("[AM] click client x: ", (uintptr_t)cx);
    log_hex("[AM] click client y: ", (uintptr_t)cy);
    log_hex("[AM] click screen x: ", (uintptr_t)sx);
    log_hex("[AM] click screen y: ", (uintptr_t)sy);
    log_hex("[AM] click client w: ", (uintptr_t)w);
    log_hex("[AM] click client h: ", (uintptr_t)h);
    log_hex("[AM] click sent: ", (uintptr_t)ok);
    return ok;
}
static void wd_hex(char* b, size_t* o, const char* key, unsigned long v)
{
    while (*key && *o < 150) b[(*o)++] = *key++;
    for (int i = 0; i < 8 && *o < 155; i++) { int n = (int)((v >> (28 - 4 * i)) & 0xF); b[(*o)++] = (char)(n < 10 ? ('0' + n) : ('A' + n - 10)); }
    b[(*o)++] = ' ';
}
static void wd_dec(char* b, size_t* o, const char* key, unsigned long v)
{
    while (*key && *o < 150) b[(*o)++] = *key++;
    char t[12]; int n = 0;
    do { t[n++] = (char)('0' + (v % 10)); v /= 10; } while (v && n < 11);
    while (n > 0 && *o < 158) b[(*o)++] = t[--n];
    b[(*o)++] = ' ';
}
static DWORD WINAPI watchdog_thread(LPVOID p)
{
    (void)p;
    unsigned long prevIter = 0, prevTick = 0, itSeen = 0, itAt = 0, slowAt = 0, hbAt = 0;
    for (;;) {
        Sleep(250);
        unsigned long nowMs = GetTickCount();
        unsigned long it = g_wdIter, tk = g_processEventCount;
        int stuck = (it == prevIter && it != 0), gfr = (tk == prevTick);
        prevIter = it; prevTick = tk;
        if (it != itSeen) { itSeen = it; itAt = nowMs; } // comp324: time of the last runtime-loop iteration advance
        unsigned long age = (itAt && nowMs > itAt) ? (nowMs - itAt) : 0;
        int slow = (it != 0 && age >= 1000);
        // comp325: cooperative recovery. After 1000 ms in one stage raise the yield flag; clear it on the first
        // tick that sees the loop advance. Sync/pose/send work in the loop never checks the flag.
        if (slow && !g_wdAbort) {
            g_wdSlowStage = g_wdStage; g_wdRecoverN++; g_wdAbort = 1;
            char ab[160]; size_t ao = 0; const char* aa = "[WD] ABORT "; while (*aa) ab[ao++] = *aa++;
            wd_hex(ab, &ao, "s=", g_wdStage); wd_hex(ab, &ao, "age=", age); wd_hex(ab, &ao, "r=", g_wdRecoverN); wd_hex(ab, &ao, "n=", g_wdIter); ab[ao] = '\0'; log_write(ab);
        } else if (!slow && g_wdAbort) {
            g_wdAbort = 0;
            char rb[160]; size_t ro = 0; const char* ra = "[WD] RECOVERED "; while (*ra) rb[ro++] = *ra++;
            wd_hex(rb, &ro, "s=", g_wdSlowStage); wd_hex(rb, &ro, "n=", g_wdRecoverN); wd_dec(rb, &ro, "ms=", nowMs); rb[ro] = '\0'; log_write(rb);
        }
        if (slow) { // comp325: keep one heartbeat per second while slow (the SLOW line carries the detail)
            if (hbAt != 0 && (nowMs - hbAt) < 1000) continue;
            hbAt = nowMs;
        } else hbAt = 0;
        char b[192]; size_t o = 0;
        const char* a = stuck ? "[WD] STUCK " : gfr ? "[WD] GAMEFROZEN " : "[WD] ok ";
        while (*a) b[o++] = *a++;
        wd_hex(b, &o, "t=", tk);
        wd_hex(b, &o, "i=", it);
        wd_hex(b, &o, "s=", g_wdStage);
        wd_hex(b, &o, "r=", g_wdRelay);
        wd_hex(b, &o, "e=", g_wdEvt);
        wd_hex(b, &o, "l=", g_wdLabel);
        wd_hex(b, &o, "p=", g_wdSpawn);
        wd_hex(b, &o, "st=", g_wdState);
        wd_hex(b, &o, "m=", g_wdMenu);
        wd_hex(b, &o, "v=", (unsigned long)g_localPosValid);
        wd_dec(b, &o, "ms=", GetTickCount());
        b[o] = '\0';
        log_write(b);
        if (it != 0 && age >= 2000 && (nowMs - slowAt) >= 1000) { // comp324/comp325: one SLOW line per second while the runtime loop stays in one stage (>= 2000 ms)
            slowAt = nowMs; char sb[192]; size_t so = 0; const char* sa = "[WD] SLOW "; while (*sa) sb[so++] = *sa++;
            wd_hex(sb, &so, "s=", g_wdStage); wd_hex(sb, &so, "age=", age); wd_hex(sb, &so, "tx=", g_coopTxStates); wd_hex(sb, &so, "rx=", g_coopRxStates); wd_hex(sb, &so, "t=", tk); wd_hex(sb, &so, "ms=", nowMs); sb[so] = '\0'; log_write(sb);
        }
    }
    return 0;
}

static DWORD WINAPI AutoMenuThread(LPVOID param)
{
    (void)param;
    HMODULE u32 = GetModuleHandleA("user32.dll");
    if (!u32) u32 = LoadLibraryA("user32.dll");
    if (u32) {
        pamEnumWindows = (void*)GetProcAddress(u32, "EnumWindows");
        pamGetPid = (void*)GetProcAddress(u32, "GetWindowThreadProcessId");
        pamIsVis = (void*)GetProcAddress(u32, "IsWindowVisible");
        pamGetRect = (void*)GetProcAddress(u32, "GetWindowRect");
        pamGetClientRect = (void*)GetProcAddress(u32, "GetClientRect");
        pamClientToScreen = (void*)GetProcAddress(u32, "ClientToScreen");
        pamGetForeground = (void*)GetProcAddress(u32, "GetForegroundWindow");
        pamSetForeground = (void*)GetProcAddress(u32, "SetForegroundWindow");
        pamSendInput = (void*)GetProcAddress(u32, "SendInput");
        pamGetSysMetrics = (void*)GetProcAddress(u32, "GetSystemMetrics");
    }
    g_amStart = GetTickCount();
    g_wdMenu = 1;
    log_write("[AM] auto menu on");
    for (;;) {
        Sleep(100);
        unsigned long now = GetTickCount();
        if (!g_localPosValid) continue;
        long x100 = (long)(g_localPos[0] * 100.0f), y100 = (long)(g_localPos[1] * 100.0f), z100 = (long)(g_localPos[2] * 100.0f);
        if (x100 > -184950 && x100 < -184450 && y100 > 1200 && y100 < 2800 && z100 < -1500000) { // school start (spawn or checkpoint continue)
            if (!g_amSchoolLogged) {
                g_amSchoolLogged = 1;
                log_hex("[AM] school after ms: ", (uintptr_t)(now - g_amStart));
                log_hex("[AM] school x*100: ", (uintptr_t)(unsigned long)x100);
            }
            log_write("[AM] done");
            g_wdMenu = 5;
            return 0;
        }
        int menu = (x100 > -50 && x100 < 50 && y100 > -550 && y100 < -450 && z100 > 198450 && z100 < 198550);
        // comp300: the title prompt screen ("Tap [mouse] repeatedly", cave map at ~(671,-8597,4502) cm; comp300_stuck_menu.png)
        // needs fast repeated LMB taps. Before, the thread treated it as "left menu" and stopped clicking, so the game
        // waited at the prompt forever (3 starts in a row). Now it taps the center every 130 ms and resumes the menu clicks after.
        {
            static unsigned long amTapAt = 0, amTapOnAt = 0; static int amTapLog = 0, amTapActive = 0;
            int tap = (x100 > 0 && x100 < 200000 && y100 > -900000 && y100 < -800000 && z100 > 400000 && z100 < 500000);
            if (tap) {
                if (!amTapActive) { amTapActive = 1; amTapOnAt = now; }
                if (!amTapLog) { amTapLog = 1; log_hex("[AM] tap screen x*100: ", (unsigned long)x100); log_hex("[AM] tap screen y*100: ", (unsigned long)y100); log_hex("[AM] tap screen z*100: ", (unsigned long)z100); }
                // comp300b: fast synthetic taps through the input queue (g_injMouseBtn = DirectInput button byte +
                // queued data events), 70 ms down / 70 ms up = 7 taps/s. The real SendInput clicks (5/s, one focus
                // grab each) did not move the prompt in 390 taps.
                if (now - amTapAt >= 70) { amTapAt = now; g_injMouseBtn = g_injMouseBtn ? 0 : 1; mq_push(12, g_injMouseBtn ? 0x80UL : 0UL); }
                g_amMenuSince = 0; g_amMenuLogged = 0; g_amSkipDone = 1; g_amIdx = 0;
                continue;
            }
            // comp328: leaving the tap prompt: always release the injected button (a held 0x80 stayed in the
            // DirectInput state for the rest of the run when the prompt ended on a down toggle) and log the pass.
            if (amTapActive) {
                amTapActive = 0; amTapLog = 0; g_injMouseBtn = 0; mq_push(12, 0UL);
                log_hex("[AM] tap screen done ms: ", (uintptr_t)(now - amTapOnAt));
                log_hex("[AM] tap screen done x*100: ", (uintptr_t)(unsigned long)x100);
                log_hex("[AM] tap screen done z*100: ", (uintptr_t)(unsigned long)z100);
            }
        }
        if (!menu) {
            if (g_amClicks > 0) {
                log_hex("[AM] left menu at x*100: ", (uintptr_t)(unsigned long)x100);
                log_hex("[AM] left menu at y*100: ", (uintptr_t)(unsigned long)y100);
                log_hex("[AM] left menu at z*100: ", (uintptr_t)(unsigned long)z100);
                g_wdMenu = 6;
                return 0;
            }
            continue;
        }
        if (g_amMenuSince == 0) g_amMenuSince = now ? now : 1;
        if (!g_amMenuLogged && !g_amSkipDone && (long)(now - g_amMenuSince) >= 1200) {
            // The menu map is loaded (hero at the menu position) but the startup logo movie is
            // still playing: one click in the middle of the client skips the skippable movie
            // (+SkippableMovies=IntroLogo). Empty menu space, so harmless if the movie is done.
            g_amSkipDone = 1;
            log_hex("[AM] logo skip click ms: ", (uintptr_t)(now - g_amStart));
            am_click_frac(5000, 5000);
        }
        long w = 0, h = 0;
        am_client_size(&w, &h);
        if (w <= 0 || h <= 0) continue;
        if (g_amLaunchW == 0) { g_amLaunchW = w; g_amLaunchH = h; }
        int resized = (w != g_amLaunchW || h != g_amLaunchH);
        int timeout = (long)(now - g_amMenuSince) >= 16000;
        if (!g_amMenuLogged) {
            if (!resized && !timeout) continue;
            g_amMenuLogged = 1;
            log_hex("[AM] menu up after ms: ", (uintptr_t)(now - g_amStart));
            log_hex("[AM] menu up client w: ", (uintptr_t)w);
            log_hex("[AM] menu up client h: ", (uintptr_t)h);
            log_hex("[AM] menu up by (1=resize 2=time): ", (uintptr_t)(resized ? 1 : 2));
            continue; // next tick does the first click with the fresh rect
        }
        if (g_amLastClick == 0 || now - g_amLastClick >= 2200) {
            if (g_amIdx >= 4) { g_amIdx = 0; g_amRounds++; log_hex("[AM] retry round: ", (uintptr_t)g_amRounds); }
            if (am_click(g_amIdx)) g_amIdx++;
            g_wdMenu = 100 + (unsigned long)g_amIdx;
            g_amLastClick = now;
        }
    }
    return 0;
}

// ---- Puppet: move an OLDoor actor's StaticMeshComponent to the remote player's position/yaw ----
// Verified live 2026-12-19 (comp2/comp3 runs): OLDoor actor +0x68 = component array (pointer at +0x68);
// entries: DynamicLightEnvironmentComponent, StaticMeshComponent, SkeletalMeshComponent, OLSoundConnectorComponent.
// The StaticMeshComponent holds the render transform: +0x1F0 FMatrix LocalToWorld (4 rows x 4 floats:
// row0 = X axis, row1 = Y axis, row2 = Z axis, row3 = (x, y, z, 1)). Example locker at (-1615.92,-119.97,-19998)
// with actor yaw -90 deg: rows (0,-1,0,0), (1,0,0,0), (0,0,1,0), (-1615.92,-119.97,-19998,1).
// Actor-level +0x88/+0x94..+0x9C writes had no visible effect (sections 10-11).
static volatile uintptr_t g_puppetDoor = 0, g_puppetObj = 0; // g_puppetObj = StaticMeshComponent of the puppet door
static volatile unsigned long g_puppetLastScan = 0, g_puppetSets = 0, g_puppetLogs = 0;

int safe_write_bytes(uintptr_t addr, const void* src, size_t len)
{
    if (addr < 0x10000ULL || addr + len > 0x00007FFFFFFFFFFFULL) return 0;
    MEMORY_BASIC_INFORMATION mbi;
    if (VirtualQuery((const void*)addr, &mbi, sizeof(mbi)) == 0) return 0;
    if (mbi.State != MEM_COMMIT) return 0;
    DWORD b = mbi.Protect & 0xFF;
    if (!(b == PAGE_READWRITE || b == PAGE_WRITECOPY || b == PAGE_EXECUTE_READWRITE || b == 0x80)) return 0; // 0x80 = PAGE_EXECUTE_WRITECOPY
    if (addr + len > (uintptr_t)mbi.BaseAddress + mbi.RegionSize) return 0;
    memcpy((void*)addr, src, len);
    return 1;
}

static uintptr_t pup_pick(void)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    uintptr_t found = 0; int count = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        if (samp_name_guarded(obj, "OLDoor", nd, nn)) { found = obj; count++; }
    }
    log_hex("[PUP] door candidates: ", (uintptr_t)count);
    return found;
}

static uintptr_t pup_door_comp(uintptr_t door)
{
    uintptr_t arr = 0;
    if (!safe_read_bytes(door + 0x68, &arr, 8) || arr < 0x10000ULL) return 0;
    uintptr_t comp = 0;
    for (int k = 0; k < 16; k++) {
        uintptr_t p = 0;
        if (!safe_read_bytes(arr + 8 * (uintptr_t)k, &p, 8)) break;
        if (p >= 0x10000ULL && samp_name_guarded(p, "StaticMeshComponent", g_gnameData, g_gnameNum)) comp = p;
    }
    return comp;
}

static void pup_sincos(float r, float* os, float* oc)
{
    while (r > 3.14159265f) r -= 6.2831853f;
    while (r < -3.14159265f) r += 6.2831853f;
    float r2 = r * r;
    *os = r * (1.0f - r2 / 6.0f + r2 * r2 / 120.0f - r2 * r2 * r2 / 5040.0f);
    *oc = 1.0f - r2 / 2.0f + r2 * r2 / 24.0f - r2 * r2 * r2 / 720.0f;
}

static void pup_update(void)
{
    if (!g_puppetObj) return;
    int s = -1;
    for (int k = 0; k < COOP_MAX_PLAYERS; k++) { if (g_remoteStateSeen[k]) { s = k; break; } }
    if (s < 0) return;
    float x = g_remoteStates[s].pos[0], y = g_remoteStates[s].pos[1], z = g_remoteStates[s].pos[2];
    if (!(x > -1.0e7f && x < 1.0e7f && y > -1.0e7f && y < 1.0e7f && z > -1.0e7f && z < 1.0e7f)) return;
    float yaw = g_remoteStates[s].bodyYaw;
    if (!(yaw > -3600.0f && yaw < 3600.0f)) yaw = g_remoteStates[s].yaw;
    float sn, cn; pup_sincos(yaw * 0.017453292f, &sn, &cn);
    float m[16];
    m[0] = cn;  m[1] = sn;  m[2] = 0.0f; m[3] = 0.0f;
    m[4] = -sn; m[5] = cn;  m[6] = 0.0f; m[7] = 0.0f;
    m[8] = 0.0f; m[9] = 0.0f; m[10] = 1.0f; m[11] = 0.0f;
    m[12] = x; m[13] = y; m[14] = z; m[15] = 1.0f;
    if (!safe_write_bytes(g_puppetObj + 0x1F0, m, 64)) return; // LocalToWorld of the StaticMeshComponent
    g_puppetSets++;
    if (g_puppetLogs < 6) {
        g_puppetLogs++;
        log_hex("[PUP] comp set x*100: ", (uintptr_t)(long)(x * 100.0f));
        log_hex("[PUP] comp set z*100: ", (uintptr_t)(long)(z * 100.0f));
        log_hex("[PUP] comp set yaw*100: ", (uintptr_t)(long)(yaw * 100.0f));
    }
}

// ---- Puppet v2: spawned SkeletalMeshActor driven by the engine SetLocation (mv) ----
// Verified comp15/comp16: RVA 0x56B540(rcx=world, rdx=actor, r8=&FVector, r9=0, 0, 0) moves OLHero and
// a level SkeletalMeshActor (returns 1; actor+0x88 = new loc). world = *(exeBase + 0x219C390).
// Spawn: RVA 0x569510 (called by execSpawn RVA 0x6A6DA0; class ptr from a live actor instance +0x58).
static volatile unsigned long g_pupLastMove = 0, g_pupMoveLogs = 0, g_pupMoves = 0; // g_pupSpawnFails/g_pupLastSpawnTry declared early (comp213); g_pupActor early (comp218)
static uintptr_t pup2_world(void)
{
    uintptr_t world = 0;
    if (!g_imageBase || !safe_read_bytes(g_imageBase + 0x219C390, &world, 8) || world < 0x10000ULL) return 0;
    return world;
}
static int pup2_remote(int* slotOut, float* x, float* y, float* z, float* yawDeg)
{
    int s = -1;
    if (g_pupForce) { if (slotOut) *slotOut = 0; *x = g_pupForcePos[0]; *y = g_pupForcePos[1]; *z = g_pupForcePos[2]; *yawDeg = g_pupForceYaw; return 1; } // comp213: solo puppet test
    for (int k = 0; k < COOP_MAX_PLAYERS; k++) { if (g_remoteStateSeen[k]) { s = k; break; } }
    if (s < 0) return 0;
    float px = g_remoteStates[s].pos[0], py = g_remoteStates[s].pos[1], pz = g_remoteStates[s].pos[2];
    if (!(px > -1.0e7f && px < 1.0e7f && py > -1.0e7f && py < 1.0e7f && pz > -1.0e7f && pz < 1.0e7f)) return 0;
    float yw = g_remoteStates[s].bodyYaw;
    if (!(yw > -3600.0f && yw < 3600.0f)) yw = g_remoteStates[s].yaw;
    if (slotOut) *slotOut = s;
    *x = px; *y = py; *z = pz; *yawDeg = yw;
    return 1;
}
static uintptr_t pup2_find_class(void)
{
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    uintptr_t cls = 0;
    // comp213: pass 0 = the CLASS object itself (own name SkeletalMeshActor, class Class); pass 1 = an instance's class
    for (unsigned int pass = 0; pass < 2 && !cls; pass++) {
        for (unsigned int i = 0; i < gn && !cls; i++) {
            uintptr_t obj = 0;
            if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
            if (obj < 0x10000ULL) continue;
            if (!samp_name_guarded(obj, "SkeletalMeshActor", nd, nn)) continue;
            uintptr_t c = 0; float l[3];
            if (!safe_read_bytes(obj + 0x58, &c, 8) || c < 0x10000ULL) continue;
            if (pass == 0) {
                if (!samp_name_guarded(c, "Class", nd, nn)) continue;
                cls = obj;
                log_hex("[PUP] class object: ", obj);
                break;
            }
            if (!samp_name_guarded(c, "SkeletalMeshActor", nd, nn)) continue;
            if (!safe_read_bytes(obj + 0x88, l, 12)) continue;
            if (!(l[0] > -1.0e6f && l[0] < 1.0e6f && l[2] > -1.0e6f && l[2] < 1.0e6f)) continue;
            cls = c;
        }
    }
    return cls;
}
static uintptr_t pup2_find_lit_actor(void) // comp243: nearest level SkeletalMeshActor instance to the hero (same scan as ld=) — template for the spawn
{
    names2_load_globals(); uintptr_t la = 0; float bestD = 1.0e30f; float hl[3]; int hok = g_sampHero && safe_read_bytes(g_sampHero + 0x88, hl, 12);
    if (!g_gobjData || !g_gnameData || g_gnameNum < 1000) return 0;
    for (unsigned int i = 0; i < g_gobjNum; i++) {
        uintptr_t o = 0, c = 0, ca = 0; unsigned int cn = 0; float l[3];
        if (!safe_read_bytes(g_gobjData + 8 * (uintptr_t)i, &o, 8) || o < 0x10000ULL || o == g_pupActor) continue;
        if (!samp_name_guarded(o, "SkeletalMeshActor", g_gnameData, g_gnameNum)) continue;
        if (!safe_read_bytes(o + 0x58, &c, 8) || c < 0x10000ULL || !samp_name_guarded(c, "SkeletalMeshActor", g_gnameData, g_gnameNum)) continue;
        if (!safe_read_bytes(o + 0x68, &ca, 8) || !safe_read_bytes(o + 0x70, &cn, 4) || cn < 2 || cn > 16) continue;
        if (!safe_read_bytes(o + 0x88, l, 12) || !(l[0] > -1.0e6f && l[0] < 1.0e6f)) continue;
        if (hok) { float dx = l[0] - hl[0], dy = l[1] - hl[1], dz = l[2] - hl[2]; float d = dx * dx + dy * dy + dz * dz; if (d < bestD) { bestD = d; la = o; } }
    }
    return la;
}
static void pup2_spawn_try(void)
{
    names2_load_globals();
    int s = 0; float x = 0, y = 0, z = 0, yaw = 0;
    if (!pup2_remote(&s, &x, &y, &z, &yaw)) return;
    uintptr_t world = pup2_world();
    if (!world) { log_write("[PUP] no world ptr"); return; }
    uintptr_t cls = pup2_find_class();
    if (!cls) { log_write("[PUP] no SkeletalMeshActor class found"); return; }
    { uintptr_t tpl = 0; if (g_pupTplOn) { tpl = g_pupTplSel ? g_pupTplSel : pup2_find_lit_actor(); log_hex("[TPL] template actor: ", tpl); if (tpl) { uintptr_t tc = 0; safe_read_bytes(tpl + 0x58, &tc, 8); log_hex("[TPL] template class: ", tc); log_hex("[TPL] spawn class: ", cls); } } g_gtSpawnTpl = tpl; } // comp243
    float loc[3]; loc[0] = x; loc[1] = y; loc[2] = z;
    int rot[3]; rot[0] = 0; rot[1] = (int)(yaw * (65536.0f / 360.0f)); rot[2] = 0;
    // Queue the spawn for the game thread (Hook_ProcessEvent calls 0x569510 with bNoCollisionFail=1).
    g_gtSpawnWorld = world; g_gtSpawnCls = cls; g_gtSpawnInst11C = 0;
    memcpy(g_gtSpawnLoc, loc, 12); memcpy(g_gtSpawnRot, rot, 12);
    g_pupMeshCopyReq = 1;
    g_gtSpawnReq = 1;
    log_write("[PUP] spawn requested (game thread)"); log_hex("[PUP] spawn cls: ", cls);
    log_hex("[PUP] spawn x*100: ", (uintptr_t)(long)(x * 100.0f)); log_hex("[PUP] spawn z*100: ", (uintptr_t)(long)(z * 100.0f));
}
// Pick the StaticMeshActor instance nearest to the local hero (corridor: the table at -1592,150,-19860).
static void pup2_pick_actor(void)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData; unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return;
    float hx = g_localPos[0], hz = g_localPos[2];
    uintptr_t best = 0; float bestD = 4000.0f * 4000.0f;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        if (!samp_name_guarded(obj, "StaticMeshActor", nd, nn)) continue;
        uintptr_t c = 0; float l[3];
        if (!safe_read_bytes(obj + 0x58, &c, 8) || c < 0x10000ULL) continue;
        if (!samp_name_guarded(c, "StaticMeshActor", nd, nn)) continue;
        if (!safe_read_bytes(obj + 0x88, l, 12)) continue;
        if (!(l[0] > -1.0e6f && l[0] < 1.0e6f && l[2] > -1.0e6f && l[2] < 1.0e6f)) continue;
        float dx = l[0] - hx, dz = l[2] - hz; float d = dx * dx + dz * dz;
        if (d < bestD) { bestD = d; best = obj; }
    }
    if (best) { g_pupActor = best; g_pupSpawnFails = 0; log_write("[PUP] picked StaticMeshActor"); log_hex("[PUP] actor: ", best); }
    else { g_pupSpawnFails++; log_write("[PUP] no StaticMeshActor near hero"); }
}
static void pup2_move(void)
{
    int s = 0; float x = 0, y = 0, z = 0, yaw = 0;
    if (!(g_pupActor && pup2_remote(&s, &x, &y, &z, &yaw))) return;
    // comp213: engine Move returns 0 outside the world tick; write Location/Rotation and queue ForceUpdateComponents(bTransformOnly=1)
    uintptr_t actor = g_pupActor;
    float req[3]; req[0] = x; req[1] = y; req[2] = z;
    int rot[3]; rot[0] = 0; rot[1] = (int)(yaw * (65536.0f / 360.0f)); rot[2] = 0;
    int w1 = safe_write_bytes(actor + 0x88, req, 12);
    int w2 = safe_write_bytes(actor + 0x94, rot, 12);
    g_pupMoves++;
    if (g_pupFucFn && !g_pupFucReq) g_pupFucReq = 1;
    if (g_pupMoveLogs < 6 || (g_pupMoveLogs % 100) == 0) {
        g_pupMoveLogs++;
        log_hex("[PUP] mv writes: ", (uintptr_t)(w1 * 10 + w2));
        log_hex("[PUP] mv x*100: ", (uintptr_t)(long)(x * 100.0f));
        log_hex("[PUP] mv z*100: ", (uintptr_t)(long)(z * 100.0f));
        log_hex("[PUP] mv fuc: ", (uintptr_t)g_pupFucReq);
    }
}

// On-screen label: topmost small overlay window that shows the remote player position and distance.
// win_min.h has no window APIs, so user32/gdi32 functions are loaded with GetProcAddress.
typedef void* HWND_t; typedef void* HDC_t; typedef void* HBRUSH_t;
typedef long long (WINAPI *fn_WndProc)(void* h, UINT m, unsigned long long w, long long l);
typedef struct { long left, top, right, bottom; } OL2RECT;
typedef struct { UINT style; fn_WndProc lpfnWndProc; int cbClsExtra; int cbWndExtra; HMODULE hInstance; void* hIcon; void* hCursor; void* hbrBackground; LPCSTR lpszMenuName; LPCSTR lpszClassName; } OL2WNDCLASS;
static HWND_t g_labelWnd = 0;
static char g_labelText[200] = "OL2COOP label";
static fn_WndProc pDefWindowProcA = 0;
static void* (WINAPI *pRegisterClassA)(void*) = 0;
static HWND_t (WINAPI *pCreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, void*, void*, HMODULE, void*) = 0;
static HDC_t (WINAPI *pGetDC)(void*) = 0;
static int (WINAPI *pReleaseDC)(void*, HDC_t) = 0;
static BOOL (WINAPI *pInvalidateRect)(void*, OL2RECT*, BOOL) = 0;
static BOOL (WINAPI *pUpdateWindow)(void*) = 0;
static BOOL (WINAPI *pSetLayeredWindowAttributes)(void*, DWORD, BYTE, DWORD) = 0;
static int (WINAPI *pFillRect)(HDC_t, OL2RECT*, void*) = 0;
static void* (WINAPI *pCreateSolidBrush)(DWORD) = 0;
static BOOL (WINAPI *pDeleteObject)(void*) = 0;
static int (WINAPI *pSetBkMode)(HDC_t, int) = 0;
static DWORD (WINAPI *pSetTextColor)(HDC_t, DWORD) = 0;
static int (WINAPI *pDrawTextA)(HDC_t, LPCSTR, int, OL2RECT*, UINT) = 0;
static long long WINAPI OL2LabelProc(void* h, UINT m, unsigned long long w, long long l)
{
    if (m == 0x0021) return 3; // WM_MOUSEACTIVATE -> MA_NOACTIVATE (never take focus from the game)
    if (m == 0x0084) return -1; // WM_NCHITTEST -> HTTRANSPARENT (click-through)
    if (m == 0x000F && pGetDC && pFillRect) { // WM_PAINT
        long long r = pDefWindowProcA(h, m, w, l);
        HDC_t dc = pGetDC(h);
        if (dc) {
            OL2RECT rc; rc.left = 0; rc.top = 0; rc.right = 900; rc.bottom = 26;
            void* br = pCreateSolidBrush(0x000000);
            pFillRect(dc, &rc, br);
            pDeleteObject(br);
            pSetBkMode(dc, 1);
            pSetTextColor(dc, 0x0000FFFF); // BGR yellow
            rc.left = 6; rc.right = 894;
            pDrawTextA(dc, g_labelText, -1, &rc, 0x0000 | 0x0004 | 0x0020 | 0x0800); // LEFT|VCENTER|SINGLELINE|NOPREFIX
            pReleaseDC(h, dc);
        }
        return r;
    }
    return pDefWindowProcA(h, m, w, l);
}
typedef long long (WINAPI *fn_EnumProc)(void* h, long long l);
static void* (WINAPI *pEnumWindows)(fn_EnumProc cb, long long l) = 0;
static DWORD (WINAPI *pGetWindowThreadProcessId)(void* h, DWORD* pid) = 0;
static BOOL (WINAPI *pGetWindowRect)(void* h, OL2RECT* r) = 0;
static BOOL (WINAPI *pIsWindowVisible)(void* h) = 0;
static void* g_labelParent = 0;
static long g_labelBestArea = 0;
static long long WINAPI OL2LabelEnumProc(void* h, long long l)
{
    DWORD pid = 0;
    if (!pGetWindowThreadProcessId) return 1;
    pGetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && pIsWindowVisible && pIsWindowVisible(h) && pGetWindowRect) {
        OL2RECT r;
        if (pGetWindowRect(h, &r)) {
            long a = (long)(r.right - r.left) * (long)(r.bottom - r.top);
            if (a > g_labelBestArea) { g_labelBestArea = a; g_labelParent = h; }
        }
    }
    return 1;
}
static BOOL (WINAPI *pDestroyWindow)(void* h) = 0;
static HMODULE g_labelHInst = 0;
static int g_labelIsChild = 0;
// comp145 (window-switch freeze fix): the overlay label must NOT be a child window of the game
// window. With a child window inside the game window, the game froze every time its window got
// focus back (comp137-comp144: main thread stuck in PeekMessageW, engine tick stopped, window
// "not responding"; comp144 label-only = FROZEN, NOLABEL = ALIVE, role=solo = ALIVE, no mod = ALIVE).
// The label is now a separate top-level popup (no-activate, layered, click-through, tool window)
// owned by the relay thread; it follows the game window's client area.
static BOOL (WINAPI *pGetClientRect)(void* h, OL2RECT* r) = 0;
static BOOL (WINAPI *pClientToScreen)(void* h, long* pt) = 0;
static BOOL (WINAPI *pSetWindowPos)(void* h, void* after, int x, int y, int cx, int cy, UINT flags) = 0;
static BOOL (WINAPI *pIsWindow)(void* h) = 0;
static int g_labelPosX = -32000, g_labelPosY = -32000;
static int label_make_child(void)
{
    if (g_dbgNoLabel) return 0;
    if (!pEnumWindows || !pCreateWindowExA || !g_labelHInst) return 0;
    g_labelBestArea = 0; g_labelParent = 0; pEnumWindows(OL2LabelEnumProc, 0);
    if (!g_labelParent) return 0;
    if (g_labelWnd && pDestroyWindow) { pDestroyWindow(g_labelWnd); g_labelWnd = 0; }
    g_labelWnd = pCreateWindowExA(0, "OL2CoopLabel", "", 0x50000000UL, 30, 130, 900, 26, g_labelParent, 0, g_labelHInst, 0);
    log_hex("[LABEL] parent window: ", (uintptr_t)g_labelParent);
    log_hex("[LABEL] child window: ", (uintptr_t)g_labelWnd);
    g_labelIsChild = (g_labelWnd != 0);
    return g_labelIsChild;
}
static void label_create(void)
{
    if (g_dbgNoLabel) return;
    HMODULE u32 = LoadLibraryA("user32.dll"), g32 = LoadLibraryA("gdi32.dll");
    if (!u32 || !g32) { log_write("[LABEL] no user32/gdi32"); return; }
    pDefWindowProcA = (fn_WndProc)GetProcAddress(u32, "DefWindowProcA");
    pRegisterClassA = (void*)GetProcAddress(u32, "RegisterClassA");
    pCreateWindowExA = (void*)GetProcAddress(u32, "CreateWindowExA");
    pGetDC = (void*)GetProcAddress(u32, "GetDC");
    pReleaseDC = (void*)GetProcAddress(u32, "ReleaseDC");
    pInvalidateRect = (void*)GetProcAddress(u32, "InvalidateRect");
    pUpdateWindow = (void*)GetProcAddress(u32, "UpdateWindow");
    pSetLayeredWindowAttributes = (void*)GetProcAddress(u32, "SetLayeredWindowAttributes");
    pCreateSolidBrush = (void*)GetProcAddress(g32, "CreateSolidBrush");
    pDeleteObject = (void*)GetProcAddress(g32, "DeleteObject");
    pFillRect = (void*)GetProcAddress(u32, "FillRect");
    pSetBkMode = (void*)GetProcAddress(g32, "SetBkMode");
    pSetTextColor = (void*)GetProcAddress(g32, "SetTextColor");
    pDrawTextA = (void*)GetProcAddress(u32, "DrawTextA");
    pEnumWindows = (void*)GetProcAddress(u32, "EnumWindows");
    pGetWindowThreadProcessId = (void*)GetProcAddress(u32, "GetWindowThreadProcessId");
    pGetWindowRect = (void*)GetProcAddress(u32, "GetWindowRect");
        pIsWindowVisible = (void*)GetProcAddress(u32, "IsWindowVisible");
    pDestroyWindow = (void*)GetProcAddress(u32, "DestroyWindow");
    pGetClientRect = (void*)GetProcAddress(u32, "GetClientRect");
    pClientToScreen = (void*)GetProcAddress(u32, "ClientToScreen");
    pSetWindowPos = (void*)GetProcAddress(u32, "SetWindowPos");
    pIsWindow = (void*)GetProcAddress(u32, "IsWindow");
    if (!pDefWindowProcA || !pRegisterClassA || !pCreateWindowExA || !pInvalidateRect || !pUpdateWindow) { log_write("[LABEL] api missing"); return; }
    g_labelHInst = GetModuleHandleA(0);
    OL2WNDCLASS wc; memset(&wc, 0, sizeof(wc)); wc.lpfnWndProc = OL2LabelProc; wc.hInstance = g_labelHInst; wc.lpszClassName = "OL2CoopLabel";
    pRegisterClassA(&wc);
    // comp145: always a separate top-level popup (never a child of the game window). Ex style:
    // NOACTIVATE | LAYERED | TOPMOST | TOOLWINDOW | TRANSPARENT; label_update keeps it over the
    // game window's client area.
    g_labelWnd = pCreateWindowExA(0x080800A8UL, "OL2CoopLabel", "", 0x90000000UL, 30, 130, 900, 26, 0, 0, g_labelHInst, 0);
    if (g_labelWnd && pSetLayeredWindowAttributes) pSetLayeredWindowAttributes(g_labelWnd, 0, 215, 2);
    g_labelIsChild = 0;
    log_hex("[LABEL] window: ", (uintptr_t)g_labelWnd);
}
static char* lb_str(char* q, const char* s) { while (*s) *q++ = *s++; return q; }
static char* lb_int(char* q, long v) { char t[16]; int n = 0; if (v < 0) { *q++ = '-'; v = -v; } if (v == 0) t[n++] = '0'; while (v > 0) { t[n++] = (char)('0' + (int)(v % 10)); v /= 10; } while (n > 0) *q++ = t[--n]; return q; }
static float lb_sqrt(float v) { if (v <= 0.0f) return 0.0f; float x = v; for (int i = 0; i < 24; i++) x = 0.5f * (x + v / x); return x; }
static void label_update(void)
{
    if (g_dbgNoLabel) return;
    if (!g_labelWnd) return;
    // comp145: keep the popup over the game window's client area (30,130), follow moves/resizes.
    if (g_processEventCount >= 100 && g_imageBase) {
        if (!g_labelParent || !pIsWindow || !pIsWindow(g_labelParent)) {
            g_labelBestArea = 0; g_labelParent = 0;
            if (pEnumWindows) pEnumWindows(OL2LabelEnumProc, 0);
        }
        if (g_labelParent && pGetClientRect && pClientToScreen && pSetWindowPos) {
            OL2RECT cr; long pt[2]; pt[0] = 0; pt[1] = 0;
            if (pGetClientRect(g_labelParent, &cr) && pClientToScreen(g_labelParent, pt)) {
                int nx = (int)pt[0] + 30, ny = (int)pt[1] + 130;
                if (nx != g_labelPosX || ny != g_labelPosY) {
                    g_labelPosX = nx; g_labelPosY = ny;
                    pSetWindowPos(g_labelWnd, 0, nx, ny, 900, 26, 0x0010 | 0x0004 | 0x0040); // NOACTIVATE|NOZORDER|SHOWWINDOW
                }
            }
        }
    }
    int s = -1; for (int k = 0; k < COOP_MAX_PLAYERS; k++) if (g_remoteStateSeen[k]) { s = k; break; }
    char* q = g_labelText;
    if (s >= 0) {
        float rx = g_remoteStates[s].pos[0], ry = g_remoteStates[s].pos[1], rz = g_remoteStates[s].pos[2];
        float dx = rx - g_localPos[0], dy = ry - g_localPos[1], dz = rz - g_localPos[2];
        float d = lb_sqrt(dx * dx + dy * dy + dz * dz);
        long d10 = (long)(d * 10.0f + 0.5f);
        long y10 = (long)(g_remoteStates[s].yaw * 10.0f), b10 = (long)(g_remoteStates[s].bodyYaw * 10.0f);
        long yr = y10 % 10; if (yr < 0) yr = -yr;
        long br = b10 % 10; if (br < 0) br = -br;
        q = lb_str(q, "REMOTE s"); q = lb_int(q, s);
        q = lb_str(q, " x "); q = lb_int(q, (long)(rx * 100.0f));
        q = lb_str(q, " y "); q = lb_int(q, (long)(ry * 100.0f));
        q = lb_str(q, " z "); q = lb_int(q, (long)(rz * 100.0f));
        q = lb_str(q, " d "); q = lb_int(q, d10 / 10); q = lb_str(q, "."); q = lb_int(q, d10 % 10); q = lb_str(q, "m");
        q = lb_str(q, " yaw "); q = lb_int(q, y10 / 10); q = lb_str(q, "."); q = lb_int(q, yr);
        q = lb_str(q, " body "); q = lb_int(q, b10 / 10); q = lb_str(q, "."); q = lb_int(q, br);
    } else {
        q = lb_str(q, "REMOTE: no state yet");
    }
    q = lb_str(q, g_localPosValid ? " | ok | sync D" : " | ? | sync D");
    q = lb_int(q, (long)g_syncEv[0]); q = lb_str(q, " I"); q = lb_int(q, (long)g_syncEv[1]);
    q = lb_str(q, " C"); q = lb_int(q, (long)g_syncEv[2]); q = lb_str(q, " T"); q = lb_int(q, (long)g_syncEv[3]);
    if (g_gateR100 > 0) {
        long long gd = gate_peer_dist(0);
        if (gd < 0) q = lb_str(q, " | GATE wait pos");
        else if (gd > g_gateR100) { q = lb_str(q, " | WAIT host area "); q = lb_int(q, (long)(gd / 100)); q = lb_str(q, "m"); }
        else q = lb_str(q, " | GATE ok");
    }
    if (g_coopRole == 1 && g_gatePaused) q = lb_str(q, " | PAUSE story held");
    *q = 0;
    // comp92: log the label text once per gate state change (hint evidence: WAIT host area / PAUSE)
    {
        static int lbLastState = -1; static int lbLogN = 0;
        long long gd = (g_gateR100 > 0) ? gate_peer_dist(0) : -1;
        int st = 0;
        if (g_gateR100 > 0) st = (gd < 0) ? 4 : ((gd > g_gateR100) ? 1 : 2);
        if (g_coopRole == 1 && g_gatePaused) st = 3;
        if (st != lbLastState && lbLogN < 40) {
            lbLastState = st; lbLogN++;
            log_hex("[LBL] gate state: ", (uintptr_t)st);
            log_write("[LBL] text: "); log_write(g_labelText); log_write("\n");
        }
    }
    if (pInvalidateRect && pUpdateWindow) { pInvalidateRect(g_labelWnd, NULL, TRUE); pUpdateWindow(g_labelWnd); }
}

// ---- coop.ini (friend package config next to dinput8.dll; env vars still override) ----
static int g_iniHasRole = 0, g_iniIsHost = 0, g_iniHasHostIp = 0;
static char g_iniHostIp[32];
static unsigned short g_iniPort = 0;

static DWORD WINAPI CoopRuntimeThread(LPVOID param)
{
    (void)param;
    char role[16];
    DWORD n = GetEnvironmentVariableA("OL2COOP_ROLE", role, 15);
    int isHost = 0;
    if (n > 0 && n < 15) {
        if (role[0] == 'h' || role[0] == 'H') { isHost = 1; g_coopRole = 1; }
        else if (role[0] == 'c' || role[0] == 'C') { isHost = 0; g_coopRole = 2; }
        else return 0;
    } else if (g_iniHasRole) {
        isHost = g_iniIsHost;
        g_coopRole = isHost ? 1 : 2;
    } else return 0; // solo mode

    unsigned short port = 7777;
    char pb[16];
    DWORD pn = GetEnvironmentVariableA("OL2COOP_PORT", pb, 15);
    if (pn > 0 && pn < 15) {
        unsigned short v = 0;
        for (DWORD i = 0; i < pn; i++) { if (pb[i] >= '0' && pb[i] <= '9') v = (unsigned short)(v * 10 + (pb[i] - '0')); else break; }
        if (v) port = v;
    } else if (g_iniPort) {
        port = g_iniPort;
    }

    if (coop_net_init() != 0) {
        log_write("[COOP] WSAStartup failed.");
        g_coopRole = 0;
        return 0;
    }
    coop_relay_init(&g_relay, isHost);
    coop_relay_set_sink(&g_relay, coop_sink, NULL);

    if (isHost) {
        if (coop_relay_host_start(&g_relay, port) != 0) {
            log_write("[COOP] host bind FAILED.");
            log_hex("[COOP] host bind port: ", (uintptr_t)port);
            g_coopRole = 0;
            return 0;
        }
        log_hex("[COOP] host listening, UDP port: ", (uintptr_t)port);
    } else {
        char ipstr[32] = "127.0.0.1";
        DWORD in = GetEnvironmentVariableA("OL2COOP_HOSTIP", ipstr, 31);
        if (in == 0 || in >= 31) {
            if (g_iniHasHostIp) { for (int k = 0; k < 31 && g_iniHostIp[k]; k++) ipstr[k] = g_iniHostIp[k], ipstr[k + 1] = 0; }
            else { ipstr[0] = '1'; ipstr[1] = '2'; ipstr[2] = '7'; ipstr[3] = '.'; ipstr[4] = '0'; ipstr[5] = '.'; ipstr[6] = '0'; ipstr[7] = '.'; ipstr[8] = '1'; ipstr[9] = 0; }
        }
        unsigned int ip = parse_ipv4_net(ipstr);
        if (coop_relay_client_start(&g_relay, ip, port) != 0) {
            log_write("[COOP] client start FAILED.");
            g_coopRole = 0;
            return 0;
        }
        log_hex("[COOP] client targeting host ip (net): ", (uintptr_t)ip);
        log_hex("[COOP] client targeting host port: ", (uintptr_t)port);
    }

    g_coopStartTick = GetTickCount();
    unsigned long lastState = 0, lastJoin = 0, lastReport = 0;
    int g_pkLastPeers = 0; // comp81: last seen relay player count (pickup taken-list resend on join)
    unsigned long g_pkLastResend = 0; // comp82: last periodic taken-list resend
    unsigned long selftest = 0;
    { char sb[8]; DWORD sn = GetEnvironmentVariableA("OL2COOP_SELFTEST", sb, 7); if (sn > 0 && sb[0] == '1') selftest = 1; }
    label_create();
    coop_events_set_role(isHost ? 1 : 2);
    if (isHost) CreateThread(NULL, 0, gate_pause_thread, NULL, 0, NULL); // comp92b: 2 ms gate pause poll
    unsigned long lastLabel = 0, lastSyncPoll = 0;
    for (;;) {
        unsigned long now = GetTickCount();
        if (g_stallReq > 0) { int sms = g_stallReq; g_stallReq = 0; log_hex("[STALL] ms: ", (uintptr_t)sms); Sleep((DWORD)sms); now = GetTickCount(); } // comp267: forced stall (relay thread blocked, no sends/pump)
        g_wdIter++; g_wdStage = 1;
        { static unsigned long wdSeenN = 0; if (g_wdAbort && wdSeenN != g_wdRecoverN) { wdSeenN = g_wdRecoverN; log_hex("[WD] RECOVER s: ", g_wdSlowStage); log_hex("[WD] RECOVER ms: ", now); } } // comp325: the loop saw the yield flag and continues
        coop_relay_pump(&g_relay, now); g_wdRelay++;
        g_wdStage = 2;
        if (lastLabel == 0 || now - lastLabel >= 250) { lastLabel = now; g_wdLabel++; label_update(); }
        g_wdStage = 3;
        // Host: door transform sync (comp55+): poll InterpActor yaw and send changes.
        if (isHost && g_processEventCount >= 100 && g_imageBase && (lastSyncPoll == 0 || now - lastSyncPoll >= 300)) {
            lastSyncPoll = now;
            if (!g_dbgNoSync) { g_wdStage = 31; ia_sync_poll(); } // comp325: watchdog stage marker (ia yaw poll + list scan)
            g_wdStage = 32; // comp325: watchdog stage marker (pending flush + host event poll)
            if (g_evPendN > 0 && coop_relay_player_count(&g_relay) > 0) { // comp267: flush events queued while the host had 0 players
                while (g_evPendN > 0) {
                    int r2 = send_wev(&g_evPendQ[0], now);
                    log_hex("[EVT] host flush kind: ", (uintptr_t)g_evPendQ[0].kind); log_hex("[EVT] host flush id: ", (uintptr_t)g_evPendQ[0].actorId); log_hex("[EVT] host flush result: ", (uintptr_t)r2);
                    if (r2 != 0) break;
                    for (int q = 1; q < g_evPendN; q++) g_evPendQ[q - 1] = g_evPendQ[q]; g_evPendN--;
                }
            }
            CoopWorldEvent wev;
            // comp325: skip the poll while the watchdog yield flag is set or a kind 3/2 event is held (held slots
            // are single; a new latch would overwrite one). g_wdAbort is raised only after 1000 ms in one stage.
            if (g_evModuleOn && !g_wdAbort && !g_gateHeld && !g_gateHeld2 && coop_events_host_poll(&wev, now)) { // comp326: now_ms for retry + burst window
                if ((wev.kind == 3 || wev.kind == 2 || wev.kind == 4) && gate_locked()) {
                    // Story gate (comp70): hold the story event until every connected player is close.
                    // comp94: checkpoint events (kind 2) are held the same way but do not pause the
                    // host (the checkpoint save on the host is harmless; only the client copy waits).
                    // comp327: cutscene starts (kind 4) are held and pause the host like kind 3.
                    if (wev.kind == 3 || wev.kind == 4) { g_gateHeldEv = wev; g_gateHeld = 1; g_gateHeldAt = now; }
                    else { g_gateHeldEv2 = wev; g_gateHeld2 = 1; }
                    log_hex("[GATE] hold kind: ", (uintptr_t)wev.kind);
                    log_hex("[GATE] hold id: ", (uintptr_t)wev.actorId);
                    log_hex("[GATE] hold arg0: ", (uintptr_t)wev.arg0);
                } else {
                    int r = send_wev(&wev, now);
                    log_hex("[EVT] host send kind: ", (uintptr_t)wev.kind);
                    log_hex("[EVT] host send id: ", (uintptr_t)wev.actorId);
                    log_hex("[EVT] host send arg0: ", (uintptr_t)wev.arg0);
                    if (wev.name[0]) { log_hex("[EVT] host send serial: ", (uintptr_t)wev.arg1); log_write("[EVT] host send name: "); log_write(wev.name); log_write("\n"); } // comp326
                    log_hex("[EVT] host send result: ", (uintptr_t)r);
                    if (r != 0) { // comp267: sent while the host session had 0 players -> queue, flushed when a player is back
                        if (g_evPendN >= EV_PEND_MAX) { for (int q = 1; q < EV_PEND_MAX; q++) g_evPendQ[q - 1] = g_evPendQ[q]; g_evPendN = EV_PEND_MAX - 1; }
                        g_evPendQ[g_evPendN++] = wev; log_hex("[EVT] host queued kind: ", (uintptr_t)wev.kind); log_hex("[EVT] host queued n: ", (uintptr_t)g_evPendN);
                    }
                }
            }
            if (!g_dbgNoSync) { g_wdStage = 33; gate_mat_poll(); } // comp85: freeze/release the matinee play rate (native hold); comp325: watchdog stage marker
            if ((g_gateHeld || g_gatePend || g_gateHeld2) && !gate_locked()) {
                // Gate open: fire the held story for everyone together, and replay the blocked host call.
                if (g_gateHeld2) {
                    g_gateHeld2 = 0;
                    int r = send_wev(&g_gateHeldEv2, now);
                    log_hex("[GATE] release checkpoint kind: ", (uintptr_t)g_gateHeldEv2.kind);
                    log_hex("[GATE] release checkpoint id: ", (uintptr_t)g_gateHeldEv2.actorId);
                    log_hex("[GATE] release checkpoint send result: ", (uintptr_t)r);
                }
                if (g_gateHeld) {
                    g_gateHeld = 0;
                    int r = send_wev(&g_gateHeldEv, now);
                    log_hex("[GATE] release kind: ", (uintptr_t)g_gateHeldEv.kind);
                    log_hex("[GATE] release id: ", (uintptr_t)g_gateHeldEv.actorId);
                    log_hex("[GATE] release arg0: ", (uintptr_t)g_gateHeldEv.arg0);
                    log_hex("[GATE] release send result: ", (uintptr_t)r);
                    log_hex("[GATE] held ms: ", (uintptr_t)(now - g_gateHeldAt));
                }
                if (g_gatePend) {
                    g_gatePend = 0;
                    g_gtPeObj = g_gatePendObj; g_gtPeFunc = g_gatePendFunc; g_gtPeIdx = 1;
                    g_gtPeUseParms = g_gatePendParms ? 1 : 0;
                    if (g_gatePendParms) memcpy(g_peParms[0], g_gateParms, sizeof(g_gateParms));
                    g_gtPeReq = 1;
                    log_hex("[GATE] replay local obj: ", g_gatePendObj);
                    log_hex("[GATE] replay local use parms: ", (uintptr_t)g_gtPeUseParms);
                    g_gatePendParms = 0;
                }
            }
        }
        g_wdEvt++;
        // Host: polled OLDoor+0xA58 as a door state (comp29): that dword changes all the time (880 events in 41 s),
        // so it is not a door flag and a raw write does not render (comp57). Disabled until a stable door field and
        // a native apply call are found; the client arg0=1 apply is now rejected too (comp325, coop_sink).
        if (0 && isHost && g_processEventCount >= 100 && g_imageBase && (lastSyncPoll == 0 || now - lastSyncPoll >= 300)) {
            lastSyncPoll = now;
            if (g_syncDoorCount < 0) {
                int n = sync_list_doors();
                if (n > 0) {
                    g_syncDoorCount = n;
                    for (int k = 0; k < n; k++) { unsigned int v = 0; if (safe_read_bytes(g_syncDoors[k] + 0xA58, &v, 4)) g_syncDoorVal[k] = v; }
                    log_hex("[SYNC] host door list count: ", (uintptr_t)n);
                }
            } else {
                for (int k = 0; k < g_syncDoorCount; k++) {
                    unsigned int v = 0;
                    if (!safe_read_bytes(g_syncDoors[k] + 0xA58, &v, 4)) continue;
                    if (v != g_syncDoorVal[k]) {
                        unsigned int old = g_syncDoorVal[k]; g_syncDoorVal[k] = v;
                        CoopWorldEvent ev; memset(&ev, 0, sizeof(ev));
                        ev.kind = 0; ev.actorId = (unsigned char)k; ev.arg0 = 1; ev.arg1 = 0;
                        memcpy(&ev.extra, &v, 4);
                        int r = coop_relay_send_event(&g_relay, &ev);
                        g_syncEv[0]++;
                        log_hex("[SYNC] host door changed idx: ", (uintptr_t)k);
                        log_hex("[SYNC] host door old: ", old);
                        log_hex("[SYNC] host door new: ", v);
                        log_hex("[SYNC] host door send result: ", (uintptr_t)r);
                    }
                }
            }
        }

        g_wdStage = 4;
        // Puppet: keep the StaticMeshComponent of an OLDoor actor at the remote player's position/yaw.
        // Guard: never touch GObjects/GNames before the engine tables are ready (a remote state can
        // arrive in the first second after launch; scanning then crashed the client in DINPUT8.dll).
        // comp194: fast camera/follow trace ([CF] every g_cfPeriod ms until g_cfUntil): hero loc/rotator, mesh, cam actor,
        // follow target, flags [cam+0x130], cam pose +0x70..+0x84, and the follow-update copies at hero+0x7E74/+0x7E80
        if (!g_wdAbort && g_cfPeriod && GetTickCount() < g_cfUntil && g_processEventCount >= 100 && g_imageBase) { // comp325: optional diagnostics yield to the watchdog
            static unsigned long cfAt = 0;
            if (cfAt == 0 || now - cfAt >= g_cfPeriod) {
                cfAt = now;
                uintptr_t hero = g_sampHero;
                log_hex("[CF] ms: ", now); log_hex("[CF] ticks: ", (uintptr_t)g_processEventCount); log_hex("[CF] hero: ", hero);
                if (hero) {
                    float l[3]; int r[3]; uintptr_t mesh = 0, ca = 0;
                    if (safe_read_bytes(hero + 0x88, l, 12)) { log_hex("[CF] hx*100: ", (uintptr_t)(long)(l[0] * 100.0f)); log_hex("[CF] hy*100: ", (uintptr_t)(long)(l[1] * 100.0f)); log_hex("[CF] hz*100: ", (uintptr_t)(long)(l[2] * 100.0f)); }
                    if (safe_read_bytes(hero + 0x94, r, 12)) { log_hex("[CF] hrot: ", (uintptr_t)(long)r[0]); log_hex("[CF] hyaw: ", (uintptr_t)(long)r[1]); log_hex("[CF] hroll: ", (uintptr_t)(long)r[2]); }
                    safe_read_bytes(hero + 0x44C, &mesh, 8); safe_read_bytes(hero + 0x7DFC, &ca, 8);
                    log_hex("[CF] mesh: ", mesh); log_hex("[CF] camA: ", ca);
                    if (mesh) { float ml[3]; if (safe_read_bytes(mesh + 0x94, ml, 12)) { log_hex("[CF] m94x*100: ", (uintptr_t)(long)(ml[0] * 100.0f)); log_hex("[CF] m94y*100: ", (uintptr_t)(long)(ml[1] * 100.0f)); log_hex("[CF] m94z*100: ", (uintptr_t)(long)(ml[2] * 100.0f)); } }
                    if (ca) {
                        uintptr_t tgt = 0; unsigned int fl = 0; float c[6]; float fp[3]; int fr[3];
                        safe_read_bytes(ca + 0x68, &tgt, 8); safe_read_bytes(ca + 0x130, &fl, 4);
                        log_hex("[CF] tgt: ", tgt); log_hex("[CF] c130: ", (uintptr_t)fl);
                        if (safe_read_bytes(ca + 0x70, c, 24)) { log_hex("[CF] cx*100: ", (uintptr_t)(long)(c[0] * 100.0f)); log_hex("[CF] cy*100: ", (uintptr_t)(long)(c[1] * 100.0f)); log_hex("[CF] cz*100: ", (uintptr_t)(long)(c[2] * 100.0f)); log_hex("[CF] cyaw*100: ", (uintptr_t)(long)(c[3] * 100.0f)); log_hex("[CF] cpitch*100: ", (uintptr_t)(long)(c[4] * 100.0f)); log_hex("[CF] croll*100: ", (uintptr_t)(long)(c[5] * 100.0f)); }
                        if (safe_read_bytes(hero + 0x7E74, fp, 12)) { log_hex("[CF] f74x*100: ", (uintptr_t)(long)(fp[0] * 100.0f)); log_hex("[CF] f74y*100: ", (uintptr_t)(long)(fp[1] * 100.0f)); log_hex("[CF] f74z*100: ", (uintptr_t)(long)(fp[2] * 100.0f)); }
                        if (safe_read_bytes(hero + 0x7E80, fr, 12)) { log_hex("[CF] f80: ", (uintptr_t)(long)fr[0]); log_hex("[CF] f82: ", (uintptr_t)(long)fr[1]); log_hex("[CF] f84: ", (uintptr_t)(long)fr[2]); }
                    }
                }
            }
        }
        // comp187: camera trace every 2 s: which OLHero the sampled camera follows ([cam+0x68]), its loc and angles
        if (!g_wdAbort && g_processEventCount >= 100 && g_localPosValid && g_imageBase) { // comp325: optional diagnostics yield to the watchdog
            static unsigned long camAt = 0;
            if (camAt == 0 || now - camAt >= 2000) {
                camAt = now;
                uintptr_t cam = g_sampCam, own = 0;
                if (cam) {
                    float cl[3]; int ca[3];
                    if (safe_read_bytes(cam + 0x68, &own, 8) && safe_read_bytes(cam + 0x70, cl, 12)) {
                        log_hex("[CAM] ptr: ", cam); log_hex("[CAM] target: ", own);
                        { uintptr_t cc = 0, pp = 0; if (safe_read_bytes(g_imageBase + 0x219FF58, &cc, 8) && cc > 0x10000ULL && safe_read_bytes(cc + 0xC38, &pp, 8)) log_hex("[CAM] pawn: ", pp); } // comp209: fresh controlled hero for scripts
                        log_hex("[CAM] x*100: ", (uintptr_t)(long)(cl[0] * 100.0f)); log_hex("[CAM] y*100: ", (uintptr_t)(long)(cl[1] * 100.0f)); log_hex("[CAM] z*100: ", (uintptr_t)(long)(cl[2] * 100.0f));
                        float cf[3]; if (safe_read_bytes(cam + 0x7C, cf, 12)) { log_hex("[CAM] yawd*100: ", (uintptr_t)(long)(cf[0] * 100.0f)); log_hex("[CAM] pitchd*100: ", (uintptr_t)(long)(cf[1] * 100.0f)); log_hex("[CAM] rolld*100: ", (uintptr_t)(long)(cf[2] * 100.0f)); }
                    }
                    { int hr[3]; if (safe_read_bytes(g_sampHero + 0x94, hr, 12)) { log_hex("[HR] rot0: ", (uintptr_t)(long)hr[0]); log_hex("[HR] rot1: ", (uintptr_t)(long)hr[1]); log_hex("[HR] rot2: ", (uintptr_t)(long)hr[2]); } }
                } else { log_hex("[CAM] ptr: ", (uintptr_t)cam); }
            }
        }
        { // comp221: [PD] hero comp 0x300..0x380 diff + pose-array checksums; moved OUT of the puppet branch (runs with or without a puppet)
            static unsigned long pdAt = 0; static uintptr_t pdPrev[16]; static int pdInit = 0; static int pdZero = 0;
            static unsigned int ps18 = 0, ps28 = 0, ps38 = 0, ps48 = 0; static int psInit = 0;
            if (!g_wdAbort && g_pupPdOn && g_sampHero && (pdAt == 0 || now - pdAt >= 400)) { // comp325: optional diagnostics yield to the watchdog
                pdAt = now;
                uintptr_t hc = 0;
                if (safe_read_bytes(g_sampHero + 0x44C, &hc, 8) && hc) {
                    uintptr_t cur[16];
                    if (safe_read_bytes(hc + 0x300, cur, sizeof(cur))) {
                        for (int k = 0; k < 16; k++) {
                            if (pdInit && cur[k] != pdPrev[k]) {
                                log_hex("[PD] chg ofs: ", (uintptr_t)(0x300 + 8 * k)); log_hex("[PD] old: ", pdPrev[k]); log_hex("[PD] new: ", cur[k]);
                                { long long dlt = (long long)(cur[k] - pdPrev[k]); log_hex("[PD] delta: ", (uintptr_t)dlt); }
                            }
                            pdPrev[k] = cur[k];
                        }
                        pdInit = 1;
                    }
                    uintptr_t a18 = 0, a28 = 0, a38 = 0, a48 = 0; unsigned int n18 = 0, n28 = 0, n38 = 0, n48 = 0;
                    safe_read_bytes(hc + 0x318, &a18, 8); safe_read_bytes(hc + 0x320, &n18, 4);
                    safe_read_bytes(hc + 0x328, &a28, 8); safe_read_bytes(hc + 0x330, &n28, 4);
                    safe_read_bytes(hc + 0x338, &a38, 8); safe_read_bytes(hc + 0x340, &n38, 4);
                    safe_read_bytes(hc + 0x348, &a48, 8); safe_read_bytes(hc + 0x350, &n48, 4);
                    unsigned int s18 = pd_arr_sum(a18, n18), s28 = pd_arr_sum(a28, n28), s38 = pd_arr_sum(a38, n38), s48 = pd_arr_sum(a48, n48);
                    if (psInit && (s18 != ps18 || s28 != ps28 || s38 != ps38 || s48 != ps48)) {
                        log_hex("[PD] arr318 sum: ", s18); log_hex("[PD] arr328 sum: ", s28); log_hex("[PD] arr338 sum: ", s38); log_hex("[PD] arr348 sum: ", s48);
                        log_hex("[PD] arr counts 18/28/38/48: ", (uintptr_t)(n18 * 1000000 + n28 * 1000 + n38)); log_hex("[PD] arr count 48: ", n48);
                    }
                    ps18 = s18; ps28 = s28; ps38 = s38; ps48 = s48; psInit = 1;
                    if (pdZero < 3) { pdZero++; log_write("[PD] sample\n"); }
                }
            }
        }
        // Puppet v3 (comp213): a plain SkeletalMeshActor with the hero's mesh (no OLHero init, no camera), moved by
        // writing Location/Rotation + ForceUpdateComponents(bTransformOnly=1) on the game thread; hidden when no peer.
        if (g_processEventCount >= 100 && g_localPosValid && g_imageBase) {
            if (g_gtSpawnActor && g_pupActor == 0) {
                g_pupActor = g_gtSpawnActor; g_gtSpawnActor = 0; g_pupSpawnFails = 0;
                g_pupFucActor = g_pupActor; g_pupHidden = 0; g_pupHideReq = 0; g_pupFucReq = 1;
                log_hex("[PUP] spawn ok actor: ", g_pupActor);
            }
            // comp328: only a SkeletalMeshActor is a peer puppet. An OLHero actor (the own hero class) is never accepted.
            if (g_pupActor && (!samp_name_guarded(g_pupActor, "SkeletalMeshActor", g_gnameData, g_gnameNum) || g_pupActor == g_sampHero || (pup_ctrl_pawn() && g_pupActor == pup_ctrl_pawn()))) {
                log_hex("[PUP] actor rejected (not a peer puppet): ", g_pupActor);
                g_pupActor = 0; g_pupFucActor = 0; g_pupPComp = 0; g_pupOwnInst = 0; g_pupAnimInited = 0;
                log_write("[PUP] actor lost");
            }
            static uintptr_t pupHeroPrev = 0; static unsigned long pupHeroSince = 0;
            if (g_sampHero != pupHeroPrev) { pupHeroPrev = g_sampHero; pupHeroSince = now; }
            int anyRemote = 0;
            for (int k = 0; k < COOP_MAX_PLAYERS; k++) if (g_remoteStateSeen[k]) anyRemote = 1;
            if (anyRemote || g_pupForce) g_pupRemoteAt = now;
            if (g_pupActor == 0) {
                // spawn only after the local pawn has been stable for 3 s (ghost-co-op gotcha 5); forced pos = solo test
                if ((anyRemote || g_pupForce) && g_sampHero && pupHeroSince && now - pupHeroSince >= 3000 && g_pupSpawnFails < 20 && (g_pupLastSpawnTry == 0 || now - g_pupLastSpawnTry >= 3000)) {
                    g_pupLastSpawnTry = now;
                    g_wdSpawn++;
                    pup2_spawn_try();
                }
            } else {
                if (!anyRemote && !g_pupForce) { if (!g_pupHidden && g_pupRemoteAt && now - g_pupRemoteAt >= 3000) { g_pupHidden = 1; g_pupHideReq = 1; log_write("[PUP] hidden (no peer)\n"); } }
                else if (g_pupHidden) { g_pupHidden = 0; g_pupHideReq = 0; log_write("[PUP] shown (peer back)\n"); }
                // comp164: log the spawned actor's own position every 2 s (is it being moved by the game?)
                static unsigned long pupLocAt = 0;
                if (pupLocAt == 0 || now - pupLocAt >= 2000) {
                    float l4[3];
                    if (safe_read_bytes(g_pupActor + 0x88, l4, 12)) {
                        pupLocAt = now;
                        log_hex("[PUP] actor x*100: ", (uintptr_t)(long)(l4[0] * 100.0f));
                        log_hex("[PUP] actor y*100: ", (uintptr_t)(long)(l4[1] * 100.0f));
                        log_hex("[PUP] actor z*100: ", (uintptr_t)(long)(l4[2] * 100.0f));
                        { int ar2[3]; if (safe_read_bytes(g_pupActor + 0x94, ar2, 12)) log_hex("[PUP] actor yaw*100: ", (uintptr_t)(long)((float)ar2[1] * (36000.0f / 65536.0f))); }
                        log_hex("[PUP] ticks: ", (uintptr_t)g_processEventCount); log_hex("[PUP] ms: ", now);
                    }
                }
                static unsigned long rmtAt = 0; // comp215: peer state 1 Hz (next to the shots)
                if (g_remoteStateSeen[0] && (rmtAt == 0 || now - rmtAt >= 1000)) {
                    rmtAt = now;
                    log_hex("[RMT] pos x*100: ", (uintptr_t)(long)(g_remoteStates[0].pos[0] * 100.0f));
                    log_hex("[RMT] pos y*100: ", (uintptr_t)(long)(g_remoteStates[0].pos[1] * 100.0f));
                    log_hex("[RMT] pos z*100: ", (uintptr_t)(long)(g_remoteStates[0].pos[2] * 100.0f));
                    log_hex("[RMT] bodyyaw*100: ", (uintptr_t)(long)(g_remoteStates[0].bodyYaw * 100.0f));
                    log_hex("[RMT] yaw*100: ", (uintptr_t)(long)(g_remoteStates[0].yaw * 100.0f));
                }
                static unsigned long pupAnimAt = 0; // comp215: puppet anim tick ~30 Hz on the game thread
                if (g_pupAnimOn && (g_pupPComp || g_pupSwapComp) && (pupAnimAt == 0 || now - pupAnimAt >= 33)) { pupAnimAt = now; g_pupAnimReq = 1; }
                if (g_pupLastMove == 0 || now - g_pupLastMove >= 100) {
                    g_pupLastMove = now;
                    pup2_move();
                }
            }
        }

        if (!isHost && (lastJoin == 0 || now - lastJoin >= 2000)) { // comp267: periodic JOIN = rejoin handshake (host re-adds an expired player, keeps the slot, sends the state snapshot)
            lastJoin = now;
            coop_relay_join(&g_relay);
        }

        // comp327: cutscene state machine on both roles (host hold timer; client start/play/end-state/fallback).
        if (g_evModuleOn) coop_events_cutscene_poll(now);
        // comp326: client sends a kind 2/3 confirm (NOT_READY / QUEUED / APPLIED / FAILED) as soon as one is ready.
        if (!isHost && g_evModuleOn) {
            CoopEventAck ack;
            if (coop_events_ack_step(&ack)) {
                int ar = coop_relay_send_ack(&g_relay, &ack);
                log_hex("[EVT] ack sent kind: ", (uintptr_t)ack.kind);
                log_hex("[EVT] ack sent res: ", (uintptr_t)ack.result);
                log_hex("[EVT] ack sent result: ", (uintptr_t)ar);
                if (ack.name[0]) { log_write("[EVT] ack sent name: "); log_write(ack.name); log_write("\n"); }
            }
        }

        // comp81/82: if the connected player count grew, a new client is in: replay the taken-item list.
        // It also repeats every 5 s while a client is present: a joining client is still loading its
        // world, so the first copies can arrive before its pickup objects exist (comp82).
        if (isHost && g_evModuleOn) {
            int pkPeers = coop_relay_player_count(&g_relay);
            if (pkPeers > g_pkLastPeers || (pkPeers > 0 && (g_pkLastResend == 0 || now - g_pkLastResend >= 5000))) {
                coop_events_request_resend();
                g_pkLastResend = now;
            }
            g_pkLastPeers = pkPeers;
        }

        // Only stream state once useful (host always; client after join or periodically).
        if (!isHost && !g_coopJoined) {
            Sleep(10);
            continue;
        }

        if ((lastState == 0 || now - lastState >= 40) && !(g_evModuleOn && coop_events_cutscene_active())) { // comp327: no state stream while a cutscene plays
            g_wdStage = 5;
            lastState = now;
            CoopPlayerState st;
            memset(&st, 0, sizeof(st));
            st.slot = 0;
            st.stamina = 100;
            if (g_localPosValid) {
                st.pos[0] = g_localPos[0]; st.pos[1] = g_localPos[1]; st.pos[2] = g_localPos[2];
                st.yaw = g_localYaw; st.pitch = g_localPitch; st.bodyYaw = g_localBodyYaw;
                // comp267: local speed (cm/s) over a ~100 ms window -> st.vel[0]; family + own gait phase -> animFam/animPhase
                static float sP[8][3]; static unsigned long sT[8]; static int sI = 0, sN = 0; float sp = 0.0f;
                sP[sI][0] = g_localPos[0]; sP[sI][1] = g_localPos[1]; sP[sI][2] = g_localPos[2]; sT[sI] = now; sI = (sI + 1) & 7; if (sN < 8) sN++;
                for (int k = 1; k < sN; k++) { int j = (sI - 1 - k + 16) & 7; unsigned long d = now - sT[j]; if (d >= 90) { float dx = g_localPos[0] - sP[j][0], dy = g_localPos[1] - sP[j][1], dz = g_localPos[2] - sP[j][2]; sp = pose_sqrt(dx * dx + dy * dy + dz * dz) * 1000.0f / (float)d; if (sp > 1500.0f) sp = 0.0f; break; } }
                g_localSpeed = sp; st.vel[0] = sp;
                // comp274: local hero BODY state (not keys): eye height = camera z - pawn z (stand ~141.6), vertical speed, height over the ground reference;
                // crouch / air flags with hysteresis; [ST] log every 250 ms. This is what selects the pose family (see pl_local_family).
                {
                    static unsigned long zT = 0, stLogAt = 0; static float zPrev = 0.0f, vzF = 0.0f, gndZ = 0.0f; static int zInit = 0, cSt = 0, aSt = 0; static unsigned long airAt = 0, calT = 0, restT = 0;
                    float hz = g_localPos[2];
                    if (!zInit) { zInit = 1; zPrev = hz; gndZ = hz; zT = now; restT = now; }
                    if (now != zT) { float dtz = (float)(now - zT) * 0.001f; if (dtz > 0.005f) { float vz = (hz - zPrev) / dtz; if (vz > 1500.0f) vz = 0.0f; if (vz < -1500.0f) vz = 0.0f; vzF = vzF * 0.6f + vz * 0.4f; zPrev = hz; zT = now; } }
                    float cp[3]; float eyeH = 0.0f;
                    if (g_sampCam && safe_read_bytes(g_sampCam + 0x70, cp, 12)) eyeH = cp[2] - hz;
                    // comp283: ground reference. The first sample can be taken during level load at another height (school: alt read -22087 cm and never
                    // recovered), so the reference snaps to the body height only when the hero was at rest for 600 ms.
                    // comp304: the cave start (z 4497 cm) showed alt 2512 cm stuck: the air flag kept toggling and never let the reference snap.
                    // Now: 600 ms without vertical movement means grounded: reference snaps and air is off (a jump/fall needs |vz| > 70 or alt > 20
                    // while rest time is short).
                    int rest = (vzF < 20.0f && vzF > -20.0f);
                    if (rest) { if ((now - restT) >= 600) { gndZ = hz; if (aSt) { aSt = 0; g_bodyLandUntil = now + 1500; } } } else restT = now;
                    float alt = hz - gndZ;
                    if (rest) gndZ += (hz - gndZ) * 0.05f; // slow ground reference follow (stairs)
                    if (!aSt && !rest && vzF > -45.0f && alt > -40.0f && alt < 40.0f) { gndZ += (hz - gndZ) * 0.35f; alt = hz - gndZ; } // comp313: while grounded the ground reference follows slope steps (no false air on a walk down a slope)
                    // comp283: crouch = eye height below 112 cm for 300 ms continuously (a pawn teleport makes the camera lag for ~200 ms: not a crouch),
                    // off above 128 cm. Never crouched in the hero body in the school: keys (comp276) and the Duck exec function (comp281) leave eyeH at 141.5 cm.
                    if (eyeH > 5.0f && eyeH < 112.0f) { if (!calT) calT = now; } else calT = 0;
                    if (!cSt) { if (calT && (now - calT) >= 300) cSt = 1; } else if (eyeH > 128.0f) cSt = 0;
                    // comp283: air = real jump rise or real fall: height over the ground > 20 cm or vertical speed > 70 cm/s up or < -70 cm/s down;
                    // off when back near the ground with |vz| < 30 cm/s (or after 1.5 s); the 450 ms after air is the landing window.
                    int wasAir = aSt;
                    if (!aSt) { if (alt > 20.0f || vzF > 70.0f || vzF < -70.0f) { aSt = 1; airAt = now; } }
                    else if ((alt < 8.0f && vzF < 30.0f && vzF > -30.0f) || (now - airAt) > 1500) aSt = 0;
                    if (wasAir && !aSt) g_bodyLandUntil = now + 1500; // comp293: landing window 1.5 s (was 450 ms): check for a real landing stance after touchdown
                    g_bodyEyeH = eyeH; g_bodyVz = vzF; g_bodyAlt = alt; g_bodyCrouch = cSt; g_bodyAir = aSt;
                    // comp288: also log the hero state bytes at +0x7F0..+0x7F3 (the helper's stance/mode bytes), the hero Z (+0x90) and the measured speed every 250 ms.
                    static float hz90L = 0.0f; if ((now - stLogAt) >= 250) { unsigned char stb[4] = { 0, 0, 0, 0 }; uintptr_t hh = g_sampHero; if (hh) { safe_read_bytes(hh + 0x7F0, stb, 4); safe_read_bytes(hh + 0x90, &hz90L, 4); } stLogAt = now; log_hex("[ST] eyeH x10: ", (uintptr_t)(long)(eyeH * 10.0f)); log_hex("[ST] vz x10: ", (uintptr_t)(long)(vzF * 10.0f)); log_hex("[ST] alt x10: ", (uintptr_t)(long)(alt * 10.0f)); log_hex("[ST] crouch: ", (uintptr_t)cSt); log_hex("[ST] air: ", (uintptr_t)aSt); log_hex("[ST] st7F0: ", stb[0]); log_hex("[ST] st7F1: ", stb[1]); log_hex("[ST] st7F2: ", stb[2]); log_hex("[ST] st7F3: ", stb[3]); log_hex("[ST] z90 x10: ", (uintptr_t)(long)(hz90L * 10.0f)); log_hex("[ST] sp x10: ", (uintptr_t)(long)(sp * 10.0f)); }
                }
                {
                    static int sFam = 0; static float sPh = 0.0f; static unsigned long sPhT = 0; float dt = sPhT ? (float)(now - sPhT) * 0.001f : 0.04f; if (dt > 0.2f) dt = 0.2f; sPhT = now;
                    // comp283: gait phase from the real movement distance of the body (cm per tick), not from speed x time: starts, stops and back-steps
                    // advance the phase only as far as the hero really moved. One walk cycle = 172 cm, run = 235 cm, crouch walk = 110 cm.
                    static float ppX = 0.0f, ppY = 0.0f; static int ppInit = 0; float moved = 0.0f;
                    if (!ppInit) { ppInit = 1; ppX = g_localPos[0]; ppY = g_localPos[1]; }
                    { float ddx = g_localPos[0] - ppX, ddy = g_localPos[1] - ppY; ppX = g_localPos[0]; ppY = g_localPos[1];
                      moved = pose_sqrt(ddx * ddx + ddy * ddy); if (moved > 50.0f) moved = 0.0f; } // > 50 cm in one tick = teleport: no phase jump
                    int fam = pl_local_family(sp);
                    if (fam != sFam) { if (fam == 1 || fam == 2 || fam == 4 || fam == 6) sPh = 0.0f; if (fam == 3 || fam == 5) sPh = 0.5f; log_hex("[AN] family: ", (uintptr_t)fam); log_hex("[AN] speed x10: ", (uintptr_t)(long)(sp * 10.0f)); log_hex("[AN] moved x100: ", (uintptr_t)(long)(moved * 100.0f)); sFam = fam; }
                    switch (fam) { case 1: sPh += moved / 172.0f; break; case 2: sPh += moved / 235.0f; break; case 3: sPh += dt * 0.12f; break; case 4: sPh += dt / 0.8f; break; case 5: sPh += moved / 110.0f; break; case 6: sPh += dt / 0.45f; break; default: sPh += dt * 0.12f; }
                    while (sPh >= 1.0f) sPh -= 1.0f; while (sPh < 0.0f) sPh += 1.0f;
                    st.animFam = (unsigned char)fam; st.animPhase = sPh;
                    { int rt = fam == 1 ? (int)(sp / 172.0f * 100.0f) : fam == 2 ? (int)(sp / 235.0f * 100.0f) : fam == 5 ? (int)(sp / 110.0f * 100.0f) : 100; if (rt < 0) rt = 0; if (rt > 255) rt = 255; st.animRate = (unsigned char)rt; }
                    if (fam == 3) st.flags = COOP_FLAG_CROUCH; else if (fam == 5) st.flags = COOP_FLAG_PRONE; // comp324: crawl (5) sends PRONE now (was CROUCH); the receiver selects family 5 for both, the flags now match the stance; comp309: no SPRINT flag from a family (family 2 dropped for good)
                    if (g_forceFlag >= 0) st.flags = (unsigned char)g_forceFlag; // comp300: test-only forced sender flags
                    if (g_forceFam >= 0) { fam = g_forceFam; st.animFam = (unsigned char)fam; st.animPhase = sPh; } // comp300: test-only forced sender family
                    // comp294: phase drift test: distance-based cycles (moved/172) vs the old speed-based cycles (speed x dt / 172), plus the real path length (cm).
                    { static float phDist = 0.0f, phOld = 0.0f, phCm = 0.0f; static unsigned long phLogAt = 0;
                      if (fam == 1 || fam == 2) { phDist += moved / 172.0f; phOld += sp * dt / 172.0f; phCm += moved; }
                      if ((now - phLogAt) >= 500) { phLogAt = now; log_hex("[PH] dist cyc x1000: ", (uintptr_t)(long)(phDist * 1000.0f)); log_hex("[PH] old cyc x1000: ", (uintptr_t)(long)(phOld * 1000.0f)); log_hex("[PH] path cm x10: ", (uintptr_t)(long)(phCm * 10.0f)); log_hex("[PH] fam: ", (uintptr_t)fam); } }
                }
            } else if (selftest) {
                float t = (float)(now - g_coopStartTick) * 0.001f;
                st.pos[0] = t * 10.0f; st.pos[1] = 20.0f; st.pos[2] = 30.0f;
                st.yaw = t * 5.0f;
            }
            coop_relay_send_state(&g_relay, &st);
            g_coopTxStates++;
            g_wdState++; g_wdStage = 6;
        }

        if (!g_wdAbort && (lastReport == 0 || now - lastReport >= 2000)) { // comp325: skip the 2 s report while yielded
            lastReport = now;
            log_hex("[COOP] tx states: ", (uintptr_t)g_coopTxStates);
            log_hex("[COOP] rx states: ", (uintptr_t)g_coopRxStates);
            log_hex("[COOP] rx packets: ", (uintptr_t)g_coopRxPackets);
            log_hex("[COOP] relay players: ", (uintptr_t)coop_relay_player_count(&g_relay));
            log_hex("[COOP] local valid: ", (uintptr_t)g_localPosValid);
            log_hex("[COOP] local x*100: ", (uintptr_t)(long)(g_localPos[0] * 100.0f));
            log_hex("[COOP] local y*100: ", (uintptr_t)(long)(g_localPos[1] * 100.0f));
            log_hex("[COOP] local z*100: ", (uintptr_t)(long)(g_localPos[2] * 100.0f));
            log_hex("[COOP] local yaw*100: ", (uintptr_t)(long)(g_localYaw * 100.0f));
            log_hex("[COOP] local bodyyaw*100: ", (uintptr_t)(long)(g_localBodyYaw * 100.0f));
            for (int s = 0; s < COOP_MAX_PLAYERS; s++) {
                if (g_remoteStateSeen[s]) {
                    log_hex("[COOP] slot seen: ", (uintptr_t)s);
                    log_hex("[COOP] slot pos.x*100: ", (uintptr_t)(long)(g_remoteStates[s].pos[0] * 100.0f));
                    log_hex("[COOP] slot pos.y*100: ", (uintptr_t)(long)(g_remoteStates[s].pos[1] * 100.0f));
                    log_hex("[COOP] slot pos.z*100: ", (uintptr_t)(long)(g_remoteStates[s].pos[2] * 100.0f));
                    log_hex("[COOP] slot yaw*100: ", (uintptr_t)(long)(g_remoteStates[s].yaw * 100.0f));
                    log_hex("[COOP] slot pitch*100: ", (uintptr_t)(long)(g_remoteStates[s].pitch * 100.0f));
                    log_hex("[COOP] slot bodyyaw*100: ", (uintptr_t)(long)(g_remoteStates[s].bodyYaw * 100.0f));
                }
            }
        }
        g_wdStage = 7;
        Sleep(10);
    }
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
    HRESULT hr = g_pRealDirectInput8Create(hinst, dwVersion, riidltf, ppvOut, punkOuter);
    if (!g_vanilla && (g_hooks & 4) && hr == 0 && ppvOut && *ppvOut) PatchDirectInputObject(*ppvOut);
    return hr;
}

// ---- coop.ini reader: plain key=value lines, # or ; comments, [sections] ignored ----
static char ini_lower(char c) { if (c >= 'A' && c <= 'Z') return (char)(c + 32); return c; }
static int ini_eq_key(const char* a, int alen, const char* b)
{
    int i = 0;
    while (i < alen && b[i]) { if (ini_lower(a[i]) != ini_lower(b[i])) return 0; i++; }
    return (i == alen && b[i] == 0);
}
static unsigned long ini_num(const char* s, int len)
{
    unsigned long v = 0; int i = 0;
    while (i < len && (s[i] < '0' || s[i] > '9')) i++;
    for (; i < len && s[i] >= '0' && s[i] <= '9'; i++) v = v * 10 + (unsigned long)(s[i] - '0');
    return v;
}
static void ini_apply(const char* key, int klen, const char* val, int vlen)
{
    while (klen > 0 && (key[0] == ' ' || key[0] == '\t')) { key++; klen--; }
    while (klen > 0 && (key[klen - 1] == ' ' || key[klen - 1] == '\t')) klen--;
    while (vlen > 0 && (val[0] == ' ' || val[0] == '\t')) { val++; vlen--; }
    while (vlen > 0 && (val[vlen - 1] == ' ' || val[vlen - 1] == '\t' || val[vlen - 1] == '\r')) vlen--;
    if (ini_eq_key(key, klen, "role")) {
        if (vlen >= 4 && ini_lower(val[0]) == 'h') { g_iniHasRole = 1; g_iniIsHost = 1; log_write("[INI] role: host"); }
        else if (vlen >= 6 && ini_lower(val[0]) == 'c') { g_iniHasRole = 1; g_iniIsHost = 0; log_write("[INI] role: client"); }
        else if (vlen >= 4 && ini_lower(val[0]) == 's') { g_iniHasRole = 0; log_write("[INI] role: solo"); }
    } else if (ini_eq_key(key, klen, "hostip")) {
        int i = 0, ok = 0;
        while (i < vlen && i < 31) {
            char c = val[i];
            if ((c >= '0' && c <= '9') || c == '.') { g_iniHostIp[i] = c; if (c == '.') ok = 1; i++; }
            else break;
        }
        g_iniHostIp[i] = 0;
        if (i > 0 && ok) {
            g_iniHasHostIp = 1;
            char m[64]; m[0] = 0;
            str_cat(m, "[INI] hostip: ", 64);
            str_cat(m, g_iniHostIp, 64);
            log_write(m);
        }
    } else if (ini_eq_key(key, klen, "port")) {
        unsigned long v = ini_num(val, vlen);
        if (v > 0 && v < 65536) { g_iniPort = (unsigned short)v; log_hex("[INI] port: ", v); }
    } else if (ini_eq_key(key, klen, "sgate")) {
        unsigned long v = ini_num(val, vlen);
        if (v <= 100000UL) { g_gateR100 = (long)(v * 100); log_hex("[INI] sgate cm: ", v); }
    } else if (ini_eq_key(key, klen, "gpause")) {
        unsigned long v = ini_num(val, vlen);
        g_gatePauseEnable = v ? 1 : 0; log_hex("[INI] gpause: ", (uintptr_t)g_gatePauseEnable);
    } else if (ini_eq_key(key, klen, "gcap")) {
        unsigned long v = ini_num(val, vlen);
        if (v > 0) { g_gatePauseCap = v; log_hex("[INI] gcap ms: ", v); }
    }
}
static void ini_load(const char* path)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { log_write("[INI] no coop.ini (using env vars only)"); return; }
    char buf[1024];
    DWORD got = 0;
    if (!ReadFile(h, buf, 1023, &got, NULL)) got = 0;
    CloseHandle(h);
    buf[got] = 0;
    log_write("[INI] loaded coop.ini");
    int i = 0;
    while (buf[i]) {
        int ls = i;
        while (buf[i] && buf[i] != '\n') i++;
        int le = i;
        if (buf[i] == '\n') i++;
        int p = ls;
        while (p < le && (buf[p] == ' ' || buf[p] == '\t' || buf[p] == '\r')) p++;
        if (p >= le || buf[p] == '#' || buf[p] == ';' || buf[p] == '[') continue;
        int eq = p;
        while (eq < le && buf[eq] != '=') eq++;
        if (eq >= le) continue;
        ini_apply(buf + p, eq - p, buf + eq + 1, le - eq - 1);
    }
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
                g_inputPath[0] = '\0';
                str_cat(g_inputPath, modPath, 260);
                str_cat(g_inputPath, "ol2_input.txt", 260);
            }
        }
        {
            char iniPath[260];
            iniPath[0] = '\0';
            int k = 0;
            while (g_logPath[k] && k < 250) { iniPath[k] = g_logPath[k]; k++; }
            while (k > 0 && iniPath[k - 1] != '\\' && iniPath[k - 1] != '/') k--;
            iniPath[k] = 0;
            str_cat(iniPath, "coop.ini", 260);
            ini_load(iniPath);
        }
        {
            char v[8];
            DWORD n = GetEnvironmentVariableA("OL2COOP_INPUT_LOG", v, 7);
            if (n > 0 && n < 7 && v[0] == '1') g_inputLog = 1;
        }
        {
            char v[8];
            DWORD n = GetEnvironmentVariableA("OL2COOP_EVENTS_OFF", v, 7);
            if (n > 0 && n < 7 && v[0] == '1') g_evModuleOn = 0;
        }
        {
            char v[8]; DWORD n;
            n = GetEnvironmentVariableA("OL2COOP_NOGATE", v, 7); if (n > 0 && n < 7 && v[0] == '1') g_dbgNoGate = 1;
            n = GetEnvironmentVariableA("OL2COOP_NOLABEL", v, 7); if (n > 0 && n < 7 && v[0] == '1') g_dbgNoLabel = 1;
            n = GetEnvironmentVariableA("OL2COOP_NOSYNC", v, 7); if (n > 0 && n < 7 && v[0] == '1') g_dbgNoSync = 1;
        }

        {
            char v[8];
            DWORD n = GetEnvironmentVariableA("OL2COOP_VANILLA", v, 7);
            if (n > 0 && n < 7 && v[0] == '1') g_vanilla = 1;
        }
        {
            char v[16];
            DWORD n = GetEnvironmentVariableA("OL2COOP_HOOKS", v, 15);
            if (n > 0 && n < 15) { int x = 0; for (DWORD i = 0; i < n; i++) { if (v[i] >= '0' && v[i] <= '9') x = x * 10 + (v[i] - '0'); else break; } g_hooks = x; }
        }
        {
            HMODULE k32 = GetModuleHandleA("kernel32.dll");
            void* (WINAPI *pAVEH)(DWORD, void*) = k32 ? (void*)GetProcAddress(k32, "AddVectoredExceptionHandler") : 0;
            if (pAVEH) { pAVEH(1, (void*)ol2_veh); log_write("[INIT] crash logger (VEH) on"); }
        }
        log_write("[INIT] Outlast 2 Co-op Proxy DLL (dinput8.dll) attached.");
        log_hex("[INIT] event module: ", (uintptr_t)(unsigned)g_evModuleOn);
        CreateThread(NULL, 0, ModWorkerThread, NULL, 0, NULL);
        CreateThread(NULL, 0, CoopRuntimeThread, NULL, 0, NULL);
        CreateThread(NULL, 0, HeroSamplerThread, NULL, 0, NULL);
        { char wdb[8]; DWORD wdn = GetEnvironmentVariableA("OL2COOP_WD", wdb, 7); if (!(wdn > 0 && wdn < 7 && wdb[0] == '0')) CreateThread(NULL, 0, watchdog_thread, NULL, 0, NULL); }
        {
            char v[8];
            DWORD n = GetEnvironmentVariableA("OL2COOP_AUTO_MENU", v, 7);
            if (n > 0 && n < 7 && v[0] == '1') CreateThread(NULL, 0, AutoMenuThread, NULL, 0, NULL);
        }
    }
    return TRUE;
}

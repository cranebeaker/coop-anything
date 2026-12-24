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
static int NameFromEntry(void* entry, char* out, int cap);

typedef struct _COOP_MBI {
    void*     BaseAddress;
    void*     AllocationBase;
    DWORD     AllocationProtect;
    DWORD     __alignment1;
    uintptr_t RegionSize;
    DWORD     State;
    DWORD     Protect;
    DWORD     Type;
    DWORD     __alignment2;
} COOP_MBI;
__declspec(dllimport) uintptr_t __stdcall VirtualQuery(const void*, COOP_MBI*, uintptr_t);

#define COOP_MEM_COMMIT 0x1000
#define COOP_READABLE (0x02 /*READONLY*/ | 0x04 /*READWRITE*/ | 0x20 /*EXECUTE_READ*/ | 0x40 /*EXECUTE_READWRITE*/ | 0x08 /*WRITECOPY*/ | 0x80 /*EXECUTE_WRITECOPY*/)

// Bytes readable from p within its own committed region, 0 if p is not readable at all.
// A cheap alignment test is not enough: the field-offset walk dereferenced an aligned
// non-null garbage pointer and took the game down with it (exit code 3). But requiring a
// fixed large span is also wrong - a short FName entry can sit at the end of a region,
// and demanding 64 bytes rejected almost every name. So callers ask how much is there.
static uintptr_t ReadableBytes(const void* p)
{
    COOP_MBI mbi;
    uintptr_t v = (uintptr_t)p;
    if (v < 0x10000) return 0;
    if (VirtualQuery(p, &mbi, sizeof(mbi)) != sizeof(mbi)) return 0;
    if (mbi.State != COOP_MEM_COMMIT) return 0;
    if (!(mbi.Protect & COOP_READABLE)) return 0;
    if (mbi.Protect & 0x100 /*PAGE_GUARD*/) return 0;
    return ((uintptr_t)mbi.BaseAddress + mbi.RegionSize) - v;
}

static int Readable(const void* p, uintptr_t size)
{
    if (((uintptr_t)p & 7) != 0) return 0;
    return ReadableBytes(p) >= size;
}

static int PlausiblePointer(void* p)
{
    /* a UObject read reaches Name at +0x50 and Class at +0x58 */
    return Readable(p, 0x60);
}

// Copies an FNameEntry's ANSI chars into out. Returns 0 if the entry looks unusable.
static int NameFromEntry(void* entry, char* out, int cap)
{
    /* No alignment requirement here: FNameEntry blocks are sized by string length and
       are not all 8-aligned, and demanding 8-alignment rejected ~90% of the name table. */
    uintptr_t avail = ReadableBytes(entry);
    if (avail < FNAME_STR_OFF + 2) return 0;              /* index + at least one char */
    int index = *(int*)((BYTE*)entry + 8);
    if (index & 1) return 0;                              /* wide name: not needed here */
    const char* src = (const char*)entry + FNAME_STR_OFF;
    int room = (int)(avail - FNAME_STR_OFF);
    if (room > cap - 1) room = cap - 1;
    int i = 0;
    while (i < room && src[i] >= 0x20 && src[i] < 0x7F) { out[i] = src[i]; i++; }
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


// Writes an unsigned decimal into out (no NUL) and returns the number of chars written.
static int u32_to_dec(unsigned int v, char* out)
{
    char tmp[12];
    int n = 0;
    if (v == 0) { out[0] = '0'; return 1; }
    while (v && n < 12) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    return n;
}


// Scores every 4-byte slot in a UObject header as a candidate FName index field, across
// many live objects from GObjects. The right offset resolves to a printable name for
// almost every object AND yields thousands of distinct names; a wrong offset (a float,
// a counter, a pointer half) either fails to resolve or collapses to a few values.
// With GNames.Num < 65536 a 64 Kbit bitmap counts distinct indices exactly.
#define PROBE_OBJECTS 8192
static unsigned char g_idxSeen[8192]; /* 65536 bits */


static void FindNameOffset(CoopTArray* names, CoopTArray* objs)
{
    char buf[128];
    char line[256];
    int bestOff = -1, bestDistinct = 0, bestValid = 0;

    if (!names->Data || !objs->Data || objs->Num <= 0) {
        log_write("[NAMEOFF] globals not readable; skipping.");
        return;
    }
    int total = objs->Num < PROBE_OBJECTS ? objs->Num : PROBE_OBJECTS;

    log_write("[NAMEOFF] scoring candidate FName offsets over live objects:");
    for (int off = 0x08; off <= 0x80; off += 4) {
        for (int z = 0; z < (int)sizeof(g_idxSeen); z++) g_idxSeen[z] = 0;
        int valid = 0, distinct = 0, seen = 0;
        for (int i = 0; i < total; i++) {
            void* obj = objs->Data[i];
            if (!PlausiblePointer(obj)) continue;
            seen++;
            int idx = *(int*)((BYTE*)obj + off);
            if (idx < 0 || idx >= names->Num) continue;
            if (!NameByIndex(names, idx, buf, sizeof(buf))) continue;
            valid++;
            unsigned u = (unsigned)idx;
            if (!(g_idxSeen[u >> 3] & (1u << (u & 7)))) {
                g_idxSeen[u >> 3] |= (unsigned char)(1u << (u & 7));
                distinct++;
            }
        }
        if (seen == 0) break;
        /* report as: offset, valid-of-seen, distinct */
        int i = 0;
        const char* pre = "[NAMEOFF]  +0x";
        while (pre[i]) { line[i] = pre[i]; i++; }
        line[i++] = "0123456789ABCDEF"[(off >> 4) & 0xF];
        line[i++] = "0123456789ABCDEF"[off & 0xF];
        const char* mid = "  valid=";
        for (int k = 0; mid[k]; k++) line[i++] = mid[k];
        i += u32_to_dec(valid, line + i);
        const char* mid2 = "/";
        for (int k = 0; mid2[k]; k++) line[i++] = mid2[k];
        i += u32_to_dec(seen, line + i);
        const char* mid3 = "  distinct=";
        for (int k = 0; mid3[k]; k++) line[i++] = mid3[k];
        i += u32_to_dec(distinct, line + i);
        line[i] = '\0';
        log_write(line);

        /* winner must resolve for nearly every object, not just many of them */
        if (valid * 20 >= seen * 19 && distinct > bestDistinct) {
            bestDistinct = distinct; bestOff = off; bestValid = valid;
        }
    }

    if (bestOff < 0) {
        log_write("[NAMEOFF] INCONCLUSIVE: no offset resolved for >=95% of objects.");
        return;
    }
    {
        int i = 0;
        const char* pre = "[NAMEOFF] BEST = +0x";
        while (pre[i]) { line[i] = pre[i]; i++; }
        line[i++] = "0123456789ABCDEF"[(bestOff >> 4) & 0xF];
        line[i++] = "0123456789ABCDEF"[bestOff & 0xF];
        const char* mid = " with distinct=";
        for (int k = 0; mid[k]; k++) line[i++] = mid[k];
        i += u32_to_dec(bestDistinct, line + i);
        line[i] = '\0';
        log_write(line);
    }
    /* Name the first objects at the winning offset. UE3 creates its core classes first,
       so these should read like engine class/package names, not like noise. */
    log_write("[NAMEOFF] first live objects at that offset:");
    {
        int shown = 0;
        for (int i = 0; i < total && shown < 12; i++) {
            void* obj = objs->Data[i];
            if (!PlausiblePointer(obj)) continue;
            int idx = *(int*)((BYTE*)obj + bestOff);
            if (!NameByIndex(names, idx, buf, sizeof(buf))) continue;
            int j = 0;
            const char* pre = "[NAMEOFF]   [";
            while (pre[j]) { line[j] = pre[j]; j++; }
            j += u32_to_dec(i, line + j);
            line[j++] = ']'; line[j++] = ' ';
            for (int k = 0; buf[k] && j < 240; k++) line[j++] = buf[k];
            line[j] = '\0';
            log_write(line);
            shown++;
        }
    }
}


// ================= Object naming (offsets confirmed in-game, see NOTES section 13) ====
#define UOBJECT_NAME_OFF  0x50   /* FName index; 8192/8192 objects resolve, 5765 distinct */
#define USTRUCT_SUPER_OFF 0x80   /* UStruct::SuperField, per the GObjects IsA() walk      */

static CoopTArray* g_names = NULL;
static CoopTArray* g_objects = NULL;

static const char* ObjName(void* obj, char* out, int cap)
{
    if (!PlausiblePointer(obj) || !g_names) return NULL;
    int idx = *(int*)((BYTE*)obj + UOBJECT_NAME_OFF);
    return NameByIndex(g_names, idx, out, cap);
}

static int StrEq(const char* a, const char* b)
{
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == *b;
}

static void AppendStr(char* line, int* i, const char* s, int cap)
{
    for (int k = 0; s[k] && *i < cap - 1; k++) line[(*i)++] = s[k];
}

// Finds the UClass object with this name by scanning GObjects. Returns NULL if absent.
static void* FindClassObject(const char* className)
{
    char nbuf[128], cbuf[128];
    if (!g_objects || !g_objects->Data) return NULL;
    for (int i = 0; i < g_objects->Num; i++) {
        void* obj = g_objects->Data[i];
        if (!PlausiblePointer(obj)) continue;
        const char* n = ObjName(obj, nbuf, sizeof(nbuf));
        if (!n || !StrEq(n, className)) continue;
        void* cls = *(void**)((BYTE*)obj + UOBJECT_CLASS_OFF);
        const char* cn = ObjName(cls, cbuf, sizeof(cbuf));
        if (cn && StrEq(cn, "Class")) return obj;   /* the class itself, not an instance */
    }
    return NULL;
}

// Calibrates UStruct::Children and UField::Next by walking a known class and keeping the
// offset pair that produces the longest chain of nameable objects. Same principle as the
// FName offset scorer: assume no layout, report what the layout turns out to be.
static void FindFieldOffsets(const char* probeClass)
{
    char buf[128], line[256];
    void* cls = FindClassObject(probeClass);
    int bestChild = -1, bestNext = -1, bestLen = 0;

    if (!cls) {
        int i = 0; line[0] = '\0';
        AppendStr(line, &i, "[FIELDS] class not found in GObjects: ", sizeof(line));
        AppendStr(line, &i, probeClass, sizeof(line));
        line[i] = '\0'; log_write(line);
        return;
    }
    log_hex("[FIELDS] probe class object: ", (uintptr_t)cls);

    for (int childOff = 0x58; childOff <= 0xD0; childOff += 8) {
        void* first = *(void**)((BYTE*)cls + childOff);
        if (!PlausiblePointer(first)) continue;
        if (!ObjName(first, buf, sizeof(buf))) continue;
        for (int nextOff = 0x38; nextOff <= 0x90; nextOff += 8) {
            int len = 0;
            void* node = first;
            while (PlausiblePointer(node) && len < 4096) {
                if (!ObjName(node, buf, sizeof(buf))) break;
                len++;
                void* nxt = *(void**)((BYTE*)node + nextOff);
                if (nxt == node) break;             /* self-loop: wrong offset */
                node = nxt;
            }
            if (len > bestLen) { bestLen = len; bestChild = childOff; bestNext = nextOff; }
        }
    }

    if (bestLen < 2) { log_write("[FIELDS] INCONCLUSIVE: no offset pair walked a field chain."); return; }
    {
        int i = 0; line[0] = '\0';
        AppendStr(line, &i, "[FIELDS] BEST Children=+0x", sizeof(line));
        line[i++] = "0123456789ABCDEF"[(bestChild >> 4) & 0xF];
        line[i++] = "0123456789ABCDEF"[bestChild & 0xF];
        AppendStr(line, &i, " Next=+0x", sizeof(line));
        line[i++] = "0123456789ABCDEF"[(bestNext >> 4) & 0xF];
        line[i++] = "0123456789ABCDEF"[bestNext & 0xF];
        AppendStr(line, &i, " chain=", sizeof(line));
        i += u32_to_dec((unsigned)bestLen, line + i);
        line[i] = '\0'; log_write(line);
    }
    /* Name the first members so a human can see whether this really is the class body. */
    {
        void* node = *(void**)((BYTE*)cls + bestChild);
        for (int k = 0; k < 14 && PlausiblePointer(node); k++) {
            char cbuf[128];
            if (!ObjName(node, buf, sizeof(buf))) break;
            void* ncls = *(void**)((BYTE*)node + UOBJECT_CLASS_OFF);
            const char* cn = ObjName(ncls, cbuf, sizeof(cbuf));
            int i = 0; line[0] = '\0';
            AppendStr(line, &i, "[FIELDS]   ", sizeof(line));
            AppendStr(line, &i, buf, sizeof(line));
            AppendStr(line, &i, " : ", sizeof(line));
            AppendStr(line, &i, cn ? cn : "?", sizeof(line));
            line[i] = '\0'; log_write(line);
            node = *(void**)((BYTE*)node + bestNext);
        }
    }
}


// ================= UProperty::Offset calibration + the offsets the sync layer needs ====
#define USTRUCT_CHILDREN_OFF 0x88   /* confirmed: walking Object gives its 401 members   */
#define UFIELD_NEXT_OFF      0x68   /* confirmed: OLHero chain walks 1805 members        */
#define USTRUCT_PROPSIZE_OFF 0x90   /* PropertiesSize = Offset + ElementSize*ArrayDim (0x50D37) */
/* UProperty, from code: 0x50D37 computes PropertiesSize from these three in one run, and
   ProcessEvent's parm walk reads flags at +0x78 then `movsxd r8,[rbx+0x94]`.
   These structs are packed to 4, so +0x94 is NOT 8-aligned: read it unaligned and never
   let a C struct re-pad it. PropertyFlags is 64-bit; the low dword alone loses flags. */
#define UPROP_ARRAYDIM_OFF   0x70   /* int32  */
#define UPROP_ELEMSIZE_OFF   0x74   /* int32  */
#define UPROP_FLAGS_OFF      0x78   /* uint64 */
#define UPROP_OFFSET_OFF     0x94   /* int32, signed, read with movsxd */

static int EndsWithProperty(const char* n)
{
    int len = 0;
    while (n[len]) len++;
    if (len < 8) return 0;
    const char* suf = "Property";
    for (int i = 0; i < 8; i++) if (n[len - 8 + i] != suf[i]) return 0;
    return 1;
}

static int IsPropertyNode(void* node, char* cbuf, int cap)
{
    void* cls = *(void**)((BYTE*)node + UOBJECT_CLASS_OFF);
    const char* cn = ObjName(cls, cbuf, cap);
    return cn && EndsWithProperty(cn);
}

// Verifies UProperty::Offset = +0x94 against the class it is given, instead of searching.
// A blind search is not safe here: scoring by "distinct and in range" alone picked +0x40,
// which is a per-export identifier, and produced Location and Rotation 11 bytes apart -
// impossible for a 12-byte FVector. The real test is structural: field extents, computed
// as Offset + ElementSize*ArrayDim, must not overlap and must fit inside PropertiesSize.
static int VerifyOffsetField(void* cls)
{
    char nbuf[128], cbuf[128], line[256];
    int propsSize = *(int*)((BYTE*)cls + USTRUCT_PROPSIZE_OFF);
    int props = 0, inRange = 0, maxEnd = 0;

    log_hex("[PROPOFF] PropertiesSize: ", (uintptr_t)(unsigned)propsSize);
    void* node = *(void**)((BYTE*)cls + USTRUCT_CHILDREN_OFF);
    for (int k = 0; k < 4096 && PlausiblePointer(node); k++) {
        if (!ObjName(node, nbuf, sizeof(nbuf))) break;
        if (IsPropertyNode(node, cbuf, sizeof(cbuf))) {
            props++;
            int off  = *(int*)((BYTE*)node + UPROP_OFFSET_OFF);
            int dim  = *(int*)((BYTE*)node + UPROP_ARRAYDIM_OFF);
            int esz  = *(int*)((BYTE*)node + UPROP_ELEMSIZE_OFF);
            int end  = off + (dim > 0 ? dim : 1) * (esz > 0 ? esz : 1);
            if (off >= 0 && propsSize > 0 && end <= propsSize) inRange++;
            if (end > maxEnd) maxEnd = end;
        }
        node = *(void**)((BYTE*)node + UFIELD_NEXT_OFF);
    }
    int i = 0; line[0] = '\0';
    AppendStr(line, &i, "[PROPOFF] properties=", sizeof(line));
    i += u32_to_dec((unsigned)props, line + i);
    AppendStr(line, &i, " fitting PropertiesSize=", sizeof(line));
    i += u32_to_dec((unsigned)inRange, line + i);
    AppendStr(line, &i, " maxFieldEnd=", sizeof(line));
    i += u32_to_dec((unsigned)maxEnd, line + i);
    line[i] = '\0'; log_write(line);
    log_write(props > 0 && inRange == props
              ? "[PROPOFF] CONFIRMED: every field fits inside PropertiesSize."
              : "[PROPOFF] WARNING: some fields fall outside PropertiesSize.");
    return UPROP_OFFSET_OFF;
}

// Reports the instance offset of the properties the sync layer actually needs, walking
// the class and all its parents. Read-only: it reports, it does not touch game state.
static void ReportSyncProperties(const char* className, int propOff)
{
    static const char* kWanted[] = {
        "Location", "Rotation", "Velocity", "Physics", "Role", "RemoteRole", "Base",
        "Health", "HealthMax", "PreciseHealth", "Stamina", "CamcorderState",
        "bMicrophoneActive", "bIsCrouched", "Controller", "Pawn", 0
    };
    char nbuf[128], cbuf[128], snbuf[128], line[256];
    void* cls = FindClassObject(className);
    if (!cls || propOff < 0) { log_write("[SYNC] cannot report (class or offset unknown)."); return; }

    int i0 = 0; line[0] = '\0';
    AppendStr(line, &i0, "[SYNC] property offsets for ", sizeof(line));
    AppendStr(line, &i0, className, sizeof(line));
    AppendStr(line, &i0, " and parents:", sizeof(line));
    line[i0] = '\0'; log_write(line);

    void* cur = cls;
    for (int depth = 0; depth < 12 && PlausiblePointer(cur); depth++) {
        const char* sn = ObjName(cur, snbuf, sizeof(snbuf));
        if (!sn) break;
        void* node = *(void**)((BYTE*)cur + USTRUCT_CHILDREN_OFF);
        for (int k = 0; k < 4096 && PlausiblePointer(node); k++) {
            const char* n = ObjName(node, nbuf, sizeof(nbuf));
            if (!n) break;
            if (IsPropertyNode(node, cbuf, sizeof(cbuf))) {
                for (int w = 0; kWanted[w]; w++) {
                    if (StrEq(n, kWanted[w])) {
                        int v = *(int*)((BYTE*)node + propOff);
                        int i = 0; line[0] = '\0';
                        AppendStr(line, &i, "[SYNC]   ", sizeof(line));
                        AppendStr(line, &i, snbuf, sizeof(line));
                        AppendStr(line, &i, "::", sizeof(line));
                        AppendStr(line, &i, nbuf, sizeof(line));
                        AppendStr(line, &i, " : ", sizeof(line));
                        AppendStr(line, &i, cbuf, sizeof(line));
                        AppendStr(line, &i, " @ +0x", sizeof(line));
                        line[i++] = "0123456789ABCDEF"[(v >> 12) & 0xF];
                        line[i++] = "0123456789ABCDEF"[(v >> 8) & 0xF];
                        line[i++] = "0123456789ABCDEF"[(v >> 4) & 0xF];
                        line[i++] = "0123456789ABCDEF"[v & 0xF];
                        line[i] = '\0'; log_write(line);
                        break;
                    }
                }
            }
            node = *(void**)((BYTE*)node + UFIELD_NEXT_OFF);
        }
        cur = *(void**)((BYTE*)cur + USTRUCT_SUPER_OFF);
    }
}


// ================= GWorld -> Levels -> Actors (offsets confirmed statically) ===========
// Evidence: GWorld has 3588 refs and only 7 writes; the stored value receives
// UObject::ObjectFlags at +0x18. The nested loop at RVA 0x0017A490-0x0017A50D walks
// Levels then each level's Actors. See NOTES.md section 14.
#define GWORLD_RVA            0x0219C390
#define UWORLD_LEVELS_DATA    0x78   /* TArray<ULevel*> */
#define UWORLD_LEVELS_NUM     0x80
#define UWORLD_PERSISTENT_LVL 0x88
#define ULEVEL_ACTORS_DATA    0x68   /* TTransArray<AActor*> */
#define ULEVEL_ACTORS_NUM     0x70

// Finds the local player's pawn by class name, walking every loaded level. Read-only.
// Actors arrays are sparse, so every element is null-checked (the engine's own fast loop
// at 0x0017A4D0 does not, but its callers guarantee what we cannot).
static void* FindActorByClass(const char* wantClass, int* outCount)
{
    char cbuf[128], nbuf[128];
    void* found = NULL;
    int total = 0;
    if (!g_moduleBase) return NULL;
    void* world = *(void**)(g_moduleBase + GWORLD_RVA);
    if (!Readable(world, UWORLD_PERSISTENT_LVL + 8)) { log_write("[WORLD] GWorld is null or unreadable (no map loaded yet)."); return NULL; }
    log_hex("[WORLD] GWorld: ", (uintptr_t)world);

    void** levels = *(void***)((BYTE*)world + UWORLD_LEVELS_DATA);
    int levelCount = *(int*)((BYTE*)world + UWORLD_LEVELS_NUM);
    log_hex("[WORLD] Levels.Num: ", (uintptr_t)(unsigned)levelCount);
    if (levelCount < 0 || levelCount > 4096) return NULL;
    if (!Readable(levels, (uintptr_t)levelCount * 8)) { log_write("[WORLD] Levels.Data unreadable."); return NULL; }

    for (int li = 0; li < levelCount; li++) {
        void* level = levels[li];
        if (!Readable(level, ULEVEL_ACTORS_NUM + 8)) continue;
        void** actors = *(void***)((BYTE*)level + ULEVEL_ACTORS_DATA);
        int actorCount = *(int*)((BYTE*)level + ULEVEL_ACTORS_NUM);
        if (actorCount < 0 || actorCount > 100000) continue;
        if (!Readable(actors, (uintptr_t)actorCount * 8)) continue;
        total += actorCount;
        for (int ai = 0; ai < actorCount; ai++) {
            void* actor = actors[ai];
            if (!PlausiblePointer(actor)) continue;       /* sparse array: nulls expected */
            void* cls = *(void**)((BYTE*)actor + UOBJECT_CLASS_OFF);
            const char* cn = ObjName(cls, cbuf, sizeof(cbuf));
            if (cn && StrEq(cn, wantClass) && !found) {
                found = actor;
                const char* an = ObjName(actor, nbuf, sizeof(nbuf));
                char line[256]; int i = 0; line[0] = '\0';
                AppendStr(line, &i, "[WORLD] found ", sizeof(line));
                AppendStr(line, &i, wantClass, sizeof(line));
                AppendStr(line, &i, " named ", sizeof(line));
                AppendStr(line, &i, an ? nbuf : "?", sizeof(line));
                line[i] = '\0'; log_write(line);
                log_hex("[WORLD]   actor pointer: ", (uintptr_t)actor);
            }
        }
    }
    if (outCount) *outCount = total;
    log_hex("[WORLD] actors scanned: ", (uintptr_t)(unsigned)total);
    if (!found) {
        char line[160]; int i = 0; line[0] = '\0';
        AppendStr(line, &i, "[WORLD] no actor of class ", sizeof(line));
        AppendStr(line, &i, wantClass, sizeof(line));
        AppendStr(line, &i, " in any loaded level (expected in menu).", sizeof(line));
        line[i] = '\0'; log_write(line);
    }
    return found;
}

// Logs what classes the loaded levels actually contain, so a human can see where the
// session is (menu vs gameplay) without guessing from the absence of OLHero.
static void SummariseWorld(void)
{
    char cbuf[128];
    if (!g_moduleBase) return;
    void* world = *(void**)(g_moduleBase + GWORLD_RVA);
    if (!Readable(world, UWORLD_PERSISTENT_LVL + 8)) return;
    void** levels = *(void***)((BYTE*)world + UWORLD_LEVELS_DATA);
    int levelCount = *(int*)((BYTE*)world + UWORLD_LEVELS_NUM);
    if (levelCount < 0 || levelCount > 4096 || !Readable(levels, (uintptr_t)levelCount * 8)) return;
    log_write("[WORLD] first actor classes per level:");
    for (int li = 0; li < levelCount && li < 4; li++) {
        void* level = levels[li];
        if (!Readable(level, ULEVEL_ACTORS_NUM + 8)) continue;
        void** actors = *(void***)((BYTE*)level + ULEVEL_ACTORS_DATA);
        int actorCount = *(int*)((BYTE*)level + ULEVEL_ACTORS_NUM);
        if (actorCount < 0 || actorCount > 100000 || !Readable(actors, (uintptr_t)actorCount * 8)) continue;
        int shown = 0;
        for (int ai = 0; ai < actorCount && shown < 8; ai++) {
            void* actor = actors[ai];
            if (!PlausiblePointer(actor)) continue;
            void* cls = *(void**)((BYTE*)actor + UOBJECT_CLASS_OFF);
            const char* cn = ObjName(cls, cbuf, sizeof(cbuf));
            if (!cn) continue;
            char line[200]; int i = 0; line[0] = '\0';
            AppendStr(line, &i, "[WORLD]   L", sizeof(line));
            i += u32_to_dec((unsigned)li, line + i);
            AppendStr(line, &i, " ", sizeof(line));
            AppendStr(line, &i, cbuf, sizeof(line));
            line[i] = '\0'; log_write(line);
            shown++;
        }
    }
}

static void ReportEngineGlobals(void* pObject, void* pFunction)
{
    char buf[128];
    if (!g_moduleBase) return;
    CoopTArray* names = (CoopTArray*)(g_moduleBase + GNAMES_RVA);
    CoopTArray* objs  = (CoopTArray*)(g_moduleBase + GOBJECTS_RVA);
    g_names = names; g_objects = objs;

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
    FindNameOffset(names, objs);
    FindFieldOffsets("Object");
    FindFieldOffsets("OLHero");
    {
        void* actorCls = FindClassObject("Actor");
        int propOff = actorCls ? VerifyOffsetField(actorCls) : -1;
        ReportSyncProperties("OLHero", propOff);
        ReportSyncProperties("OLPlayerController", propOff);
    }
    {
        int n = 0;
        SummariseWorld();
        FindActorByClass("OLHero", &n);
    }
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

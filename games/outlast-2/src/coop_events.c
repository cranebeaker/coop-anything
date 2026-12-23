// World-event sync helpers for the Outlast 2 co-op layer (items, checkpoints, story triggers).
// New file, 2026-12-19. Freestanding (no CRT). See coop_events.h and EVENTS_CHAT2_NOTES.md.

#include "win_min.h"
#include "coop_events.h"

// ================= Helpers reused from dinput8proxy.c (extern, not copied) =================
extern uintptr_t g_gobjData, g_gnameData;
extern unsigned int g_gobjNum, g_gnameNum;
extern void names2_load_globals(void);
extern int safe_read_bytes(uintptr_t addr, void* out, size_t len);
extern int safe_write_bytes(uintptr_t addr, const void* src, size_t len);
extern int pc_obj_name_guarded(uintptr_t obj, uintptr_t nd, unsigned int nn, char* nm, int cap);
extern int pc_find(const char* buf, const char* key, int* after);
extern int pc_parse_num(const char* s, int base, uintptr_t* out);
extern int str_contains_ci(const char* hay, const char* needle);
extern void log_write(const char* msg);
extern void log_hex(const char* prefix, uintptr_t val);
extern void log_hex_bytes(const char* prefix, const void* p, int len);
extern char* pd_str(char* p, const char* s);
extern char* pd_int(char* p, long v);
extern char* pd_hex(char* p, uintptr_t v);
extern void* memcpy(void* dest, const void* src, size_t count);
// ProcessEvent replay path already in dinput8proxy.c (Hook_ProcessEvent block for pef=/per=).
extern volatile int g_gtPeReq;
extern volatile uintptr_t g_gtPeObj, g_gtPeFunc;
extern volatile int g_gtPeIdx, g_gtPeUseParms;
// comp325: watchdog yield flag (raised after 1000 ms in one runtime-loop stage; checked in the long scan loops).
extern volatile int g_wdAbort;
// comp327: cutscene helpers exported by dinput8proxy.c (input block, hero move/rot, SetHidden, ForceActivateInput).
extern int coop_gt_cs_input(int on);
extern int coop_gt_hero_move(float x, float y, float z);
extern int coop_gt_hero_rot(float yawDeg);
extern int coop_gt_set_hidden(uintptr_t obj, int hidden);
extern int coop_gt_force_input(uintptr_t obj, const char* cls, int inputIdx);

// ================= Known / unverified game offsets =================
// Verified in NOTES.md (2026-12-19):
//   UObject name FName index +0x50, class pointer +0x58, outer +0x48 (section 2, 32, 42).
//   AActor Location +0x88 (x,y,z floats), Rotation +0x94/+0x98/+0x9C (section 10, 15).
//   OLHero body yaw +0x98, OLHeroCamera owner +0x68 (section 4).
//   Actor flag dwords +0xF0..+0x104 exist (fl=, section 23.3 / comp26) but NO hidden bit
//   was identified in them (they are identical for hero and static actors).
//   Item classes exist with locations (section 22.2): OLBatteriesPickupFactory,
//   OLBandagesPickupFactory, OLCollectiblePickup, OLGameplayItemPickup.
//   Checkpoint classes exist (section 22.3): OLSeqEvent_ApplyCheckpointState (42),
//   OLSeqEvent_SpawnedAtCheckpoint (38); named actors CP_School_LockerStart / CP_School_DeadJessica.
//   Door chain (section 40.3): Trigger::Touch -> SeqEvent_Touch::Activated -> SeqAct_Interp::Activated.
//
// NOT YET VERIFIED on the game (keep 0 = off until the probes in EVENTS_CHAT2_NOTES.md find them):
//   - item "picked up" / hidden field. The factory/door/pickup objects sit in another map area
//     (section 27.4), so a pickup was never taken in the school corridor.
//   - checkpoint state/index field. comp52 snapshot of 4 OLSeqEvent_ApplyCheckpointState objects
//     closed vs open = 0 different dwords (section 40.4). No state field is known.
//   - story trigger state field. Only the generic ProcessEvent chain is known.
// Offsets set at runtime with probe `eoff=<kind>,0xOFF` without a rebuild.
static unsigned int g_evOff[4] = { 0, 0, 0, 0 }; // [0] unused, [1] item, [2] checkpoint, [3] trigger
static int g_evCallOn = 0;
static int g_evRole = 0; // 0 none, 1 host, 2 client
static int g_evLogCount = 0;
// comp81 (item kind 1): host-authoritative taken list. The host records every taken pickup id
// (index among the kind-1 objects) and sends it; a client that joins later gets the list again.
static unsigned char g_evTakenSet[COOP_EVENTS_MAX_IDS];
static volatile int g_evResend = 0, g_evResendCursor = 0;

// comp326 (Helper 1): kind 2/3 late-join resend + confirm path.
// Identity is kind + object name (GObjects positional ids differ per map/process). A per-object serial
// (arg1) lets a re-firing of the same object pass the client dedupe. Host retry entries stay until the
// client ACKs APPLIED or 30 s / 8 tries pass. Kind 2 latches of a map-load burst (45 at the cave) are
// counted and skipped on the host (the client's own map load fires them; double apply risk).
#define EV_RETRY_MAX 32
#define EV_APPLIED_MAX 32
typedef struct EvRetry {
    unsigned char used, kind, arg0, serial, tries;
    unsigned int hash;
    char name[48];
    char fn[24];
    unsigned long first_ms, last_ms;
} EvRetry;
static EvRetry g_evRetry[EV_RETRY_MAX];
static int g_evRetryKick = 0, g_evRetryLogs = 0;
static unsigned int g_evLoadGn = 0, g_evBurstK2 = 0, g_evBurstLogs = 0;
static int g_evLoadWin = 0;
static unsigned long g_evLoadAt = 0;
typedef struct EvApplied { unsigned char used, kind, serial; unsigned int hash; } EvApplied;
static EvApplied g_evApplied[EV_APPLIED_MAX];
static int g_evAppliedNext = 0;
typedef struct EvAckData { unsigned char kind, result, serial, pad; unsigned int hash, total; char name[48]; } EvAckData;
static EvAckData g_ackPend, g_ackWait;
static volatile int g_ackReady = 0, g_ackWaitValid = 0;
static volatile uintptr_t g_ackWaitObj = 0, g_ackWaitFn = 0;
static void ev_ack_set(unsigned char kind, unsigned char result, unsigned char serial, unsigned int hash, unsigned int total, const char* name);
static void ev_log_endstate(const char* who, unsigned char kind, const char* name);

// comp327 (Helper A/B): cutscene playback. Host detects a cutscene root latch, sends a
// COOP_PKT_CUTSCENE start; client triggers its own Kismet root by name and plays the whole
// cutscene with its own engine; acks kind 4 (1 started, 2 done, 3 fallback done).
// The engine has no play-matinee-by-name call: the start call is ProcessEvent("Activated") on
// the map's own root event object (same call the engine makes), not a blind matinee Start.
typedef struct EvCutscene {
    const char* name;    // root Kismet object name in the map
    const char* cls;     // its class
    const char* fn;      // start function ("Activated")
    unsigned long dur_ms; // expected length from the package InterpData
    unsigned char endCode; // k_endStates code (fallback / end correction)
} EvCutscene;
static const EvCutscene k_cutscenes[] = {
    { "OLSeqEvent_SpawnedAtCheckpoint_2", "OLSeqEvent_SpawnedAtCheckpoint", "Activated", 38000, 2 },
    { "SeqEvent_RemoteEvent_2", "SeqEvent_RemoteEvent", "Activated", 38000, 2 },
    { "OLSeqAct_QTEDrivenMatinee_1", "OLSeqAct_QTEDrivenMatinee", "Activated", 15000, 2 },
    { "OLSeqAct_HeroTeleport_1", "OLSeqAct_HeroTeleport", "Activated", 1200, 2 },
    { "OLSeqAct_TieWrap_1", "OLSeqAct_TieWrap", "Activated", 62000, 4 },
    { 0, 0, 0, 0, 0 }
};
static int g_csHostActive = 0, g_csHostCliAck = 0;
static char g_csHostName[48]; static unsigned char g_csHostSerial = 0;
static unsigned long g_csHostStart = 0, g_csHostDur = 0;
static int g_csCliPhase = 0; // 0 idle, 1 start retry, 2 wait replay, 3 playing, 4 end-state apply
static char g_csCliName[48], g_csCliCls[48], g_csCliFnName[24];
static unsigned char g_csCliSerial = 0, g_csCliEndCode = 0;
static unsigned int g_csCliHash = 0;
static unsigned long g_csCliStart = 0, g_csCliEndAt = 0, g_csCliPhaseAt = 0, g_csCliDur = 0;
static uintptr_t g_csCliObj = 0, g_csCliFn = 0; static volatile int g_csStartDone = 0;
static int g_csCliFallback = 0, g_csForceFallback = 0;
static char g_csDoneName[48]; static unsigned char g_csDoneSerial = 0; static int g_csDoneValid = 0;
static uintptr_t g_csEndObjs[5]; static int g_csEndObjsHave = 0;
static int g_csAct = 0, g_csActAt = 0, g_csActTry = 0;
static char g_csStartName[48]; static volatile int g_csStartReq = 0; // comp328: probe csstart=<name> (host-side cutscene start, enters the normal latch path)

// ================= Class table: which objects belong to which kind =================
// Order matters: the first matching entry decides the kind. A kind is matched by exact
// class name, class-name prefix, or object-name prefix (for name-only actors like CP_*).
typedef struct EvKindClass {
    unsigned char kind;
    const char* clsExact;
    const char* clsPrefix;
    const char* namePrefix;
} EvKindClass;

static const EvKindClass k_evClasses[] = {
    { COOP_EV_ITEM,       "OLBatteriesPickupFactory",       "", "" },
    { COOP_EV_ITEM,       "OLBandagesPickupFactory",        "", "" },
    { COOP_EV_ITEM,       "OLCollectiblePickup",            "", "" },
    { COOP_EV_ITEM,       "OLGameplayItemPickup",           "", "" },
    { COOP_EV_CHECKPOINT, "OLSeqEvent_ApplyCheckpointState","", "" },
    { COOP_EV_CHECKPOINT, "OLSeqEvent_SpawnedAtCheckpoint", "", "" },
    { COOP_EV_CHECKPOINT, "", "", "CP_" },
    // comp77b: the root ProcessEvent call of the door and AISpawn story chains is SeqEvent_Touch.Activated
    // (blocking OLSeqAct_TieWrap.Activated did not stop the matinee). Gate/block this event node.
    { COOP_EV_TRIGGER,    "SeqEvent_Touch", "", "" },
    { COOP_EV_TRIGGER,    "", "OLSeqEvent_", "" },
    { COOP_EV_TRIGGER,    "", "OLSeqAct_",   "" },
    { COOP_EV_TRIGGER,    "", "", "Story" },
    // comp327: cutscene start nodes (plain Kismet events/actions the mod did not watch before).
    // Host latches them as kind 4; host_poll drops any name that is not in k_cutscenes.
    { COOP_EV_CUTSCENE,   "SeqEvent_RemoteEvent", "", "" },
    { COOP_EV_CUTSCENE,   "SeqAct_Interp", "", "" },
    { 0, 0, 0, 0 }
};

static int ev_str_eq(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static int ev_prefix(const char* s, const char* p)
{
    while (*p) { if (*s != *p) return 0; s++; p++; }
    return 1;
}

static int ev_has_prefix(const char* s, const char* p)
{
    return p && p[0] && ev_prefix(s, p);
}

// comp326: FNV-1a of the object name; 24 bits fit exactly in the float `extra` field.
static unsigned int ev_hash_name(const char* s)
{
    unsigned int h = 2166136261u;
    while (s && *s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h & 0xFFFFFFu;
}

static int ev_cs_index(const char* name)
{
    if (!name || !name[0]) return -1;
    for (int i = 0; k_cutscenes[i].name; i++) if (ev_str_eq(k_cutscenes[i].name, name)) return i;
    return -1;
}

// comp326 (Helper 2): chapter 1 (crash) end states decoded from the packages (see CHAPTER1_EVENTS.md).
// The client plays no full cutscene; it needs the end state only. This turn logs [END] lines only
// (no client writes: teleport / hide / camcorder apply wait for a real run).
typedef struct EvEndState {
    unsigned char code;   // 1 = wake-up CP, 2 = wake-up cutscene end, 3 = ToChopper CP, 4 = PostChopper/tumble end
    const char* object;
    const char* cp;
    float hx, hy, hz;
    float yaw;
    const char* hideA;
    const char* hideB;
    const char* showA;
} EvEndState;
static const EvEndState k_endStates[] = {
    { 1, "OLSeqEvent_ApplyCheckpointState_5", "CP_Crash_CrashSiteWakeUp", 670.211f, -8627.930f, 4501.921f, 142.73f, "", "", "" },
    { 1, "OLSeqEvent_SpawnedAtCheckpoint_2", "CP_Crash_CrashSiteWakeUp", 670.211f, -8627.930f, 4501.921f, 142.73f, "", "", "" },
    { 2, "OLSeqAct_HeroTeleport_1", "CP_Crash_CrashSiteToChopper", 529.365f, -8573.966f, 4489.532f, -140.625f, "SkeletalMeshActor_3", "InterpActor_1", "InterpActor_2" },
    { 3, "OLSeqEvent_ApplyCheckpointState_2", "CP_Crash_CrashSiteToChopper", 706.762f, -8412.052f, 4472.782f, 35.33f, "InterpActor_2", "SkeletalMeshActor_3", "InterpActor_1" },
    { 3, "OLSeqEvent_ApplyCheckpointState_1", "CP_Crash_CrashSiteToChopper", 706.762f, -8412.052f, 4472.782f, 35.33f, "InterpActor_2", "SkeletalMeshActor_3", "InterpActor_1" },
    { 4, "OLSeqAct_TieWrap_1", "CP_Crash_PostChopper", -5980.353f, 1286.670f, 579.000f, 200.0f, "InterpActor_1", "SkeletalMeshActor_2", "" },
    { 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0 }
};
static void ev_log_endstate(const char* who, unsigned char kind, const char* name)
{
    if (!name || !name[0]) return;
    for (int i = 0; k_endStates[i].code; i++) {
        if (!ev_str_eq(k_endStates[i].object, name)) continue;
        const EvEndState* e = &k_endStates[i];
        log_write("[END] who: "); log_write(who); log_write("\n");
        log_hex("[END] kind: ", (uintptr_t)kind);
        log_hex("[END] code: ", (uintptr_t)e->code);
        log_write("[END] object: "); log_write(e->object); log_write("\n");
        log_write("[END] cp: "); log_write(e->cp); log_write("\n");
        log_hex("[END] hero x*100: ", (uintptr_t)(long)(e->hx * 100.0f));
        log_hex("[END] hero y*100: ", (uintptr_t)(long)(e->hy * 100.0f));
        log_hex("[END] hero z*100: ", (uintptr_t)(long)(e->hz * 100.0f));
        log_hex("[END] hero yaw*100: ", (uintptr_t)(long)(e->yaw * 100.0f));
        log_write("[END] hide: "); log_write(e->hideA); log_write(" "); log_write(e->hideB); log_write("\n");
        log_write("[END] show: "); log_write(e->showA); log_write("\n");
        log_write("[END] cam: HUD on fade: 0 (end state)\n");
        return;
    }
}

static unsigned char ev_retry_insert(unsigned char kind, const char* name, const char* fn, unsigned long now_ms)
{
    unsigned int h = ev_hash_name(name);
    EvRetry* e = 0;
    for (int i = 0; i < EV_RETRY_MAX; i++) {
        if (g_evRetry[i].used && g_evRetry[i].kind == kind && g_evRetry[i].hash == h && ev_str_eq(g_evRetry[i].name, name)) { e = &g_evRetry[i]; break; }
    }
    if (e) {
        unsigned char s = (unsigned char)(e->serial + 1); if (!s) s = 1;
        e->serial = s;
    } else {
        for (int i = 0; i < EV_RETRY_MAX; i++) if (!g_evRetry[i].used) { e = &g_evRetry[i]; break; }
        if (!e) {
            e = &g_evRetry[0];
            for (int i = 1; i < EV_RETRY_MAX; i++) if (g_evRetry[i].first_ms < e->first_ms) e = &g_evRetry[i];
            log_write("[EVT] retry table full, replace\n");
        }
        e->used = 1; e->kind = kind; e->hash = h; e->serial = 1;
        { int n = 0; while (name[n] && n < 47) { e->name[n] = name[n]; n++; } e->name[n] = 0; }
    }
    e->arg0 = 1; e->tries = 0; e->first_ms = now_ms; e->last_ms = now_ms;
    { int n = 0; while (fn[n] && n < 23) { e->fn[n] = fn[n]; n++; } e->fn[n] = 0; }
    if (g_evRetryLogs < 80) {
        g_evRetryLogs++;
        log_hex("[EVT] retry add kind: ", (uintptr_t)kind);
        log_hex("[EVT] retry add serial: ", (uintptr_t)e->serial);
        log_write("[EVT] retry add name: "); log_write(e->name); log_write("\n");
    }
    return e->serial;
}

static int ev_applied_find(unsigned char kind, unsigned int hash, unsigned char serial)
{
    for (int i = 0; i < EV_APPLIED_MAX; i++)
        if (g_evApplied[i].used && g_evApplied[i].kind == kind && g_evApplied[i].hash == hash && g_evApplied[i].serial == serial) return 1;
    return 0;
}

static void ev_applied_add(unsigned char kind, unsigned int hash, unsigned char serial)
{
    EvApplied* a = &g_evApplied[g_evAppliedNext & (EV_APPLIED_MAX - 1)];
    a->used = 1; a->kind = kind; a->hash = hash; a->serial = serial;
    g_evAppliedNext = (g_evAppliedNext + 1) & (EV_APPLIED_MAX - 1);
}

static void ev_ack_set(unsigned char kind, unsigned char result, unsigned char serial, unsigned int hash, unsigned int total, const char* name)
{
    g_ackPend.kind = kind; g_ackPend.result = result; g_ackPend.serial = serial; g_ackPend.pad = 0;
    g_ackPend.hash = hash; g_ackPend.total = total;
    { int n = 0; if (name) while (name[n] && n < 47) { g_ackPend.name[n] = name[n]; n++; }
      g_ackPend.name[n] = 0; for (n = n + 1; n < 48; n++) g_ackPend.name[n] = 0; }
    g_ackReady = 1;
}

int coop_events_ack_step(CoopEventAck* out)
{
    if (!out || !g_ackReady) return 0;
    g_ackReady = 0;
    out->hdr.magic = 0; out->hdr.version = 0; out->hdr.type = 0; out->hdr.seq = 0;
    out->kind = g_ackPend.kind; out->result = g_ackPend.result; out->serial = g_ackPend.serial; out->reserved = 0;
    out->nameHash = g_ackPend.hash; out->total = g_ackPend.total;
    for (int i = 0; i < 48; i++) out->name[i] = g_ackPend.name[i];
    return 1;
}

void coop_events_host_acked(const CoopEventAck* ack)
{
    if (!ack) return;
    if (ack->kind == COOP_EV_CUTSCENE) {
        unsigned int h = ack->name[0] ? ev_hash_name(ack->name) : (ack->nameHash & 0xFFFFFFu);
        log_write("[CS] host ack name: "); log_write(ack->name); log_write("\n");
        log_hex("[CS] host ack res: ", (uintptr_t)ack->result);
        log_hex("[CS] host ack serial: ", (uintptr_t)ack->serial);
        for (int i = 0; i < EV_RETRY_MAX; i++) {
            EvRetry* e = &g_evRetry[i];
            if (!e->used || e->kind != COOP_EV_CUTSCENE || e->hash != h) continue;
            if (ack->name[0] && !ev_str_eq(e->name, ack->name)) continue;
            if (ack->result != 0) { e->used = 0; log_write("[EVT] retry acked\n"); }
            break;
        }
        if (ack->result != 0 && g_csHostActive) g_csHostCliAck = (int)ack->result;
        return;
    }
    if (ack->kind != COOP_EV_CHECKPOINT && ack->kind != COOP_EV_TRIGGER) return;
    unsigned int h = ack->name[0] ? ev_hash_name(ack->name) : (ack->nameHash & 0xFFFFFFu);
    log_hex("[EVT] ack kind: ", (uintptr_t)ack->kind);
    log_hex("[EVT] ack result: ", (uintptr_t)ack->result);
    log_hex("[EVT] ack serial: ", (uintptr_t)ack->serial);
    log_hex("[EVT] ack total: ", (uintptr_t)ack->total);
    log_write("[EVT] ack name: "); log_write(ack->name); log_write("\n");
    for (int i = 0; i < EV_RETRY_MAX; i++) {
        EvRetry* e = &g_evRetry[i];
        if (!e->used || e->kind != ack->kind || e->hash != (h & 0xFFFFFFu)) continue;
        if (ack->name[0] && !ev_str_eq(e->name, ack->name)) continue;
        if (ack->result == 2) { e->used = 0; log_write("[EVT] retry acked\n"); }
        return;
    }
}

static unsigned char ev_kind_for(const char* cls, const char* name)
{
    for (int i = 0; k_evClasses[i].kind; i++) {
        const EvKindClass* k = &k_evClasses[i];
        if (k->clsExact && k->clsExact[0] && !ev_str_eq(cls, k->clsExact)) continue;
        if (k->clsPrefix && k->clsPrefix[0] && !ev_has_prefix(cls, k->clsPrefix)) continue;
        if (k->namePrefix && k->namePrefix[0] && !ev_has_prefix(name, k->namePrefix)) continue;
        return k->kind;
    }
    return 0;
}

// Guarded object name (+0x50 FName) and class name (+0x58) using pc_obj_name_guarded.
static int ev_obj_names(uintptr_t obj, char* nm, int ncap, char* cl, int ccap)
{
    uintptr_t nd = g_gnameData;
    unsigned int nn = g_gnameNum;
    nm[0] = 0; cl[0] = 0;
    if (obj < 0x10000ULL || !nd || nn < 1000) return 0;
    if (pc_obj_name_guarded(obj, nd, nn, nm, ncap) <= 0) return 0;
    uintptr_t cp = 0;
    if (safe_read_bytes(obj + 0x58, &cp, 8) && cp >= 0x10000ULL)
        pc_obj_name_guarded(cp, nd, nn, cl, ccap);
    return 1;
}

// ================= Registry =================
static int ev_is_watched_obj(uintptr_t obj, unsigned char* kindOut)
{
    char nm[56], cl[56];
    if (!ev_obj_names(obj, nm, 56, cl, 56)) return 0;
    if (ev_prefix(nm, "Default__")) return 0;
    unsigned char kind = ev_kind_for(cl, nm);
    if (!kind) return 0;
    if (kindOut) *kindOut = kind;
    return 1;
}

static uintptr_t ev_find_nth(unsigned char kind, unsigned int wantIndex, unsigned int* totalOut)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    unsigned int n = 0, total = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        unsigned char k = 0;
        if (!ev_is_watched_obj(obj, &k) || k != kind) continue;
        total++;
        if (n == wantIndex) { if (totalOut) *totalOut = total; return obj; }
        n++;
    }
    if (totalOut) *totalOut = total;
    return 0;
}

// comp326: exact-name lookup among watched objects of `kind` (kind 2/3 identity on the client).
// comp328: the scan has its own budget. The 1 s watchdog flag (g_wdAbort) is only noted, NEVER used to
// return early: the old `if (g_wdAbort) return 0` made every client kind 2/3 apply end as "apply no
// object, count: 0" during the cave load (the scan of ~177k GObjects takes ~9 s), so no story or
// checkpoint event reached the client. The scan now finishes; the host retry window (20 tries / 30 s)
// covers the scan time. Host work is not involved (the host latches by pointer).
static uintptr_t ev_find_by_name(unsigned char kind, const char* want, unsigned int* totalOut)
{
    if (totalOut) *totalOut = 0;
    if (!want || !want[0]) return 0;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    unsigned long t0 = GetTickCount(); int wdSeen = 0;
    unsigned int total = 0; uintptr_t hit = 0;
    for (unsigned int i = 0; i < gn && !hit; i++) {
        if ((i & 0x3FF) == 0 && g_wdAbort) wdSeen = 1; // note only: the watchdog flag does not abort this scan
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56], cl[56];
        if (!ev_obj_names(obj, nm, 56, cl, 56)) continue;
        if (ev_prefix(nm, "Default__")) continue;
        unsigned char k = ev_kind_for(cl, nm);
        if (k != kind) continue;
        total++;
        if (ev_str_eq(nm, want)) hit = obj;
    }
    if (totalOut) *totalOut = total;
    { unsigned long ms = GetTickCount() - t0;
      if (ms >= 200 || wdSeen || !hit) {
          log_hex("[SYNC] name scan ms: ", (uintptr_t)ms); log_hex("[SYNC] name scan wd flag seen: ", (uintptr_t)wdSeen);
          log_hex("[SYNC] name scan kind: ", (uintptr_t)kind); log_hex("[SYNC] name scan found: ", (uintptr_t)(hit ? 1 : 0)); log_hex("[SYNC] name scan count: ", (uintptr_t)total);
          log_write("[SYNC] name scan name: "); log_write(want); log_write("\n");
      } }
    return hit;
}

uintptr_t coop_reg_resolve(unsigned char kind, unsigned int index)
{
    if (kind < 1 || kind > 3) return 0;
    return ev_find_nth(kind, index, 0);
}

int coop_reg_count(unsigned char kind)
{
    if (kind < 1 || kind > 3) return 0;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    int total = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        unsigned char k = 0;
        if (ev_is_watched_obj(obj, &k) && k == kind) total++;
    }
    return total;
}

int coop_reg_id_of(unsigned char kind, uintptr_t want)
{
    if (kind < 1 || kind > 3 || !want) return -1;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return -1;
    int id = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        unsigned char k = 0;
        if (!ev_is_watched_obj(obj, &k) || k != kind) continue;
        if (obj == want) return id;
        id++;
    }
    return -1;
}

void coop_events_set_role(int role) { g_evRole = role; }
void coop_events_set_offset(unsigned char kind, unsigned int off) { if (kind >= 1 && kind <= 3) g_evOff[kind] = off; }
void coop_events_set_call(int on) { g_evCallOn = on ? 1 : 0; }

// ================= Host detection =================
// Baseline per kind/id: object pointer + last dword read at the configured offset.
static uintptr_t g_evBaseObj[4][COOP_EVENTS_MAX_IDS];
static unsigned int g_evBaseVal[4][COOP_EVENTS_MAX_IDS];

// One ProcessEvent-latched checkpoint/story event, drained by coop_events_host_poll.
// comp325: a single slot lost bursts (hand320: 45 cave-load kind-2 latches hit while a 300 ms poll was doing
// a full id scan; every new latch overwrote the previous one). Fixed-size SPSC ring: the game thread pushes
// at head, the runtime thread pops one per poll at tail. If full, drop the NEW latch and keep the older ones.
#define EV_LATCH_RING 64
typedef struct EvLatchItem { unsigned char kind, arg0; uintptr_t obj; char fn[24]; char name[48]; } EvLatchItem;
static EvLatchItem g_evLatchQ[EV_LATCH_RING];
static volatile unsigned int g_evLatchHead = 0, g_evLatchTail = 0;
static int g_evLatchDropLogs = 0;
// comp325: world-result compare hook (log-only): last kind 2/3 object resolved (host latch or client apply);
// coop_events_replay_done logs a byte sum after the next ProcessEvent replay completes.
static volatile int g_evrPend = 0;
static volatile unsigned char g_evrKind = 0;
static volatile unsigned int g_evrId = 0;
static volatile uintptr_t g_evrObj = 0;

// comp63/comp67: fast class-pointer filter for the ProcessEvent latch (main thread).
// Full name scans per ProcessEvent stalled the level load (game hung after the menu clicks).
// The hook does 1 guarded read per event; the relay thread fills this class-pointer set
// INCREMENTALLY (3000 GObjects per poll, ~15 s per full pass, never blocks the 300 ms sync poll),
// and the set only grows (UClass pointers stay valid).
static uintptr_t g_evClsSet[512];
static unsigned char g_evClsKind[512]; // comp255: watched kind of that class (0 = not watched)
static volatile int g_evClsN = 0;
static unsigned int g_evClsScanI = 0, g_evClsPass = 0;

static int ev_cls_index(uintptr_t cp)
{
    int n = g_evClsN;
    for (int i = 0; i < n; i++) if (g_evClsSet[i] == cp) return i;
    return -1;
}

// comp255: remember a class once (from the relay scan or from the on-demand main-thread check).
static void ev_cls_remember(uintptr_t cp, unsigned char kind)
{
    if (!cp || cp < 0x10000ULL) return;
    if (ev_cls_index(cp) >= 0) return;
    int n = g_evClsN;
    if (n >= 512) return;
    g_evClsSet[n] = cp; g_evClsKind[n] = kind;
    g_evClsN = n + 1;
}

static void ev_cls_scan_step(void)
{
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return;
    unsigned int i = g_evClsScanI;
    if (i >= gn) i = 0;
    unsigned int end = i + 3000;
    if (end > gn) end = gn;
    for (; i < end; i++) {
        if ((i & 0x3FF) == 0 && g_wdAbort) return; // comp325: watchdog yield (class set stays valid; this step restarts later)
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        unsigned char k = 0;
        if (!ev_is_watched_obj(obj, &k)) continue;
        uintptr_t cp = 0;
        if (!safe_read_bytes(obj + 0x58, &cp, 8) || cp < 0x10000ULL) continue;
        ev_cls_remember(cp, k ? k : 1);
    }
    if (i >= gn) { g_evClsScanI = 0; g_evClsPass++; if (g_evClsPass <= 3 || (g_evClsPass % 20) == 0) { log_hex("[EVT] class scan pass: ", (uintptr_t)g_evClsPass); log_hex("[EVT] class scan set n: ", (uintptr_t)g_evClsN); log_hex("[EVT] class scan gn: ", gn); } }
    else g_evClsScanI = i;
}

static int ev_detect_state_kind(unsigned char kind, CoopWorldEvent* evOut)
{
    unsigned int off = g_evOff[kind];
    if (!off) return 0;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    unsigned int id = 0;
    for (unsigned int i = 0; i < gn && id < COOP_EVENTS_MAX_IDS; i++) {
        if ((i & 0x3FF) == 0 && g_wdAbort) return 0; // comp325: watchdog yield (partial baseline writes are safe)
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        unsigned char k = 0;
        if (!ev_is_watched_obj(obj, &k) || k != kind) continue;
        unsigned int cur = 0;
        if (!safe_read_bytes(obj + off, &cur, 4)) { id++; continue; }
        if (g_evBaseObj[kind][id] != obj) {
            g_evBaseObj[kind][id] = obj;
            g_evBaseVal[kind][id] = cur;
            id++;
            continue;
        }
        if (cur != g_evBaseVal[kind][id]) {
            unsigned int old = g_evBaseVal[kind][id];
            g_evBaseVal[kind][id] = cur;
            evOut->kind = kind;
            evOut->actorId = (unsigned char)id;
            evOut->arg0 = (unsigned char)(cur & 0xFF);
            evOut->arg1 = 0;
            evOut->extra = 0.0f;
            evOut->fn[0] = 0;
            evOut->name[0] = 0;
            if (g_evLogCount < 60) {
                g_evLogCount++;
                log_hex("[EVT] host state change kind: ", (uintptr_t)kind);
                log_hex("[EVT] host state change id: ", (uintptr_t)id);
                log_hex("[EVT] host state old: ", old);
                log_hex("[EVT] host state new: ", cur);
                log_hex("[EVT] host state off: ", (uintptr_t)off);
            }
            return 1;
        }
        id++;
    }
    return 0;
}

int coop_events_on_process_event(void* pObject, void* pFunction)
{
    if (g_evRole != 1) return 0; // host only
    if (!pObject || !pFunction) return 0;
    uintptr_t obj = (uintptr_t)pObject;
    uintptr_t cp = 0;
    if (!safe_read_bytes(obj + 0x58, &cp, 8) || cp < 0x10000ULL) return 0;
    // comp63: names are read only for watched classes. comp255: the relay thread builds the class
    // set incrementally (~17 s per full pass), so a pickup taken right after the level load could be
    // dropped here. When the class is not known yet, resolve it ONCE on this thread and remember
    // the answer (watched kind, or 0 = not watched), so every other call stays one array lookup.
    int ci = ev_cls_index(cp);
    if (ci >= 0) { if (!g_evClsKind[ci]) return 0; }
    else {
        if (!(g_gnameData && g_gnameNum > 1000)) return 0;
        char nm0[56], cl0[56];
        unsigned char k0 = 0;
        if (ev_obj_names(obj, nm0, 56, cl0, 56) && !ev_prefix(nm0, "Default__")) k0 = ev_kind_for(cl0, nm0);
        ev_cls_remember(cp, k0);
        if (k0) { log_hex("[EVT] new class on demand kind: ", (uintptr_t)k0); log_hex("[EVT] new class on demand ptr: ", cp); }
        if (!k0) return 0;
    }
    if (!(g_gnameData && g_gnameNum > 1000)) return 0;
    char nm[56], cl[56];
    if (!ev_obj_names(obj, nm, 56, cl, 56)) return 0;
    unsigned char kind = ev_kind_for(cl, nm);
    if (kind != COOP_EV_CHECKPOINT && kind != COOP_EV_TRIGGER && kind != COOP_EV_ITEM && kind != COOP_EV_CUTSCENE) return 0;
    char fn[56];
    if (pc_obj_name_guarded((uintptr_t)pFunction, g_gnameData, g_gnameNum, fn, 56) <= 0) return 0;
    int hit;
    if (kind == COOP_EV_CUTSCENE) {
        hit = ev_str_eq(fn, "Activated");
    } else if (kind == COOP_EV_ITEM) {
        // comp79/81: pickups stream in with PreBeginPlay/PostBeginPlay events, so only a take-like call
        // counts as "this item was taken" (PickupFactory: state Pickup.Touch -> GiveTo -> PickedUpBy,
        // then the actor is hidden/destroyed). Never latch the stream-in / state init calls.
        hit = ev_str_eq(fn, "Touch") || ev_str_eq(fn, "PickedUpBy") || ev_str_eq(fn, "GiveTo") ||
              ev_str_eq(fn, "Destroy") || ev_str_eq(fn, "Destroyed") || ev_str_eq(fn, "SetHidden") ||
              str_contains_ci(fn, "Pickup") || str_contains_ci(fn, "PickedUp");
        if (str_contains_ci(fn, "CheckTouching") || str_contains_ci(fn, "RegisterEvent")) hit = 0;
    } else {
        // Same shape as the door chain (section 40.3): Activated / Touch / Trigger, plus obvious names.
        hit = ev_str_eq(fn, "Activated") || ev_str_eq(fn, "Touch") || ev_str_eq(fn, "Trigger") ||
              str_contains_ci(fn, "Checkpoint") || str_contains_ci(fn, "Story");
    }
    if (!hit) return 0;
    // comp63: no registry scan on the main thread; host_poll resolves the id.
    // comp325: push into the latch ring (SPSC). A full ring drops the NEW latch and keeps the older ones.
    {
        unsigned int h = g_evLatchHead, t = g_evLatchTail;
        if (h - t >= EV_LATCH_RING) {
            if (g_evLatchDropLogs < 5) { g_evLatchDropLogs++; log_write("[EVT] latch ring full, dropped\n"); }
        } else {
            EvLatchItem* it = &g_evLatchQ[h & (EV_LATCH_RING - 1)];
            it->kind = kind; it->arg0 = 1; it->obj = obj;
            { int k = 0; while (fn[k] && k < 23) { it->fn[k] = fn[k]; k++; } it->fn[k] = 0; } // comp94
            { int k = 0; while (nm[k] && k < 47) { it->name[k] = nm[k]; k++; } it->name[k] = 0; } // comp326: object name for kind 2/3 identity
            g_evLatchHead = h + 1; // publish after the fields are written
        }
    }
    if (g_evLogCount < 60) {
        g_evLogCount++;
        log_hex("[EVT] host pe latch kind: ", (uintptr_t)kind);
        log_hex("[EVT] host pe latch obj: ", obj);
        log_write("[EVT] host pe latch fn: "); log_write(fn); log_write("\n");
    }
    return (int)kind;
}

// comp325: do not reset the cursor while a resend pass is running (JOIN arrives every 2 s and every 5 s;
// the old unconditional reset restarted the item list before it finished).
void coop_events_request_resend(void) { if (!g_evResend) { g_evResend = 1; g_evResendCursor = 0; } g_evRetryKick = 1; } // comp326: also kick unacked kind 2/3 retries

int coop_events_host_poll(CoopWorldEvent* ev, unsigned long now_ms)
{
    if (!ev || g_evRole != 1) return 0;
    if (g_csStartReq) { // comp328: probe csstart=<name> (written by the probe thread; runs here on the runtime thread = same thread as the ring consumer)
        g_csStartReq = 0;
        int csi = ev_cs_index(g_csStartName);
        if (csi >= 0) {
            unsigned int h = g_evLatchHead, t = g_evLatchTail;
            if (h - t >= EV_LATCH_RING) { if (g_evLatchDropLogs < 5) { g_evLatchDropLogs++; log_write("[EVT] latch ring full, dropped\n"); } }
            else {
                EvLatchItem* it = &g_evLatchQ[h & (EV_LATCH_RING - 1)];
                it->kind = COOP_EV_CUTSCENE; it->arg0 = 1; it->obj = 0;
                { int j = 0; while (k_cutscenes[csi].fn[j] && j < 23) { it->fn[j] = k_cutscenes[csi].fn[j]; j++; } it->fn[j] = 0; }
                { int j = 0; while (g_csStartName[j] && j < 47) { it->name[j] = g_csStartName[j]; j++; } it->name[j] = 0; }
                g_evLatchHead = h + 1;
                log_write("[CS] probe csstart queued: "); log_write(g_csStartName); log_write("\n");
            }
        }
    }
    // comp67: incremental class-set scan (never a long blocking scan here: the 300 ms sync poll must run).
    ev_cls_scan_step();
    // comp326: map-load window (GObjects count change). The 45 kind-2 latches of a cave load burst are
    // counted and skipped (the client's own map load fires them; blind resend risks a double apply).
    names2_load_globals();
    if (g_gobjNum != g_evLoadGn) { g_evLoadGn = g_gobjNum; g_evLoadWin = 1; g_evLoadAt = now_ms; }
    if (g_evLoadWin && now_ms - g_evLoadAt >= 15000) {
        g_evLoadWin = 0;
        if (g_evBurstK2) {
            log_hex("[EVT] load burst kind=2 n: ", (uintptr_t)g_evBurstK2);
            log_write("[EVT] load burst skipped resend\n");
            g_evBurstK2 = 0;
        }
    }
    // comp325: latches go before the item resend pass (old order: the resend preempted latches).
    while (g_evLatchHead != g_evLatchTail) {
        unsigned int t = g_evLatchTail;
        EvLatchItem it = g_evLatchQ[t & (EV_LATCH_RING - 1)];
        g_evLatchTail = t + 1; // pop before the id scan; the ring keeps later latches
        unsigned char k = it.kind, a0 = it.arg0;
        uintptr_t obj = it.obj;
        // comp327: cutscene roots (kind 2/3/4 names in k_cutscenes) start a client cutscene, not a plain
        // event. Checked BEFORE the kind-2 burst skip (OLSeqEvent_SpawnedAtCheckpoint_2 is kind 2).
        {
            int csi = ev_cs_index(it.name);
            if (csi >= 0 && ev_str_eq(it.fn, k_cutscenes[csi].fn) && (k == COOP_EV_CHECKPOINT || k == COOP_EV_TRIGGER || k == COOP_EV_CUTSCENE)) {
                unsigned int h = ev_hash_name(it.name);
                unsigned char serial = ev_retry_insert(COOP_EV_CUTSCENE, it.name, it.fn, now_ms);
                ev->kind = COOP_EV_CUTSCENE; ev->actorId = (unsigned char)(h & 0xFF); ev->arg0 = 1; ev->arg1 = serial; ev->extra = (float)h;
                { int f = 0; while (f < 23 && it.fn[f]) { ev->fn[f] = it.fn[f]; f++; } ev->fn[f] = 0; }
                { int n = 0; while (n < 47 && it.name[n]) { ev->name[n] = it.name[n]; n++; } ev->name[n] = 0; }
                log_hex("[EVT] latch id: ", (uintptr_t)h);
                log_hex("[EVT] latch kind: ", (uintptr_t)k);
                log_hex("[EVT] latch serial: ", (uintptr_t)serial);
                log_write("[EVT] latch name: "); log_write(it.name); log_write("\n");
                log_write("[CS] cutscene latch name: "); log_write(it.name); log_write("\n");
                ev_log_endstate("host", k, it.name);
                g_evrKind = k; g_evrId = h; g_evrObj = obj; g_evrPend = 1;
                return 1;
            }
        }
        if (k == COOP_EV_CHECKPOINT || k == COOP_EV_TRIGGER) {
            unsigned int depth = g_evLatchHead - g_evLatchTail;
            if (k == COOP_EV_CHECKPOINT && (g_evBurstK2 > 0 || depth >= 6)) {
                // comp326: map-load burst kind 2: count and skip (no send, no retry entry).
                g_evBurstK2++; g_evLoadAt = now_ms;
                if (g_evBurstLogs < 3) {
                    g_evBurstLogs++;
                    log_hex("[EVT] load burst skip kind: ", (uintptr_t)k);
                    log_write("[EVT] load burst skip name: "); log_write(it.name); log_write("\n");
                }
                if (g_evLatchHead == g_evLatchTail) {
                    log_hex("[EVT] load burst kind=2 n: ", (uintptr_t)g_evBurstK2);
                    log_write("[EVT] load burst skipped resend\n");
                    g_evBurstK2 = 0;
                }
                continue;
            }
            // comp326: kind 2/3 identity = kind + object name (no 5 s coop_reg_id_of scan on the host).
            unsigned int h = ev_hash_name(it.name);
            unsigned char serial = ev_retry_insert(k, it.name, it.fn, now_ms);
            ev->kind = k; ev->actorId = (unsigned char)(h & 0xFF); ev->arg0 = a0; ev->arg1 = serial; ev->extra = (float)h;
            { int f = 0; while (f < 23 && it.fn[f]) { ev->fn[f] = it.fn[f]; f++; } ev->fn[f] = 0; } // comp94
            { int n = 0; while (n < 47 && it.name[n]) { ev->name[n] = it.name[n]; n++; } ev->name[n] = 0; }
            log_hex("[EVT] latch id: ", (uintptr_t)h);
            log_hex("[EVT] latch kind: ", (uintptr_t)k);
            log_hex("[EVT] latch serial: ", (uintptr_t)serial);
            log_write("[EVT] latch name: "); log_write(it.name); log_write("\n");
            ev_log_endstate("host", k, it.name);
            // comp325: world-result compare hook (log-only): remember this kind 2/3 object for coop_events_replay_done.
            g_evrKind = k; g_evrId = h; g_evrObj = obj; g_evrPend = 1;
            return 1;
        }
        if (k == COOP_EV_CUTSCENE) continue; // kind 4 name not in k_cutscenes: not a cutscene root, drop
        int id = coop_reg_id_of(k, obj);
        if (id < 0) {
            log_hex("[EVT] latch unresolved kind: ", (uintptr_t)k);
            log_hex("[EVT] latch unresolved obj: ", obj);
            continue;
        }
        ev->kind = k; ev->actorId = (unsigned char)(id & 0xFF); ev->arg0 = a0; ev->arg1 = 0; ev->extra = (float)id; ev->name[0] = 0;
        { int f = 0; while (f < 23 && it.fn[f]) { ev->fn[f] = it.fn[f]; f++; } ev->fn[f] = 0; } // comp94
        log_hex("[EVT] latch id: ", (uintptr_t)id);
        if (k == COOP_EV_ITEM && id >= 0 && id < COOP_EVENTS_MAX_IDS) {
            g_evTakenSet[id] = 1; // comp81: host-authoritative taken record (also used for late join)
            log_hex("[EVT] item taken id: ", (uintptr_t)id);
        }
        return 1;
    }
    if (g_evResend) {
        // comp81: late join -> replay the taken-item list to the new client, one item per poll.
        int cur = g_evResendCursor;
        while (cur < COOP_EVENTS_MAX_IDS && !g_evTakenSet[cur]) cur++;
        if (cur >= COOP_EVENTS_MAX_IDS) { g_evResend = 0; g_evResendCursor = 0; }
        else {
            g_evResendCursor = cur + 1;
            ev->kind = COOP_EV_ITEM; ev->actorId = (unsigned char)(cur & 0xFF); ev->arg0 = 1; ev->arg1 = 0; ev->extra = (float)cur; ev->fn[0] = 0; ev->name[0] = 0;
            log_hex("[EVT] item resend id: ", (uintptr_t)cur);
            return 1;
        }
    }
    // comp326: kind 2/3 retry pass (unacked entries; 1.5 s spacing, 8 tries, 30 s max).
    if (g_evRetryKick) { g_evRetryKick = 0; for (int i = 0; i < EV_RETRY_MAX; i++) if (g_evRetry[i].used) g_evRetry[i].last_ms = 0; }
    for (int i = 0; i < EV_RETRY_MAX; i++) {
        EvRetry* e = &g_evRetry[i];
        if (!e->used) continue;
        if (now_ms - e->first_ms >= 30000 || e->tries >= 20) { // comp328: 20 tries (1.5 s spacing) inside the same 30 s cap: covers a slow client name scan
            log_hex("[EVT] resend timeout kind: ", (uintptr_t)e->kind);
            log_hex("[EVT] resend timeout tries: ", (uintptr_t)e->tries);
            log_write("[EVT] resend timeout name: "); log_write(e->name); log_write("\n");
            e->used = 0;
            continue;
        }
        if (e->last_ms != 0 && now_ms - e->last_ms < 1500) continue;
        e->tries++; e->last_ms = now_ms;
        if (e->kind == COOP_EV_CUTSCENE) { log_write("[CS] host retry name: "); log_write(e->name); log_write("\n"); log_hex("[CS] host retry try: ", (uintptr_t)e->tries); }
        ev->kind = e->kind; ev->actorId = (unsigned char)(e->hash & 0xFF); ev->arg0 = 1; ev->arg1 = e->serial; ev->extra = (float)e->hash;
        { int f = 0; while (f < 23 && e->fn[f]) { ev->fn[f] = e->fn[f]; f++; } ev->fn[f] = 0; }
        { int n = 0; while (n < 47 && e->name[n]) { ev->name[n] = e->name[n]; n++; } ev->name[n] = 0; }
        if (g_evRetryLogs < 160) {
            g_evRetryLogs++;
            log_hex("[EVT] retry resend kind: ", (uintptr_t)e->kind);
            log_hex("[EVT] retry resend serial: ", (uintptr_t)e->serial);
            log_hex("[EVT] retry resend try: ", (uintptr_t)e->tries);
            log_write("[EVT] retry resend name: "); log_write(e->name); log_write("\n");
        }
        return 1;
    }
    if (ev_detect_state_kind(COOP_EV_ITEM, ev)) return 1;
    if (ev_detect_state_kind(COOP_EV_CHECKPOINT, ev)) return 1;
    if (ev_detect_state_kind(COOP_EV_TRIGGER, ev)) return 1;
    return 0;
}

// ================= ProcessEvent call (existing replay path only) =================
// Finds a UFunction object in GObjects by exact name and owner-class name, then queues it
// on the proxy's game-thread replay path (Hook_ProcessEvent: g_gtPeReq). No address guesses.
static int ev_queue_call(uintptr_t obj, const char* cls, const char* fnName)
{
    if (g_gtPeReq) return 0; // one queued call at a time
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t fobj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &fobj, 8)) continue;
        if (fobj < 0x10000ULL) continue;
        // comp325: compare the object name first (one name lookup per GObjects entry), read class name only on a hit.
        char nm[56]; nm[0] = 0;
        if (pc_obj_name_guarded(fobj, nd, nn, nm, 56) <= 0) continue;
        if (!ev_str_eq(nm, fnName)) continue;
        uintptr_t fcp = 0; char fcl[56]; fcl[0] = 0;
        if (!safe_read_bytes(fobj + 0x58, &fcp, 8) || fcp < 0x10000ULL) continue;
        if (pc_obj_name_guarded(fcp, nd, nn, fcl, 56) <= 0) continue;
        if (!ev_str_eq(fcl, "Function")) continue;
        uintptr_t outer = 0;
        if (!safe_read_bytes(fobj + 0x48, &outer, 8) || outer < 0x10000ULL) continue;
        char on[56]; on[0] = 0;
        if (pc_obj_name_guarded(outer, nd, nn, on, 56) <= 0) continue;
        int ok = ev_str_eq(on, cls) || ev_str_eq(on, "Actor") ||
                 ev_str_eq(on, "SequenceOp") || ev_str_eq(on, "SequenceEvent");
        if (!ok) continue;
        g_gtPeObj = obj;
        g_gtPeFunc = fobj;
        g_gtPeIdx = 0;
        g_gtPeUseParms = 0;
        g_gtPeReq = 1;
        log_hex("[SYNC] queue call obj: ", obj);
        log_hex("[SYNC] queue call fn: ", fobj);
        log_write("[SYNC] queue call fn name: "); log_write(fnName); log_write("\n");
        return 1;
    }
    return 0;
}

// ================= Client apply =================
int coop_events_apply(const CoopWorldEvent* ev)
{
    if (!ev) return 0;
    unsigned char kind = ev->kind;
    if (kind < 1 || kind > 3) return 0;
    unsigned int total = 0;
    unsigned int rid = (unsigned int)ev->actorId;
    { float fx = ev->extra;
      if (fx >= 256.0f && fx < 16777216.0f) { int xi = (int)(fx + 0.5f); if ((float)xi == fx) rid = (unsigned int)xi; } }
    // comp82: a late joiner gets the taken list while it still loads its world; the host repeats it
    // every ~5 s, so skip items already applied here.
    if (kind == COOP_EV_ITEM && rid < COOP_EVENTS_MAX_IDS && g_evTakenSet[rid]) {
        log_hex("[SYNC] apply item already applied id: ", (uintptr_t)rid);
        return 0;
    }
    // comp326: kind 2/3 with an object name resolve by kind + name (positional ids differ per map).
    unsigned char serial = ev->arg1;
    int named = (kind == COOP_EV_CHECKPOINT || kind == COOP_EV_TRIGGER) && ev->name[0] != 0;
    unsigned int h = named ? ev_hash_name(ev->name) : rid;
    if (named) rid = h;
    log_hex("[SYNC] apply event kind: ", (uintptr_t)kind);
    log_hex("[SYNC] apply event id: ", (uintptr_t)rid);
    log_hex("[SYNC] apply event arg0: ", (uintptr_t)ev->arg0);
    if (named) {
        log_hex("[SYNC] apply event serial: ", (uintptr_t)serial);
        log_write("[SYNC] apply event name: "); log_write(ev->name); log_write("\n");
        ev_log_endstate("client", kind, ev->name);
    }
    if (named && serial && ev_applied_find(kind, h, serial)) {
        log_write("[SYNC] apply duplicate, already applied\n");
        ev_ack_set(kind, 2, serial, h, 0, ev->name);
        return 1;
    }
    uintptr_t obj = named ? ev_find_by_name(kind, ev->name, &total) : ev_find_nth(kind, rid, &total);
    if (!obj) {
        log_hex("[SYNC] apply no object, count: ", (uintptr_t)total);
        if (named) {
            log_write("[SYNC] apply no object name: "); log_write(ev->name); log_write("\n");
            ev_ack_set(kind, 0, serial, h, total, ev->name);
        }
        return 0;
    }
    log_hex("[SYNC] apply obj: ", obj);
    // 1) State field first (only when the offset was verified and set with eoff=).
    unsigned int off = g_evOff[kind];
    if (off) {
        unsigned int v = (kind == COOP_EV_ITEM) ? (ev->arg0 ? 1u : 0u) : (unsigned int)ev->arg0;
        if (safe_write_bytes(obj + off, &v, 4)) {
            log_hex("[SYNC] apply state off: ", (uintptr_t)off);
            log_hex("[SYNC] apply state val: ", (uintptr_t)v);
            if (named) ev_ack_set(kind, 2, serial, h, total, ev->name);
            return 1;
        }
        log_write("[SYNC] apply state write failed");
    }
    // 2) Item taken (comp81): remove the pickup on this side. comp80: ProcessEvent(pickup, Destroy)
    //    runs cleanly through the replay path (AActor::Destroy). Done regardless of ecallon for kind 1.
    if (kind == COOP_EV_ITEM) {
        char nm[56], cl[56];
        if (ev_obj_names(obj, nm, 56, cl, 56)) {
            if (ev_queue_call(obj, cl, "Destroy") || ev_queue_call(obj, cl, "SetHidden")) {
                if (rid < COOP_EVENTS_MAX_IDS) g_evTakenSet[rid] = 1; // applied (client side dedupe)
                return 1;
            }
        }
        log_write("[SYNC] apply item: no call found");
        return 0;
    }
    // 2b) comp94: checkpoint/story kinds 2/3 - replay the same function the host latched (fn carried
    //     in the event, e.g. "Activated") on this side's matching object, always (like kind 1).
    if ((kind == COOP_EV_CHECKPOINT || kind == COOP_EV_TRIGGER) && ev->fn[0]) {
        char want[24]; int w = 0;
        while (w < 23 && ev->fn[w]) { want[w] = ev->fn[w]; w++; }
        want[w] = 0;
        char nm[56], cl[56];
        if (ev_obj_names(obj, nm, 56, cl, 56) && ev_queue_call(obj, cl, want)) {
            log_write("[SYNC] apply call fn: "); log_write(want); log_write("\n");
            // comp325: world-result compare hook (log-only): remember this object until the replay completes.
            g_evrKind = kind; g_evrId = rid; g_evrObj = obj; g_evrPend = 1;
            if (named) {
                // comp326: client dedupe + ACK: QUEUED now, APPLIED when the replay finishes (coop_events_replay_done).
                ev_applied_add(kind, h, serial ? serial : 1);
                g_ackWait.kind = kind; g_ackWait.result = 1; g_ackWait.serial = serial; g_ackWait.pad = 0;
                g_ackWait.hash = h; g_ackWait.total = total;
                { int n = 0; while (n < 47 && ev->name[n]) { g_ackWait.name[n] = ev->name[n]; n++; } g_ackWait.name[n] = 0; }
                g_ackWaitObj = obj; g_ackWaitFn = (uintptr_t)g_gtPeFunc; g_ackWaitValid = 1;
                ev_ack_set(kind, 1, serial, h, total, ev->name);
            }
            return 1;
        }
        log_hex("[SYNC] apply fn no call found kind: ", (uintptr_t)kind);
        if (named) ev_ack_set(kind, 3, serial, h, total, ev->name);
    }
    // 3) Function call through the existing ProcessEvent path, only when enabled and the
    //    UFunction is found by name in GObjects.
    if (g_evCallOn) {
        char nm[56], cl[56];
        if (ev_obj_names(obj, nm, 56, cl, 56)) {
            if (kind == COOP_EV_ITEM) {
                if (ev_queue_call(obj, cl, "SetHidden")) return 1;
                if (ev_queue_call(obj, cl, "Pickup")) return 1;
                if (ev_queue_call(obj, cl, "Destroy")) return 1;
                if (ev_queue_call(obj, cl, "Deactivate")) return 1;
            } else {
                if (ev_queue_call(obj, cl, "Activated")) return 1;
                if (ev_queue_call(obj, cl, "Trigger")) return 1;
                if (ev_queue_call(obj, cl, "Touch")) return 1;
            }
        }
    }
    log_write("[SYNC] apply skipped (state offset / function unverified)");
    return 0;
}

// comp325: called from the proxy right after a queued ProcessEvent replay completes ([PE] replay done).
// Log-only world-result check: sum 64 dwords at obj+0x80..+0x17F for the last resolved kind 2/3 event, so
// both logs carry [EVR] kind/id/sum for the same event id. No behavior change, one guarded 256-byte read.
void coop_events_replay_done(void)
{
    // comp327: the queued cutscene start call finished (same obj + fn match as the ACK path).
    if (g_csCliPhase == 2 && g_csCliObj && (uintptr_t)g_gtPeObj == g_csCliObj && (uintptr_t)g_gtPeFunc == g_csCliFn) g_csStartDone = 1;
    // comp326: if this replay is the queued kind 2/3 event, confirm APPLIED to the host (match obj + fn;
    // g_gtPeReq is shared with puppet/probe replays, so a bare "replay done" is not enough).
    if (g_ackWaitValid && (uintptr_t)g_gtPeObj == g_ackWaitObj && (uintptr_t)g_gtPeFunc == g_ackWaitFn) {
        g_ackWaitValid = 0;
        log_hex("[SYNC] apply done kind: ", (uintptr_t)g_ackWait.kind);
        log_write("[SYNC] apply done name: "); log_write(g_ackWait.name); log_write("\n");
        ev_ack_set(g_ackWait.kind, 2, g_ackWait.serial, g_ackWait.hash, g_ackWait.total, g_ackWait.name);
    }
    if (!g_evrPend) return;
    g_evrPend = 0;
    unsigned char k = g_evrKind; unsigned int id = g_evrId; uintptr_t obj = g_evrObj; g_evrObj = 0;
    if (!obj) return;
    unsigned char b[0x100];
    if (!safe_read_bytes(obj + 0x80, b, sizeof(b))) { log_write("[EVR] read failed\n"); return; }
    unsigned int sum = 0;
    for (int i = 0; i < 0x100; i += 4) { unsigned int v = 0; memcpy(&v, b + i, 4); sum += v; }
    log_hex("[EVR] kind: ", (uintptr_t)k);
    log_hex("[EVR] id: ", (uintptr_t)id);
    log_hex("[EVR] sum: ", (uintptr_t)sum);
}

// ================= comp327: client cutscene playback =================
static const EvEndState* ev_cs_endstate(unsigned char code)
{
    for (int i = 0; k_endStates[i].code; i++) if (k_endStates[i].code == code) return &k_endStates[i];
    return 0;
}

unsigned long coop_events_cutscene_dur(const char* name)
{
    int i = ev_cs_index(name);
    return i >= 0 ? k_cutscenes[i].dur_ms : 0;
}

// Exact-name scan over GObjects (yields to the watchdog every 1024 entries).
static uintptr_t ev_find_obj_any(const char* want, const char* cls, unsigned int* totalOut)
{
    if (totalOut) *totalOut = 0;
    if (!want || !want[0]) return 0;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return 0;
    unsigned int total = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56], cl[56];
        if (!ev_obj_names(obj, nm, 56, cl, 56)) continue;
        if (ev_prefix(nm, "Default__")) continue;
        if (!ev_str_eq(nm, want)) continue;
        if (cls && cls[0] && !ev_str_eq(cl, cls)) continue;
        total++;
        if (totalOut) *totalOut = total;
        return obj;
    }
    if (totalOut) *totalOut = total;
    return 0;
}

// One GObjects pass for several names (one scan instead of five).
static void ev_find_one_of(const char* const* names, const char* const* clss, int n, uintptr_t* out)
{
    for (int k = 0; k < n; k++) out[k] = 0;
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) return;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56], cl[56];
        if (!ev_obj_names(obj, nm, 56, cl, 56)) continue;
        if (ev_prefix(nm, "Default__")) continue;
        for (int k = 0; k < n; k++) {
            if (!names[k] || !names[k][0] || out[k]) continue;
            if (!ev_str_eq(nm, names[k])) continue;
            if (clss[k] && clss[k][0] && !ev_str_eq(cl, clss[k])) continue;
            out[k] = obj;
        }
    }
}

static int ev_cs_endobjs(const EvEndState* e)
{
    if (!e) return 0;
    const char* names[5]; const char* clss[5];
    names[0] = e->hideA; names[1] = e->hideB; names[2] = e->showA;
    for (int k = 0; k < 3; k++) {
        clss[k] = "";
        if (names[k] && names[k][0]) {
            if (ev_prefix(names[k], "InterpActor")) clss[k] = "InterpActor";
            else if (ev_prefix(names[k], "SkeletalMeshActor")) clss[k] = "SkeletalMeshActor";
        }
    }
    names[3] = 0; clss[3] = 0; names[4] = 0; clss[4] = 0;
    if (e->code == 2) { names[3] = "OLSeqAct_Camcorder_8"; clss[3] = "OLSeqAct_Camcorder"; names[4] = "SeqAct_CameraFade_3"; clss[4] = "SeqAct_CameraFade"; }
    ev_find_one_of(names, clss, 5, g_csEndObjs);
    for (int k = 0; k < 5; k++) {
        if (!names[k] || !names[k][0]) continue;
        log_hex("[END] apply obj idx: ", (uintptr_t)k);
        log_write("[END] apply obj name: "); log_write(names[k]); log_write("\n");
        log_hex("[END] apply obj: ", g_csEndObjs[k]);
    }
    return 1;
}

static void ev_cs_finish(unsigned long now_ms)
{
    coop_gt_cs_input(0);
    log_write("[CS] client end name: "); log_write(g_csCliName); log_write("\n");
    log_hex("[CS] client end ms: ", (uintptr_t)(now_ms - g_csCliStart));
    log_hex("[CS] client end res: ", (uintptr_t)(g_csCliFallback ? 3 : 2));
    ev_ack_set(COOP_EV_CUTSCENE, (unsigned char)(g_csCliFallback ? 3 : 2), g_csCliSerial, g_csCliHash, 0, g_csCliName);
    { int n = 0; while (g_csCliName[n] && n < 47) { g_csDoneName[n] = g_csCliName[n]; n++; } g_csDoneName[n] = 0; }
    g_csDoneSerial = g_csCliSerial; g_csDoneValid = 1;
    g_csCliPhase = 0; g_csCliFallback = 0; g_csEndObjsHave = 0; g_csAct = 0;
}

static void ev_cs_apply_step(unsigned long now_ms)
{
    const EvEndState* e = ev_cs_endstate(g_csCliEndCode);
    if (!e) { ev_cs_finish(now_ms); return; }
    if (now_ms - g_csCliPhaseAt >= 20000) { log_write("[CS] apply timeout, finish\n"); ev_cs_finish(now_ms); return; }
    if (!g_csEndObjsHave) {
        g_csEndObjsHave = 1;
        ev_cs_endobjs(e);
        log_hex("[END] apply code: ", (uintptr_t)e->code);
        log_hex("[END] apply target hero x*100: ", (uintptr_t)(long)(e->hx * 100.0f));
        log_hex("[END] apply target hero y*100: ", (uintptr_t)(long)(e->hy * 100.0f));
        log_hex("[END] apply target hero z*100: ", (uintptr_t)(long)(e->hz * 100.0f));
        log_hex("[END] apply target hero yaw*100: ", (uintptr_t)(long)(e->yaw * 100.0f));
        log_write("[END] apply hide: "); log_write(e->hideA); log_write(" "); log_write(e->hideB); log_write("\n");
        log_write("[END] apply show: "); log_write(e->showA); log_write("\n");
    }
    if (g_csActAt && (long)(now_ms - g_csActAt) < 150) return; // spacing between engine calls
    if (g_csActTry == 0) g_csActTry = (int)now_ms;
    if (now_ms - (unsigned long)g_csActTry > 2000) {
        log_hex("[END] apply act timeout: ", (uintptr_t)g_csAct);
        g_csAct++; g_csActAt = (int)now_ms; g_csActTry = 0;
        return;
    }
    if (g_csAct == 0) {
        if (coop_gt_hero_move(e->hx, e->hy, e->hz)) {
            log_hex("[END] apply hero move queued x*100: ", (uintptr_t)(long)(e->hx * 100.0f));
            g_csAct = 1; g_csActAt = (int)now_ms; g_csActTry = 0;
        }
        return;
    }
    if (g_csAct == 1) {
        int ok = coop_gt_hero_rot(e->yaw);
        log_hex("[END] apply hero rot ok: ", (uintptr_t)ok);
        g_csAct = 2; g_csActAt = (int)now_ms; g_csActTry = 0; return;
    }
    if (g_csAct >= 2 && g_csAct <= 4) {
        int k = g_csAct - 2; // 0 hideA, 1 hideB, 2 showA
        int hidden = (k < 2) ? 1 : 0;
        uintptr_t obj = g_csEndObjs[k];
        if (!obj) { g_csAct++; g_csActAt = (int)now_ms; g_csActTry = 0; return; }
        if (coop_gt_set_hidden(obj, hidden)) {
            log_hex("[END] apply hidden: ", (uintptr_t)hidden);
            log_hex("[END] apply hidden obj: ", obj);
            g_csAct++; g_csActAt = (int)now_ms; g_csActTry = 0;
        }
        return;
    }
    if (g_csAct == 5) {
        uintptr_t ob = g_csEndObjs[3];
        int ok = (ob && e->code == 2) ? coop_gt_force_input(ob, "OLSeqAct_Camcorder", 6) : 0;
        log_hex("[END] apply cam queued: ", (uintptr_t)ok);
        g_csAct++; g_csActAt = (int)now_ms; g_csActTry = 0; return;
    }
    if (g_csAct == 6) {
        uintptr_t ob = g_csEndObjs[4];
        int ok = (ob && e->code == 2) ? coop_gt_force_input(ob, "SeqAct_CameraFade", 0) : 0;
        log_hex("[END] apply fade queued: ", (uintptr_t)ok);
        g_csAct++; g_csActAt = (int)now_ms; g_csActTry = 0; return;
    }
    ev_cs_finish(now_ms);
}

static void ev_cs_fallback(const char* reason, unsigned long now_ms)
{
    log_write("[CS] client fallback name: "); log_write(g_csCliName); log_write("\n");
    log_write("[CS] client fallback reason: "); log_write(reason); log_write("\n");
    g_csCliFallback = 1; g_csCliPhase = 4; g_csCliPhaseAt = now_ms; g_csAct = 0; g_csActAt = 0; g_csActTry = 0; g_csEndObjsHave = 0;
}

void coop_events_cutscene_host_sent(const char* name, unsigned char serial, unsigned long now_ms, unsigned long dur_ms)
{
    if (!name) return;
    if (g_csHostActive && g_csHostSerial == serial && ev_str_eq(g_csHostName, name)) return;
    g_csHostActive = 1; g_csHostSerial = serial; g_csHostCliAck = 0;
    g_csHostDur = dur_ms < 1500 ? 1500 : dur_ms;
    g_csHostStart = now_ms;
    { int n = 0; while (name[n] && n < 47) { g_csHostName[n] = name[n]; n++; } g_csHostName[n] = 0; }
    log_write("[CS] host start name: "); log_write(name); log_write("\n");
    log_hex("[CS] host start serial: ", (uintptr_t)serial);
    log_hex("[CS] host start dur_ms: ", (uintptr_t)dur_ms);
    log_write("[CS] host hold\n");
}

int coop_events_cutscene_active(void)
{
    return (g_csHostActive || g_csCliPhase != 0) ? 1 : 0;
}

void coop_events_cutscene_recv(const CoopCutscene* cs)
{
    if (!cs || g_evRole != 2) return;
    if (!cs->name[0]) return;
    int csi = ev_cs_index(cs->name);
    if (csi < 0) { log_write("[CS] client unknown name: "); log_write(cs->name); log_write("\n"); return; }
    unsigned int h = ev_hash_name(cs->name);
    if (g_csCliPhase != 0 && g_csCliSerial == cs->serial && ev_str_eq(g_csCliName, cs->name)) {
        ev_ack_set(COOP_EV_CUTSCENE, (unsigned char)(g_csCliPhase >= 2 ? 1 : 0), cs->serial, h, 0, cs->name);
        return;
    }
    if (g_csDoneValid && g_csDoneSerial == cs->serial && ev_str_eq(g_csDoneName, cs->name)) {
        ev_ack_set(COOP_EV_CUTSCENE, 2, cs->serial, h, 0, cs->name);
        return;
    }
    if (g_csCliPhase != 0) { log_write("[CS] client busy, ignore name: "); log_write(cs->name); log_write("\n"); return; }
    g_csCliPhase = 1; g_csCliSerial = cs->serial; g_csCliHash = h; g_csCliEndCode = k_cutscenes[csi].endCode;
    g_csCliDur = (unsigned long)(cs->durMs > 0.0f ? cs->durMs : (float)k_cutscenes[csi].dur_ms);
    g_csCliStart = (unsigned long)GetTickCount(); g_csCliPhaseAt = g_csCliStart;
    g_csCliFallback = 0; g_csCliObj = 0; g_csCliFn = 0; g_csStartDone = 0; g_csEndObjsHave = 0; g_csAct = 0; g_csActAt = 0; g_csActTry = 0;
    { int n = 0; while (cs->name[n] && n < 47) { g_csCliName[n] = cs->name[n]; n++; } g_csCliName[n] = 0; }
    { int n = 0; while (k_cutscenes[csi].cls[n] && n < 47) { g_csCliCls[n] = k_cutscenes[csi].cls[n]; n++; } g_csCliCls[n] = 0; }
    { int n = 0; while (k_cutscenes[csi].fn[n] && n < 23) { g_csCliFnName[n] = k_cutscenes[csi].fn[n]; n++; } g_csCliFnName[n] = 0; }
    log_write("[CS] client start name: "); log_write(cs->name); log_write("\n");
    log_hex("[CS] client start serial: ", (uintptr_t)cs->serial);
    log_hex("[CS] client start dur_ms: ", (uintptr_t)(long)cs->durMs);
    // comp327: block the client's own movement input for the whole cutscene; released at the end state.
    coop_gt_cs_input(1);
    if (g_csForceFallback) { ev_cs_fallback("probe csfallback", g_csCliStart); return; }
    unsigned int tot = 0;
    uintptr_t obj = ev_find_obj_any(g_csCliName, g_csCliCls, &tot);
    if (!obj) {
        log_hex("[CS] client start count: ", (uintptr_t)tot);
        ev_cs_fallback("no_object", (unsigned long)GetTickCount());
        return;
    }
    char nm[56], cl[56];
    if (!ev_obj_names(obj, nm, 56, cl, 56)) { ev_cs_fallback("no_name", (unsigned long)GetTickCount()); return; }
    g_csCliObj = obj;
    log_hex("[CS] client start obj: ", obj);
    log_write("[CS] client start class: "); log_write(cl); log_write("\n");
    log_write("[CS] client start fn: "); log_write(g_csCliFnName); log_write("\n");
    if (ev_queue_call(obj, cl, g_csCliFnName)) {
        g_csCliFn = (uintptr_t)g_gtPeFunc;
        log_write("[CS] client start queued\n");
        g_csCliPhase = 2; g_csCliPhaseAt = (unsigned long)GetTickCount();
        ev_ack_set(COOP_EV_CUTSCENE, 1, cs->serial, h, 0, cs->name); // QUEUED: host stops retrying, keeps the hold
    } else {
        log_write("[CS] client start queue busy, retry in poll\n");
    }
}

void coop_events_cutscene_poll(unsigned long now_ms)
{
    if (g_evRole == 1) {
        if (!g_csHostActive) return;
        int hostDone = (now_ms - g_csHostStart >= g_csHostDur);
        int cliDone = (g_csHostCliAck == 2 || g_csHostCliAck == 3);
        if (hostDone && (cliDone || now_ms - g_csHostStart >= g_csHostDur + 10000)) {
            log_write("[CS] host end name: "); log_write(g_csHostName); log_write("\n");
            log_hex("[CS] host end ms: ", (uintptr_t)(now_ms - g_csHostStart));
            log_write("[CS] host release\n");
            g_csHostActive = 0; g_csHostCliAck = 0;
        }
        return;
    }
    if (g_evRole != 2 || g_csCliPhase == 0) return;
    if (g_csCliPhase == 1) { // start not queued yet (replay slot busy): retry, fall back after 3 s
        if (now_ms - g_csCliPhaseAt >= 3000) { ev_cs_fallback("start_timeout", now_ms); return; }
        if (g_csCliObj) {
            char nm[56], cl[56];
            if (ev_obj_names(g_csCliObj, nm, 56, cl, 56) && ev_queue_call(g_csCliObj, cl, g_csCliFnName)) {
                g_csCliFn = (uintptr_t)g_gtPeFunc;
                log_write("[CS] client start queued\n");
                g_csCliPhase = 2; g_csCliPhaseAt = now_ms;
                ev_ack_set(COOP_EV_CUTSCENE, 1, g_csCliSerial, g_csCliHash, 0, g_csCliName);
            }
        }
        return;
    }
    if (g_csCliPhase == 2) { // waiting for the queued Activated call to run on the game thread
        if (g_csStartDone || (!g_gtPeReq && now_ms - g_csCliPhaseAt >= 300)) {
            g_csCliPhase = 3;
            unsigned long d = g_csCliDur < 1500 ? 1500 : g_csCliDur;
            g_csCliEndAt = now_ms + d;
            log_write("[CS] client started name: "); log_write(g_csCliName); log_write("\n");
        } else if (now_ms - g_csCliPhaseAt >= 3000) ev_cs_fallback("start_timeout", now_ms);
        return;
    }
    if (g_csCliPhase == 3) { // own engine plays the cutscene; timer runs to the expected length
        if (now_ms >= g_csCliEndAt) {
            log_write("[CS] client play end name: "); log_write(g_csCliName); log_write("\n");
            log_hex("[CS] client play ms: ", (uintptr_t)(now_ms - g_csCliStart));
            g_csCliPhase = 4; g_csCliPhaseAt = now_ms; g_csAct = 0; g_csActAt = 0; g_csActTry = 0; g_csEndObjsHave = 0;
        }
        return;
    }
    if (g_csCliPhase == 4) ev_cs_apply_step(now_ms); // end-state correction: hero, hide/show, camcorder, fade
}

// ================= Probe console =================
static void ev_escan(const char* arg)
{
    // comp327: escan=<substring> | @kind[,<id>[,<n>]] with kind 1..3 + 4 (cutscene roots).
    // `id` is the ordinal among all watched objects of that kind in GObjects order - the same
    // number the [EVT] latch id lines print (coop_reg_id_of). Kind mode has no 64 cap and can
    // filter one id (decimal or 0x hex), so 0x39F / 0x186 / 0x1A9 can be tied to object names.
    // comp328 FIX: the id after the comma is parsed from the RAW argument. The old code copied `want` only
    // up to the first comma, so `want` was always "@3" (want[2] == 0) and the id filter never ran:
    // escan=@3,0x39F printed all 958 lines again. Now: @3 = all kind 3; @3,0x39F = id 927 only; @3,0x39F,20 = id + max 20 lines.
    int kind = 0, wantId = -1; unsigned int cap = 64; char want[40]; int k = 0; want[0] = 0;
    if (arg[0] == '@') {
        if (!(arg[1] >= '1' && arg[1] <= '4')) { log_write("[ES] bad args (use @1..@4[,id[,n]])\n"); return; }
        kind = arg[1] - '0'; cap = 4096;
        const char* p = arg + 2;
        if (*p == ',') {
            p++;
            unsigned int v = 0; int base = 10, any = 0, comma = 0;
            if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
            while (*p && *p != '\n' && *p != '\r' && *p != ' ' && *p != '\t') {
                if (*p == ',') { comma = 1; break; }
                int d = -1;
                if (*p >= '0' && *p <= '9') d = *p - '0';
                else if (base == 16 && ((*p | 32) >= 'a' && (*p | 32) <= 'f')) d = (*p | 32) - 'a' + 10;
                if (d < 0) break;
                v = v * (unsigned int)base + (unsigned int)d; any = 1; p++;
            }
            if (!any) { log_write("[ES] bad id\n"); return; }
            wantId = (int)(v & 0xFFFFFFu);
            if (comma) {
                p++; unsigned int c2 = 0; int any2 = 0;
                while (*p >= '0' && *p <= '9') { c2 = c2 * 10u + (unsigned int)(*p - '0'); any2 = 1; p++; }
                if (any2 && c2 >= 1) cap = c2;
            }
        } else if (*p && *p != '\n' && *p != '\r' && *p != ' ' && *p != '\t') { log_write("[ES] bad args (use @1..@4[,id[,n]])\n"); return; }
    } else {
        while (arg[k] && arg[k] != '\n' && arg[k] != '\r' && arg[k] != ' ' && arg[k] != ',' && k < 39) { want[k] = arg[k]; k++; }
        want[k] = 0;
        if (!k) { log_write("[ES] bad args\n"); return; }
    }
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) { log_write("[ES] tables not ready"); return; }
    int ids[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    int shown = 0, foundId = 0;
    if (kind && wantId >= 0) log_hex("[ES] target id: ", (uintptr_t)wantId);
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56], cl[56];
        if (!ev_obj_names(obj, nm, 56, cl, 56)) continue;
        if (ev_prefix(nm, "Default__")) continue;
        unsigned char kk = ev_kind_for(cl, nm);
        if (!kk) continue;
        int id = ids[kk]++;
        int match = kind ? (kk == kind) : (str_contains_ci(cl, want) || str_contains_ci(nm, want));
        if (!match) continue;
        if (kind && wantId >= 0 && id != wantId) continue;
        if ((unsigned int)shown >= cap) continue;
        shown++;
        if (kind && wantId >= 0) foundId = 1;
        float l[3];
        l[0] = 0.0f; l[1] = 0.0f; l[2] = 0.0f;
        if (!safe_read_bytes(obj + 0x88, l, 12)) { l[0] = 0.0f; l[1] = 0.0f; l[2] = 0.0f; }
        char line[420]; char* p = line; // comp64: 260 could overflow with long name+class
        p = pd_str(p, "[ES] kind="); p = pd_int(p, (long)kk);
        p = pd_str(p, " id="); p = pd_int(p, (long)id);
        p = pd_str(p, " idhex=0x"); p = pd_hex(p, (unsigned int)id & 0xFFFFFFu);
        p = pd_str(p, " i="); p = pd_int(p, (long)i);
        p = pd_str(p, " obj=0x"); p = pd_hex(p, obj);
        p = pd_str(p, " x*100="); p = pd_int(p, (long)(int)(l[0] * 100.0f));
        p = pd_str(p, " y*100="); p = pd_int(p, (long)(int)(l[1] * 100.0f));
        p = pd_str(p, " z*100="); p = pd_int(p, (long)(int)(l[2] * 100.0f));
        p = pd_str(p, " name="); p = pd_str(p, nm);
        p = pd_str(p, " class="); p = pd_str(p, cl);
        *p = 0; log_write(line);
    }
    log_hex("[ES] shown: ", (uintptr_t)shown);
    log_hex("[ES] items: ", (uintptr_t)ids[1]);
    log_hex("[ES] checkpoints: ", (uintptr_t)ids[2]);
    log_hex("[ES] triggers: ", (uintptr_t)ids[3]);
    log_hex("[ES] cutscenes: ", (uintptr_t)ids[4]);
    if (kind && wantId >= 0) {
        log_hex("[ES] target id: ", (uintptr_t)wantId);
        log_hex("[ES] target shown: ", (uintptr_t)foundId);
        if (!foundId || wantId >= ids[kind]) log_write("[ES] target not found\n");
    }
}

static void ev_estate(const char* s)
{
    uintptr_t obj = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj) || obj < 0x10000ULL) { log_write("[EST] bad args"); return; }
    names2_load_globals();
    char nm[56], cl[56];
    ev_obj_names(obj, nm, 56, cl, 56);
    char line[200]; char* p = line;
    p = pd_str(p, "[EST] obj=0x"); p = pd_hex(p, obj);
    p = pd_str(p, " name="); p = pd_str(p, nm);
    p = pd_str(p, " class="); p = pd_str(p, cl);
    *p = 0; log_write(line);
    // Actor flag dwords +0xF0..+0x10C (same place as fl=), then candidate state bytes.
    char l2[300]; char* q = l2;
    q = pd_str(q, "[EST] flagsF0..10C:");
    for (unsigned int o = 0xF0; o <= 0x10C; o += 4) {
        unsigned int v = 0;
        if (!safe_read_bytes(obj + o, &v, 4)) v = 0;
        q = pd_str(q, " "); q = pd_hex(q, v);
    }
    *q = 0; log_write(l2);
    for (int o = 0x80; o < 0x180; o += 0x20)
        log_hex_bytes("[EST] bytes: ", (const void*)(obj + (uintptr_t)o), 0x20);
    log_hex("[EST] off item: ", (uintptr_t)g_evOff[COOP_EV_ITEM]);
    log_hex("[EST] off checkpoint: ", (uintptr_t)g_evOff[COOP_EV_CHECKPOINT]);
    log_hex("[EST] off trigger: ", (uintptr_t)g_evOff[COOP_EV_TRIGGER]);
}

#define EV_DIFF_MAX 48
#define EV_DIFF_LEN 0x200
static uintptr_t g_edObj[EV_DIFF_MAX];        // previous list
static int g_edObjKind[EV_DIFF_MAX];
static int g_edObjId[EV_DIFF_MAX];
static unsigned char g_edPrev[EV_DIFF_MAX][EV_DIFF_LEN];
static uintptr_t g_edNxtObj[EV_DIFF_MAX];     // current list
static int g_edNxtKind[EV_DIFF_MAX];
static int g_edNxtId[EV_DIFF_MAX];
static unsigned char g_edCur[EV_DIFF_MAX][EV_DIFF_LEN];
static int g_edCount = 0;
static int g_edHave = 0;
static char g_edLabel[24];

static void ev_ediff(const char* arg)
{
    char label[24]; int k = 0;
    while (arg[k] && arg[k] != '\n' && arg[k] != '\r' && arg[k] != ' ' && arg[k] != ',' && k < 23) { label[k] = arg[k]; k++; }
    label[k] = 0;
    if (!k) { log_write("[ED] bad args"); return; }
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) { log_write("[ED] tables not ready"); return; }
    int n = 0;
    int ids[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    for (unsigned int i = 0; i < gn && n < EV_DIFF_MAX; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56], cl[56];
        if (!ev_obj_names(obj, nm, 56, cl, 56)) continue;
        if (ev_prefix(nm, "Default__")) continue;
        unsigned char kk = ev_kind_for(cl, nm);
        if (!kk) continue;
        int id = ids[kk]++;
        g_edNxtObj[n] = obj; g_edNxtKind[n] = (int)kk; g_edNxtId[n] = id;
        for (int o = 0; o < EV_DIFF_LEN; o += 0x20) {
            if (!safe_read_bytes(obj + (uintptr_t)o, g_edCur[n] + o, 0x20))
                for (int j = 0; j < 0x20; j++) g_edCur[n][o + j] = 0;
        }
        n++;
    }
    int sameLabel = g_edHave && ev_str_eq(label, g_edLabel);
    int changed = 0;
    if (sameLabel) {
        for (int a = 0; a < g_edCount; a++) {
            int b = -1;
            for (int t = 0; t < n; t++) if (g_edNxtObj[t] == g_edObj[a]) { b = t; break; }
            if (b < 0) {
                log_hex("[ED] object gone kind: ", (uintptr_t)g_edObjKind[a]);
                log_hex("[ED] object gone id: ", (uintptr_t)g_edObjId[a]);
                log_hex("[ED] object gone obj: ", g_edObj[a]);
                changed++;
                continue;
            }
            int diff = 0;
            for (int o = 0; o < EV_DIFF_LEN; o += 4) {
                unsigned int ov = 0, nv = 0;
                memcpy(&ov, g_edPrev[a] + o, 4);
                memcpy(&nv, g_edCur[b] + o, 4);
                if (ov == nv) continue;
                if (diff < 8) {
                    log_hex("[ED] kind: ", (uintptr_t)g_edObjKind[a]);
                    log_hex("[ED] id: ", (uintptr_t)g_edObjId[a]);
                    log_hex("[ED] obj: ", g_edObj[a]);
                    log_hex("[ED] off: ", (uintptr_t)o);
                    log_hex("[ED] old: ", ov);
                    log_hex("[ED] new: ", nv);
                }
                diff++;
            }
            if (diff) changed++;
        }
    }
    log_write("[ED] label: "); log_write(label); log_write("\n");
    log_hex("[ED] objects: ", (uintptr_t)n);
    log_hex("[ED] changed: ", (uintptr_t)changed);
    for (int t = 0; t < n; t++) {
        g_edObj[t] = g_edNxtObj[t];
        g_edObjKind[t] = g_edNxtKind[t];
        g_edObjId[t] = g_edNxtId[t];
        for (int o = 0; o < EV_DIFF_LEN; o++) g_edPrev[t][o] = g_edCur[t][o];
    }
    g_edCount = n;
    int l = 0; while (label[l] && l < 23) { g_edLabel[l] = label[l]; l++; }
    g_edLabel[l] = 0;
    g_edHave = 1;
}

static void ev_ecall(const char* s)
{
    uintptr_t obj = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!pc_parse_num(s, 16, &obj)) { log_write("[EC] bad obj"); return; }
    while ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'f') || (*s >= 'A' && *s <= 'F')) s++;
    if (*s != ',') { log_write("[EC] bad comma"); return; }
    s++;
    char fn[40]; int k = 0;
    while (s[k] && s[k] != '\n' && s[k] != '\r' && s[k] != ' ' && s[k] != ',' && k < 39) { fn[k] = s[k]; k++; }
    fn[k] = 0;
    if (!k || obj < 0x10000ULL) { log_write("[EC] bad args"); return; }
    names2_load_globals();
    char nm[56], cl[56];
    if (!ev_obj_names(obj, nm, 56, cl, 56)) { log_write("[EC] obj has no name"); return; }
    log_write("[EC] obj name: "); log_write(nm); log_write(" class: "); log_write(cl); log_write("\n");
    int r = ev_queue_call(obj, cl, fn);
    log_hex("[EC] queued: ", (uintptr_t)r);
    // comp81: probe-only. The replay path calls the original ProcessEvent directly (it bypasses the
    // hook), so a probe call on the host would never reach the host latch. Feed it here to simulate
    // a real game ProcessEvent on the pickup (e.g. a take). Client role: coop_events_on_process_event
    // returns 0. Real game calls still latch through Hook_ProcessEvent.
    if (r && g_evRole == 1 && g_gtPeFunc) {
        int lk = coop_events_on_process_event((void*)obj, (void*)g_gtPeFunc);
        log_hex("[EC] host latch: ", (uintptr_t)lk);
    }
}

static void ev_eapply(const char* s)
{
    int v[5]; int n = 0;
    while (*s && n < 5) {
        if (*s == ',' || *s == ' ') { s++; continue; }
        int neg = 0; if (*s == '-') { neg = 1; s++; }
        uintptr_t x = 0; if (!pc_parse_num(s, 10, &x)) break;
        v[n++] = neg ? -(int)x : (int)x;
        while (*s >= '0' && *s <= '9') s++;
    }
    if (n < 3) { log_write("[EA] bad args"); return; }
    CoopWorldEvent ev;
    // plain zeroing without memset
    unsigned char* b = (unsigned char*)&ev;
    for (size_t i = 0; i < sizeof(ev); i++) b[i] = 0;
    ev.kind = (unsigned char)v[0];
    ev.actorId = (unsigned char)v[1];
    ev.arg0 = (unsigned char)v[2];
    ev.arg1 = (unsigned char)(n > 3 ? v[3] : 0);
    ev.extra = (float)(n > 4 ? v[4] : 0) / 100.0f;
    int r = coop_events_apply(&ev);
    log_hex("[EA] apply result: ", (uintptr_t)r);
}

static void ev_eoff(const char* s)
{
    int kind = 0;
    while (*s == ' ' || *s == '\t' || *s == ',') s++;
    if (*s >= '1' && *s <= '3') { kind = *s - '0'; s++; }
    if (!kind) { log_write("[EO] bad kind"); return; }
    while (*s == ' ' || *s == '\t' || *s == ',') s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    uintptr_t off = 0;
    if (!pc_parse_num(s, 16, &off)) { log_write("[EO] bad offset"); return; }
    coop_events_set_offset((unsigned char)kind, (unsigned int)off);
    log_hex("[EO] kind: ", (uintptr_t)kind);
    log_hex("[EO] offset: ", off);
}

// efn=<substr> (comp79): list GObjects members whose Outer name contains substr: functions
// (class Function) and properties (BoolProperty/IntProperty/...) of the pickup/story classes,
// so the taken-state field and the pickup callbacks can be named before probing values.
static void ev_efn(const char* arg)
{
    char want[40]; int k = 0;
    while (arg[k] && arg[k] != '\n' && arg[k] != '\r' && arg[k] != ' ' && arg[k] != ',' && k < 39) { want[k] = arg[k]; k++; }
    want[k] = 0;
    if (!k) { log_write("[EF] bad args"); return; }
    names2_load_globals();
    uintptr_t gd = g_gobjData, nd = g_gnameData;
    unsigned int gn = g_gobjNum, nn = g_gnameNum;
    if (!gd || !nd || nn < 1000) { log_write("[EF] tables not ready"); return; }
    int shown = 0, total = 0;
    for (unsigned int i = 0; i < gn; i++) {
        uintptr_t obj = 0;
        if (!safe_read_bytes(gd + 8 * (uintptr_t)i, &obj, 8)) continue;
        if (obj < 0x10000ULL) continue;
        char nm[56], cl[56], on[56];
        if (!ev_obj_names(obj, nm, 56, cl, 56)) continue;
        uintptr_t outer = 0;
        if (!safe_read_bytes(obj + 0x48, &outer, 8) || outer < 0x10000ULL) continue;
        on[0] = 0;
        if (pc_obj_name_guarded(outer, nd, nn, on, 56) <= 0) continue;
        if (!str_contains_ci(on, want)) continue;
        total++;
        if (shown >= 140) continue;
        shown++;
        char line[380]; char* p = line;
        p = pd_str(p, "[EF] i="); p = pd_int(p, (long)i);
        p = pd_str(p, " obj=0x"); p = pd_hex(p, obj);
        p = pd_str(p, " cls="); p = pd_str(p, cl);
        p = pd_str(p, " outer="); p = pd_str(p, on);
        p = pd_str(p, " name="); p = pd_str(p, nm);
        if (!ev_str_eq(cl, "Function")) {
            p = pd_str(p, " dw60..");
            for (unsigned int o = 0x60; o <= 0x84; o += 4) {
                unsigned int v = 0;
                if (!safe_read_bytes(obj + o, &v, 4)) v = 0;
                p = pd_hex(p, v); p = pd_str(p, ",");
            }
        }
        *p = 0; log_write(line);
    }
    log_hex("[EF] total: ", (uintptr_t)total);
    log_hex("[EF] shown: ", (uintptr_t)shown);
}

void coop_events_console(const char* buf)
{
    int at = 0;
    if (!buf) return;
    if (pc_find(buf, "efn=", &at)) { ev_efn(buf + at); return; }
    if (pc_find(buf, "eapply=", &at)) { ev_eapply(buf + at); return; }
    if (pc_find(buf, "escan=", &at)) { ev_escan(buf + at); return; }
    if (pc_find(buf, "estate=0x", &at)) { ev_estate(buf + at); return; }
    if (pc_find(buf, "ediff=", &at)) { ev_ediff(buf + at); return; }
    if (pc_find(buf, "ecall=", &at)) { ev_ecall(buf + at); return; }
    if (pc_find(buf, "eoff=", &at)) { ev_eoff(buf + at); return; }
    if (pc_find(buf, "csfallback=", &at)) {
        uintptr_t v = 0;
        if (pc_parse_num(buf + at, 10, &v)) { g_csForceFallback = v ? 1 : 0; log_hex("[CS] force fallback: ", v ? 1 : 0); }
    }
    if (pc_find(buf, "ecallon=", &at)) {
        uintptr_t v = 0;
        if (pc_parse_num(buf + at, 10, &v)) { coop_events_set_call(v ? 1 : 0); log_hex("[EO] call enabled: ", v ? 1 : 0); }
    }
    if (pc_find(buf, "csstart=", &at)) { // comp328: csstart=<cutscene root name> | csstart=wake (alias of OLSeqEvent_SpawnedAtCheckpoint_2)
        const char* s = buf + at; char nm[48]; int k = 0;
        while (s[k] && s[k] != '\n' && s[k] != '\r' && s[k] != ' ' && s[k] != ',' && k < 47) { nm[k] = s[k]; k++; }
        nm[k] = 0;
        if (!k) { log_write("[CS] probe csstart bad args\n"); return; }
        if (ev_str_eq(nm, "wake")) { const char* w = "OLSeqEvent_SpawnedAtCheckpoint_2"; int j = 0; while (w[j] && j < 47) { nm[j] = w[j]; j++; } nm[j] = 0; }
        int csi = ev_cs_index(nm);
        if (csi < 0) { log_write("[CS] probe csstart unknown name: "); log_write(nm); log_write("\n"); return; }
        { int j = 0; while (nm[j] && j < 47) { g_csStartName[j] = nm[j]; j++; } g_csStartName[j] = 0; }
        g_csStartReq = 1;
        log_write("[CS] probe csstart name: "); log_write(nm); log_write("\n");
    }
}

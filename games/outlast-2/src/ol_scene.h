// Cutscenes together, the game side. The rules are in coop_scene.c.
// Included by dinput8proxy.c, after what it uses.
//
// Kismet starts every cutscene. Whatever is about to run, an event or an action, passes one
// function (QUEUE_OP_RVA) that puts it in its sequence's list. A scene is held there: it is not
// put in the list and its marks are taken back, as if it had not happened. So nothing of it has
// begun and the player stays free. Mostly the event that sets off everything is held, not
// the action that takes the camera: it often spawns enemies and moves props as well.
//
// It is started the way the game does it, also in a copy that has not reached it: an event
// by ActivateEvent, an action by its first input and the same function.
//
// kScenes lists the story scenes, by the FNV-1a hash of the lower-case object path with the
// package first. The game has no mark that tells them from levers, tutorials and traps, which
// everybody plays alone. Scenes that begin with a level load are not listed: held, they would
// leave the player in a place the scene has not set up yet.

#define QUEUE_OP_RVA          0x006DCE90       /* USequence::QueueSequenceOp(sequence, op, at the front) */
#define ACTIVATE_EVENT_RVA    0x006DE1B0       /* USequenceEvent::ActivateEvent */
#define GOBJECTS_RVA          0x021E2DC8
#define UOBJECT_OUTER_OFF     0x48
#define UOBJECT_NUMBER_OFF    0x54             /* of the name: 5 = ends in _4 */
#define OP_PARENT_OFF         0x6C             /* the sequence it is in */
#define OP_FLAGS_OFF          0xD4
#define OP_ACTIVE             4u
#define OP_INPUTS_OFF         0xEC             /* TArray; an input is 0x38 bytes */
#define INPUT_IMPULSE_OFF     0x10
#define OP_OUTPUTS_OFF        0xFC             /* TArray */
#define OUTPUT_SIZE           0x44
#define OUTPUT_IMPULSE_OFF    0x20
#define HEROCONTROL_TIME_OFF  0x0174           /* FixedDuration of OLSeqAct_HeroControl, seconds; 0 = at walking speed */
#define EVENT_ORIGINATOR_OFF  0x014C           /* of a touch: the trigger */
#define EVENT_COUNT_OFF       0x0160           /* TriggerCount */
#define EVENT_ENABLED_OFF     0x016C
#define OP_SIZE               0x0170

#define LOCOMOTION_CINEMATIC  9
#define SCENE_NEAR            600.0f           /* 6 m around the trigger */
#define HERO_PAIRED_OFF       0x7BF4           /* who leads the hero by the hand, or leans on him */
#define SCENE_USE_MOVE        0x37             /* the hero's special move while using a marker */
#define SCENE_STUCK_MS        2000
#define SCENE_HELD_MAX        4

typedef struct { int* data; int num, max; } SceneInts;
typedef uintptr_t (*fn_QueueOp)(BYTE* sequence, BYTE* op, int front);
typedef void (*fn_ActivateEvent)(BYTE* event, BYTE* originator, BYTE* instigator, const SceneInts* outputs, int front, int queued);

enum {
    SCENE_HOLD,      /* waits until everybody is near */
    SCENE_OWN,       /* the same, but a walk with Lynn or Jessica leads there: each player's own has to end first */
    SCENE_PULL       /* a chase, a fall, a raft: starts for all at once, wherever they are */
};
typedef struct { DWORD at, scene; BYTE kind; } SceneEntry;   /* at = what is held; scene = its id, shared by several ways into one scene */
static const SceneEntry kScenes[] = {
    { 0x8EDD2BEC, 0x8EDD2BEC, SCENE_PULL },    /* School-00_Art_LD: caught in the dream, leads to the aircraft door */
    { 0xD9783FE0, 0xD9783FE0, SCENE_HOLD },    /* Crash-04_LD */
    { 0xDC784499, 0xDC784499, SCENE_HOLD },
    { 0x0D289B13, 0x0D289B13, SCENE_PULL },    /* a flash; its story flag turns it off for the others */
    { 0x6D13F466, 0x6D13F466, SCENE_OWN },
    { 0xBB2E130D, 0xBB2E130D, SCENE_OWN },
    { 0x5C6CE77D, 0x5C6CE77D, SCENE_OWN },     /* Crash-05_SE */
    { 0xF8701338, 0xF8701338, SCENE_PULL },    /* MineFacility */
    { 0xA47103FB, 0xA47103FB, SCENE_HOLD },
    { 0x8BC8FDD6, 0x8BC8FDD6, SCENE_HOLD },
    { 0xB914E39E, 0xB914E39E, SCENE_PULL },
    { 0xBEB50F82, 0xBEB50F82, SCENE_PULL },
    { 0xD6B333FD, 0xD6B333FD, SCENE_PULL },
    { 0xC2EDF9DF, 0xC2EDF9DF, SCENE_PULL },
    { 0xA62ACCE7, 0xA62ACCE7, SCENE_HOLD },    /* UG_Mine */
    { 0xA52ACB54, 0xA52ACB54, SCENE_HOLD },
    { 0x2C306990, 0x2C306990, SCENE_OWN },
    { 0x95152C73, 0x95152C73, SCENE_HOLD },    /* BurntForest */
    { 0xCAEBC968, 0xCAEBC968, SCENE_OWN },
    { 0x94152AE0, 0x94152AE0, SCENE_HOLD },
    { 0x8ACC271B, 0x8ACC271B, SCENE_HOLD },
    { 0xD1EBD46D, 0xD1EBD46D, SCENE_OWN },
    { 0x18C4594E, 0x18C4594E, SCENE_HOLD },    /* to the ending */
    { 0x09F02CB9, 0x09F02CB9, SCENE_PULL },    /* River */
    { 0x81D1CDED, 0x81D1CDED, SCENE_PULL },
    { 0x3BCF16BE, 0x3BCF16BE, SCENE_PULL },    /* back on the raft, three ways */
    { 0x39CF1398, 0x3BCF16BE, SCENE_PULL },
    { 0x3ACF152B, 0x3BCF16BE, SCENE_PULL },
    { 0x3643DEAB, 0x3643DEAB, SCENE_PULL },
    { 0xFCDC8FE4, 0xFCDC8FE4, SCENE_PULL },
    { 0xFADC8CBE, 0xFADC8CBE, SCENE_PULL },
    { 0x226C8ED6, 0x226C8ED6, SCENE_HOLD },    /* School */
    { 0xC8ED26A2, 0xC8ED26A2, SCENE_OWN },
    { 0xD632572B, 0xD632572B, SCENE_PULL },    /* four volumes, one scene */
    { 0xD5325598, 0xD632572B, SCENE_PULL },
    { 0xDC32609D, 0xD632572B, SCENE_PULL },
    { 0xDB325F0A, 0xD632572B, SCENE_PULL },
    { 0xC33C02D5, 0xC33C02D5, SCENE_HOLD },
    { 0xAE04F19E, 0xAE04F19E, SCENE_HOLD },
    { 0xC55413BF, 0xC55413BF, SCENE_HOLD },
    { 0x7E2FB6EF, 0x7E2FB6EF, SCENE_PULL },
    { 0x22A5FBA2, 0x22A5FBA2, SCENE_PULL },
    { 0x354D738A, 0x354D738A, SCENE_PULL },    /* a sound or a timer of each copy starts it */
    { 0xFDCC9CEB, 0xFDCC9CEB, SCENE_HOLD },
    { 0x857FB473, 0x857FB473, SCENE_PULL },
    { 0x63D5AA36, 0x63D5AA36, SCENE_HOLD },    /* a well, one way in per direction */
    { 0x6FD5BD1A, 0x63D5AA36, SCENE_HOLD },
    { 0xE0D29D66, 0x63D5AA36, SCENE_HOLD },
    { 0xDFD29BD3, 0x63D5AA36, SCENE_HOLD },
    { 0x1F7C6E65, 0x63D5AA36, SCENE_HOLD },
    { 0x1E7C6CD2, 0x63D5AA36, SCENE_HOLD },
    { 0x237C74B1, 0x63D5AA36, SCENE_HOLD },
    { 0x227C731E, 0x63D5AA36, SCENE_HOLD },
    { 0x8ED6842A, 0x8ED6842A, SCENE_HOLD },
    { 0xB899AAFF, 0xB899AAFF, SCENE_PULL },
    { 0x17287CEF, 0x17287CEF, SCENE_HOLD },
    { 0x423A1311, 0x423A1311, SCENE_PULL },    /* Syphilitics: held where its two triggers meet; one only waits for a player on the beam */
    { 0xA5C16BC4, 0xA5C16BC4, SCENE_HOLD },    /* Syphilitics2 */
    { 0xF9002B8C, 0xF9002B8C, SCENE_HOLD },
    { 0xB3C47A12, 0xB3C47A12, SCENE_PULL },
    { 0xF636844C, 0xF636844C, SCENE_PULL },
    { 0x1ADFC04B, 0x1ADFC04B, SCENE_HOLD },
    { 0x26D17751, 0x26D17751, SCENE_PULL },    /* VSlice */
    { 0xC571925F, 0xC571925F, SCENE_HOLD },
    { 0xDDB0240E, 0xDDB0240E, SCENE_PULL },
    { 0x4CA1BB4D, 0x4CA1BB4D, SCENE_PULL },
    { 0x1DE821EB, 0x1DE821EB, SCENE_PULL },    /* its trigger only waits for the climb, and stops when the player leaves it */
    { 0xECA77B95, 0xECA77B95, SCENE_HOLD },
};
#define SCENE_COUNT ((int)(sizeof(kScenes) / sizeof(kScenes[0])))

static fn_QueueOp g_originalQueueOp = NULL;
static struct {
    const BYTE* world, *hero;                  /* everything here is about these, in this chapter */
    unsigned int level;
    struct { const SceneEntry* what; BYTE* op; DWORD since; int stuck; FVec at; } held[SCENE_HELD_MAX];
    DWORD done[COOP_SCENE_SEEN];               /* started here: a trigger that is touched again must not start them again */
    int   doneNext;
    DWORD playing, cameraOffSince;             /* the scene, 0 = none */
    int   cameraSeen;                          /* it has taken the camera */
    int   fetched;                             /* the player here did not reach it, a friend did */
    BYTE* late;                                /* started, but the map it plays in is not shown yet */
    DWORD lateSince, lateLook;
    DWORD wanted, wantedSince, wantedLook;     /* pulled into this one, but the level of its trigger is not in the game here */
    const BYTE* letting;                       /* the op that may pass now */
    BYTE* found[SCENE_COUNT];                  /* the loaded object for each entry, checked again before use */
    uintptr_t searched;                        /* the levels that were loaded at the last search */
    int   starts;                              /* tests */
} g_scene;
static BYTE g_sceneTimes[SCENE_COUNT];         /* for the test: how often each was started, by its first entry */
static DWORD g_sceneAsked;                     /* for the test: a friend waits at this one */

static int SceneIndex(DWORD scene)
{
    int i = 0;
    while (i < SCENE_COUNT - 1 && kScenes[i].scene != scene) i++;
    return i;
}
static int SceneTimes(DWORD scene) { return g_sceneTimes[SceneIndex(scene)]; }

// 1 = an event, 2 or 3 (moves the hero to a place) = an action that can be in kScenes, 4 = an event only in kSceneBefore, 0 = none. Latent actions come by every frame, so it is remembered per class.
static int SceneOpKind(const BYTE* op)
{
    static struct { const void* cls; int kind; } known[2048];
    const void* cls = *(const void* const*)(op + UOBJECT_CLASS_OFF);
    int i = (int)((uintptr_t)cls >> 4 & 2047);
    char name[48];
    if (known[i].cls != cls) {
        if (!ObjName(cls, name, sizeof(name))) return 0;
        known[i].cls = cls;
        known[i].kind = StrEq(name, "SeqEvent_Touch") || StrEq(name, "OLSeqEvent_CSAActivated") ? 1 :
                        StrEq(name, "SeqAct_ToggleCinematicMode") ? 2 : StrEq(name, "OLSeqAct_HeroControl") ? 3 :
                        StrEq(name, "SeqEvent_RemoteEvent") ? 4 : 0;
    }
    return known[i].kind;
}

static DWORD SceneHash(DWORD h, const char* s)
{
    for (; *s; s++) h = (h ^ (BYTE)(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s)) * 0x01000193u;
    return h;
}

static DWORD ScenePathHash(const BYTE* object)
{
    const BYTE* chain[16];
    char name[128];
    int n = 0;
    DWORD h = 0x811C9DC5u;
    for (; object && n < 16; object = *(const BYTE* const*)(object + UOBJECT_OUTER_OFF)) {
        if (!Readable(object, UOBJECT_CLASS_OFF + 8)) return 0;
        chain[n++] = object;
    }
    while (n--) {
        if (!ObjName(chain[n], name, sizeof(name))) return 0;
        h = SceneHash(h, name);
        int number = *(const int*)(chain[n] + UOBJECT_NUMBER_OFF);
        if (number > 0) {
            Line l;
            l.n = 0;
            put_char(&l, '_'); put_int(&l, number - 1);
            l.s[l.n] = 0;
            h = SceneHash(h, l.s);
        }
        if (n) h = SceneHash(h, ".");
    }
    return h;
}

static const SceneEntry* SceneOf(const BYTE* op)
{
    if (!SceneOpKind(op) || SceneOpKind(op) == 4) return NULL;
    DWORD h = ScenePathHash(op);
    for (int i = 0; h && i < SCENE_COUNT; i++) if (kScenes[i].at == h) return &kScenes[i];
    return NULL;
}

// A level that was streamed out keeps its objects until the next clean-up; nothing may be started in it.
static int SceneLoaded(const BYTE* op)
{
    CoopTArray levels;
    const BYTE* world = World();
    if (!Readable(world, UWORLD_LEVELS_OFF + sizeof(CoopTArray)) || !ReadArray(world + UWORLD_LEVELS_OFF, 4096, &levels)) return 0;
    for (int depth = 0; depth < 16 && Readable(op, UOBJECT_CLASS_OFF + 8); depth++, op = *(const BYTE* const*)(op + UOBJECT_OUTER_OFF))
        for (int i = 0; i < levels.Num; i++) if (levels.Data[i] == op) return 1;
    return 0;
}

static int SceneUsable(const BYTE* op, const SceneEntry* what)
{
    return Readable(op, OP_SIZE) && SceneOf(op) == what && SceneLoaded(op) && Readable(*(const BYTE* const*)(op + OP_PARENT_OFF), OP_SIZE);
}

// The loaded object of an entry. Looks through all of the game's objects (30 ms) once for every change of the loaded levels.
static BYTE* SceneFind(const SceneEntry* what)
{
    int k = (int)(what - kScenes);
    uintptr_t now = 1;
    const BYTE* world = World();
    CoopTArray objects, levels;
    if (g_scene.found[k]) {
        if (SceneUsable(g_scene.found[k], what)) return g_scene.found[k];
        g_scene.searched = 0;                                /* its level may be back at the same address: search again */
    }
    g_scene.found[k] = NULL;
    if (!Readable(world, UWORLD_LEVELS_OFF + sizeof(CoopTArray)) || !ReadArray(world + UWORLD_LEVELS_OFF, 4096, &levels)) return NULL;
    for (int i = 0; i < levels.Num; i++) now = now * 31 + (uintptr_t)levels.Data[i];
    if (now == g_scene.searched || !ReadArray(g_moduleBase + GOBJECTS_RVA, 1 << 22, &objects)) return NULL;
    g_scene.searched = now;
    for (int i = 0; i < objects.Num; i++) {
        BYTE* o = (BYTE*)objects.Data[i];
        const SceneEntry* e = o ? SceneOf(o) : NULL;   /* listed objects are alive */
        if (e && SceneUsable(o, e)) g_scene.found[e - kScenes] = o;
    }
    return g_scene.found[k];
}

static void SceneLog(const char* what, DWORD scene)
{
    Line l;
    l.n = 0;
    put(&l, "[SCENE] "); put(&l, what); put_char(&l, ' '); put_hex(&l, scene, 8);
    put(&l, " ms="); put_int(&l, (int)(GetTickCount() & 0xFFFFFF));
    log_line(&l);
}

// As if it had not happened.
static void SceneTakeBack(BYTE* op)
{
    if (SceneOpKind(op) == 1) {
        CoopTArray outputs = *(CoopTArray*)(op + OP_OUTPUTS_OFF);
        *(DWORD*)(op + OP_FLAGS_OFF) &= ~OP_ACTIVE;
        for (int i = 0; i < outputs.Num; i++) *(DWORD*)((BYTE*)outputs.Data + i * OUTPUT_SIZE + OUTPUT_IMPULSE_OFF) &= ~1u;
        if (*(int*)(op + EVENT_COUNT_OFF) > 0) --*(int*)(op + EVENT_COUNT_OFF);
    } else *(DWORD*)(*(BYTE**)(op + OP_INPUTS_OFF) + INPUT_IMPULSE_OFF) &= ~1u;
}

// Is it the start of it? The other outputs and inputs are "left the trigger" and "switch off".
static int SceneIsStart(const BYTE* op, int kind)
{
    const CoopTArray* a = (const CoopTArray*)(op + (kind == 1 ? OP_OUTPUTS_OFF : OP_INPUTS_OFF));
    int at = kind == 1 ? OUTPUT_IMPULSE_OFF : INPUT_IMPULSE_OFF;
    return a->Num > 0 && Readable(a->Data, 0x38) && *(const DWORD*)((const BYTE*)a->Data + at) & 1;
}

static int SceneCinematic(const BYTE* hero)
{
    const BYTE* pc = hero ? HeroController(hero) : NULL;
    return pc && *(const DWORD*)(pc + PC_CINEMATIC_OFF) & PC_CINEMATIC;
}

static int SceneDone(DWORD scene)
{
    for (int i = 0; i < COOP_SCENE_SEEN; i++) if (g_scene.done[i] == scene) return 1;
    return 0;
}

// After a death, a checkpoint load (always a new hero, often in the same world) or in another chapter the
// story here is an earlier one, and its scenes have to run again. The logic forgets as well.
static void SceneForget(const BYTE* hero)
{
    const BYTE* world = hero ? World() : NULL;
    unsigned int level = hero ? LevelId() : 0;
    if (world == g_scene.world && hero == g_scene.hero) {    /* what is held stays held: its trigger was taken back and may not come again */
        if (level == g_scene.level) return;
        if (g_scene.level) {                                 /* 0 for a moment during a load */
            if (g_scene.playing) coop_scene_end(&g_game.scene, g_scene.playing);
            g_scene.playing = g_scene.wanted = 0;
            g_scene.late = NULL;
            memset(g_scene.done, 0, sizeof(g_scene.done));
        }
        g_scene.level = level;
        return;
    }
    coop_scene_forget(&g_game.scene);
    memset(&g_scene, 0, sizeof(g_scene));
    g_scene.world = world;
    g_scene.hero = hero;
    g_scene.level = level;
}

// 1 = does not run now
static int SceneStop(BYTE* op)
{
    int kind = g_game.relay.started && op != g_scene.letting ? SceneOpKind(op) : 0;
    const SceneEntry* what = kind && SceneIsStart(op, kind) ? SceneOf(op) : NULL;
    BYTE* hero = what ? Hero() : NULL;
    if (!hero || IsDead(hero)) return 0;
    SceneForget(hero);
    if (SceneDone(what->scene) || g_scene.wanted == what->scene) { SceneTakeBack(op); return 1; }   /* wanted: SceneWant starts it */
    for (int i = 0; i < SCENE_HELD_MAX; i++) if (g_scene.held[i].what && g_scene.held[i].what->scene == what->scene) { SceneTakeBack(op); return 1; }
    for (int i = 0; i < SCENE_HELD_MAX; i++) {
        if (g_scene.held[i].what) continue;
        if (coop_scene_hold(&g_game.scene, what->scene, what->kind == SCENE_PULL ? COOP_SCENE_PULL : COOP_SCENE_MEET) != COOP_SCENE_WAIT) return 0;
        g_scene.held[i].what = what;
        g_scene.held[i].op = op;
        g_scene.held[i].since = GetTickCount();
        g_scene.held[i].stuck = 0;
        g_scene.held[i].at = *(const FVec*)(hero + ACTOR_LOCATION_OFF);
        SceneTakeBack(op);
        SceneLog("reached, holding", what->scene);
        return 1;
    }
    return 0;
}

// Before the timeline the game walks the hero to its mark. One who was far away when a friend set the scene off
// got there half a minute late, through the walls, and then the scene did not go on: such a player is there in a second.
static void SceneFetch(BYTE* op)
{
    if (g_scene.playing && g_scene.fetched && SceneOpKind(op) == 3 && SceneIsStart(op, 3) && *(float*)(op + HEROCONTROL_TIME_OFF) <= 0.0f)
        *(float*)(op + HEROCONTROL_TIME_OFF) = 1.0f;
}

static uintptr_t Hook_QueueOp(BYTE* sequence, BYTE* op, int front)
{
    if (op) SceneFetch(op);
    return op && SceneStop(op) ? 1 : g_originalQueueOp(sequence, op, front);
}

// Some scenes need a trigger the player walks through before them. Someone who was brought past it would see a
// picture that stands still, or fall out of a map that is not shown yet, so it goes off with the scene. Twice does no harm.
#define SCENE_WORLD_END       0x18C4594E
static const struct { DWORD scene, event; } kSceneBefore[] = {
    { SCENE_WORLD_END, 0x08E6D33B },           /* shows the last map */
    { SCENE_WORLD_END, 0x19C45AE1 },           /* until then its timeline pauses */
    /* the rest: the remote event that shows the map this scene leads to, raised by a trigger, door or item on the way */
    { 0x63D5AA36, 0x36A4DB63 },                /* the wells */
    { 0xA52ACB54, 0xBAF66455 },
    { 0xD632572B, 0xDBC78B85 },
    { 0xC33C02D5, 0x4B333F1C },
    { 0xC33C02D5, 0x4A333D89 },                /* and locks what streams in */
    { 0xB899AAFF, 0x863C98DC },
    { 0xAE04F19E, 0x4B22E952 },
    { 0x354D738A, 0x0BEB48F4 },
    { 0xFDCC9CEB, 0x0DEEC80A },
    { 0x7E2FB6EF, 0xF30666AE },
    { 0xFADC8CBE, 0x799ED80F },
    { 0xA47103FB, 0x811F4FFC },                /* its own trigger does it too, but is in a level that a player brought there does not have */
};
#define SCENE_BEFORE_COUNT ((int)(sizeof(kSceneBefore) / sizeof(kSceneBefore[0])))

static void SceneBefore(BYTE* hero, DWORD scene, const SceneInts* outputs)
{
    CoopTArray objects;
    int any = 0;
    for (int k = 0; k < SCENE_BEFORE_COUNT; k++) any |= kSceneBefore[k].scene == scene;
    if (!any || !ReadArray(g_moduleBase + GOBJECTS_RVA, 1 << 22, &objects)) return;
    for (int i = 0; i < objects.Num; i++) {
        BYTE* o = (BYTE*)objects.Data[i];
        DWORD id = o && (SceneOpKind(o) == 1 || SceneOpKind(o) == 4) ? ScenePathHash(o) : 0;
        for (int k = 0; id && k < SCENE_BEFORE_COUNT; k++) {
            if (kSceneBefore[k].scene != scene || kSceneBefore[k].event != id || !SceneLoaded(o)) continue;
            ((fn_ActivateEvent)(g_moduleBase + ACTIVATE_EVENT_RVA))(o, *(BYTE**)(o + EVENT_ORIGINATOR_OFF), hero, outputs, 0, 0);
            SceneLog("with the trigger before it", id);
        }
    }
}

// The picture of these is in another level than the trigger, which hears of it once, by a remote event: that has to
// be in the game by then. Someone who walked there has it already; someone far behind gets it now, at the trigger.
// A level is listed before its sequence is hung into the game's own, and only then it hears anything.
#define SCENE_CLIFF_FALL      0xB899AAFF
static const struct { DWORD scene, event; } kSceneHears[] = {
    { SCENE_CLIFF_FALL, 0x7947315D },
    { 0xD6B333FD, 0xC38DDD61 },                /* the silo */
    { 0xB3C47A12, 0x68159F08 },
    { 0x81D1CDED, 0x9F9B8EF4 },                /* the river */
    { 0x3BCF16BE, 0xBAD7F72D },
    { 0xFCDC8FE4, 0x1989D68C },
    { 0xFADC8CBE, 0x68B94167 },
};
#define SCENE_LATE_MS         15000
static int SceneHeard(DWORD scene)
{
    CoopTArray objects;
    DWORD event = 0;
    for (int i = 0; i < (int)(sizeof(kSceneHears) / sizeof(kSceneHears[0])); i++) if (kSceneHears[i].scene == scene) event = kSceneHears[i].event;
    if (!event) return 1;
    if (!ReadArray(g_moduleBase + GOBJECTS_RVA, 1 << 22, &objects)) return 0;
    for (int i = 0; i < objects.Num; i++) {
        const BYTE* o = (const BYTE*)objects.Data[i];
        if (!o || SceneOpKind(o) != 4 || ScenePathHash(o) != event || !SceneLoaded(o)) continue;
        o = *(const BYTE* const*)(o + OP_PARENT_OFF);
        return Readable(o, OP_SIZE) && *(const BYTE* const*)(o + OP_PARENT_OFF) != NULL;
    }
    return 0;
}

// These move the player into another part of the world by a distance, not to a place: someone who was fetched
// from elsewhere would end up beside it, out of the picture or in the void. He starts from the trigger instead.
static const DWORD kSceneFromTrigger[] = {
    0xF8701338, 0xA47103FB, 0xD632572B, 0xC33C02D5, 0xAE04F19E, 0xFDCC9CEB, 0x8ED6842A, 0xC2EDF9DF, SCENE_CLIFF_FALL,
};

static void SceneToTrigger(BYTE* hero, const BYTE* op)
{
    const BYTE* trigger = SceneOpKind(op) == 1 ? *(BYTE**)(op + EVENT_ORIGINATOR_OFF) : NULL;
    if (!Readable(trigger, ACTOR_LOCATION_OFF + sizeof(FVec))) return;
    MovePuppet(hero, (const FVec*)(trigger + ACTOR_LOCATION_OFF), (const FRot*)(hero + ACTOR_ROTATION_OFF));
    memset(hero + ACTOR_VELOCITY_OFF, 0, sizeof(FVec));      /* he may have to wait there without a floor */
}

static void SceneRun(BYTE* hero, BYTE* op)
{
    static int first = 0;
    const SceneInts outputs = { &first, 1, 1 };
    for (int i = 0; i < (int)(sizeof(kSceneFromTrigger) / sizeof(kSceneFromTrigger[0])); i++) {
        if (!g_scene.fetched || kSceneFromTrigger[i] != g_scene.playing) continue;
        SceneToTrigger(hero, op);
        SceneLog("put at its trigger", g_scene.playing);
    }
    g_scene.letting = op;
    if (SceneOpKind(op) == 1)
        ((fn_ActivateEvent)(g_moduleBase + ACTIVATE_EVENT_RVA))(op, *(BYTE**)(op + EVENT_ORIGINATOR_OFF), hero, &outputs, 0, 0);
    else {
        *(DWORD*)(*(BYTE**)(op + OP_INPUTS_OFF) + INPUT_IMPULSE_OFF) |= 1u;
        g_originalQueueOp(*(BYTE**)(op + OP_PARENT_OFF), op, 0);
    }
    g_scene.letting = NULL;
}

static BYTE* SceneEvent(DWORD scene)
{
    BYTE* op = NULL;
    for (int i = 0; i < SCENE_COUNT && !op; i++) if (kScenes[i].scene == scene) op = SceneFind(&kScenes[i]);
    return op;
}

static int SceneStart(BYTE* hero, DWORD scene)
{
    static int first = 0;
    const SceneInts outputs = { &first, 1, 1 };
    const SceneEntry* what = NULL;
    BYTE* op = NULL;
    int fetched = 1;
    if (SceneDone(scene)) return 0;                          /* had it: a repeated or late word from the host */
    for (int i = 0; i < SCENE_HELD_MAX; i++) {
        if (!g_scene.held[i].what || g_scene.held[i].what->scene != scene) continue;
        what = g_scene.held[i].what;
        op = g_scene.held[i].op;
        g_scene.held[i].what = NULL;
        fetched = hero && Moved(hero, &g_scene.held[i].at) > SCENE_NEAR;   /* walked away while it waited */
    }
    if (!op) op = SceneEvent(scene);
    if (!op || !hero) { SceneLog("cannot start", scene); return 0; }
    g_scene.done[g_scene.doneNext++ % COOP_SCENE_SEEN] = scene;
    if (g_scene.playing) coop_scene_end(&g_game.scene, g_scene.playing);   /* one goes straight into the next */
    g_scene.playing = scene;
    g_scene.cameraOffSince = GetTickCount();
    g_scene.cameraSeen = 0;
    g_scene.fetched = fetched;
    g_scene.late = NULL;                                     /* that was for the one before */
    g_scene.starts++;
    g_sceneTimes[SceneIndex(scene)]++;
    SceneLog("start", scene);
    SceneBefore(hero, scene, &outputs);
    if (!SceneHeard(scene)) {
        SceneLog("waiting for its map", scene);
        g_scene.late = op;
        g_scene.lateSince = g_scene.lateLook = GetTickCount();
    } else SceneRun(hero, op);
    return 1;
}

static int SceneIsNear(const BYTE* hero, const BYTE* actor)
{
    if (!Readable(actor, ACTOR_LOCATION_OFF + sizeof(FVec))) return 0;
    const FVec* a = (const FVec*)(hero + ACTOR_LOCATION_OFF), *b = (const FVec*)(actor + ACTOR_LOCATION_OFF);
    float x = a->x - b->x, y = a->y - b->y, z = a->z - b->z;
    return x * x + y * y + z * z < SCENE_NEAR * SCENE_NEAR;
}

// A SCENE_OWN one has no trigger: its place is where a friend holds it. For a player with no walk of
// his own to end (joined late, or was brought there); one who is still led gets there by himself.
static int SceneIsNearHolder(const BYTE* hero, DWORD scene)
{
    if (*(const BYTE* const*)(hero + HERO_PAIRED_OFF) || hero[OLPAWN_SPECIAL_OFF]) return 0;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++)
        for (int k = 0; k < COOP_SCENES_PER_PLAYER; k++) {
            const CoopSceneEntry* e = &g_game.scene.player[i].entry[k];
            const BYTE* puppet = (const BYTE*)g_game.puppets[i];
            if (e->scene == scene && e->state == COOP_SCENE_HELD && ActorListed(World(), puppet) && SceneIsNear(hero, puppet)) return 1;
        }
    return 0;
}

// A friend pulled the player here into a scene whose level this copy does not have: far behind, or before a trigger
// that shows it. He goes to the friend, the level comes to him, and then it starts.
static void SceneWant(BYTE* hero, DWORD now)
{
    if ((int)(now - g_scene.wantedLook) < 0) return;
    g_scene.wantedLook = now + 250;
    int found = SceneEvent(g_scene.wanted) != NULL, late = now - g_scene.wantedSince > SCENE_LATE_MS;
    if (found || late) {
        DWORD scene = g_scene.wanted;
        g_scene.wanted = 0;
        if (!SceneStart(hero, scene)) coop_scene_end(&g_game.scene, scene);
        return;
    }
    for (int i = 0; i < COOP_MAX_PLAYERS; i++)
        for (int k = 0; k < COOP_SCENES_PER_PLAYER; k++) {
            const CoopSceneEntry* e = &g_game.scene.player[i].entry[k];
            const BYTE* puppet = (const BYTE*)g_game.puppets[i];
            if (e->scene != g_scene.wanted || (e->state != COOP_SCENE_PULLS && e->state != COOP_SCENE_PLAYING) || !ActorListed(World(), puppet)) continue;
            MovePuppet(hero, (const FVec*)(puppet + ACTOR_LOCATION_OFF), (const FRot*)(hero + ACTOR_ROTATION_OFF));
            memset(hero + ACTOR_VELOCITY_OFF, 0, sizeof(FVec));
            return;
        }
}

// Someone waits at `scene`: is the player here ready, and what to tell them.
static void SceneAnswer(BYTE* hero, DWORD scene, int here, int of)
{
    static DWORD shown = 0;                                  /* when */
    const SceneEntry* what = NULL;
    int held = 0, ready = 0;
    Line l;
    l.n = 0;
    g_sceneAsked = scene;
    for (int i = 0; i < SCENE_HELD_MAX; i++) if (g_scene.held[i].what && g_scene.held[i].what->scene == scene) held = 1;
    for (int i = 0; i < SCENE_COUNT && !ready; i++) {
        if (kScenes[i].scene != scene) continue;
        what = &kScenes[i];
        BYTE* op = held ? NULL : SceneFind(what);
        if (!op && !held && GetTickCount() - shown > 10000 && SceneIsNearHolder(hero, scene)) {   /* brought here: its level is not shown to him yet */
            static int first = 0;
            const SceneInts outputs = { &first, 1, 1 };
            shown = GetTickCount();
            SceneBefore(hero, scene, &outputs);
        }
        ready = op && !SceneCinematic(hero) && (what->kind == SCENE_OWN ? SceneIsNearHolder(hero, scene) :
                                                SceneIsNear(hero, *(const BYTE* const*)(op + EVENT_ORIGINATOR_OFF)));
    }
    coop_scene_set_ready(&g_game.scene, scene, ready);
    if (!what || SceneCinematic(hero) || g_revive.me.state == COOP_REVIVE_DOWN || of < 2) return;
    put(&l, held || ready ? "Waiting for the others: " : "A friend is waiting for you to go on: ");
    put_int(&l, here); put(&l, " of "); put_int(&l, of); put(&l, " here");
    l.s[l.n] = 0;
    ShowText(hero, l.s);
}

// Two flashes, and timers on the raft: the picture stays the player's own, so the friend must not vanish for long.
static int SceneNoCamera(DWORD scene) { return scene == 0x0D289B13 || scene == 0x26D17751 || scene == 0x81D1CDED; }

// Every frame, after the network.
static void SceneTick(void)
{
    BYTE* hero = Hero();
    DWORD now = GetTickCount(), scene;
    int at = 0, here, of;
    if (hero && IsDead(hero)) hero = NULL;
    SceneForget(hero);
    if (!hero || !g_originalQueueOp) return;
    if (MenuGamePaused()) g_scene.cameraOffSince = g_scene.lateSince = g_scene.wantedSince = now;   /* the story stands still, the network does not */
    for (int i = 0; i < SCENE_HELD_MAX; i++) {
        const SceneEntry* what = g_scene.held[i].what;
        if (!what) continue;
        if (!SceneUsable(g_scene.held[i].op, what)) {        /* its level was streamed out: the player can reach it again */
            SceneLog("its level is gone, let go", what->scene);
            g_scene.held[i].what = NULL;
            coop_scene_end(&g_game.scene, what->scene);
            continue;
        }
        /* A scene started with the use key: should the hero not come out of that move while it waits, it waits no longer.
           shortcut: whether that happens was not seen in a game yet; drop this when it is known not to. */
        int stuck = now - g_scene.held[i].since > SCENE_STUCK_MS && hero[OLPAWN_SPECIAL_OFF] == SCENE_USE_MOVE;
        if (stuck && !g_scene.held[i].stuck) {
            g_scene.held[i].stuck = 1;
            coop_scene_end(&g_game.scene, what->scene);      /* what kind of hold it is counts at its beginning only */
            SceneLog("the hero cannot move, starting for all", what->scene);
        }
        if (coop_scene_hold(&g_game.scene, what->scene, what->kind == SCENE_PULL || g_scene.held[i].stuck ? COOP_SCENE_PULL : COOP_SCENE_MEET) == COOP_SCENE_PLAY)
            SceneStart(hero, what->scene);
    }
    while ((scene = coop_scene_next_start(&g_game.scene)) != 0)
        if (!SceneStart(hero, scene)) {
            static int first = 0;
            const SceneInts outputs = { &first, 1, 1 };
            if (SceneDone(scene) || g_scene.wanted) { coop_scene_end(&g_game.scene, scene); continue; }
            g_scene.wanted = scene;
            g_scene.wantedSince = g_scene.wantedLook = now;
            SceneBefore(hero, scene, &outputs);
        }
    if (g_scene.wanted) SceneWant(hero, now);
    g_game.scene.wanted = g_scene.wanted;
    while ((scene = coop_scene_waiting(&g_game.scene, &at, &here, &of)) != 0) SceneAnswer(hero, scene, here, of);

    if (g_scene.late) {
        g_scene.cameraOffSince = now;
        if (SceneLoaded(g_scene.late) && g_scene.fetched) SceneToTrigger(hero, g_scene.late);   /* a level comes to where the player is */
        if (!SceneLoaded(g_scene.late)) g_scene.late = NULL;
        else if ((int)(now - g_scene.lateLook) >= 0) {       /* the search takes 30 ms */
            int ready = SceneHeard(g_scene.playing);
            g_scene.lateLook = now + 250;
            if (ready || (int)(now - g_scene.lateSince) > SCENE_LATE_MS) {
                BYTE* op = g_scene.late;
                g_scene.late = NULL;
                SceneLog(ready ? "its map is there" : "its map did not come", g_scene.playing);
                SceneRun(hero, op);
            }
        }
    }
    if (!g_scene.playing) return;
    now = GetTickCount();                                    /* a start above can take a while; before cameraOffSince it would be over at once */
    if (SceneCinematic(hero)) { g_scene.cameraSeen = 1; g_scene.cameraOffSince = now; }
    if ((int)(now - g_scene.cameraOffSince) < (g_scene.cameraSeen ? 1000 : SceneNoCamera(g_scene.playing) ? 200 : 8000)) return;   /* between two parts it can be off for a moment */
    SceneLog("over", g_scene.playing);
    coop_scene_end(&g_game.scene, g_scene.playing);
    g_scene.playing = 0;
}

// The others stand in the same place during a scene, with a body the game does not animate. The
// logic knows the scenes of kScenes; the pose and the own camera cover those that begin with a level load.
// shortcut: a friend at a lever or in a tutorial that takes the camera is hidden for that time as well.
static int SceneHides(const CoopPlayerState* to)
{
    return coop_scene_players(&g_game.scene) >> to->slot & 1 || to->pose.mode == LOCOMOTION_CINEMATIC || SceneCinematic(Hero());
}

static int SceneRuns(void) { return g_scene.playing || g_scene.wanted; }

static const BYTE kQueueOpPrologue[15] = {
    0x48,0x89,0x54,0x24,0x10, 0x48,0x83,0xEC,0x28, 0x45,0x33,0xD2, 0x4C,0x8B,0xD9   /* mov [rsp+10h], rdx; sub rsp, 28h; xor r10d, r10d; mov r11, rcx */
};

// Without it every copy plays its own scenes, as before.
static void InstallSceneHook(void)
{
    g_originalQueueOp = (fn_QueueOp)PrepareHook(QUEUE_OP_RVA, kQueueOpPrologue, sizeof(kQueueOpPrologue));
    if (g_originalQueueOp) ActivateHook(QUEUE_OP_RVA, sizeof(kQueueOpPrologue), (const void*)&Hook_QueueOp);
}

// ================= Test ("scene"), two copies ============================================
// The host is put into the nearest trigger that has a scene, while the others stay at the
// checkpoint. The scene must wait, the host must be able to walk, and once the others are near
// it must start in every copy, once, with the other player hidden, and give control back.
// The launcher compares the start times: GetTickCount is the same clock for all copies on one PC.
// A map whose nearest scene is a SCENE_PULL one tests that it starts for the one far away.
// Then both load the checkpoint they began at, and all of it has to happen once more.
// Without a scene near the checkpoint, the one that began with the load is judged alone.
//
// The launcher's -Scene picks one entry of kScenes instead (COOP_TEST_SCENE = its number and where it is,
// from scenes.tsv), once. Being there makes the game load its level. A trigger that does not go off, because
// the story is not that far, is raised by the test: that shows the scene plays for all, not that it is reached.
#define PC_PRESSED_OFF     0x0D10              /* what was pressed since the last frame; the game's input code reads and clears it */
#define PC_PRESSED_USE     2u
#define HERO_MASH_OFF      0x9B64              /* the button mash that is on, or NULL */
#define HERO_WAITS_OFF     0x8CD0              /* the OLSeqAct_WaitForPlayerInput that is on ("press to ..."), or NULL */
#define SCENE_TEST_NEAR    3000.0f

static struct { int on, cameras, shown, hidden; DWORD since; } g_sceneSeen;   /* cameras = how often one ended */

static void SceneCheck(const char* what, int ok, int* failures)
{
    Line l;
    l.n = 0;
    put(&l, ok ? "[TEST] scene ok: " : "[TEST] scene FAILED: "); put(&l, what);
    log_line(&l);
    if (!ok) ++*failures;
}

static void ScenePressUse(BYTE* hero)
{
    BYTE* pc = HeroController(hero);
    if (pc) *(DWORD*)(pc + PC_PRESSED_OFF) |= PC_PRESSED_USE;
}

static int SceneTestBodies(int shown)                        /* how many of the others have a body that is shown, or hidden */
{
    int n = 0;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        const BYTE* p = (const BYTE*)g_game.puppets[i];
        if (p && ActorListed(World(), p) && !(*(const DWORD*)(p + ACTOR_FLAGS1_OFF) & ACTOR_HIDDEN) == shown) n++;
    }
    return n;
}

// From the start of the run, 20 times a second: plays the button mashes, watches the friend, takes pictures.
static void SceneTestWatch(BYTE* hero)
{
    static DWORD pressed = 0, shot = 0;
    static int mashing = 0, visible = -1;
    DWORD now = GetTickCount();
    int mash = *(BYTE**)(hero + HERO_MASH_OFF) != NULL || *(BYTE**)(hero + HERO_WAITS_OFF) != NULL, on = SceneCinematic(hero);
    int hidden = SceneTestBodies(0), shown = SceneTestBodies(1) ? 1 : hidden ? 0 : -1;
    if (mash != mashing) { mashing = mash; SceneLog(mash ? "button mash begins" : "button mash over", 0); if (mash) TakeScreenshot(hero); }
    if (mash && now - pressed > 150) { pressed = now; ScenePressUse(hero); }
    if (shown != visible) { visible = shown; SceneLog(shown < 0 ? "friend: no body" : shown ? "friend: shown" : "friend: hidden", 0); }
    if (on != g_sceneSeen.on) {
        g_sceneSeen.on = on;
        g_sceneSeen.since = shot = now;
        if (!on) g_sceneSeen.cameras++;
        SceneLog(on ? "camera taken" : "camera back", 0);
    }
    if (on && shown == 1 && now - g_sceneSeen.since > 200) g_sceneSeen.shown = 1;   /* the friend moves once a frame, after this */
    if (on && !shown && hidden >= g_testPlayers - 1) g_sceneSeen.hidden = 1;   /* all of them */
    if (on && now - shot > 9000) { shot = now; TakeScreenshot(hero); }
}

// COOP_TEST_SCENE: "8EDD2BEC", "8EDD2BEC -12 34 56" or that and " now", " leaves" or " paused" (how = its first letter). 0 = not given; -1 = no such entry.
static int SceneTestPick(const SceneEntry** what, FVec* place, int* hasPlace, char* how)
{
    char text[64];
    const char* s = text;
    DWORD id = 0;
    float at[3];
    int n = 0;
    if (!GetEnvironmentVariableA("COOP_TEST_SCENE", text, sizeof(text))) return 0;
    for (; *s && *s != ' '; s++) id = id * 16 + (DWORD)(*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
    while (*s == ' ' && n < 3) {
        int minus = *++s == '-', v = 0;
        for (s += minus; *s >= '0' && *s <= '9'; s++) v = v * 10 + *s - '0';
        at[n++] = (float)(minus ? -v : v);
    }
    if (n == 3) { place->x = at[0]; place->y = at[1]; place->z = at[2]; *hasPlace = 1; }
    *how = *s ? s[1] : 0;
    for (int i = 0; i < SCENE_COUNT; i++) if (kScenes[i].at == id) { *what = &kScenes[i]; return 1; }
    return -1;
}

static int SceneTestHeld(DWORD scene)
{
    for (int i = 0; i < SCENE_HELD_MAX; i++) if (g_scene.held[i].what && g_scene.held[i].what->scene == scene) return 1;
    return 0;
}

static void SceneTestStay(BYTE* hero, const FVec* where)         /* in the air as well: its floor may not be loaded */
{
    float* vel = (float*)(hero + ACTOR_VELOCITY_OFF);
    MovePuppet(hero, where, (FRot*)(hero + ACTOR_ROTATION_OFF));
    vel[0] = vel[1] = vel[2] = 0.0f;
}

static void SceneTestRaise(BYTE* hero, BYTE* op, DWORD scene)    /* as if it was reached; the hook then holds it */
{
    static int first = 0;
    const SceneInts outputs = { &first, 1, 1 };
    SceneLog("raised by the test", scene);
    if (SceneOpKind(op) == 1) ((fn_ActivateEvent)(g_moduleBase + ACTIVATE_EVENT_RVA))(op, *(BYTE**)(op + EVENT_ORIGINATOR_OFF), hero, &outputs, 0, 0);
    else {
        *(DWORD*)(*(BYTE**)(op + OP_INPUTS_OFF) + INPUT_IMPULSE_OFF) |= 1u;
        Hook_QueueOp(*(BYTE**)(op + OP_PARENT_OFF), op, 0);
    }
}

// The guest opens the pause menu before the host goes to the scene, and closes it once the host has been in it for 10 s.
static int SceneTestPaused(BYTE* hero, DWORD scene)          /* 1 = it is not over yet */
{
    static DWORD opened = 0, seen = 0, closed = 0, pressed = 0;
    DWORD now = GetTickCount();
    int paused = MenuGamePaused();
    for (int k = 0; k < COOP_SCENES_PER_PLAYER && !seen; k++) {
        const CoopSceneEntry* e = &g_game.scene.player[COOP_HOST_SLOT].entry[k];
        if (opened && e->scene == scene && e->state == COOP_SCENE_PLAYING) { seen = now; SceneLog("the host is in it, paused here", scene); }
    }
    if (closed) return now - closed < 12000;                 /* the scene may take a moment to come */
    if (!opened && paused) { opened = now; log_write("[TEST] scene: paused"); }
    if (opened && !paused) { closed = now; log_write(seen && now - seen >= 10000 ? "[TEST] scene: goes on" : "[TEST ERROR] scene: the pause ended too early"); return 1; }
    if (now - pressed < 2000 || (!opened && SceneCinematic(hero))) return 1;
    if (!opened) { pressed = now; MenuTestKey(VK_ESCAPE); }
    else if (seen && now - seen >= 10000) { pressed = now; MenuCall(MenuObject(MenuController(), "HUD"), "ClosePauseMenu", NULL, 0, NULL, 0); }
    return 1;
}

static void AdminDo(int cmd, int slot, unsigned value);          /* ol_admin.h */
static void SceneTest(BYTE* hero, DWORD ms)
{
    static const SceneEntry* what = NULL;
    static int picked = -2, hasPlace = 0, early = 0;         /* picked: -2 = not asked yet, 1 = by the launcher; early: the host starts it while the guests are far away */
    static char how = 0;                                     /* 'n': early; 'l': the host goes away once it is held; 'p': SceneTestPaused */
    static int cp = -1, round = 1;
    static const BYTE* before = NULL;
    static FVec came, home, spot, walkedFrom;
    static int step = 0, failures = 0, raised = 0, cameras = 0, near = 0, showed = 0, quiet = 0;
    static DWORD at = 0, since = 0, met = 0;
    int host = g_game.relay.is_host, pausing = 0;
    const BYTE* other = (const BYTE*)g_game.puppets[host ? 1 : 0];
    DWORD now = GetTickCount();
    Line l;
    l.n = 0;
    if (step < 0) return;
    if (picked == -2) {
        picked = SceneTestPick(&what, &spot, &hasPlace, &how);
        early = how == 'n';
        came = *(FVec*)(hero + ACTOR_LOCATION_OFF);
        since = now;
        if (picked < 0) { log_write("[TEST] scene failed: no such entry in kScenes"); step = -1; return; }
        if (picked) step = 10;
    }
    if (picked == 1 && host && !quiet && other && !WorldIsBusy(World())) { quiet = 1; AdminDo(COOP_ADMIN_ENEMIES_OFF, COOP_SLOT_ALL, 1); }   /* they are not what is tested */
    if (picked == 1 && HeroController(hero)) *(DWORD*)(HeroController(hero) + PC_GOD_OFF) |= PC_GOD;   /* it stands still in a chase */
    if (!what) {
        float best = 0.0f;
        SceneFind(&kScenes[0]);                              /* finds all */
        DWORD took = GetTickCount() - now;
        for (int i = 0; i < SCENE_COUNT; i++) {
            const BYTE* trigger = g_scene.found[i] && SceneOpKind(g_scene.found[i]) == 1 ? *(BYTE**)(g_scene.found[i] + EVENT_ORIGINATOR_OFF) : NULL;
            if (!trigger || !Readable(trigger, ACTOR_LOCATION_OFF + 12)) continue;
            const FVec* a = (const FVec*)(hero + ACTOR_LOCATION_OFF), *b = (const FVec*)(trigger + ACTOR_LOCATION_OFF);
            float x = a->x - b->x, y = a->y - b->y, z = a->z - b->z, d = x * x + y * y + z * z;
            if (!what || d < best) { what = &kScenes[i]; best = d; spot = *b; }
        }
        const WldName* cps = WldCheckpoints();
        if (cp < 0 && cps && WldGame()) cp = WldCheckpointHere(WldGame(), cps);
        if (g_sceneSeen.cameras && (!what || best > SCENE_TEST_NEAR * SCENE_TEST_NEAR)) {
            SceneCheck("the scene of the load ran, the friend stayed hidden", !g_sceneSeen.shown, &failures);
            SceneCheck("control is back", !SceneCinematic(hero) && hero[OLPAWN_LOCOMOTION_OFF] != LOCOMOTION_CINEMATIC, &failures);
            SceneCheck("the other player is shown again", SceneTestBodies(1) >= g_testPlayers - 1, &failures);
            what = &kScenes[0]; step = 7; round = 2;
            return;
        }
        if (!what) return;
        put(&l, "[TEST] scene: nearest is "); put_hex(&l, what->at, 8); put(&l, " kind "); put_int(&l, what->kind);
        put(&l, " search ms="); put_int(&l, (int)took);
        log_line(&l);
        return;
    }
    if (how == 'p') {
        if (!met && other) met = now;
        if (!met || (host && now - met < 15000)) return;     /* the guest pauses first */
        pausing = !host && SceneTestPaused(hero, what->scene);
    }
    BYTE* event = SceneFind(what);
    if (step >= 1 && step <= 4 && (host || !early) && !g_scene.playing && ((FVec*)(hero + ACTOR_LOCATION_OFF))->z < spot.z - 150.0f && Moved(hero, &spot) < 5000)
        SceneTestStay(hero, &spot);                          /* no floor before a trigger on the way has shown it: falling takes him out of the level */
    switch (step) {
    case 10:                                                 /* -Scene: go where it is, until its level is there */
        if (!TestReady()) return;
        if (SceneTimes(what->scene) || SceneTestHeld(what->scene)) { step = 0; return; }   /* the checkpoint itself led to it */
        if (ms < 4000 || (SceneCinematic(hero) && now - since < 120000)) return;
        if (SceneTimes(SCENE_WORLD_END) && now - g_sceneSeen.since < 15000) return;   /* just arrived in the last map, it has no floor further on yet */
        if (event || (!host && what->kind != SCENE_PULL && (what->at != 0x17287CEF || SceneTimes(SCENE_WORLD_END)))) {
            const BYTE* trigger = event && SceneOpKind(event) == 1 ? *(BYTE**)(event + EVENT_ORIGINATOR_OFF) : NULL;
            if (!hasPlace) spot = *(const FVec*)((Readable(trigger, ACTOR_LOCATION_OFF + 12) ? trigger : hero) + ACTOR_LOCATION_OFF);
            if (what->scene == 0x63D5AA36) spot.x -= 180.0f;   /* beside the well, not over it */
            put(&l, "[TEST] scene: picked "); put_hex(&l, what->at, 8); put(&l, " kind "); put_int(&l, what->kind);
            log_line(&l);
            step = 0;
            return;
        }
        if (!raised) { raised = 1; since = now; }            /* since = the way there began */
        if (what->at == 0x17287CEF && SceneTimes(SCENE_WORLD_END) == 0) {   /* no checkpoint leads there, only the scene before it: both go to that one */
            static const FVec end = { -11679.0f, -2419.0f, -765.0f };
            const SceneEntry* last = &kScenes[SceneIndex(SCENE_WORLD_END)];
            BYTE* op = SceneFind(last);
            SceneTestStay(hero, &end);
            if (host && op && now - since > 5000 && !SceneTestHeld(last->scene)) SceneTestRaise(hero, op, last->scene);
            if (now - since < 45000) return;
        }
        if (what->at == 0x17287CEF && !event && now - since < 120000) return;
        if (!host && what->kind == SCENE_PULL && now - since < 120000) return;   /* stays behind: it has to pull him there */
        if (hasPlace) SceneTestStay(hero, &spot);
        if (now - since > 10000 && !showed) {                  /* a trigger on the way would show its level */
            static int first = 0;
            const SceneInts outputs = { &first, 1, 1 };
            showed = 1;
            SceneBefore(hero, what->scene, &outputs);
        }
        if (now - since < 45000) return;
        put(&l, "[TEST] scene not loaded here "); put_hex(&l, what->at, 8);
        log_line(&l);
        step = -1;
        return;
    case 0:                                                  /* the host goes there */
        if (round == 1 && ms < 4000) return;
        home = *(FVec*)(hero + ACTOR_LOCATION_OFF);
        g_sceneSeen.shown = g_sceneSeen.hidden = raised = 0;
        cameras = g_sceneSeen.cameras;
        at = now;
        if (SceneTimes(what->scene) >= round) { step = 4; return; }
        if (host && event) {
            if (SceneOpKind(event) == 1) *(DWORD*)(event + EVENT_ENABLED_OFF) |= 1u;
            SceneTestStay(hero, &spot);
        }
        step = 1;
        return;
    case 1:
        if (what->kind == SCENE_PULL) { step = 4; return; }
        if (SceneTimes(what->scene) >= round) {              /* right, if the checkpoint is that close to it */
            if (host) SceneCheck("started at once: the others were near", other && Moved(other, &spot) < SCENE_NEAR + 100, &failures);
            step = 4;
            return;
        }
        if (!host) {
            SceneCheck("not started without me", SceneTimes(what->scene) < round, &failures);
            step = 3; since = 0;
            return;
        }
        if (picked == 1 && now - at < 2000) SceneTestStay(hero, &spot);   /* until there is a floor */
        if (!SceneTestHeld(what->scene)) {
            if (event && ObjName(*(void**)(event + UOBJECT_CLASS_OFF), l.s, 64) && StrEq(l.s, "OLSeqEvent_CSAActivated")) ScenePressUse(hero);
            if (now - at > 2500 && !raised && event) { raised = 1; SceneTestRaise(hero, event, what->scene); }
            if (now - at < 3000) return;
        }
        if (now - at < 2500) return;
        put(&l, "[TEST] scene: while held, special move "); put_int(&l, hero[OLPAWN_SPECIAL_OFF]);
        put(&l, " locomotion "); put_int(&l, hero[OLPAWN_LOCOMOTION_OFF]);
        log_line(&l);
        SceneCheck("held when reached", SceneTestHeld(what->scene) && SceneTimes(what->scene) < round, &failures);
        SceneCheck("the player is free", !SceneCinematic(hero) && hero[OLPAWN_LOCOMOTION_OFF] != LOCOMOTION_CINEMATIC, &failures);
        near = other && Moved(other, &spot) < SCENE_NEAR + 100;   /* the checkpoint is that close: it goes on by itself */
        walkedFrom = *(FVec*)(hero + ACTOR_LOCATION_OFF);
        HoldForward(hero, 1);
        since = now;
        step = 2;
        return;
    case 2:
        if (now - since < 600) return;                       /* further away the game streams the level out */
        HoldForward(hero, 0);
        if (Moved(hero, &walkedFrom) > 20) SceneCheck("can walk while waiting", 1, &failures);
        else if (picked == 1) log_write("[TEST] scene: did not walk while waiting, there may be a wall");
        else SceneCheck("can walk while waiting", 0, &failures);
        SceneTestStay(hero, &walkedFrom);
        step = 3;
        return;
    case 3:
        if (how == 'l' && SceneTimes(what->scene) >= round) { at = now; step = 4; return; }   /* the checkpoint is that close: nobody has to leave */
        if (host) {
            if (now - at < 7000) return;
            SceneCheck("still waiting, or the others were near", SceneTimes(what->scene) < round || near, &failures);
            if (early) {
                SceneCheck("the guest is far away", !near, &failures);
                AdminDo(COOP_ADMIN_START_SCENE, COOP_SLOT_ALL, 1);
            }
            if (how == 'l') {                                /* 50 m back the way he came: likely the levels stay */
                float far = (float)Moved(hero, &came), k = far > 100.0f ? 5000.0f / far : 0.0f;
                SceneCheck("held as the host leaves", SceneTestHeld(what->scene), &failures);
                spot.x += k ? (came.x - spot.x) * k : 5000.0f; spot.y += (came.y - spot.y) * k; spot.z += (came.z - spot.z) * k;
                SceneTestStay(hero, &spot);
            }
        } else {
            if (g_sceneAsked != what->scene) {
                if (now - at > 90000) { SceneCheck("a friend waits for me", 0, &failures); step = 7; }
                return;
            }
            if (early) { at = now; step = 4; return; }
            if (!since) since = now;
            if (now - since < 8000) return;                  /* after the host's check above */
            if (how == 'l') {
                if (other && Moved(other, &spot) < 4000 && now - since < 60000) return;
                SceneCheck("the host is far away", other && Moved(other, &spot) >= 4000, &failures);
            } else if (other) spot = *(const FVec*)(other + ACTOR_LOCATION_OFF);   /* where the host stands: there is a floor */
            SceneTestStay(hero, &spot);
            raised = 0;
        }
        at = now; step = 4;
        return;
    case 4:
        if (SceneTimes(what->scene) >= round) { at = now; step = 5; return; }
        if (how == 'l' && host && !SceneTestHeld(what->scene) && other && Moved(other, &walkedFrom) < SCENE_NEAR && now - at > 10000) {
            log_write("[TEST] scene: its level was gone, the host comes back");   /* let go: he has to, for the friend who holds it now */
            spot = walkedFrom; at = now; how = 0; raised = 1;
            SceneTestStay(hero, &spot);
        }
        if (host ? how == 'l' : !event && !early) SceneTestStay(hero, &spot);     /* until its level is there */
        if (event && !raised && now - at > 3000 && (what->kind == SCENE_PULL ? host : (what->kind == SCENE_OWN || how == 'l') && !host)) {
            raised = 1;
            SceneTestRaise(hero, event, what->scene);
        }
        if (now - at > 60000) { SceneCheck("started", 0, &failures); step = 7; }
        return;
    case 5:                                                  /* the catalogue's longest is 279 s; it may lead into another map */
        if (what->at == 0x17287CEF && WldAtMainMenu()) {     /* the end of the game: the credits, then the menu */
            SceneCheck("the other player was hidden", g_sceneSeen.hidden && !g_sceneSeen.shown, &failures);
            step = 7;
            return;
        }
        if ((g_scene.playing == what->scene || g_sceneSeen.on || now - g_sceneSeen.since < 4000 || pausing) && now - at < 300000) return;
        if (what->at == 0x81D1CDED && g_sceneSeen.cameras < cameras + 2 && now - at < 120000) return;   /* a bump, and the wave after a minute */
        if (how == 'p' && !host) SceneCheck("was paused, and goes on", !pausing, &failures);
        if (what->at != 0x7E2FB6EF) {                        /* only a jump from one locker to another */
            if (SceneNoCamera(what->scene) && what->at != 0x81D1CDED) { at = now; step = 6; return; }
            SceneCheck("took the camera", g_sceneSeen.cameras > cameras, &failures);
            SceneCheck("the other player was hidden", g_sceneSeen.hidden && !g_sceneSeen.shown, &failures);
        }
        SceneCheck("control is back", g_scene.playing != what->scene && !SceneCinematic(hero) && hero[OLPAWN_LOCOMOTION_OFF] != LOCOMOTION_CINEMATIC, &failures);
        at = now; step = 6;
        return;
    case 6: {
        if (g_sceneSeen.on && now - since < 300000) { at = now; return; }   /* it led into another one */
        int shown = SceneTestBodies(1) >= g_testPlayers - 1;
        if (now - at < 6000 || (!shown && now - at < 30000)) return;   /* the others may still be loading */
        SceneCheck("started once", SceneTimes(what->scene) == round, &failures);
        SceneCheck("the other player is shown again", shown, &failures);
        if (early) SceneCheck("arrived where the other is", other && SceneIsNear(hero, other), &failures);
        step = 7;
        return;
    }
    case 7: {
        const WldName* cps = WldCheckpoints();
        if (round == 2 || picked == 1 || failures || cp < 0 || !cps) { step = 9; return; }
        round = 2;
        before = hero;
        log_write("[TEST] scene: both load the checkpoint they began at");
        at = now; step = 8;
        WldLoadCheckpoint(hero, &cps[cp]);
        return;
    }
    case 8:                                                  /* a new hero, standing, with its friend, back where it began */
        if (hero == before || SceneCinematic(hero) || hero[ACTOR_PHYSICS_OFF] != PHYS_WALKING || !ActorListed(World(), other) || !event || SceneDone(what->scene) || Moved(hero, &home) > 500) {
            if (now - at > 60000) { SceneCheck("back at the checkpoint", 0, &failures); step = 9; }
            return;
        }
        if (now - at < 15000) return;
        spot = *(FVec*)(*(BYTE**)(event + EVENT_ORIGINATOR_OFF) + ACTOR_LOCATION_OFF);
        g_sceneAsked = 0;
        log_write("[TEST] scene: once more");
        step = 0;
        return;
    default:
        put(&l, failures ? "[TEST] scene failed, failures=" : "[TEST] scene passed, failures="); put_int(&l, failures);
        log_line(&l);
        step = -1;
    }
}

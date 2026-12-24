// Shared world state: doors, story flags, checkpoints and key items.
//
//   WldPoll      what changed here since the last call; send each to the other players
//   WldApply     a change received from another player
//   WldSnapshot  everything, for a player who joins late
//
// `g_wld` holds the state both players agreed on. A local difference from it is a change to
// report; a received change is written there first and then carried out, so it is never
// reported back. A door in a level that is not loaded yet, and everything the game rewinds
// when this player dies, is put right from it as soon as it can be.
//
// Needs reliable, ordered messages. When both players change one thing at the same moment,
// let the host decide: it applies what a client sent and sends the result to everybody.
//
// Included by dinput8proxy.c. Game thread only.
#ifndef OL_WORLD_H
#define OL_WORLD_H

enum { WLD_DOOR = 1, WLD_FLAG, WLD_CHECKPOINT, WLD_ITEM };
typedef struct {
    DWORD id;      /* door: hash of its guid; flag, checkpoint: place in the game's list; item: place in kWldItems */
    BYTE  kind;
    BYTE  value;   /* door: 0 closed .. 100 open; flag: 1 on, 0 off; checkpoint, item: 1 */
    BYTE  bits;    /* door: WLD_LOCKED, WLD_BROKEN, WLD_FORWARD */
} WldChange;
#define WLD_LOCKED   1
#define WLD_BROKEN   2
#define WLD_FORWARD  4                     /* which way it broke */

enum { WLD_REFUSED = 0, WLD_OK = 1, WLD_LATER = 2 };   /* LATER: nothing loaded yet, keep it and try again */

#define WLD_FLAGS       82                 /* OLGameStateList */
#define WLD_CHECKPOINTS 181                /* OLCheckpointList */
#define WLD_ITEMS       2
#define WLD_DOORS       256                /* the level files hold 204, their ids all differ */
#define WLD_MAX_CHANGES (1 + WLD_FLAGS + WLD_ITEMS + WLD_DOORS)   /* size of a full snapshot */

// Every key item in the level files. Batteries, bandages and documents stay with each player.
static const char* const kWldItems[WLD_ITEMS] = { "PrisonKey", "DOC_SC_Acetate-02" };

enum { WLD_CLEAN = 0, WLD_MOVE = 1, WLD_SET = 2 };     /* door still to be moved: with animation and sound, or at once */
typedef struct {
    DWORD id;
    BYTE* actor;                           /* only compared, never followed: may be long gone */
    int   poll;                            /* the last poll that saw it */
    BYTE  value, bits, todo;
} WldDoor;

static struct {
    int     ready;                         /* 0 = take the game's state as it is at the next poll */
    int     poll;
    DWORD   aliveSince;                    /* 0 = no living hero */
    int     resumed;
    BYTE*   hero;                          /* only compared: a new one means the level was loaded again */
    int     checkpoint;                    /* agreed; the game follows one step per poll */
    int     checkpointHere;                /* the game's own, last poll */
    BYTE    flagOn[WLD_FLAGS], flagTodo[WLD_FLAGS];
    BYTE    itemOwned[WLD_ITEMS], itemTodo[WLD_ITEMS];
    int     doorCount;
    WldDoor doors[WLD_DOORS];
} g_wld;

// ----- the game's side -----------------------------------------------------------------
typedef struct { int index, number; } WldName;                     /* FName */
typedef struct { WldName name; int autoActivate[2]; DWORD bits; } WldFlag;
typedef struct { BYTE* data; int num, max; } WldArray;
#define WLD_FLAG_ACTIVE          2u
#define WLD_GAME_VTBL_RVA        0x01C01A80   /* OLGame */
#define WLD_WORLDINFO_GAME_OFF   0x06C8
#define WLD_LEVEL_OFF            0x88         /* UWorld.PersistentLevel */
#define WLD_GAME_CHECKPOINT_OFF  0x04F0
#define WLD_FLAG_LIST_RVA        0x00E088B0   /* returns the array inside OLGameStateList */
#define WLD_FLAG_ON_RVA          0x00E08DF0
#define WLD_FLAG_OFF_RVA         0x00E08F60
#define WLD_CP_LIST_RVA          0x00E07A40   /* returns the OLCheckpointList */
#define WLD_CP_ARRAY_OFF         0x0248
#define WLD_CP_REACHED_VTBL      0x07B8
#define WLD_HERO_OLPC_OFF        0x6680
#define WLD_PC_INVENTORY_OFF     0x0C48
#define WLD_OWNED_OFF            0x68         /* OLInventoryManager.OwnedInventory, names */
#define WLD_ADD_UNIQUE_RVA       0x00029700
#define WLD_KEY_VTBL_RVA         0x01BD2800   /* OLGameplayItemPickup */
#define WLD_KEY_PICKED_UP_RVA    0x00F1FA20
#define WLD_DOC_VTBL_RVA         0x01BD2070   /* OLCollectiblePickup */
#define WLD_FIRE_PICKUP_RVA      0x00F1ED50   /* fires the level's pickup events */
#define WLD_PICKUP_MESH_OFF      0x0248
#define WLD_PICKUP_FLAGS_OFF     0x0258
#define WLD_PICKUP_USED          1u
#define WLD_PICKUP_NAME_OFF      0x02A0       /* same place in both classes */
#define WLD_DOOR_MAX_ANGLE_OFF   0x02D4
#define WLD_DOOR_FORWARD         0x80000000u
#define WLD_DOOR_SET_RATIO_RVA   0x00E106A0
#define WLD_DOOR_SET_BROKEN_RVA  0x00E10A50
#define WLD_DOOR_IS_BROKEN       2            /* DOOR_BREAK_OFF */
typedef WldArray* (*fn_WldFlagList)(void);
typedef BYTE* (*fn_WldCpList)(void);
typedef void  (*fn_WldSetFlag)(const WldName* name);
typedef void  (*fn_WldCpReached)(BYTE* game, WldName name);
typedef void  (*fn_WldAddUnique)(WldArray* names, const WldName* name);
typedef void  (*fn_WldPickup)(BYTE* pickup, BYTE* hero);
typedef void  (*fn_WldDoorRatio)(BYTE* door, float ratio);
typedef void  (*fn_WldDoorBroken)(BYTE* door, int forward);

static BYTE* WldGame(void)
{
    CoopTArray actors;
    const BYTE* world = World();
    if (!Readable(world, WLD_LEVEL_OFF + 8)) return NULL;
    const BYTE* level = *(BYTE* const*)(world + WLD_LEVEL_OFF);
    if (!Readable(level, ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) return NULL;
    if (!ReadArray(level + ULEVEL_ACTORS_OFF, 100000, &actors)) return NULL;
    const BYTE* info = (const BYTE*)actors.Data[0];
    if (!Readable(info, WLD_WORLDINFO_GAME_OFF + 8)) return NULL;
    BYTE* game = *(BYTE* const*)(info + WLD_WORLDINFO_GAME_OFF);
    return Readable(game, WLD_GAME_CHECKPOINT_OFF + 8) && *(BYTE**)game == g_moduleBase + WLD_GAME_VTBL_RVA ? game : NULL;
}

static WldFlag* WldFlags(void)
{
    const WldArray* a = ((fn_WldFlagList)(g_moduleBase + WLD_FLAG_LIST_RVA))();
    return a && a->num == WLD_FLAGS && Readable(a->data, WLD_FLAGS * sizeof(WldFlag)) ? (WldFlag*)a->data : NULL;
}

static const WldName* WldCheckpoints(void)
{
    const BYTE* list = ((fn_WldCpList)(g_moduleBase + WLD_CP_LIST_RVA))();
    if (!Readable(list, WLD_CP_ARRAY_OFF + sizeof(WldArray))) return NULL;
    const WldArray* a = (const WldArray*)(list + WLD_CP_ARRAY_OFF);
    return a->num == WLD_CHECKPOINTS && Readable(a->data, WLD_CHECKPOINTS * sizeof(WldName)) ? (const WldName*)a->data : NULL;
}

static int WldCheckpointHere(const BYTE* game, const WldName* list)
{
    const WldName* now = (const WldName*)(game + WLD_GAME_CHECKPOINT_OFF);
    for (int i = 0; i < WLD_CHECKPOINTS; i++)
        if (list[i].index == now->index && list[i].number == now->number) return i;
    return -1;
}

static int WldItemOf(const WldName* name)
{
    char text[32];
    if (name->number || !NameByIndex(name->index, text, sizeof(text))) return -1;
    for (int i = 0; i < WLD_ITEMS; i++) if (StrEq(text, kWldItems[i])) return i;
    return -1;
}

static WldArray* WldInventory(const BYTE* hero)
{
    if (!Readable(hero, WLD_HERO_OLPC_OFF + 8)) return NULL;
    const BYTE* pc = *(BYTE* const*)(hero + WLD_HERO_OLPC_OFF);
    if (!Readable(pc, WLD_PC_INVENTORY_OFF + 8)) return NULL;
    BYTE* inv = *(BYTE* const*)(pc + WLD_PC_INVENTORY_OFF);
    return Readable(inv, WLD_OWNED_OFF + sizeof(WldArray)) ? (WldArray*)(inv + WLD_OWNED_OFF) : NULL;
}

static int WldOwns(const WldArray* inv, int item)
{
    if (inv->num <= 0 || inv->num > 1000 || !Readable(inv->data, (uintptr_t)inv->num * sizeof(WldName))) return 0;
    for (int i = 0; i < inv->num; i++) if (WldItemOf((const WldName*)inv->data + i) == item) return 1;
    return 0;
}

// The loaded pickup of a key item, NULL if its level is not here.
static BYTE* WldFindPickup(int item)
{
    CoopTArray levels, actors;
    if (!ReadArray(World() + UWORLD_LEVELS_OFF, 4096, &levels)) return NULL;
    for (int li = 0; li < levels.Num; li++) {
        const BYTE* level = (const BYTE*)levels.Data[li];
        if (!Readable(level, ULEVEL_ACTORS_OFF + sizeof(CoopTArray))) continue;
        if (!ReadArray(level + ULEVEL_ACTORS_OFF, 100000, &actors)) continue;
        for (int ai = 0; ai < actors.Num; ai++) {
            BYTE* a = (BYTE*)actors.Data[ai];
            if (!a || !Readable(a, WLD_PICKUP_NAME_OFF + 8)) continue;
            const BYTE* table = *(BYTE**)a;
            if (table != g_moduleBase + WLD_KEY_VTBL_RVA && table != g_moduleBase + WLD_DOC_VTBL_RVA) continue;
            if (WldItemOf((const WldName*)(a + WLD_PICKUP_NAME_OFF)) == item) return a;
        }
    }
    return NULL;
}

// Gives the item to the local hero, never to a puppet: these functions use the hero's controller.
static int WldGiveItem(BYTE* hero, WldArray* inv, int item)
{
    BYTE* pickup = WldFindPickup(item);
    if (!pickup) return 0;                                   /* used only in the level it lies in: wait for that */
    DWORD* bits = (DWORD*)(pickup + WLD_PICKUP_FLAGS_OFF);
    if (!(*bits & WLD_PICKUP_USED)) {
        if (*(BYTE**)pickup == g_moduleBase + WLD_KEY_VTBL_RVA) {
            ((fn_WldPickup)(g_moduleBase + WLD_KEY_PICKED_UP_RVA))(pickup, hero);
        } else {
            *bits |= WLD_PICKUP_USED;
            ((fn_WldPickup)(g_moduleBase + WLD_FIRE_PICKUP_RVA))(pickup, hero);
        }
        BYTE* mesh = *(BYTE**)(pickup + WLD_PICKUP_MESH_OFF);
        if (Readable(mesh, 8)) (*(fn_SetHidden*)(*(BYTE**)mesh + SET_HIDDEN_VTBL))(mesh, 1);
    }
    ((fn_WldAddUnique)(g_moduleBase + WLD_ADD_UNIQUE_RVA))(inv, (const WldName*)(pickup + WLD_PICKUP_NAME_OFF));
    return 1;
}

static DWORD WldDoorId(const BYTE* door)                     /* 0 = the level file gave it no guid */
{
    const BYTE* guid = door + DOOR_GUID_OFF;
    DWORD h = 2166136261u, any = 0;
    for (int i = 0; i < 16; i++) { any |= guid[i]; h = (h ^ guid[i]) * 16777619u; }
    return any ? h : 0;
}

// Where the door is, or is heading.
static void WldReadDoor(const BYTE* door, BYTE* value, BYTE* bits)
{
    DWORD f = *(const DWORD*)(door + DOOR_FLAGS_OFF);
    int moving = door[DOOR_STATE_OFF] == 1 || door[DOOR_STATE_OFF] == 2;
    float r = *(const float*)(door + (moving ? DOOR_TARGET_OFF : DOOR_RATIO_OFF));
    *value = !(r > 0.0f) ? 0 : r >= 1.0f ? 100 : (BYTE)(int)(r * 100.0f + 0.5f);   /* !(>) also catches NaN */
    *bits = f & DOOR_LOCKED ? WLD_LOCKED : 0;
    if (door[DOOR_BREAK_OFF] == WLD_DOOR_IS_BROKEN) *bits |= WLD_BROKEN | (f & WLD_DOOR_FORWARD ? WLD_FORWARD : 0);
}

static int WldFar(int a, int b, int by) { return a - b >= by || b - a >= by; }

static void WldMoveDoor(BYTE* door, WldDoor* d)
{
    BYTE value, bits;
    WldReadDoor(door, &value, &bits);
    if (d->todo == WLD_SET && (WldFar(value, d->value, 2) || bits != d->bits)) LogDoor("[WORLD] door to put right:", door);
    if (bits & WLD_BROKEN) { d->todo = WLD_CLEAN; return; }  /* the game cannot repair a door */
    if (d->bits & WLD_BROKEN) {
        ((fn_WldDoorBroken)(g_moduleBase + WLD_DOOR_SET_BROKEN_RVA))(door, (d->bits & WLD_FORWARD) != 0);
        d->todo = WLD_CLEAN;
        return;
    }
    if ((bits ^ d->bits) & WLD_LOCKED)
        ((fn_DoorCall)(g_moduleBase + (d->bits & WLD_LOCKED ? LOCK_DOOR_RVA : UNLOCK_DOOR_RVA)))(door);
    if (WldFar(value, d->value, 2)) {
        float maxAngle = *(const float*)(door + WLD_DOOR_MAX_ANGLE_OFF);
        int partly = d->value < 100;
        if (d->todo == WLD_MOVE && !d->value)
            ((fn_StartClosing)(g_moduleBase + START_CLOSING_RVA))(door, NULL, 0.0f, 0);
        else if (d->todo == WLD_MOVE && d->value > value && (!partly || (maxAngle > 1.0f && maxAngle < 360.0f)))
            ((fn_StartOpening)(g_moduleBase + START_OPENING_RVA))(door, NULL, 0.0f, partly ? maxAngle * d->value / 100.0f : 0.0f, 0);
        else                                                 /* also a door pulled partly shut: it jumps there */
            ((fn_WldDoorRatio)(g_moduleBase + WLD_DOOR_SET_RATIO_RVA))(door, d->value / 100.0f);
        WldReadDoor(door, &value, &bits);
        if (WldFar(value, d->value, 2)) return;              /* refused, e.g. the hero is using it: next poll again */
    }
    d->todo = WLD_CLEAN;
}

// ----- the shared state ------------------------------------------------------------------
static WldDoor* WldDoorEntry(DWORD id, int* isNew)
{
    *isNew = 0;
    for (int i = 0; i < g_wld.doorCount; i++) if (g_wld.doors[i].id == id) return &g_wld.doors[i];
    if (g_wld.doorCount == WLD_DOORS) return NULL;
    WldDoor* d = &g_wld.doors[g_wld.doorCount++];
    d->id = id; d->actor = NULL; d->poll = 0;
    d->value = d->bits = d->todo = 0;
    *isNew = 1;
    return d;
}

// Forgets everything agreed and starts again from the game as it is: a new game, or both
// players going back to a checkpoint together.
static void WldForget(void) { g_wld.ready = 0; g_wld.doorCount = 0; }

static void WldEmit(WldChange* out, int* n, BYTE kind, DWORD id, BYTE value, BYTE bits)
{
    WldChange c = { id, kind, value, bits };
    out[(*n)++] = c;
}

// Carries out what is still to do, and stores up to `cap` local changes in `out`. Returns how
// many; what does not fit comes with the next call. Call it a few times per second.
static int WldPoll(WldChange* out, int cap)
{
    int n = 0;
    DWORD now = GetTickCount() | 1;
    BYTE* hero = Hero();
    BYTE* game = WldGame();
    if (!hero || !game || *(const int*)(hero + PAWN_HEALTH_OFF) <= 0) { g_wld.aliveSince = 0; g_wld.resumed = 0; return 0; }
    if (!g_wld.aliveSince || hero != g_wld.hero) { g_wld.aliveSince = now; g_wld.resumed = 0; g_wld.hero = hero; }
    if (now - g_wld.aliveSince < 1000 || WorldIsBusy(World())) return 0;   /* the game restores its own state first */
    WldFlag* flags = WldFlags();
    const WldName* cps = WldCheckpoints();
    WldArray* inv = WldInventory(hero);
    int cp = cps ? WldCheckpointHere(game, cps) : -1;
    if (!flags || !inv || cp < 0) {
        static char last[LINE_MAX];
        Line l;
        l.n = 0;
        put(&l, "[WORLD] not ready: flags=");  put_int(&l, flags != NULL);
        put(&l, " checkpoints="); put_int(&l, cps != NULL);
        put(&l, " inventory=");   put_int(&l, inv != NULL);
        put(&l, " checkpoint=");  put_int(&l, cp);
        log_changed(&l, last);
        return 0;
    }

    if (g_wld.ready && !g_wld.resumed && (cp < g_wld.checkpointHere || cp > g_wld.checkpoint)) {
        log_write("[WORLD] another checkpoint was loaded; starting from its state");
        WldForget();
    }
    if (!g_wld.ready) {
        g_wld.checkpoint = cp;
        for (int i = 0; i < WLD_FLAGS; i++) { g_wld.flagOn[i] = (flags[i].bits & WLD_FLAG_ACTIVE) != 0; g_wld.flagTodo[i] = 0; }
        for (int i = 0; i < WLD_ITEMS; i++) { g_wld.itemOwned[i] = (BYTE)WldOwns(inv, i); g_wld.itemTodo[i] = 0; }
        g_wld.ready = 1;
    } else if (!g_wld.resumed) {                             /* back from death or a level load: undo the rewind */
        int undone = 0;
        Line l;
        for (int i = 0; i < WLD_FLAGS; i++) { g_wld.flagTodo[i] = 1; undone += g_wld.flagOn[i] != ((flags[i].bits & WLD_FLAG_ACTIVE) != 0); }
        l.n = 0;
        put(&l, "[WORLD] back from a death or a level load; story flags to put right: "); put_int(&l, undone);
        log_line(&l);
        for (int i = 0; i < WLD_ITEMS; i++) g_wld.itemTodo[i] = g_wld.itemOwned[i];
        for (int i = 0; i < g_wld.doorCount; i++) g_wld.doors[i].todo = WLD_SET;
    }
    g_wld.resumed = 1;
    g_wld.poll++;

    /* Checkpoints: a skipped one makes the game kill the player, so exactly one step at a time. */
    if (cp < g_wld.checkpoint) {
        (*(fn_WldCpReached*)(*(BYTE**)game + WLD_CP_REACHED_VTBL))(game, cps[cp + 1]);
        cp = WldCheckpointHere(game, cps);
    } else if (cp > g_wld.checkpoint && n < cap) {
        g_wld.checkpoint++;
        WldEmit(out, &n, WLD_CHECKPOINT, (DWORD)g_wld.checkpoint, 1, 0);
    }
    g_wld.checkpointHere = cp;

    for (int i = 0; i < WLD_FLAGS; i++) {
        BYTE on = (flags[i].bits & WLD_FLAG_ACTIVE) != 0;
        if (on != g_wld.flagOn[i]) {
            if (g_wld.flagTodo[i]) {
                WldName name = flags[i].name;
                ((fn_WldSetFlag)(g_moduleBase + (on ? WLD_FLAG_OFF_RVA : WLD_FLAG_ON_RVA)))(&name);
            } else if (n < cap) {
                g_wld.flagOn[i] = on;
                WldEmit(out, &n, WLD_FLAG, (DWORD)i, on, 0);
            }
        }
        g_wld.flagTodo[i] = 0;
    }

    for (int i = 0; i < WLD_ITEMS; i++) {                    /* a used-up key is not reported as lost */
        int owns = WldOwns(inv, i);
        if (g_wld.itemTodo[i]) {
            if (owns || WldGiveItem(hero, inv, i)) g_wld.itemTodo[i] = 0;
        } else if (owns && !g_wld.itemOwned[i] && n < cap) {
            g_wld.itemOwned[i] = 1;
            WldEmit(out, &n, WLD_ITEM, (DWORD)i, 1, 0);
        }
    }

    BYTE* doors[MAX_DOORS];
    int count = FindDoors(World(), doors, MAX_DOORS);
    for (int i = 0; i < count; i++) {
        BYTE value, bits, state = doors[i][DOOR_STATE_OFF];
        DWORD id = WldDoorId(doors[i]);
        int isNew;
        WldDoor* d = id ? WldDoorEntry(id, &isNew) : NULL;
        if (!d || d->poll == g_wld.poll) continue;           /* no id, table full, or a second door with this id */
        WldReadDoor(doors[i], &value, &bits);
        if (isNew) { d->value = value; d->bits = bits; }
        else if (d->actor != doors[i] || d->poll != g_wld.poll - 1) d->todo = WLD_SET;   /* its level was just loaded */
        d->actor = doors[i];
        d->poll = g_wld.poll;
        if (d->todo) {
            if (state < 3) WldMoveDoor(doors[i], d);         /* 3 and up: in someone's hands or a cutscene */
            continue;
        }
        if (d->bits & WLD_BROKEN || state > 3) continue;
        if (bits & WLD_BROKEN) value = 0;
        if ((bits != d->bits || WldFar(value, d->value, state == 3 ? 10 : 2)) && n < cap) {
            d->value = value; d->bits = bits;
            WldEmit(out, &n, WLD_DOOR, id, value, bits);
        }
    }
    return n;
}

// A change from another player. It takes effect during the next polls, repeats do nothing.
static int WldApply(const WldChange* c)
{
    if (!g_wld.ready) return WLD_LATER;
    switch (c->kind) {
    case WLD_DOOR: {
        int isNew;
        if (!c->id || c->value > 100 || c->bits > 7) return WLD_REFUSED;
        WldDoor* d = WldDoorEntry(c->id, &isNew);
        if (!d) return WLD_REFUSED;
        if (d->bits & WLD_BROKEN) return WLD_OK;
        if (isNew || d->value != c->value || d->bits != c->bits) d->todo = isNew ? WLD_SET : WLD_MOVE;
        d->value = c->value; d->bits = c->bits;
        return WLD_OK;
    }
    case WLD_FLAG:
        if (c->id >= WLD_FLAGS || c->value > 1) return WLD_REFUSED;
        if (g_wld.flagOn[c->id] != c->value) g_wld.flagTodo[c->id] = 1;
        g_wld.flagOn[c->id] = c->value;
        return WLD_OK;
    case WLD_CHECKPOINT:
        /* Further ahead than the next one: this player has to load that checkpoint instead. */
        if (c->id >= WLD_CHECKPOINTS || (int)c->id > g_wld.checkpoint + 1) return WLD_REFUSED;
        if ((int)c->id > g_wld.checkpoint) g_wld.checkpoint = (int)c->id;
        return WLD_OK;
    case WLD_ITEM:
        if (c->id >= WLD_ITEMS) return WLD_REFUSED;
        if (!g_wld.itemOwned[c->id]) g_wld.itemOwned[c->id] = g_wld.itemTodo[c->id] = 1;
        return WLD_OK;
    }
    return WLD_REFUSED;
}

// The agreed state as a list of changes: apply them in order. The checkpoint comes first; if
// the joining player's game refuses it, load that checkpoint and apply the list again.
static int WldSnapshot(WldChange* out, int cap)
{
    int n = 0;
    if (!g_wld.ready || cap < WLD_MAX_CHANGES) return 0;
    WldEmit(out, &n, WLD_CHECKPOINT, (DWORD)g_wld.checkpoint, 1, 0);
    for (int i = 0; i < WLD_FLAGS; i++) WldEmit(out, &n, WLD_FLAG, (DWORD)i, g_wld.flagOn[i], 0);
    for (int i = 0; i < WLD_ITEMS; i++) if (g_wld.itemOwned[i]) WldEmit(out, &n, WLD_ITEM, (DWORD)i, 1, 0);
    for (int i = 0; i < g_wld.doorCount; i++)
        WldEmit(out, &n, WLD_DOOR, g_wld.doors[i].id, g_wld.doors[i].value, g_wld.doors[i].bits);
    return n;
}

// ================= Test `world` (one copy) ===============================================
// "Game" steps call the function the game itself uses, behind the back of the shared state:
// each must be reported exactly once. "Applied" steps go through WldApply: each must take
// effect and not be reported. Run it at Crash_Persistent#CP_Crash_ToLynn, which has two
// doors and the only key.
static struct { int step, failed; DWORD at; BYTE* door[2]; DWORD id[2]; BYTE bits; int reports[5][2]; } g_wt;

static void WldCheck(const char* what, int ok)
{
    Line l;
    l.n = 0;
    put(&l, ok ? "[TEST] ok: " : "[TEST ERROR] "); put(&l, what);
    log_line(&l);
    if (!ok) g_wt.failed++;
}

static void WldTestApply(const char* what, BYTE kind, DWORD id, BYTE value, BYTE bits, int expect)
{
    WldChange c = { id, kind, value, bits };
    if (WldApply(&c) != expect) WldCheck(what, 0);
}

static int WldDoorIs(int k, int value, int bits)
{
    BYTE v, b;
    if (!ActorListed(World(), g_wt.door[k])) return 0;
    WldReadDoor(g_wt.door[k], &v, &b);
    return !WldFar(v, value, 2) && b == bits && !g_wt.door[k][DOOR_STATE_OFF];
}

#define WT_FLAG_A 72                       /* two flags no script in this level uses */
#define WT_FLAG_B 71
static void WldTest(BYTE* hero)
{
    static WldChange list[WLD_MAX_CHANGES];
    static DWORD polled = 0;
    static int cp = 0, died = 0;
    DWORD now = GetTickCount();
    if (g_wt.step < 0 || now - polled < 200) return;
    if (!polled) log_write("[TEST] world test started");
    polled = now;

    int n = WldPoll(list, 16);
    for (int i = 0; i < n; i++) {
        const WldChange* c = &list[i];
        Line l;
        l.n = 0;
        put(&l, "[WORLD] changed here: kind="); put_int(&l, c->kind);
        put(&l, " id=");    put_hex(&l, c->id, 8);
        put(&l, " value="); put_int(&l, c->value);
        put(&l, " bits=");  put_int(&l, c->bits);
        log_line(&l);
        int which = c->kind == WLD_DOOR ? (c->id == g_wt.id[0] ? 0 : c->id == g_wt.id[1] ? 1 : -1)
                  : c->kind == WLD_FLAG ? (c->id == WT_FLAG_A ? 0 : c->id == WT_FLAG_B ? 1 : -1) : 0;
        if (which >= 0) g_wt.reports[c->kind][which]++;
    }
    if (*(const int*)(hero + PAWN_HEALTH_OFF) <= 0 && !died) { died = 1; log_write("[TEST] the hero died"); }
    if (!g_wld.ready || (g_wt.step && now < g_wt.at)) return;

    BYTE* game = WldGame();
    WldFlag* flags = WldFlags();
    const WldName* cps = WldCheckpoints();
    WldArray* inv = WldInventory(hero);
    if (!game || !flags || !cps || !inv) return;
    int here = WldCheckpointHere(game, cps);
#define WT_ON(f)      ((flags[f].bits & WLD_FLAG_ACTIVE) != 0)
#define WT_REPORTS(k) (g_wt.reports[k][0] + g_wt.reports[k][1])
    g_wt.at = now + 3000;
    switch (g_wt.step++) {
    case 0: {
        BYTE* doors[MAX_DOORS];
        int count = FindDoors(World(), doors, MAX_DOORS), k = 0;
        for (int i = 0; i < count; i++) {
            LogDoor("[DOOR]", doors[i]);
            if (k < 2 && !doors[i][DOOR_STATE_OFF] && doors[i][DOOR_BREAK_OFF] != 2) { g_wt.door[k] = doors[i]; g_wt.id[k++] = WldDoorId(doors[i]); }
        }
        cp = here;
        if (k) { BYTE v; WldReadDoor(g_wt.door[0], &v, &g_wt.bits); }
        WldCheck("two doors, a key, its place in the lists", k == 2 && WldFindPickup(0) && cp >= 0 && !WT_ON(WT_FLAG_A) && !WT_ON(WT_FLAG_B) && !WldOwns(inv, 0));
        if (g_wt.failed) { g_wt.step = -1; return; }
        /* the game changes things */
        WldName a = flags[WT_FLAG_A].name;
        ((fn_StartOpening)(g_moduleBase + START_OPENING_RVA))(g_wt.door[0], NULL, 0.0f, 0.0f, 0);
        ((fn_WldSetFlag)(g_moduleBase + WLD_FLAG_ON_RVA))(&a);
        ((fn_WldPickup)(g_moduleBase + WLD_KEY_PICKED_UP_RVA))(WldFindPickup(0), hero);
        return;
    }
    case 1:
        WldCheck("game opened a door, reported once",        WldDoorIs(0, 100, g_wt.bits) && g_wt.reports[WLD_DOOR][0] == 1);
        WldCheck("game set a flag, reported once",           WT_ON(WT_FLAG_A) && g_wt.reports[WLD_FLAG][0] == 1);
        WldCheck("game picked up the key, reported once",    WldOwns(inv, 0) && WT_REPORTS(WLD_ITEM) == 1);
        memset(g_wt.reports, 0, sizeof(g_wt.reports));
        /* lose the key again, so that it can be applied */
        *(DWORD*)(WldFindPickup(0) + WLD_PICKUP_FLAGS_OFF) &= ~WLD_PICKUP_USED;
        inv->num = 0; g_wld.itemOwned[0] = 0;
        WldTestApply("apply close", WLD_DOOR, g_wt.id[0], 0, 0, WLD_OK);
        WldTestApply("apply break", WLD_DOOR, g_wt.id[1], 0, WLD_BROKEN | WLD_FORWARD, WLD_OK);
        WldTestApply("apply flag off", WLD_FLAG, WT_FLAG_A, 0, 0, WLD_OK);
        WldTestApply("apply flag on", WLD_FLAG, WT_FLAG_B, 1, 0, WLD_OK);
        WldTestApply("apply key", WLD_ITEM, 0, 1, 0, WLD_OK);
        return;
    case 2:
    case 3:
        WldCheck("applied door closed",     WldDoorIs(0, 0, 0));
        WldCheck("applied door broken",     ActorListed(World(), g_wt.door[1]) && g_wt.door[1][DOOR_BREAK_OFF] == WLD_DOOR_IS_BROKEN);
        WldCheck("applied flags",           !WT_ON(WT_FLAG_A) && WT_ON(WT_FLAG_B));
        WldCheck("applied key",             WldOwns(inv, 0) && inv->num == 1);
        WldCheck("none of it reported back", !WT_REPORTS(WLD_DOOR) && !WT_REPORTS(WLD_FLAG) && !WT_REPORTS(WLD_CHECKPOINT) && !WT_REPORTS(WLD_ITEM));
        if (g_wt.step == 3) {                                /* everything again, twice, and nonsense */
            n = WldSnapshot(list, WLD_MAX_CHANGES);
            Line l;
            l.n = 0;
            put(&l, "[TEST] snapshot entries="); put_int(&l, n); put(&l, " doors="); put_int(&l, g_wld.doorCount);
            log_line(&l);
            for (int r = 0; r < 2; r++) for (int i = 0; i < n; i++) if (WldApply(&list[i]) != WLD_OK) WldCheck("snapshot entry refused", 0);
            WldTestApply("skipped checkpoint", WLD_CHECKPOINT, (DWORD)cp + 2, 1, 0, WLD_REFUSED);
            WldTestApply("old checkpoint", WLD_CHECKPOINT, 0, 1, 0, WLD_OK);
            WldTestApply("checkpoint range", WLD_CHECKPOINT, WLD_CHECKPOINTS, 1, 0, WLD_REFUSED);
            WldTestApply("flag range", WLD_FLAG, WLD_FLAGS, 1, 0, WLD_REFUSED);
            WldTestApply("item range", WLD_ITEM, WLD_ITEMS, 1, 0, WLD_REFUSED);
            WldTestApply("door range", WLD_DOOR, g_wt.id[0], 101, 0, WLD_REFUSED);
            WldTestApply("door without id", WLD_DOOR, 0, 0, 0, WLD_REFUSED);
            WldTestApply("unknown kind", 9, 0, 0, 0, WLD_REFUSED);
        } else {
            WldTestApply("apply half open and locked", WLD_DOOR, g_wt.id[0], 40, WLD_LOCKED, WLD_OK);
        }
        return;
    case 4:
        WldCheck("applied half open and locked, not reported", WldDoorIs(0, 40, WLD_LOCKED) && !WT_REPORTS(WLD_DOOR));
        log_write("[TEST] skipping a checkpoint behind the mod's back: the game kills the player");
        (*(fn_WldCpReached*)(*(BYTE**)game + WLD_CP_REACHED_VTBL))(game, cps[cp + 3]);
        g_wt.at = now + 1500;
        return;
    case 5:
        if (!died || !g_wld.resumed) { g_wt.step--; g_wt.at = now + 500; return; }
        g_wt.at = now + 3000;
        return;
    case 6: {
        BYTE* doors[MAX_DOORS];                              /* new actors if the levels were loaded again */
        int count = FindDoors(World(), doors, MAX_DOORS);
        for (int k = 0; k < 2; k++) for (int i = 0; i < count; i++) if (WldDoorId(doors[i]) == g_wt.id[k]) {
            Line l;
            l.n = 0;
            put(&l, "[TEST] after death the door is "); put(&l, doors[i] == g_wt.door[k] ? "the same actor" : "a new actor");
            log_line(&l);
            g_wt.door[k] = doors[i];
            LogDoor("[DOOR]", doors[i]);
        }
        WldCheck("after death: checkpoint kept", here == cp);
        WldCheck("after death: doors as agreed", WldDoorIs(0, 40, WLD_LOCKED) && g_wt.door[1][DOOR_BREAK_OFF] == WLD_DOOR_IS_BROKEN);
        WldCheck("after death: flags and key as agreed", WT_ON(WT_FLAG_B) && !WT_ON(WT_FLAG_A) && WldOwns(inv, 0));
        WldCheck("after death: nothing reported", !WT_REPORTS(WLD_DOOR) && !WT_REPORTS(WLD_FLAG) && !WT_REPORTS(WLD_CHECKPOINT) && !WT_REPORTS(WLD_ITEM));
        /* last, because the next checkpoints unload these doors */
        (*(fn_WldCpReached*)(*(BYTE**)game + WLD_CP_REACHED_VTBL))(game, cps[cp + 1]);
        return;
    }
    case 7:
        WldCheck("game reached a checkpoint, reported once", here == cp + 1 && WT_REPORTS(WLD_CHECKPOINT) == 1);
        for (int k = 0; k < 2; k++) WldTestApply("apply checkpoint", WLD_CHECKPOINT, (DWORD)cp + 2, 1, 0, WLD_OK);
        return;
    default:
        WldCheck("applied checkpoint, not reported", here == cp + 2 && WT_REPORTS(WLD_CHECKPOINT) == 1);
        WldCheck("the hero is still alive", *(const int*)(hero + PAWN_HEALTH_OFF) > 0);
        if (!g_wt.failed) log_write("[TEST] world passed");
        g_wt.step = -1;
    }
}
#endif

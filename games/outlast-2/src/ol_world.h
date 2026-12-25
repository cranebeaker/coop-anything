// Shared world state: doors, story flags, checkpoints and key items.
//
//   WldTick       every frame: sends what changed here, makes the received changes
//   WldGameApply  a change received from another player (CoopGameCalls.apply)
//
// `g_wld` holds the state both players agreed on. A local difference from it is a change to
// report; a received change is written there first and then carried out, so it is never
// reported back. A door in a level that is not loaded yet, and everything the game rewinds
// when this player dies, is put right from it as soon as it can be.
//
// The host also announces its whole state once, so that the relay can bring a late joiner up
// to date. Meanings of id, value and flags: coop_protocol.h.
//
// Included by dinput8proxy.c. Game thread only.
#ifndef OL_WORLD_H
#define OL_WORLD_H

enum { WLD_REFUSED = 0, WLD_OK = 1, WLD_LATER = 2 };   /* LATER: no game loaded yet, ask again */

#define WLD_FLAGS       82                 /* OLGameStateList */
#define WLD_CHECKPOINTS 181                /* OLCheckpointList */
#define WLD_ITEMS       2
#define WLD_DOORS       256                /* the level files hold 204, their ids all differ */
#define WLD_POLL_MS     200
#define WLD_BEHIND_MS   1500               /* a friend is ahead for so long before this copy follows */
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
    DWORD   behind;                        /* since when checkpointHere is before it, 0 = it is not */
    int     checkpoint;                    /* agreed, -1 = not told yet; the game follows one step per poll */
    int     load;                          /* not 0: load that checkpoint, unless one step gets there; counts the tries */
    int     joined;                        /* client: has been told the host's checkpoint */
    unsigned int session;                  /* the co-op session all this belongs to, CoopGame.sessions */
    int     played;                        /* has been in a level in this session */
    int     home;                          /* client: at the main menu by choice, or no load worked: leave it there */
    int     menuWait;                      /* client: polls to go before the menu means that a load failed */
    int     told;                          /* host: the others know which checkpoint it (re)started from */
    int     checkpointHere;                /* the game's own, last poll */
    int     orders;                        /* how often the host has sent everybody to a checkpoint, 1 to 255 */
    int     ordered;                       /* host: that is still to be announced */
    int     again;                         /* client: load the checkpoint even when already at it */
    int     heard;                         /* client: has been told a checkpoint in this session */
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
#define WLD_CP_FIND_RVA          0x00F8AB90   /* OLCheckpoint by name */
#define WLD_CP_CHAPTER_OFF       0x0378       /* OLCheckpoint.PersistentLevelName */
#define WLD_HERO_OLPC_OFF        0x6680
#define WLD_PC_INVENTORY_OFF     0x0C48
#define WLD_OBJ_OUTER_OFF        0x0048       /* UObject.Outer; of the world: its package, named after the map */
#define WLD_PC_TRAVEL_OFF        0x0C78       /* bTravellingToCheckpoint: cleared by the game's "Travel complete" */
#define WLD_PC_TRAVELLING        0x80000000u
#define WLD_PC_HUD_OFF           0x0C40
#define WLD_MENU_OPEN_RVA        0x00F4D410   /* asks OLHUD.IsMainMenuOpen */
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
typedef int   (*fn_WldMenuOpen)(BYTE* hud);
typedef void  (*fn_WldSetFlag)(const WldName* name);
typedef void  (*fn_WldCpReached)(BYTE* game, WldName name);
typedef BYTE* (*fn_WldFindCp)(WldName name);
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

// 1 = at the main menu: the game's own test (what OLUtils.IsInMainMenu calls), and no game loaded, because the
// menu may still be on screen when a level is already there. The test asks the HUD's script, so call it on
// the game thread only. 0 also while loading and during the pictures before the menu.
static int WldAtMainMenu(void)
{
    const BYTE* game = WldGame();
    const BYTE* hero = Hero();                               /* there is one behind the menu too */
    if (!game || ((const WldName*)(game + WLD_GAME_CHECKPOINT_OFF))->index || !Readable(hero, WLD_HERO_OLPC_OFF + 8)) return 0;
    const BYTE* pc = *(BYTE* const*)(hero + WLD_HERO_OLPC_OFF);
    if (!Readable(pc, WLD_PC_HUD_OFF + 8)) return 0;
    BYTE* hud = *(BYTE* const*)(pc + WLD_PC_HUD_OFF);
    return Readable(hud, 8) && ((fn_WldMenuOpen)(g_moduleBase + WLD_MENU_OPEN_RVA))(hud) != 0;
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

// The chapter (persistent level) a checkpoint is in; {0} if the game does not know it.
static WldName WldChapter(WldName checkpoint)
{
    WldName none = { 0, 0 };
    const BYTE* cp = ((fn_WldFindCp)(g_moduleBase + WLD_CP_FIND_RVA))(checkpoint);
    return Readable(cp, WLD_CP_CHAPTER_OFF + 8) ? *(const WldName*)(cp + WLD_CP_CHAPTER_OFF) : none;
}

static void WldCommand(BYTE* pc, const Line* text)
{
    WORD wide[LINE_MAX];
    for (int i = 0; i < text->n; i++) wide[i] = (BYTE)text->s[i];
    wide[text->n] = 0;
    FStr cmd = { wide, text->n + 1, text->n + 1 }, result = { NULL, 0, 0 };
    (*(fn_ConsoleCommand*)(*(BYTE**)pc + CONSOLE_COMMAND_VTBL))(pc, &result, &cmd, 0);   /* the result leaks, a few bytes per load */
}

static int g_wldBadLoad = 0;                                 /* for tests only: ask for a checkpoint that does not exist */

// Loads the map again with the local player at a checkpoint, the way the launcher's -Map does;
// writes no save. The next engine tick carries it out. The chapter menu's own call
// (StartNewGameAtCheckpoint) is not enough: made a second time without a map load in between, it
// no longer finds the list of checkpoints and the hero falls out of the world.
static void WldLoadCheckpoint(BYTE* hero, const WldName* name)
{
    char map[64], cp[64];
    Line l;
    BYTE* pc = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    if (!Readable(pc, 8) || name->number || !NameByIndex(name->index, cp, sizeof(cp)) ||
        !ObjName(*(void**)(World() + WLD_OBJ_OUTER_OFF), map, sizeof(map))) return;
    l.n = 0;
    put(&l, "[WORLD] going to the other player's checkpoint "); put(&l, cp);
    log_line(&l);
    l.n = 0;
    put(&l, "open "); put(&l, map); put(&l, "#"); put(&l, g_wldBadLoad ? "CP_Nowhere" : cp);
    WldCommand(pc, &l);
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

// Where the door is, or is heading.
static void WldReadDoor(const BYTE* door, BYTE* value, BYTE* bits)
{
    DWORD f = *(const DWORD*)(door + DOOR_FLAGS_OFF);
    int moving = door[DOOR_STATE_OFF] == 1 || door[DOOR_STATE_OFF] == 2;
    float r = *(const float*)(door + (moving ? DOOR_TARGET_OFF : DOOR_RATIO_OFF));
    *value = !(r > 0.0f) ? 0 : r >= 1.0f ? 100 : (BYTE)(int)(r * 100.0f + 0.5f);   /* !(>) also catches NaN */
    *bits = f & DOOR_LOCKED ? COOP_DOOR_LOCKED : 0;
    if (door[DOOR_BREAK_OFF] == WLD_DOOR_IS_BROKEN) *bits |= COOP_DOOR_BROKEN | (f & WLD_DOOR_FORWARD ? COOP_DOOR_BROKEN_FORWARD : 0);
}

static int WldFar(int a, int b, int by) { return a - b >= by || b - a >= by; }

static void WldMoveDoor(BYTE* door, WldDoor* d)
{
    BYTE value, bits;
    WldReadDoor(door, &value, &bits);
    if (d->todo == WLD_SET && (WldFar(value, d->value, 2) || bits != d->bits)) LogDoor("[WORLD] door to put right:", door);
    if (bits & COOP_DOOR_BROKEN) { d->todo = WLD_CLEAN; return; }  /* the game cannot repair a door */
    if (d->bits & COOP_DOOR_BROKEN) {
        ((fn_WldDoorBroken)(g_moduleBase + WLD_DOOR_SET_BROKEN_RVA))(door, (d->bits & COOP_DOOR_BROKEN_FORWARD) != 0);
        d->todo = WLD_CLEAN;
        return;
    }
    if ((bits ^ d->bits) & COOP_DOOR_LOCKED)
        ((fn_DoorCall)(g_moduleBase + (d->bits & COOP_DOOR_LOCKED ? LOCK_DOOR_RVA : UNLOCK_DOOR_RVA)))(door);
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

// Forgets everything agreed and starts again from the game as it is: everybody died, or the
// host went back to an earlier checkpoint. The host then tells the others, see WldTick.
// shortcut: a door or key only the forgotten part had stays in the relay's table for late joiners,
// until the host sees that door again; needs a "clear" event if it ever matters.
static int g_wldForgot = 0;                 /* for tests only: how often */
static void WldForget(void) { g_wldForgot++; g_wld.ready = g_wld.told = 0; g_wld.doorCount = 0; }

// Has everybody died? While someone lives, the world goes on as agreed. A client that does not
// hear from the host cannot tell and answers no; the host's state settles it.
// shortcut: a player not heard from for 2 s (loading, bad connection) counts as gone, so the host may
// start again from its checkpoint without need; both still agree, as the host announces it.
static int WldAllDead(void)
{
    int host = g_game.relay.is_host, me = host ? COOP_HOST_SLOT : g_game.relay.slot, hostSeen = 0;
    CoopPlayerState other;
    if (!g_game.relay.started) return 0;                     /* the one-copy test */
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) {
        if (i == me || !coop_interp_sample(&g_game.interp, i, GetTickCount(), &other)) continue;
        if (!other.level) continue;                          /* at the main menu, where the hero never dies */
        if (!(other.flags & COOP_FLAG_DEAD)) return 0;
        if (i == COOP_HOST_SLOT) hostSeen = 1;
    }
    return host || hostSeen;
}

static void WldEmit(CoopWorldEvent* out, int* n, BYTE kind, DWORD id, BYTE value, BYTE bits)
{
    /* internally a door is 0 to 100, everything else 0 or 1 and in `flags` */
    CoopWorldEvent c = { id, kind == COOP_EVENT_DOOR ? value / 100.0f : 0.0f, kind, kind == COOP_EVENT_STORY ? value : bits, 0 };
    out[(*n)++] = c;
}

// Carries out what is still to do, and stores up to `cap` local changes in `out`. Returns how
// many; what does not fit comes with the next call. Call it a few times per second.
static int WldPoll(CoopWorldEvent* out, int cap)
{
    int n = 0, ahead = 0;
    DWORD now = GetTickCount() | 1;
    BYTE* hero = Hero();
    BYTE* game = WldGame();
    if (!hero || !game || IsDead(hero)) {   /* not by health: a player who is down keeps up with the world */
        /* a checkpoint still ahead of this copy was reached by a friend: going there needs the agreed state */
        if (hero && game && g_wld.ready && g_wld.checkpoint <= g_wld.checkpointHere && WldAllDead()) {
            log_write("[WORLD] everybody died; starting again from the checkpoint");
            WldForget();
        }
        g_wld.aliveSince = 0; g_wld.resumed = 0; return 0; }
    if (!g_wld.aliveSince || hero != g_wld.hero) { g_wld.aliveSince = now; g_wld.resumed = 0; g_wld.hero = hero; }
    const BYTE* pc = *(BYTE* const*)(hero + WLD_HERO_OLPC_OFF);
    if (!Readable(pc, WLD_PC_TRAVEL_OFF + 4) || (*(const DWORD*)(pc + WLD_PC_TRAVEL_OFF) & WLD_PC_TRAVELLING)) { g_wld.aliveSince = now; g_wld.resumed = 0; return 0; }
    if (g_wld.ready && g_wld.checkpoint < 0) return 0;       /* left the menu before it heard the host's whole state: the rest is on its way */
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

    if (g_wld.ready && !g_wld.resumed && !g_wld.load) {      /* not by a load of ours: the player's own choice */
        if (cp > g_wld.checkpoint && !g_wld.played) g_wld.load = 1;   /* a guest's save from another session */
        else if (cp > g_wld.checkpoint) ahead = 1;
        else if (cp < g_wld.checkpointHere && g_game.relay.is_host) {
            log_write("[WORLD] an earlier checkpoint was loaded; starting from its state");
            WldForget();
        } else if (cp < g_wld.checkpointHere) g_wld.load = 1;    /* only the host can take everybody back */
    }
    if (!g_wld.ready) {
        g_wld.checkpoint = cp;
        for (int i = 0; i < WLD_FLAGS; i++) { g_wld.flagOn[i] = (flags[i].bits & WLD_FLAG_ACTIVE) != 0; g_wld.flagTodo[i] = 0; }
        for (int i = 0; i < WLD_ITEMS; i++) { g_wld.itemOwned[i] = (BYTE)WldOwns(inv, i); g_wld.itemTodo[i] = 0; }
        g_wld.ready = 1;
    } else if (!g_wld.resumed) {                             /* back from death or a level load: undo the rewind */
        int undone = 0;                                      /* unless it is ahead: then what differs is news */
        Line l;
        for (int i = 0; i < WLD_FLAGS; i++) if (g_wld.flagOn[i] != ((flags[i].bits & WLD_FLAG_ACTIVE) != 0)) {
            undone++;
            l.n = 0; put(&l, "[WORLD] story flag "); put_int(&l, i); put(&l, g_wld.flagOn[i] ? " is off here" : " is on here"); log_line(&l);
        }
        l.n = 0;
        put(&l, ahead ? "[WORLD] a later checkpoint was loaded; story flags to share: "
                      : "[WORLD] back from a death or a level load; story flags to put right: "); put_int(&l, undone);
        log_line(&l);
        if (!ahead) {
            memset(g_wld.flagTodo, 1, sizeof(g_wld.flagTodo));
            for (int i = 0; i < WLD_ITEMS; i++) g_wld.itemTodo[i] = g_wld.itemOwned[i];
            for (int i = 0; i < g_wld.doorCount; i++) g_wld.doors[i].todo = WLD_SET;
        }
    }
    g_wld.resumed = g_wld.played = 1;
    g_wld.home = 0;
    g_wld.checkpointHere = cp;
    g_wld.poll++;

    if (cp >= g_wld.checkpoint) g_wld.behind = 0;
    else if (!g_wld.behind) g_wld.behind = now;
    /* Checkpoints: a skipped one makes the game kill the player, so exactly one step at a time. */
    if (g_wld.load >= 4 && cp != g_wld.checkpoint) {         /* three loads did not get there: stay, do not loop */
        log_write("[WORLD] cannot reach the other player's checkpoint; carrying on from this one");
        g_wld.checkpoint = cp;
    }
    /* a shared scene that is running, or about to start, reaches it by itself: raised from here first, its own events are switched off or skipped */
    int byItself = !g_wld.load && !g_wld.again && (SceneRuns() || now - g_wld.behind < WLD_BEHIND_MS);
    if ((cp < g_wld.checkpoint && !byItself) || (g_wld.load && (cp != g_wld.checkpoint || g_wld.again))) {
        WldName next = cps[cp < g_wld.checkpoint ? cp + 1 : g_wld.checkpoint];
        if (g_wld.again || (g_wld.load && cp + 1 != g_wld.checkpoint) || WldChapter(next).index != WldChapter(cps[cp]).index) {
            /* a cutscene that leads there is a moment behind the friend's: a load would play it again, alone */
            if (!g_wld.load && !g_wld.again && SceneCinematic(hero) && now - g_wld.behind < 15000) return n;
            g_wld.load++;
            g_wld.again = 0;
            g_wld.aliveSince = 0; g_wld.resumed = 0;
            WldLoadCheckpoint(hero, &cps[g_wld.checkpoint]);
            return n;                                        /* the map load takes `hero` */
        }
        (*(fn_WldCpReached*)(*(BYTE**)game + WLD_CP_REACHED_VTBL))(game, next);
        g_wld.checkpointHere = WldCheckpointHere(game, cps);
    } else if (cp > g_wld.checkpoint && n < cap) {
        g_wld.checkpoint = cp;
        WldEmit(out, &n, COOP_EVENT_CHECKPOINT, (DWORD)cp, 1, 0);
    }
    if (cp == g_wld.checkpoint) g_wld.load = 0;

    for (int i = 0; i < WLD_FLAGS; i++) {
        BYTE on = (flags[i].bits & WLD_FLAG_ACTIVE) != 0;
        if (on != g_wld.flagOn[i]) {
            if (g_wld.flagTodo[i]) {
                WldName name = flags[i].name;
                ((fn_WldSetFlag)(g_moduleBase + (on ? WLD_FLAG_OFF_RVA : WLD_FLAG_ON_RVA)))(&name);
            } else if (n < cap) {
                g_wld.flagOn[i] = on;
                WldEmit(out, &n, COOP_EVENT_STORY, (DWORD)i, on, 0);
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
            WldEmit(out, &n, COOP_EVENT_ITEM, (DWORD)i, 1, 0);
        }
    }

    BYTE* doors[MAX_DOORS];
    int count = FindDoors(World(), doors, MAX_DOORS);
    for (int i = 0; i < count; i++) {
        BYTE value, bits, state = doors[i][DOOR_STATE_OFF];
        DWORD id = coop_door_id(doors[i] + DOOR_GUID_OFF);
        int isNew;
        WldDoor* d = id ? WldDoorEntry(id, &isNew) : NULL;
        if (!d || d->poll == g_wld.poll) continue;           /* no id, table full, or a second door with this id */
        WldReadDoor(doors[i], &value, &bits);
        if (isNew) {
            d->value = value; d->bits = bits;
            if (g_game.relay.is_host && n < cap) WldEmit(out, &n, COOP_EVENT_DOOR, id, value, bits);   /* for late joiners */
        }
        else if (!ahead && (d->actor != doors[i] || d->poll != g_wld.poll - 1)) d->todo = WLD_SET;   /* its level was just loaded */
        d->actor = doors[i];
        d->poll = g_wld.poll;
        if (d->todo) {
            if (state < 3) WldMoveDoor(doors[i], d);         /* 3 and up: in someone's hands or a cutscene */
            continue;
        }
        if (d->bits & COOP_DOOR_BROKEN || state > 3) continue;
        if (bits & COOP_DOOR_BROKEN) value = 0;
        if ((bits != d->bits || WldFar(value, d->value, state == 3 ? 10 : 2)) && n < cap) {
            d->value = value; d->bits = bits;
            WldEmit(out, &n, COOP_EVENT_DOOR, id, value, bits);
        }
    }
    return n;
}

// A change from another player. It takes effect during the next polls, repeats do nothing.
static int WldApply(const CoopWorldEvent* c, int catchUp)
{
    if (!g_wld.ready) {
        if (g_game.relay.is_host && !g_wld.told) return WLD_OK;   /* what the host starts from settles everything, see WldTick */
        if (g_game.relay.is_host || !WldAtMainMenu()) return WLD_LATER;
        WldForget();                                         /* a client at the menu has no state of its own: it takes the host's */
        memset(g_wld.flagOn, 0, sizeof(g_wld.flagOn));
        memset(g_wld.itemOwned, 0, sizeof(g_wld.itemOwned));
        g_wld.checkpoint = -1;
        g_wld.ready = 1;
    }
    switch (c->kind) {
    case COOP_EVENT_DOOR: {
        int isNew;
        if (!coop_event_ok(c) || c->value < 0.0f) return WLD_REFUSED;
        BYTE value = (BYTE)(int)(c->value * 100.0f + 0.5f);
        WldDoor* d = WldDoorEntry(c->id, &isNew);
        if (!d) return WLD_REFUSED;
        if (d->bits & COOP_DOOR_BROKEN) return WLD_OK;
        if (isNew || d->value != value || d->bits != c->flags) d->todo = isNew || catchUp ? WLD_SET : WLD_MOVE;
        d->value = value; d->bits = c->flags;
        return WLD_OK;
    }
    case COOP_EVENT_STORY:
        if (c->id >= WLD_FLAGS || c->flags > 1) return WLD_REFUSED;
        if (g_wld.flagOn[c->id] != c->flags) g_wld.flagTodo[c->id] = 1;
        g_wld.flagOn[c->id] = c->flags;
        return WLD_OK;
    case COOP_EVENT_CHECKPOINT:
    {
        int to = (int)c->id;
        if (to >= WLD_CHECKPOINTS) return WLD_REFUSED;
        /* a new player starts where the host is, also when that is further back */
        int first = catchUp && !g_wld.joined && !g_game.relay.is_host;
        int back = c->flags && !g_game.relay.is_host;
        int order = (int)c->value;                           /* 0 = a checkpoint somebody reached */
        if (order && order != g_wld.orders && !g_game.relay.is_host) {
            if (g_wld.heard) g_wld.load = g_wld.again = 1;   /* not for a new player: that one is taken there anyway */
            g_wld.orders = order;
        }
        g_wld.joined = g_wld.heard = 1;
        if (back) {                                          /* the host started again; its doors and items follow */
            g_wld.doorCount = 0;
            memset(g_wld.itemOwned, 0, sizeof(g_wld.itemOwned));
            memset(g_wld.itemTodo, 0, sizeof(g_wld.itemTodo));
        }
        if (to > g_wld.checkpoint + 1 || ((first || back) && to < g_wld.checkpoint) || g_wld.load) g_wld.load = 1;
        if (to > g_wld.checkpoint || g_wld.load) g_wld.checkpoint = to;
        return WLD_OK;
    }
    case COOP_EVENT_ITEM:
        if (c->id >= WLD_ITEMS) return WLD_REFUSED;
        if (!g_wld.itemOwned[c->id]) g_wld.itemOwned[c->id] = g_wld.itemTodo[c->id] = 1;
        return WLD_OK;
    }
    return WLD_REFUSED;
}

// The agreed state as a list of changes. The checkpoint comes first, as the one to go (back) to.
static int WldSnapshot(CoopWorldEvent* out, int cap)
{
    int n = 0;
    if (!g_wld.ready || cap < WLD_MAX_CHANGES) return 0;
    WldEmit(out, &n, COOP_EVENT_CHECKPOINT, (DWORD)g_wld.checkpoint, 1, COOP_CHECKPOINT_BACK);
    if (g_wld.ordered) out[0].value = (float)g_wld.orders;
    for (int i = 0; i < WLD_FLAGS; i++) WldEmit(out, &n, COOP_EVENT_STORY, (DWORD)i, g_wld.flagOn[i], 0);
    for (int i = 0; i < WLD_ITEMS; i++) if (g_wld.itemOwned[i]) WldEmit(out, &n, COOP_EVENT_ITEM, (DWORD)i, 1, 0);
    for (int i = 0; i < g_wld.doorCount; i++)
        WldEmit(out, &n, COOP_EVENT_DOOR, g_wld.doors[i].id, g_wld.doors[i].value, g_wld.doors[i].bits);
    return n;
}

// Host, an admin order: everybody starts again from the checkpoint `by` places from the current one in the
// game's list, 0 = that one. This copy loads it, takes the state the game gives it there, and announces that; the
// others then load it as well. 0 = cannot: no game, dead, or no such checkpoint. `go` = 0 only asks.
static int WldOrderCheckpoint(int by, int go)
{
    BYTE* hero = Hero();
    const BYTE* game = WldGame();
    if (!g_game.relay.started || !g_game.relay.is_host || !hero || !game || IsDead(hero) ||
        g_wld.session != g_game.sessions || !g_wld.ready || !g_wld.resumed) return 0;
    const WldName* cps = WldCheckpoints();
    int cp = cps ? WldCheckpointHere(game, cps) : -1;
    if (cp < 0) return 0;
    cp += by;
    if (cp < 0 || cp >= WLD_CHECKPOINTS || !WldChapter(cps[cp]).index) return 0;
    if (!go) return 1;
    g_wld.orders = g_wld.orders % 255 + 1; g_wld.ordered = 1;
    WldForget();
    g_wld.aliveSince = 0; g_wld.resumed = 0; g_wld.load = 0;
    WldLoadCheckpoint(hero, &cps[cp]);
    return 1;
}

// What the tests below count: door 0 and 1, story flag A and B, checkpoints, items.
#define WT_FLAG_A 72                       /* three flags no script in the test level uses */
#define WT_FLAG_B 71
#define WT_FLAG_C 70
static struct { int step, failed; DWORD at; BYTE* door[2]; DWORD id[2]; BYTE bits; int reports[COOP_EVENT_ITEM + 1][2]; } g_wt;

static void WldNote(const char* tag, const CoopWorldEvent* c, int count)
{
    Line l;
    l.n = 0;
    put(&l, tag);       put(&l, " kind="); put_int(&l, c->kind);
    put(&l, " id=");    put_hex(&l, c->id, 8);
    put(&l, " value="); put_int(&l, (int)(c->value * 100.0f + 0.5f));
    put(&l, " flags="); put_int(&l, c->flags);
    log_line(&l);
    int which = c->kind == COOP_EVENT_DOOR ? (c->id == g_wt.id[0] ? 0 : c->id == g_wt.id[1] ? 1 : -1)
              : c->kind == COOP_EVENT_STORY ? (c->id == WT_FLAG_A ? 0 : c->id == WT_FLAG_B ? 1 : -1) : 0;
    if (count && which >= 0) g_wt.reports[c->kind][which]++;
}

static int WldGameApply(void* user, const CoopWorldEvent* ev, int catchUp)
{
    if (g_wld.session != g_game.sessions) return 0;          /* WldTick has still to clear the last session's state */
    int done = WldApply(ev, catchUp);
    if (done == WLD_LATER) return 0;
    if (!catchUp) WldNote("[WORLD] received", ev, 0);
    if (done == WLD_REFUSED) WldNote("[WORLD] refused", ev, 0);
    return 1;
}

static int g_wldOff = 0;                    /* for tests only */
static int UseSaveFolder(int guest);        /* dinput8proxy.c */

static int WldHostPlays(void)               /* the host is in a level, not at its menu or loading */
{
    CoopPlayerState host;
    return coop_interp_sample(&g_game.interp, COOP_HOST_SLOT, GetTickCount(), &host) && host.level;
}

// At the main menu nothing is shared or changed here; what the others do goes into the agreed state.
// A client who joined from the menu is taken to the host's checkpoint once the host is in a level. One
// who went back to the menu during the session stays there until that player starts or continues a
// game (which leads to the host's checkpoint, see WldPoll) or joins again.
static void WldInMenu(void)
{
    DWORD now = GetTickCount() | 1;
    BYTE* hero = Hero();
    if (g_wld.hero != hero) { g_wld.hero = hero; g_wld.aliveSince = now; }
    g_wld.resumed = 0;
    if (g_game.relay.is_host || g_wld.home) return;
    if (g_wld.played && !g_wld.load) {
        log_write("[WORLD] back at the main menu; staying here until a game is started or continued");
        g_wld.home = 1;
        return;
    }
    if (g_wld.menuWait) { g_wld.menuWait--; return; }
    const WldName* cps = WldCheckpoints();
    if (!hero || !cps || !g_wld.ready || !g_wld.joined || g_wld.checkpoint < 0 || !WldHostPlays() || now - g_wld.aliveSince < 2000) return;
    if (g_wld.load >= 4) {
        log_write("[WORLD] cannot reach the host's checkpoint; staying at the main menu");
        g_wld.home = 1; g_wld.load = 0;
        return;
    }
    g_wld.load = g_wld.load ? g_wld.load + 1 : 2;            /* counts as in WldPoll: 1 = still to be tried */
    g_wld.menuWait = 8000 / WLD_POLL_MS;                     /* in polls, because a slow load stops those as well */
    g_wld.again = 0;
    WldLoadCheckpoint(hero, &cps[g_wld.checkpoint]);
}

static void WldTick(void)
{
    static CoopWorldEvent list[WLD_MAX_CHANGES];
    static DWORD polled = 0;
    DWORD now = GetTickCount();
    int host = g_game.relay.is_host, resumed = g_wld.resumed;
    if (g_wld.session != g_game.sessions) {                  /* a new one: nothing agreed before counts, nor who was down */
        memset(&g_wld, 0, sizeof(g_wld));
        memset(g_revive.peer, 0, sizeof(g_revive.peer));
        g_wld.session = g_game.sessions;
        if (host) g_wld.orders = (int)(now % 255);           /* guests who stayed connected know the last session's number */
        resumed = 0;
        if (g_game.relay.started && !host && !UseSaveFolder(1)) { coop_game_stop(&g_game); return; }
    }
    if (!g_game.relay.started || (!host && g_game.relay.slot < 0)) g_wld.joined = 0;    /* next time it starts where the host is again */
    if (now - polled < WLD_POLL_MS) return;
    int menu = WldAtMainMenu();
    if (menu && (host || !g_game.relay.started)) UseSaveFolder(0);   /* only here: a game in progress goes on in its folder */
    if (g_wldOff || !g_game.relay.started) { polled = now; return; }
    /* A client that lost its host keeps its changes: they still differ when it is back. One that has not
       reached the host yet must not start comparing, or its own game's progress would be sent as news. */
    if (!host && g_game.relay.slot < 0) return;
    polled = now;
    if (menu) { WldInMenu(); return; }
    int n = WldPoll(list, WLD_MAX_CHANGES);
    if (host && g_wld.resumed && !resumed) {                 /* new, or back from a death or a load: settles any doubt */
        if (n && list[0].kind == COOP_EVENT_CHECKPOINT) { WldNote("[WORLD] sent", &list[0], 1); coop_game_send_event(&g_game, &list[0]); }
        n = WldSnapshot(list, WLD_MAX_CHANGES);
        log_write(g_wld.told ? "[WORLD] whole state announced" : "[WORLD] whole state announced, with the checkpoint to start from");
        int i = g_wld.told ? 1 : 0;                          /* others may be a checkpoint further by now */
        g_wld.told = 1; g_wld.ordered = 0;
        for (; i < n; i++) coop_game_send_event(&g_game, &list[i]);
        return;
    }
    for (int i = 0; i < n; i++) {
        WldNote("[WORLD] sent", &list[i], 1);
        if (!coop_game_send_event(&g_game, &list[i])) log_write("[WORLD ERROR] a change could not be sent");
    }
}

#ifndef WLD_OFFLINE                         /* tests/world_test.c runs only what is above, on a made-up game */
// ================= For tests with more than two copies ===================================
// Slot 0 is the host, slot 1 the guest that acts, the others look on. Kept from the start, as a guest
// that comes back may get another slot.
static int g_testMe = 0, g_testPlayers = 2;

static int TestPuppets(void)
{
    int n = 0;
    for (int i = 0; i < COOP_MAX_PLAYERS; i++) n += ActorListed(World(), (BYTE*)g_game.puppets[i]) != 0;
    return n;
}

static int TestReady(void)                                   /* two copies do not wait for each other */
{
    char n[4];
    if (GetEnvironmentVariableA("COOP_TEST_PLAYERS", n, sizeof(n)) == 1) g_testPlayers = n[0] - '0';
    g_testMe = g_game.relay.is_host ? 0 : g_testPlayers > 2 ? g_game.relay.slot : 1;
    return g_testPlayers < 3 || TestPuppets() >= g_testPlayers - 1;
}

// Test `pair`: every guest walks to and fro in a lane of its own. Each copy must see each other guest in
// its lane, turning four times (being put there once is not walking).
#define PAIR_SPACING 120.0f
static void PairWatch(const FVec* home)
{
    static float mark[COOP_MAX_PLAYERS];                     /* furthest y since the last turn */
    static int turns[COOP_MAX_PLAYERS], passed = 0;
    int good = 1;
    for (int i = 0; i < g_testPlayers; i++) {
        if (i == g_testMe) continue;
        const BYTE* p = (const BYTE*)g_game.puppets[i];
        if (!ActorListed(World(), p)) { good = 0; continue; }
        if (!i) continue;                                    /* the host stands still */
        const FVec* at = (const FVec*)(p + ACTOR_LOCATION_OFF);
        float off = at->x - home->x - PAIR_SPACING * (float)(i - 1), way = turns[i] & 1 ? -1.0f : 1.0f;
        if (off < -50.0f || off > 50.0f) turns[i] = 0;
        else if ((at->y - mark[i]) * way > 100.0f) { turns[i]++; mark[i] = at->y; }
        else if ((at->y - mark[i]) * way < 0.0f) mark[i] = at->y;
        good &= turns[i] >= 4;
    }
    if (good && !passed) { passed = 1; log_write("[TEST] pair passed"); }
}

// ================= Test `world` (one copy) ===============================================
// "Game" steps call the function the game itself uses, behind the back of the shared state:
// each must be reported exactly once. "Applied" steps go through WldApply: each must take
// effect and not be reported. Run it at Crash_Persistent#CP_Crash_ToLynn, which has two
// doors and the only key.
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
    CoopWorldEvent c = { id, kind == COOP_EVENT_DOOR ? value / 100.0f : 0.0f, kind, kind == COOP_EVENT_STORY ? value : bits, 0 };
    if (WldApply(&c, 0) != expect) WldCheck(what, 0);
}

static int WldDoorIs(int k, int value, int bits)
{
    BYTE v, b;
    if (!ActorListed(World(), g_wt.door[k])) return 0;
    WldReadDoor(g_wt.door[k], &v, &b);
    return !WldFar(v, value, 2) && b == bits && !g_wt.door[k][DOOR_STATE_OFF];
}

static void WldTest(BYTE* hero)
{
    static CoopWorldEvent list[WLD_MAX_CHANGES];
    static DWORD polled = 0;
    static int cp = 0, died = 0;
    DWORD now = GetTickCount();
    if (g_wt.step < 0 || now - polled < 200) return;
    if (!polled) log_write("[TEST] world test started");
    polled = now;

    int n = WldPoll(list, 16);
    for (int i = 0; i < n; i++) WldNote("[WORLD] changed here:", &list[i], 1);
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
            if (k < 2 && !doors[i][DOOR_STATE_OFF] && doors[i][DOOR_BREAK_OFF] != 2) { g_wt.door[k] = doors[i]; g_wt.id[k++] = coop_door_id(doors[i] + DOOR_GUID_OFF); }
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
        WldCheck("game opened a door, reported once",        WldDoorIs(0, 100, g_wt.bits) && g_wt.reports[COOP_EVENT_DOOR][0] == 1);
        WldCheck("game set a flag, reported once",           WT_ON(WT_FLAG_A) && g_wt.reports[COOP_EVENT_STORY][0] == 1);
        WldCheck("game picked up the key, reported once",    WldOwns(inv, 0) && WT_REPORTS(COOP_EVENT_ITEM) == 1);
        memset(g_wt.reports, 0, sizeof(g_wt.reports));
        /* lose the key again, so that it can be applied */
        *(DWORD*)(WldFindPickup(0) + WLD_PICKUP_FLAGS_OFF) &= ~WLD_PICKUP_USED;
        inv->num = 0; g_wld.itemOwned[0] = 0;
        WldTestApply("apply close", COOP_EVENT_DOOR, g_wt.id[0], 0, 0, WLD_OK);
        WldTestApply("apply break", COOP_EVENT_DOOR, g_wt.id[1], 0, COOP_DOOR_BROKEN | COOP_DOOR_BROKEN_FORWARD, WLD_OK);
        WldTestApply("apply flag off", COOP_EVENT_STORY, WT_FLAG_A, 0, 0, WLD_OK);
        WldTestApply("apply flag on", COOP_EVENT_STORY, WT_FLAG_B, 1, 0, WLD_OK);
        WldTestApply("apply key", COOP_EVENT_ITEM, 0, 1, 0, WLD_OK);
        return;
    case 2:
    case 3:
        WldCheck("applied door closed",     WldDoorIs(0, 0, 0));
        WldCheck("applied door broken",     ActorListed(World(), g_wt.door[1]) && g_wt.door[1][DOOR_BREAK_OFF] == WLD_DOOR_IS_BROKEN);
        WldCheck("applied flags",           !WT_ON(WT_FLAG_A) && WT_ON(WT_FLAG_B));
        WldCheck("applied key",             WldOwns(inv, 0) && inv->num == 1);
        WldCheck("none of it reported back", !WT_REPORTS(COOP_EVENT_DOOR) && !WT_REPORTS(COOP_EVENT_STORY) && !WT_REPORTS(COOP_EVENT_CHECKPOINT) && !WT_REPORTS(COOP_EVENT_ITEM));
        if (g_wt.step == 3) {                                /* everything again, twice, and nonsense */
            n = WldSnapshot(list, WLD_MAX_CHANGES);
            Line l;
            l.n = 0;
            put(&l, "[TEST] snapshot entries="); put_int(&l, n); put(&l, " doors="); put_int(&l, g_wld.doorCount);
            log_line(&l);
            for (int r = 0; r < 2; r++) for (int i = 0; i < n; i++) if (WldApply(&list[i], 0) != WLD_OK) WldCheck("snapshot entry refused", 0);
            WldTestApply("old checkpoint", COOP_EVENT_CHECKPOINT, 0, 1, 0, WLD_OK);
            WldTestApply("checkpoint range", COOP_EVENT_CHECKPOINT, WLD_CHECKPOINTS, 1, 0, WLD_REFUSED);
            WldTestApply("flag range", COOP_EVENT_STORY, WLD_FLAGS, 1, 0, WLD_REFUSED);
            WldTestApply("item range", COOP_EVENT_ITEM, WLD_ITEMS, 1, 0, WLD_REFUSED);
            WldTestApply("door range", COOP_EVENT_DOOR, g_wt.id[0], 101, 0, WLD_REFUSED);
            WldTestApply("door without id", COOP_EVENT_DOOR, 0, 0, 0, WLD_REFUSED);
            WldTestApply("unknown kind", 9, 0, 0, 0, WLD_REFUSED);
        } else {
            WldTestApply("apply half open and locked", COOP_EVENT_DOOR, g_wt.id[0], 40, COOP_DOOR_LOCKED, WLD_OK);
        }
        return;
    case 4:
        WldCheck("applied half open and locked, not reported", WldDoorIs(0, 40, COOP_DOOR_LOCKED) && !WT_REPORTS(COOP_EVENT_DOOR));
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
        for (int k = 0; k < 2; k++) for (int i = 0; i < count; i++) if (coop_door_id(doors[i] + DOOR_GUID_OFF) == g_wt.id[k]) {
            Line l;
            l.n = 0;
            put(&l, "[TEST] after death the door is "); put(&l, doors[i] == g_wt.door[k] ? "the same actor" : "a new actor");
            log_line(&l);
            g_wt.door[k] = doors[i];
            LogDoor("[DOOR]", doors[i]);
        }
        WldCheck("after death: checkpoint kept", here == cp);
        WldCheck("after death: doors as agreed", WldDoorIs(0, 40, COOP_DOOR_LOCKED) && g_wt.door[1][DOOR_BREAK_OFF] == WLD_DOOR_IS_BROKEN);
        WldCheck("after death: flags and key as agreed", WT_ON(WT_FLAG_B) && !WT_ON(WT_FLAG_A) && WldOwns(inv, 0));
        WldCheck("after death: nothing reported", !WT_REPORTS(COOP_EVENT_DOOR) && !WT_REPORTS(COOP_EVENT_STORY) && !WT_REPORTS(COOP_EVENT_CHECKPOINT) && !WT_REPORTS(COOP_EVENT_ITEM));
        /* last, because the next checkpoints unload these doors */
        (*(fn_WldCpReached*)(*(BYTE**)game + WLD_CP_REACHED_VTBL))(game, cps[cp + 1]);
        return;
    }
    case 7:
        WldCheck("game reached a checkpoint, reported once", here == cp + 1 && WT_REPORTS(COOP_EVENT_CHECKPOINT) == 1);
        for (int k = 0; k < 2; k++) WldTestApply("apply checkpoint", COOP_EVENT_CHECKPOINT, (DWORD)cp + 2, 1, 0, WLD_OK);
        return;
    case 8:
        WldCheck("applied checkpoint, not reported", here == cp + 2 && WT_REPORTS(COOP_EVENT_CHECKPOINT) == 1);
        WldCheck("the hero is still alive", *(const int*)(hero + PAWN_HEALTH_OFF) > 0);
        memset(g_wt.reports, 0, sizeof(g_wt.reports));
        WldLoadCheckpoint(hero, &cps[cp + 4]);               /* as if the player loaded a later save, without flag B */
        return;
    case 9:
        if (here != cp + 4 || !g_wld.resumed) { g_wt.step--; g_wt.at = now + 500; return; }
        return;
    case 10: {
        WldName a = flags[WT_FLAG_A].name;
        WldCheck("a later save: its flags and checkpoint reported, not undone",
                 !WT_ON(WT_FLAG_B) && !g_wld.flagOn[WT_FLAG_B] && g_wt.reports[COOP_EVENT_STORY][1] == 1 && WT_REPORTS(COOP_EVENT_CHECKPOINT) == 1);
        g_wld.checkpoint = cp + 40; g_wld.load = 4;          /* as if three loads had failed */
        ((fn_WldSetFlag)(g_moduleBase + WLD_FLAG_ON_RVA))(&a);
        return;
    }
    default:
        WldCheck("checkpoint out of reach: stays and goes on sharing",
                 here == cp + 4 && !g_wld.load && g_wld.checkpoint == here && WT_ON(WT_FLAG_A) && g_wt.reports[COOP_EVENT_STORY][0] == 1);
        if (!g_wt.failed) log_write("[TEST] world passed");
        g_wt.step = -1;
    }
}

// ================= Test `world` with -Pair ===============================================
// WldTick does all the work here; this only plays the game's part and looks at the result.
// The client leaves, the host changes things, the client comes back (late join); then the two
// take turns, each waiting for the other's change; then the client leaves again while the
// host gets five checkpoints ahead, into another chapter, and then one more.
// Further guests never leave and change nothing: they must see all of it as it happens.
static void WldPairTest(BYTE* hero)
{
    static DWORD at = 0, last = 0;
    static int cp = -1;
    DWORD now = GetTickCount();
    int host = g_game.relay.is_host;
    if (g_wt.step < 0 || now - last < 100 || *(const int*)(hero + PAWN_HEALTH_OFF) <= 0) return;
    last = now;
    BYTE* game = WldGame();
    WldFlag* flags = WldFlags();
    const WldName* cps = WldCheckpoints();
    WldArray* inv = WldInventory(hero);
    if (!game || !flags || !cps || !inv || !g_wld.ready) return;
    int here = WldCheckpointHere(game, cps);
    int actor = g_testMe == 1, many = g_testPlayers > 2;
    int alone = host && coop_relay_player_count(&g_game.relay) < g_testPlayers - 1;   /* the acting guest is away */
    WldName a = flags[WT_FLAG_A].name, b = flags[WT_FLAG_B].name, c = flags[WT_FLAG_C].name;
    if (at && now - at > (many ? 40000u : 20000u)) { WldCheck("the other copy's next change arrived in time", 0); LogDoor("[DOOR]", g_wt.door[0]); LogDoor("[DOOR]", g_wt.door[1]); g_wt.step = -1; return; }
#define WT_OPEN(k)  ((fn_StartOpening)(g_moduleBase + START_OPENING_RVA))(g_wt.door[k], NULL, 0.0f, 0.0f, 0)
#define WT_SET(f)   ((fn_WldSetFlag)(g_moduleBase + WLD_FLAG_ON_RVA))(&f)
#define WT_REACH(i) (*(fn_WldCpReached*)(*(BYTE**)game + WLD_CP_REACHED_VTBL))(game, cps[i])
#define WT_NEXT(what) do { WldCheck(what, 1); g_wt.step++; at = now; } while (0)
    if (g_wt.step == 0) {
        BYTE* doors[MAX_DOORS];
        int count = FindDoors(World(), doors, MAX_DOORS);
        if (count >= 2) for (int k = 0; k < 2; k++) { g_wt.door[k] = doors[k]; g_wt.id[k] = coop_door_id(doors[k] + DOOR_GUID_OFF); }
        if (actor && many) {                                 /* leaving at once, a slower copy would never see everybody here */
            if (!at) at = now;
            if (now - at < 3000) return;
        }
        cp = here;
        WldCheck("doors and key found", count >= 2 && WldFindPickup(0) && !WT_ON(WT_FLAG_A) && !WT_ON(WT_FLAG_B) && !WT_ON(WT_FLAG_C));
        if (g_wt.failed) { g_wt.step = -1; return; }
        if (actor) coop_game_stop(&g_game);
        g_wt.step++; at = now;
        return;
    }
    if (host) switch (g_wt.step) {
    case 1:
        if (!alone || (many && now - at < 3000)) return;     /* the slowest guest has looked around too */
        WT_OPEN(0); WT_SET(a);
        WT_NEXT("host: alone, opened door 0 and set flag A");
        return;
    case 2:
        if (!WldDoorIs(1, 100, 0)) return;                   /* the client opened it */
        WT_NEXT("host: door 1, opened by the client, is open here");
        ((fn_StartClosing)(g_moduleBase + START_CLOSING_RVA))(g_wt.door[0], NULL, 0.0f, 0);
        return;
    case 3:
        if (!WT_ON(WT_FLAG_B)) return;
        WT_NEXT("host: flag B, set by the client, is on here");
        ((fn_WldPickup)(g_moduleBase + WLD_KEY_PICKED_UP_RVA))(WldFindPickup(0), hero);
        return;
    case 4:
        if (here != cp + 1) return;
        WT_NEXT("host: the client's checkpoint was reached here");
        return;
    case 5:
        if (!alone) return;
        for (int i = cp + 2; i <= cp + 6; i++) WT_REACH(i);  /* the last one is in the next chapter */
        WT_SET(c);
        WT_NEXT("host: alone, five checkpoints ahead and flag C");
        return;
    case 6:
        if (many && TestPuppets() < g_testPlayers - 1 && now - at > 12000) at = now - 12000;
        if (now - at < 16000) return;                        /* the client is back after 5 s and then loads a map */
        WT_REACH(cp + 7);
        WT_NEXT("host: next checkpoint, again in another chapter");
        return;
    default:
        if (now - at < 6000) return;
        WldCheck("host: still at its checkpoint", here == cp + 7);
        WldCheck("host: sent only its own changes, each once",
                 g_wt.reports[COOP_EVENT_DOOR][0] == 2 && !g_wt.reports[COOP_EVENT_DOOR][1] &&
                 g_wt.reports[COOP_EVENT_STORY][0] == 1 && !g_wt.reports[COOP_EVENT_STORY][1] &&
                 g_wt.reports[COOP_EVENT_ITEM][0] == 1 && g_wt.reports[COOP_EVENT_CHECKPOINT][0] == 2);
    } else switch (g_wt.step) {
    case 1:
    case 6:
        if (actor && now - at < (many && g_wt.step == 1 ? 10000u : 5000u)) return;
        g_wt.step++; at = now;
        if (actor) coop_game_start_from_env(&g_game, &g_game.calls);
        return;
    case 2:
        if (!WldDoorIs(0, 100, COOP_DOOR_LOCKED) || !WT_ON(WT_FLAG_A)) return;
        WT_NEXT(actor ? "client: late join, door 0 is open and flag A on" : "client: door 0 is open and flag A on");
        if (actor) WT_OPEN(1);
        return;
    case 3:
        if (!WldDoorIs(0, 0, COOP_DOOR_LOCKED)) return;
        WT_NEXT("client: door 0, closed by the host, is closed here");
        if (actor) WT_SET(b);
        return;
    case 4:
        if (!WldOwns(inv, 0)) return;
        WT_NEXT("client: has the key the host picked up");
        if (actor) WT_REACH(cp + 1);
        return;
    case 5:
        if (now - at < (actor ? 3000u : 2000u)) return;      /* time for an echo to show; the others look before the host goes on */
        WldCheck("client: sent only its own changes, each once",
                 !g_wt.reports[COOP_EVENT_DOOR][0] && g_wt.reports[COOP_EVENT_DOOR][1] == actor &&
                 !g_wt.reports[COOP_EVENT_STORY][0] && g_wt.reports[COOP_EVENT_STORY][1] == actor &&
                 !g_wt.reports[COOP_EVENT_ITEM][0] && g_wt.reports[COOP_EVENT_CHECKPOINT][0] == actor);
        if (!actor) WldCheck("client: door 1, flag B and the checkpoint came from the other client", WldDoorIs(1, 100, 0) && WT_ON(WT_FLAG_B) && here == cp + 1);
        if (actor) coop_game_stop(&g_game);
        g_wt.step++; at = now;
        return;
    case 7:
        if (here != cp + 6 || !g_wld.resumed || !WT_ON(WT_FLAG_C)) return;
        WT_NEXT(actor ? "client: late join, loaded the host's checkpoint, flag C on" : "client: followed the host five checkpoints, flag C on");
        return;
    case 8:
        if (here != cp + 7 || !g_wld.resumed) return;
        WT_NEXT("client: followed the host into another chapter");
        return;
    default:
        if (now - at < 3000) return;
        /* the key is not expected: it is only handed over in the level its pickup lies in */
        WldCheck("client: flags survived the loads, key remembered", WT_ON(WT_FLAG_A) && WT_ON(WT_FLAG_B) && g_wld.itemOwned[0] && here == cp + 7);
        WldCheck("client: nothing sent back after the load",
                 g_wt.reports[COOP_EVENT_CHECKPOINT][0] == actor && !g_wt.reports[COOP_EVENT_STORY][0] && g_wt.reports[COOP_EVENT_STORY][1] == actor && !g_wt.reports[COOP_EVENT_ITEM][0]);
    }
    if (!g_wt.failed) log_write("[TEST] world passed");
    g_wt.step = -1;
}

// ================= Test `wdeath` with -Pair ==============================================
// The client dies; the host closes door 0 and sets flag C while it is dead. Then the host
// dies, and the client closes door 1 meanwhile. Each time both must agree afterwards.
static void WldDeathTest(BYTE* hero)
{
    static DWORD at = 0;
    static BYTE* before = NULL;
    static const FVec zero = { 0.0f, 0.0f, 0.0f };
    DWORD now = GetTickCount();
    int host = g_game.relay.is_host;
    WldFlag* flags = WldFlags();
    if (g_wt.step < 0 || !flags || !g_wld.ready) return;
    if (at && now - at > 25000) { WldCheck("the next step came in time", 0); LogDoor("[DOOR]", g_wt.door[0]); LogDoor("[DOOR]", g_wt.door[1]); g_wt.step = -1; return; }
    WldName a = flags[WT_FLAG_A].name, b = flags[WT_FLAG_B].name, c = flags[WT_FLAG_C].name;
    int back = before && hero != before && g_wld.resumed;
#define WT_CLOSE(k) ((fn_StartClosing)(g_moduleBase + START_CLOSING_RVA))(g_wt.door[k], NULL, 0.0f, 0)
#define WT_DIE()    do { log_write("[TEST] killing the hero"); before = hero; VTBL_CALL(fn_TakeDamage, hero, TAKE_DAMAGE_VTBL)(hero, 105, NULL, 6, &zero, 0); } while (0)
#define WT_FLAGS    (WT_ON(WT_FLAG_A) && WT_ON(WT_FLAG_B) && WT_ON(WT_FLAG_C))
    if (g_wt.step == 0) {
        BYTE* doors[MAX_DOORS];
        int count = FindDoors(World(), doors, MAX_DOORS);
        if (count >= 2) for (int k = 0; k < 2; k++) { g_wt.door[k] = doors[k]; g_wt.id[k] = coop_door_id(doors[k] + DOOR_GUID_OFF); }
        WldCheck("two doors, other player here", count >= 2 && !WT_ON(WT_FLAG_B) && !WT_ON(WT_FLAG_C) && (!host || (!WT_ON(WT_FLAG_A) && coop_relay_player_count(&g_game.relay) >= 1)));
        if (g_wt.failed) { g_wt.step = -1; return; }
        if (host) { WT_OPEN(0); WT_SET(a); }
        g_wt.step++; at = now;
        return;
    }
    if (host) switch (g_wt.step) {
    case 1:
        if (!WldDoorIs(1, 100, 0) || !WT_ON(WT_FLAG_B)) return;
        WT_NEXT("host: door 1 and flag B from the client");
        return;
    case 2:
        if (now - at < 4500) return;                         /* the client died 2.5 s ago and is dead for 7 s */
        WT_CLOSE(0); WT_SET(c);
        WT_NEXT("host: closed door 0 and set flag C while the client is dead");
        return;
    case 3:
        if (now - at < 9000) return;                         /* the client has been back for 4 s */
        WldCheck("host: nothing changed by the client's death", WldDoorIs(0, 0, COOP_DOOR_LOCKED) && WldDoorIs(1, 100, 0) && WT_FLAGS);
        WT_DIE();
        g_wt.step++; at = now;
        return;
    case 4:
        if (!back) return;
        g_wt.step++; at = now;
        return;
    default:
        if (now - at < 3000) return;
        WldCheck("host: after its own death doors and flags agree", WldDoorIs(0, 0, COOP_DOOR_LOCKED) && WldDoorIs(1, 0, 0) && WT_FLAGS);
        WldCheck("host: sent only its own changes, each once",
                 g_wt.reports[COOP_EVENT_DOOR][0] == 2 && !g_wt.reports[COOP_EVENT_DOOR][1] &&
                 g_wt.reports[COOP_EVENT_STORY][0] == 1 && !g_wt.reports[COOP_EVENT_STORY][1]);
    } else switch (g_wt.step) {
    case 1:
        if (!WldDoorIs(0, 100, COOP_DOOR_LOCKED) || !WT_ON(WT_FLAG_A)) return;
        WT_NEXT("client: door 0 and flag A from the host");
        WT_OPEN(1); WT_SET(b);
        return;
    case 2:
        if (now - at < 2000) return;
        WT_DIE();
        g_wt.step++; at = now;
        return;
    case 3:
        if (!back) return;
        g_wt.step++; at = now;
        return;
    case 4:
        if (now - at < 2000) return;
        WldCheck("client: after its own death doors and flags agree", WldDoorIs(0, 0, COOP_DOOR_LOCKED) && WldDoorIs(1, 100, 0) && WT_FLAGS);
        g_wt.step++; at = now;
        return;
    case 5: {
        static int hostDied = 0;                             /* its puppet is hidden or gone while it is dead */
        CoopPlayerState other;
        int seen = coop_interp_sample(&g_game.interp, 0, now, &other);
        if (seen && (other.flags & COOP_FLAG_DEAD)) hostDied = 1;
        if (!hostDied) return;
        WT_NEXT("client: the host is dead, closing door 1");
        WT_CLOSE(1);
        return;
    }
    default:
        if (now - at < 11000) return;
        WldCheck("client: after the host's death doors and flags agree", WldDoorIs(0, 0, COOP_DOOR_LOCKED) && WldDoorIs(1, 0, 0) && WT_FLAGS);
        WldCheck("client: sent only its own changes, each once",
                 !g_wt.reports[COOP_EVENT_DOOR][0] && g_wt.reports[COOP_EVENT_DOOR][1] == 2 &&
                 !g_wt.reports[COOP_EVENT_STORY][0] && g_wt.reports[COOP_EVENT_STORY][1] == 1);
    }
    if (!g_wt.failed) log_write("[TEST] wdeath passed");
    g_wt.step = -1;
}

// ================= Tests `wwipe` and `wback` with -Pair ==================================
// The two agree on an open door and two story flags the checkpoint knows nothing of. Then
//   wwipe  both die: the door must be as the game puts it, on both, and the flags the same (compare
//          the logs). Sharing must go on, and a client that leaves and comes back must see the same.
//          With more copies, before that all but the last die: nothing may change. And at the end the
//          last is at the main menu while the others die: that does start again from the checkpoint.
//   wback  the host loads an earlier checkpoint: the client must follow, without the flags. Then
//          the client leaves, the host gets ahead and goes back even further, the client returns.
static int WldStarted(WldFlag* flags) { return WT_ON(WT_FLAG_A) || WT_ON(WT_FLAG_B) || WT_ON(WT_FLAG_C); }

static int WldPairStep(BYTE* hero, DWORD* at)   /* shared start; 1 = go on with the test's own steps */
{
    DWORD now = GetTickCount();
    int host = g_game.relay.is_host;
    WldFlag* flags = WldFlags();
    if (g_wt.step < 0 || !flags) return 0;
    if (*at && now - *at > 30000) { WldCheck("the next step came in time", 0); LogDoor("[DOOR]", g_wt.door[0]); g_wt.step = -1; return 0; }
    if (!g_wld.ready || !g_wld.resumed) return 0;
    WldName a = flags[WT_FLAG_A].name, b = flags[WT_FLAG_B].name;
    if (g_wt.step > 1) return 1;
    if (!g_wt.step) {
        BYTE* doors[MAX_DOORS];
        if (host && coop_relay_player_count(&g_game.relay) < g_testPlayers - 1) return 0;
        int count = FindDoors(World(), doors, MAX_DOORS);
        if (count >= 2) for (int k = 0; k < 2; k++) { g_wt.door[k] = doors[k]; g_wt.id[k] = coop_door_id(doors[k] + DOOR_GUID_OFF); }
        WldCheck("two doors", count >= 2 && (!host || !WldStarted(flags)));
        if (g_wt.failed) { g_wt.step = -1; return 0; }
        if (host) { WT_OPEN(0); WT_SET(a); }
        g_wt.step++; *at = now;
        return 0;
    }
    if (!WldDoorIs(0, 100, COOP_DOOR_LOCKED) || !WT_ON(WT_FLAG_A)) return 0;
    if (g_testMe == 1 && !WT_ON(WT_FLAG_B)) WT_SET(b);
    if (!WT_ON(WT_FLAG_B) || now - *at < 3000) return 0;
    WldCheck("both have door 0 open, flags A and B on", 1);
    g_wt.step++; *at = now;
    return 0;
}

static void WldLogFlags(const char* tag, const WldFlag* flags)   /* two copies that agree log the same line */
{
    Line l;
    l.n = 0;
    put(&l, tag);
    for (int i = 0; i < WLD_FLAGS; i++) if (flags[i].bits & WLD_FLAG_ACTIVE) { put(&l, " "); put_int(&l, i); }
    log_line(&l);
}

static int WldFindDoors(void)                                /* the same two after a load, as new actors */
{
    BYTE* doors[MAX_DOORS];
    int count = FindDoors(World(), doors, MAX_DOORS), found = 0;
    for (int k = 0; k < 2; k++) for (int i = 0; i < count; i++)
        if (coop_door_id(doors[i] + DOOR_GUID_OFF) == g_wt.id[k]) { g_wt.door[k] = doors[i]; found++; }
    return found == 2;
}

static void WldQuitToMenu(BYTE* hero);
static void WldWipeTest(BYTE* hero)
{
    static DWORD at = 0;
    static BYTE* before = NULL;
    static int part = 0, forgot = 0;
    static const FVec zero = { 0.0f, 0.0f, 0.0f };
    DWORD now = GetTickCount();
    int host = g_game.relay.is_host, last = g_testPlayers > 2 ? g_testPlayers - 1 : -1;
    if (g_testMe == last && g_wt.step == 7) {
        if (!WldAtMainMenu()) { at = now; return; }
        if (now - at < 5000) return;
        WldCheck("at the main menu while the others die", g_wld.home);
        if (!g_wt.failed) log_write("[TEST] wwipe passed");
        g_wt.step = -1;
        return;
    }
    if (!WldPairStep(hero, &at)) return;
    WldFlag* flags = WldFlags();
    WldName c = flags[WT_FLAG_C].name;
    if (last > 0 && !part) {
        part = 1; at = now; forgot = g_wldForgot;
        if (g_testMe != last) WT_DIE();
        return;
    }
    if (last > 0 && part == 1) {
        if (hero == before || now - at < 12000 || !WldFindDoors()) return;
        part = 2; at = now;
        WldCheck("all but one died: door 0 is still open, flags A and B on, nothing started again",
                 WldDoorIs(0, 100, COOP_DOOR_LOCKED) && WT_ON(WT_FLAG_A) && WT_ON(WT_FLAG_B) && g_wldForgot == forgot);
        return;
    }
    switch (g_wt.step) {
    case 2:
        WldLogFlags("[TEST] flags before:", flags);
        WT_DIE();
        g_wt.step++; at = now;
        return;
    case 3:
        if (hero == before || now - at < 12000 || !WldFindDoors()) return;
        LogDoor("[DOOR]", g_wt.door[0]);
        WldLogFlags("[TEST] flags after:", flags);           /* how much is gone depends on when the game last saved */
        WldCheck("after both died: door 0 is shut again, as at the checkpoint", !WldDoorIs(0, 100, COOP_DOOR_LOCKED) && !WldDoorIs(0, 100, 0));
        if (host) WT_OPEN(1);
        g_wt.step++; at = now;
        return;
    case 4:
        if (!WldDoorIs(1, 100, 0) || now - at < 1500) return;
        WT_NEXT("door 1, opened by the host after that, is open");
        if (g_testMe == 1) coop_game_stop(&g_game);
        return;
    case 5:
        if (host) {
            if (coop_relay_player_count(&g_game.relay) >= g_testPlayers - 1) return;
            WT_SET(c);
            WT_NEXT("host: alone, set flag C");
        } else if (g_testMe > 1) {
            g_wt.step++; at = now;
        } else {
            if (now - at < 4000) return;
            coop_game_start_from_env(&g_game, &g_game.calls);
            WT_NEXT("client: joining again");
        }
        return;
    case 7: {
        CoopPlayerState s;
        if (!coop_interp_sample(&g_game.interp, last, now, &s) || s.level) { at = now; return; }
        if (now - at < 3000) return;
        forgot = g_wldForgot;
        WT_DIE();
        g_wt.step++; at = now;
        return;
    }
    case 8:
        if (hero == before || now - at < 12000 || !WldFindDoors()) return;
        WldCheck("all died but one at the main menu: door 1 is shut again, as at the checkpoint", !WldDoorIs(1, 100, 0) && (!host || g_wldForgot > forgot));
        break;
    default:
        if (!WT_ON(WT_FLAG_C) || (host && coop_relay_player_count(&g_game.relay) < g_testPlayers - 1) || now - at < 4000) return;
        WldLogFlags("[TEST] flags at the end:", flags);
        WldCheck("after the client came back: same doors", WldDoorIs(1, 100, 0) && !WldDoorIs(0, 100, COOP_DOOR_LOCKED));
        if (last > 0) {
            g_wt.step = 7; at = now;
            if (g_testMe == last) WldQuitToMenu(hero);
            return;
        }
    }
    if (!g_wt.failed) log_write("[TEST] wwipe passed");
    g_wt.step = -1;
}

static void WldBackTest(BYTE* hero)
{
    static DWORD at = 0;
    static int cp = -1;
    DWORD now = GetTickCount();
    int host = g_game.relay.is_host;
    if (!WldPairStep(hero, &at)) return;
    BYTE* game = WldGame();
    WldFlag* flags = WldFlags();
    const WldName* cps = WldCheckpoints();
    if (!game || !cps) return;
    int here = WldCheckpointHere(game, cps);
    if (cp < 0) cp = here;
    WldName a = flags[WT_FLAG_A].name, c = flags[WT_FLAG_C].name;
    switch (g_wt.step) {
    case 2:
        if (host) { log_write("[TEST] host: loading an earlier checkpoint"); WldLoadCheckpoint(hero, &cps[cp - 1]); }
        g_wt.step++; at = now;
        return;
    case 3:
        if (here != cp - 1) return;
        if (now - at < 3000 || WldStarted(flags)) return;
        WT_NEXT("the host went back while the client was there: earlier checkpoint, flags off");
        if (!host) coop_game_stop(&g_game);
        return;
    case 4:
        if (host) {
            if (coop_relay_player_count(&g_game.relay) >= 1) return;
            WT_SET(c); WT_REACH(cp);
            WT_NEXT("host: alone, flag C and one checkpoint ahead");
        } else {
            if (now - at < 2000) return;
            WT_SET(a);
            WT_NEXT("client: away, set flag A");
        }
        return;
    case 5:
        if (host) {
            if (now - at < 1000) return;
            log_write("[TEST] host: loading an even earlier checkpoint"); WldLoadCheckpoint(hero, &cps[cp - 2]);
        } else {
            if (now - at < 12000) return;
            coop_game_start_from_env(&g_game, &g_game.calls);
        }
        g_wt.step++; at = now;
        return;
    case 6:
        if (here != cp - 2) return;
        if (host) {
            WldCheck("host: went back while the client was away, flags off", coop_relay_player_count(&g_game.relay) < 1 && !WldStarted(flags));
            g_wt.step++; at = now;
            return;
        }
        if (WldStarted(flags)) return;
        WT_NEXT("client: back again, at the host's earlier checkpoint, flags off");
        return;
    default:
        if ((host && coop_relay_player_count(&g_game.relay) < 1) || now - at < 3000) return;
        WldCheck("still there, flags still off", here == cp - 2 && !WldStarted(flags));
    }
    if (!g_wt.failed) log_write("[TEST] wback passed");
    g_wt.step = -1;
}

// ================= Test `saves` with -Pair ===============================================
// Each copy continues an older save of its own, if it has one, reaches a checkpoint, follows
// another player to a further one the way WldPoll does and reaches the next. Compare the .sav
// files before and after the run.
#define WLD_ENGINE_SAVES_OFF 0x0B98        /* OLEngine.SaveFiles: SaveFileInfo[], newest first */
#define WLD_SAVE_INFO_SIZE   44
#define WLD_SAVE_NAME_OFF    0          /* the script compiler lists the fields the other way round */
#define WLD_REFRESH_VTBL     0x03F0
#define WLD_LOAD_SAVE_VTBL   0x0428
static BYTE* WldEngine(void)
{
    BYTE* engine = *(BYTE**)(g_moduleBase + GENGINE_RVA);
    return Readable(engine, WLD_ENGINE_SAVES_OFF + 16) ? engine : NULL;
}

static void WldContinue(BYTE* engine, int oldest)            /* what the menu's Continue does, with the newest or the oldest save */
{
    Line l;
    (*(void (**)(BYTE*))(*(BYTE**)engine + WLD_REFRESH_VTBL))(engine);
    WldArray* saves = (WldArray*)(engine + WLD_ENGINE_SAVES_OFF);
    l.n = 0;
    put(&l, "[TEST] saves found: "); put_int(&l, saves->num);
    log_line(&l);
    if (saves->num < 1) return;                              /* a client's first run */
    FStr copy = *(FStr*)(saves->data + (oldest ? saves->num - 1 : 0) * WLD_SAVE_INFO_SIZE + WLD_SAVE_NAME_OFF);   /* the list is rebuilt during the load; the text outlives this call */
    l.n = 0;
    put(&l, "[TEST] continuing "); for (int i = 0; i < copy.Num - 1 && i < 40; i++) { char s[2] = { (char)copy.Data[i], 0 }; put(&l, s); }
    log_line(&l);
    l.n = 0;
    put(&l, "[TEST] LoadSaveFile returned "); put_int(&l, ((BYTE (*)(BYTE*, FStr*))(*(void***)engine)[WLD_LOAD_SAVE_VTBL / 8])(engine, &copy));
    log_line(&l);
}

static void WldSavesTest(BYTE* hero)
{
    static DWORD at = 0;
    static int cp = 0;
    DWORD now = GetTickCount();
    BYTE* game = WldGame();
    const WldName* cps = WldCheckpoints();
    BYTE* engine = WldEngine();
    if (g_wt.step < 0 || !game || !cps || IsDead(hero) || now - at < (g_wt.step == 1 || g_wt.step == 3 ? 8000u : 3000u) || !engine) return;
    const BYTE* pc = *(BYTE* const*)(hero + WLD_HERO_OLPC_OFF);
    if (!Readable(pc, WLD_PC_TRAVEL_OFF + 4) || (*(const DWORD*)(pc + WLD_PC_TRAVEL_OFF) & WLD_PC_TRAVELLING)) return;
    int here = WldCheckpointHere(game, cps);
    Line l;
    l.n = 0;
    at = now;
    switch (g_wt.step++) {
    case 0:
        WldContinue(engine, 1);
        return;
    case 1:
        cp = here;
        WT_REACH(cp + 1);
        break;
    case 2:
        WldLoadCheckpoint(hero, &cps[cp + 3]);
        break;
    case 3:
        WT_REACH(here + 1);
        break;
    default:
        log_write("[TEST] saves done");
        g_wt.step = -1;
    }
    put(&l, "[TEST] was at checkpoint "); put_int(&l, here);
    log_line(&l);
}

// ================= Test `mainmenu` with -Pair and without -Map ===========================
// Both copies start in the game's main menu, already connected.
//   host    waits, starts a new game as the menu does, reaches a checkpoint (which saves), quits to
//           the menu while the client plays on, and continues that save
//   client  waits for the host and is taken along, quits to the menu, stays there, continues a save of
//           its own; at the end it joins again from the menu, first with loads that fail, then for real
static void WldMenuReport(const BYTE* hero, int menu)
{
    static char last[LINE_MAX];
    char name[64], map[64];
    const BYTE* game = WldGame();
    const WldName* cps = WldCheckpoints();
    Line l;
    l.n = 0;
    put(&l, "[TEST] menu=");  put_int(&l, menu);
    put(&l, " world=");       put(&l, ObjName(*(void**)(World() + WLD_OBJ_OUTER_OFF), map, sizeof(map)) ? map : "?");
    put(&l, " chapter=");     put(&l, LevelName(name, sizeof(name)) ? name : "-");
    put(&l, " checkpoint=");  put_int(&l, game && cps ? WldCheckpointHere(game, cps) : -2);
    put(&l, " agreed=");      put_int(&l, g_wld.ready ? g_wld.checkpoint : -2);
    put(&l, " physics=");     put_int(&l, hero[ACTOR_PHYSICS_OFF]);
    log_changed(&l, last);
}

static void WldQuitToMenu(BYTE* hero)                        /* what OLGame.TravelToStartupMap does */
{
    Line l;
    l.n = 0;
    put(&l, "open Intro_Persistent");
    log_write("[TEST] quitting to the main menu");
    WldCommand(*(BYTE**)(hero + PAWN_CONTROLLER_OFF), &l);
}

static void WldMainMenuTest(BYTE* hero)
{
    static DWORD at = 0;
    static int cp = -1, bad = 0;
    DWORD now = GetTickCount();
    int host = g_game.relay.is_host, menu = WldAtMainMenu(), other = host ? 1 : COOP_HOST_SLOT;
    BYTE* pc = *(BYTE**)(hero + PAWN_CONTROLLER_OFF);
    if (!Readable(pc, 8)) return;
    WldMenuReport(hero, menu);
    if (!at) at = now;
    if (g_wt.step < 0) return;
    if (now - at > 60000) { WldCheck("the next step came in time", 0); g_wt.step = -1; return; }
    BYTE* game = WldGame();
    BYTE* engine = WldEngine();
    const WldName* cps = WldCheckpoints();
    int here = game && cps ? WldCheckpointHere(game, cps) : -1;
    int plays = !menu && g_wld.resumed && here >= 0;
    CoopPlayerState s;
    int seen = coop_interp_sample(&g_game.interp, other, now, &s);
    int together = plays && seen && s.level == LevelId() && ActorListed(World(), (BYTE*)g_game.puppets[other]);
    if (menu && (g_game.puppets[other] || LevelId() || (g_wld.resumed && g_game.relay.started)) && !bad) { bad = 1; WldCheck("no puppet, level or sharing at the main menu", 0); }
#define WT_STEP() do { g_wt.step++; at = now; } while (0)
    if (host) switch (g_wt.step) {
    case 0:
        if (!menu || !seen) { at = now; return; }            /* a player needs time too: the menu is still opening */
        if (now - at < 5000) return;
        WldCheck("host: at the menu with a client; nothing agreed, no puppet", !g_wld.ready && !s.level && coop_relay_player_count(&g_game.relay) == 1);
        log_write("[TEST] starting a new game");
        {
            WORD wide[16];
            FStr first = Wide("CP_Start", wide, 16);
            VTBL_CALL(fn_StartAtCheckpoint, pc, START_AT_VTBL)(pc, &first, 1);
        }
        WT_STEP();
        return;
    case 1:
        if (!together) { if (!plays) at = now; return; }
        if (now - at < 8000) return;
        cp = here;
        WldCheck("host: the client came along into the new game", g_wld.checkpoint == here);
        WT_REACH(cp + 1);                                    /* in another chapter: a map load for the client */
        WT_STEP();
        return;
    case 2:
        if (!together) { at = now; return; }
        if (now - at < 9000) return;
        WldCheck("host: the client followed to the next chapter", here == cp + 1);
        WT_REACH(++cp + 1);                                  /* one step on: both games save */
        WT_STEP();
        return;
    case 3:
        if (!seen || s.level) { at = now; return; }
        if (now - at < 6000) return;                         /* longer than a load */
        WT_NEXT("host: the client is at its menu");
        return;
    case 4:
        if (!together) { at = now; return; }
        if (now - at < 9000) return;                         /* its load is over by then */
        WldCheck("host: the client is back, checkpoint unchanged", here == cp + 1 && g_wld.checkpoint == cp + 1);
        WldQuitToMenu(hero);
        WT_STEP();
        return;
    case 5:
        if (!menu || now - at < 9000) return;
        WldCheck("host: at the menu, the agreed state is kept", g_wld.ready && g_wld.checkpoint == cp + 1 && seen && s.level);
        if (engine) WldContinue(engine, 0);
        WT_STEP();
        return;
    default:
        if (!together || now - at < 4000) return;
        WldCheck("host: continued its save, same checkpoint, client still there", here == cp + 1 && g_wld.checkpoint == cp + 1);
    } else switch (g_wt.step) {
    case 0:
        if (menu && (!seen || !s.level)) { at = now; return; }   /* the host is still in its menu */
        if (!together) return;
        WldCheck("client: taken to the host's new game without a key pressed", here == g_wld.checkpoint);
        cp = here + 2;
        WT_STEP();
        return;
    case 1:
        if (!plays || here != cp) { at = now; return; }
        if (now - at < 4000) return;
        WldQuitToMenu(hero);
        WT_STEP();
        return;
    case 2:
        if (!menu) { at = now; return; }
        if (now - at < 12000) return;
        WldCheck("client: left alone at the menu while the host plays", g_wld.home && seen && s.level);
        if (engine) WldContinue(engine, 0);
        WT_STEP();
        return;
    case 3:
        if (!together) return;
        WldCheck("client: started a game again and is with the host", here == cp && g_wld.checkpoint == cp);
        WT_STEP();
        return;
    case 4:
        if (!seen || s.level) return;                        /* the host quits to its menu */
        WT_NEXT("client: the host is at its menu");
        return;
    case 5:
        if (!plays) { WldCheck("client: plays on while the host is away", 0); g_wt.step = -1; return; }
        if (!together || now - at < 4000) return;
        WldCheck("client: the host is back, nothing was loaded here", here == cp && !g_wld.load);
        coop_game_stop(&g_game);
        WldQuitToMenu(hero);
        WT_STEP();
        return;
    case 6:
        if (!menu || now - at < 3000) return;
        g_wldBadLoad = 1;
        coop_game_start_from_env(&g_game, &g_game.calls);
        WT_NEXT("client: joining from the menu, with loads that fail");
        return;
    case 7:
        if (!g_wld.home) return;
        WldCheck("client: gave up after three loads and is still at the menu", menu);
        g_wldBadLoad = 0;
        coop_game_stop(&g_game);                             /* as a player who leaves and joins at once */
        coop_game_start_from_env(&g_game, &g_game.calls);
        WT_STEP();
        return;
    default:
        if (!together) return;
        WldCheck("client: joined again from the menu and is with the host", here == cp && g_wld.checkpoint == cp);
    }
    if (!g_wt.failed) log_write("[TEST] mainmenu passed");
    g_wt.step = -1;
}
#endif  // WLD_OFFLINE
#endif

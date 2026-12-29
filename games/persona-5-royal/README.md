# Persona 5 Royal (2022)

| | |
|---|---|
| Engine | Atlus in-house (GFD), closed native x64 binary, Denuvo-protected |
| Versions tested | Steam 1.0.4.0, `P5R.exe` SHA-256 `5D9E18C383700302D029C947DDF8C811BA6AFA47E60EC1AFA0554D452BDC0CBF`, Windows 11 |
| Projects | [Persona 5+5+5+5 Super Royal Ultra Max Definitive Edition](https://github.com/Claudingitup/persona-5-royal-coop) (own copies, shared story and battles, 2 to 4 players); an older shared-screen turn-rotation prototype `p5rpc.coop` (not public) |
| QA level | automated (bots in two copies of the real game up to version 0.1.60; later versions with bots in a stand-in for the game, plus three sessions by two players) |
| Last updated | 2026-12-29 |

## Where things stand

Two players can play Persona 5 Royal together over Steam today, each with their own copy: walking around, palaces, turn
fights, story scenes, confidants, votes and shared items. It is an early version. Nobody has played the story to the end
(the furthest is April), and three or four players have only been tried in a stand-in for the game, never in the real one.

## Existing work

- **[Persona 5+5+5+5 Super Royal Ultra Max Definitive Edition](https://github.com/Claudingitup/persona-5-royal-coop)**
  (2026-12, MIT, made with Co-op Anything): every player runs their own copy, the host decides, fights run in lockstep.
- Shared-screen prototype `p5rpc.coop` (2026-10, not public): one game, each battle turn only accepts the pad of the player who
  owns the character. See "The shared-screen prototype" below.
- [morgana-x/p5r.multiplayer](https://github.com/morgana-x/p5r.multiplayer): shows other players in the field through
  p5rpc.lib. No licence file (seen 2026-12-24).
- `NotBrendan/persona5-royal-coop`: named as a battle co-op in progress, page not reachable on 2026-12-24.
- Nexus Mods, Reddit and the ShrineFox Discord not checked.
- Modding base: Reloaded-II with [p5rpc.modloader](https://github.com/Sewer56/p5rpc.modloader) ("Persona
  Essentials"). The executable is Denuvo-protected, and inlining makes functions hard to patch
  ([ShrineFox guide](https://shrinefox.com/blog/2022/10/22/modding-persona-5-royal-on-pc-switch/)).
- Useful libraries (GPL-3.0): [p5rpc.lib](https://github.com/AnimatedSwine37/p5rpc.lib) (call flowscript functions,
  sequence info) and [p5rpc.inputhook](https://github.com/AnimatedSwine37/p5rpc.inputhook) (edit the game's merged
  key list; too late for per-device routing, see below).
- No Remote Play Together on Steam: the store's feature list for app 1687950 is Single-player, Achievements, Full
  controller support, Trading Cards, Cloud and Family Sharing
  ([store API](https://store.steampowered.com/api/appdetails?appids=1687950&filters=categories)).

## How the game works (for co-op)

- **No netcode.** Single-player only.
- **Input:** `P5R.exe` imports `xinput1_4` by ordinal (#2 `XInputGetState`, #3 `XInputSetState`),
  `dinput8!DirectInput8Create`, and asks Steam for `SteamInput006`. In practice it polls XInput about 470 times a
  second. A hook on `XInputGetState` in the system DLL routes pads without touching the protected exe.
- **Flowscript function table:** 461 entries of `{fn, argc, name}` at VA `0x14192F9C0` (plaintext on disk),
  including `BTL_GET_CURRENT_CHARAID` (`0x140B295A0`) and `AI_GET_MY_ID` (`0x1407B5580`). Both read the global
  script context at `0x14293D008`, then `[ctx+0x260]`, so they only work inside a battle script. Calling them from a
  mod through p5rpc.lib would dereference null.
- **Acting party member in battle:** u16 chara id at `+0x592` of the battle object (Joker 1, Ryuji 2, Morgana 3,
  Ann 4, Yusuke 5, Makoto 6, Haru 7, Futaba 8, Akechi 9, Kasumi 10). The exe has no ASLR (DllCharacteristics
  0x8120, base `0x140000000`). Six pointer chains give the right id in all 12 probe snapshots across two launches,
  and the second launch included a One More:

  | Static (`P5R.exe+`) | Chain | Code refs to the static |
  |---|---|---|
  | `0x286C2A8` | `+0x88 -> +0x48 -> +0x592` | 142 |
  | `0x2900BF8` | `+0x98 -> +0x48 -> +0x592` | 18 |
  | `0x2530FB0` | `+0x90 -> +0x48 -> +0x592` | 11 |
  | `0x293DB58` | `+0x148 -> +0x48 -> +0x592` | 23 |
  | `0x2901F58` | `+0x380 -> +0x108 -> +0x592` | 26 |
  | `0x2536F78` | `+0x18 -> +0x18 -> +0x592` | 10 (noisy outside battle) |

  Outside battle the chains read 0 or junk, so "at least two chains agree on 1..10" is a usable in-battle test
  (seen in two tester sessions). A "One More" keeps the same actor id. Also seen in the battle object: `+0x2B0`,
  `+0x2BC`, `+0x2C4` u32 count 0, 1, 2, 3 over the first four turns (turn or slot index, unknown which).
- **Traps:** `P5R.exe+0x293EEF8` pointed at the battle object in the first probe but has no code references. Don't
  use it. `0x1423F3E70` is a generic intrusive list head (nodes linked at +8, +0x10, +0x18).
- **Launching a copy:** with Reloaded-II (`Reloaded-II.exe --launch`), a copy outside a Steam library needs
  `steam_appid.txt` with `1687950`; Steam must be running and the account must own the game.
- **Saves:** `%APPDATA%\SEGA\P5R\Steam\<steam id>\`, shared by every copy of the game. Back it up before any test.

### Found while building the own-copies mod

All addresses are for the exe above. "Seen" means seen in the real game, "read" means read from the code only.

- **Sequences** (what the game is doing): 1 title, 3 load, 4 field, 5 battle, 7 event, 9 movie, 12 calendar, 14 Infiltration
  Log, -1 in between (seen).
- **A battle is deterministic enough for lockstep** (seen). Exchange three things and two copies stay the same: the battle
  dice, the final command of each turn (call site `0x1407123B2`, after the command is final and before it runs), and the turn
  order. The order is *not* made from the battle dice, so take the host's list at the start of every turn (`0x1406E9774`).
  A fight that is repeated from the same state gives the same actions (26 of 26).
- **Take over a unit** by replacing AI slot 3 (the menu or the party script) with the base version `0x140753F10`. Ending the
  turn in "think" leaves a script running and crashes later (seen).
- **Hold-up menu** answers: 5 all-out attack, 7 let them go, 9 and 10 the end of a talk (seen for 5 and 9).
- **Field scripts** are the best place to share things: six command tables at `0x14192E820`, context pointer `0x14293D008`.
  A command that returns 0 is asked again next frame, which is all it takes to make a script wait for the other players.
  Useful ones: chance `RND` 0.17, lists `SEL` 0.36 and 0.265, `CALL_CALENDAR` 0.25, `NEXT_TIME` 0.280.
- **Room ready:** the field asks `0x1410CB150` every frame before it opens the picture. Answer "not yet" there until everybody has
  the room, and all players see the same loading picture open at the same time (seen).
- **Shared state** (party, flags, items, money) is one block: `0x142851A90`, size `0x18118`. The date on screen is kept apart, at
  the task in `0x14286C2A8`, and does not follow when a guest takes over that block (seen).
- **Save folder** is built in two places, not one. Point both at a copy before the first frame, or the game writes options into
  the player's own folder. This went wrong once with a test copy, and a backup put it right.
- **The game opens a public Steam lobby by itself** after a load, for its own online features. A friend who was invited through
  another lobby is dropped then, so those features stay off in co-op (seen).
- **Windows:** with the window in the background the game stops. Both "lost focus" handlers have to be skipped for two copies on
  one PC (seen).
- **Starting small, then failing on the ordinary:** bots that jump straight into a room never touched the title menu, loading or
  saving, and the first real session broke exactly there.

## What we changed

### The own-copies mod

The code, its structure and how to build it are in [its repository](https://github.com/Claudingitup/persona-5-royal-coop). In short:
the host's game decides day, story, enemies and dice; friends play the party members who have joined; personas are handed
out by arcana; doors to other areas and chests belong to the host; time, travel and answers are votes; every scene waits for
the slowest reader; invites go through Steam.

Faults that real play and the tests found, and their causes:

| What players saw | Cause | Fix |
|---|---|---|
| The friend vanished as soon as a save was loaded | The game opens its own Steam lobby after loading | Its online features stay off in co-op (0.1.61) |
| Joker asleep in bed for the host, standing for the friend | The little scene is the rest of the bed's script, which only ran for the host | The friend runs the same script with the host's answers and dice, and takes back what it changed (0.1.65, not seen in the real game yet) |
| A character froze at some doors for up to 1.5 s | Joker's extra movements come from the game's own store the second time, not from a file | Read the name where the door asks for it (0.1.65, not seen in the real game yet) |
| A fight opened 5 s late for the friend | The opening waits for an enemy movement that loops for ever | Go on when it loops or stands still (0.1.65, not seen in the real game yet) |
| Every room took 2.5 s longer after a friend had restarted | The two copies counted fights differently | Send the host's count along (0.1.64) |

### The shared-screen prototype

1. **Turn ownership** (pure C#, `P5RCoop.Core`): players take party members round-robin, in the order the characters
   first act in each battle. Optional pins per character; Player 1 walks outside battle.
2. **XInput gate** (`XInputGetState` hook): the game sees only the tester's pad, as pad 0. Player N gets the Nth
   connected XInput pad. If the tester has no connected pad, every pad passes.
3. **Battle actor reader:** polls the six chains every 30 ms through `ReadProcessMemory` on the pseudo-handle
   (`-1`). It caches the result, so the input hook never touches game memory. It logs actor decisions, not raw
   reads.

Bugs on the way: see lessons 84 and 85 in [playbook/lessons.md](../../playbook/lessons.md). Details are in
[NOTES.md](NOTES.md).

## QA

### The own-copies mod

- **Bots in two copies of the real game on one PC** (24 to 26 December 2026, versions up to 0.1.60). Every action and every turn
  is compared between the copies. Examples: 75 of 75 actions the same over four battles; over 35 battles in all, a tour of 40
  town rooms, 12 movies, 8 confidant evenings, votes, new days, lost fights, loading and saving. Not every run passed at the
  first try, the later versions fixed what they showed.
- **Stand-in for the game** (`testbench/` in the mod's repository): a small program that maps the player's own exe, never runs its
  entry point, and plays the parts around the mod, with bots, lag, loss and cut lines. Last full run, version 0.1.65,
  2026-12-29: every copy ended by itself (exit code 0), 0 error lines, 0 stuck, with 2 and 3 players.
- **Real sessions** by two people in different parts of the world over Steam: 0.1.61, 0.1.62 and 0.1.64.
- **Not tested:** 0.1.65 in the real game, three or four players in the real game, anything after April, Linux.

### The shared-screen prototype

- Offline: `dotnet run --project P5RCoop.Tests` covers ownership rules, pad mapping and the actor tracker.
  32 passed, 0 failed (2026-10-30). This includes the exact turn order from the in-game probe.
- Offline replay: the six chains plus the vote, re-read from both probe sessions' snapshots, give the reported actor
  order (4/4 and 8/8).
- In game: one tester playtest on one PC, two XInput pads. The log shows Joker on pad 0, Morgana on pad 1, Ann on
  pad 0, then field on pad 0. No automated in-game test yet, so the QA level is `none`.

## How to play

**Own copies:** get the zip from the [releases](https://github.com/Claudingitup/persona-5-royal-coop/releases), the same version
for everybody, unzip it and start `Start P5R Co-op`. The friend clicks JOIN A FRIEND and waits in the main menu. The host clicks
HOST A GAME, presses F8, picks the friend and loads a save. The friend answers with F5.

**Shared screen:** not released. The prototype needs Reloaded-II, `reloaded.sharedlib.hooks`, a copy of the game and two XInput pads.

## Known issues

Own copies:

- Friends can only watch until a party member has joined in the host's save.
- Evening activities with their own screen (darts, making tools, shops) are only shown to the host.
- Climbing, hook and door movements of friends can look stiff.
- No other mods together with co-op. Only Steam 1.0.4.0, only Windows.

Shared screen:

- Keyboard and DirectInput pads are not gated. A pad in DirectInput mode cannot be Player 2; switch it to XInput.
- Only Player 1 walks outside battle.
- Streaming to a remote friend is untested. Steam Remote Play Together is not available for this game.

## Next steps

- Play 0.1.65 in the real game and look at the bed scene, the doors and the openings of fights.
- Three and four players in the real game.
- The story after April: Kasumi, the later palaces, the third term. Nobody has been there in co-op.
- Evening activities with their own screen for everybody.
- Shared-screen prototype: an in-game bot for the turn-rotation test (playbook rule 11), e.g. send pad states through the
  XInput hook and assert the logged tester.

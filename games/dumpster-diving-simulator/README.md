# Dumpster Diving Simulator (2026)

| | |
|---|---|
| Engine | Unity 6000.0.58f1, Mono, URP |
| Versions tested | Steam (app 3875750), game 1.2.8, Windows x64. `DDS.exe` SHA-256 `be8d3dcae49fb530784743cd3dadb39632d005a75c4a5348a1ed7a680cd1a866`, `Assembly-CSharp.dll` SHA-256 `98e6ef95c474d029bc6f9682c790e994981aae40531d8f8bcfe3ae429cacaf3b` |
| Projects | [Dumpster Co-op](https://github.com/Xerionty/dumpster-coop) (MIT). See `data/directory.yaml`. |
| QA level | automated |
| Last updated | 2026-12-25 |

## Where things stand

Up to four players can share one world over Steam with Dumpster Co-op 1.0.0: one wallet, the same
dumpsters, items, vehicles, quests and businesses. It passes a scripted suite with real copies of
the game on one PC. Real evenings over the internet are the thin part: people have played early
builds over Steam, not yet 1.0.0. Townspeople and traffic still differ per player.

## Existing work

None found on 2026-12-23, searched again on 2026-12-25: this directory and its issues, GitHub
repositories, and web search. Not checked: Discord, Reddit, and the listings on Nexus and ModDB
directly.

## How the game works (for co-op)

Observed in the code:

- No networking code in `Assembly-CSharp`. Steamworks.NET is included and started under the game's
  own app id, so a Steam lobby and `SteamNetworkingMessages` need no extra library.
- `SaveOrchestrator.Capture()` returns the whole world as one `SaveData` object; `ApplyPhase1` and
  `ApplyPhase2` restore it in named steps. Saves are JSON in `<persistentDataPath>/Saves_AS`.
- Most saved objects have a GUID, or are found by hierarchy path. Loose items have neither.
- The code assumes one player: many lookups of the first `FirstPersonController` and of
  `Camera.main`. Loot, traffic and customers use `UnityEngine.Random`, so running every PC in step
  is not realistic.
- `SteamBoot` can relaunch the game through Steam. A test copy has to prevent that, or it ends up
  in the real install.

Measured: capturing a new world takes about 10 ms and 14 KB compressed. A guest is in the world
about 7 seconds after joining. One copy uses about 4 GB of memory.

Present in the code but not in the world of 1.2.8: a parcel locker, the player's own shop, a notice
board and the ship. Ask a running copy whether something exists before building sync for it.

## What we changed

The host's world is the real one. Guests ask, the host applies and announces.

- **Joining and shared progress use the game's own save steps.** The host captures, the guest
  loads. Later changes send one part of the save and run only its step. Saving is blocked for guests.
- **Money travels as differences, not balances.** A guest sees the host's balance plus its own
  unconfirmed changes, so two purchases at the same moment neither lose nor create money.
- **Everything automatic runs on the host only:** rent, tax, sales, customers, merging of nearby
  bags, finished work at a table. Otherwise it happens once per player. The same goes for rewards:
  only the host finishes a quest.
- **Claims.** A dumpster, counter, workbench or object belongs to one player at a time. Things in
  someone's hands are hidden, not destroyed, so they survive a disconnect.
- **Personal entries stay out of shared records.** The quest record also counts cups of coffee and
  feeling rested; those are taken out before sharing and put back afterwards.
- **Values drawn on first use are drawn before sharing.** The condition of a found item was rolled
  on every PC, so friends saw different prices.
- **Two edits at once are merged.** The host numbers versions and refuses a change made without
  knowing the latest one; the guest combines both and sends again.
- **Sleeping needs everyone.** Lying down is a wish; the night passes when all agree.
- **The mod updates itself from the main menu,** after a click. See
  [shipping-to-players](../../playbook/shipping-to-players.md).

## QA

The suite is `tools/lab/test_coop.py` in the mod's repo. It drives real, isolated copies of the game
through files and compares both sides: wallet, objects and positions, quest record, vehicles,
listings, bids, doors, the stream. The `lag` groups repeat this with delay, jitter and loss. Four
players, and a guest who leaves while carrying something, have their own checks.

Last result, 2026-12-24 and 2026-12-25, on the exact file in the 1.0.0 release (one Windows PC,
localhost TCP): every group passed. Some of them:

```
wallet clock items hands dumpster                     34 of 34 checks passed
ownership vehicles scale truck tote hostonly          45 of 45 checks passed
ride jobs                                             60 of 60 checks passed
jobs2 market                                          63 of 63 checks passed
auction auction2                                      58 of 58 checks passed
stall                                                 33 of 33 checks passed
four                                                  28 of 28 checks passed
lag2                                                  56 of 56 checks passed
lag6                                                  58 of 58 checks passed
```

One check in `lag11` failed on the first run and passed on the next: its limit left no room for the
random donations the game gives a streamer. The limit was corrected; the mod was not changed.

Also run: 58 minutes of random play by two players (128 comparisons, no difference, on 0.1.15; the
co-op code is the same in 1.0.0), a late-game save, the installer (8 of 8), and a copy marked 0.9.9
that updated itself to 1.0.0 from GitHub.

By hand: two people played 0.1.1 over Steam and reported what went wrong. This does not raise the
QA level.

Not covered: Steam between two PCs in the automated tests, 1.0.0 over the internet, Linux.

## How to play

1. Everyone: close the game, unpack the zip from
   [Releases](https://github.com/Xerionty/dumpster-coop/releases/latest), run `install.bat`.
2. Host: load a world, press F8, open it to friends and invite them.
3. Friends: start the game and accept the invite.

Everyone needs the same game and mod version. Only the host's game is saved; back up your save first.

## Known issues

- Townspeople and traffic are not the same for everyone.
- With more than two people in one car, only one passenger is visible.
- The quest card shows in the host's language.
- After a game update co-op stays off until there is a new version of the mod.

## Next steps

- Townspeople and traffic: run them on the host and show copies to guests.
- A full evening of 1.0.0 over Steam, then an automated run between two PCs.
- Linux and Steam Deck: an installer exists, but nobody has tried co-op there.

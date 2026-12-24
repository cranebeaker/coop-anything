# Crackdown (2007)

| | |
|---|---|
| Engine | Xbox 360 game, statically recompiled to native PC code with the ReXGlue SDK |
| Versions tested | Xbox 360 retail disc (title ID `4D5307DC`) with Title Update 6, on Windows 11 |
| Projects | [Crackdown PC port, Co-op Edition](https://github.com/Mitchell-Monte/crackdown-xbox360-recompiled) (GPL-3.0), a fork of [saulob's PC port](https://github.com/saulob/crackdown-xbox360-recompiled) |
| QA level | automated (two real game clients on one PC, driven by bots); no full playthrough |
| Last updated | 2026-12-23 |

## Where things stand

Two people can play the campaign together on one PC, on two monitors or in split screen, with a controller each.
Each player runs their own copy of the game, and the copies are linked by the game's own System Link co-op. It has been
tested with bots for sessions of up to 65 minutes. Nobody has written up a full campaign played in co-op.

## Existing work

- **[saulob/crackdown-xbox360-recompiled](https://github.com/saulob/crackdown-xbox360-recompiled)**: the native PC
  port. It brings back the game's two-player online co-op, and since v1.1.0 its Local Network (System Link) co-op for
  two PCs. Its [v1.1.0 notes](https://github.com/saulob/crackdown-xbox360-recompiled/releases/tag/v1.1.0) say online,
  LAN and 60 FPS co-op have automated tests but had not been checked in a real match between two PCs.
- **[Co-op Edition](https://github.com/Mitchell-Monte/crackdown-xbox360-recompiled)**: the fork described here. It adds
  co-op on one PC, a resync that keeps the two copies in step, and a busier city.

## How the game works (for co-op)

- **Two-player co-op is in the original game**, online or over System Link. Both consoles simulate both players from
  shared inputs, and every simulation step sums the state into a checksum. A mismatch ends the session with
  "co-op error code 8".
- **The simulation is not fully deterministic between copies.** The crowd job, streaming and AI detail follow each
  copy's own camera.
- **Entities near nobody are put to sleep.** Each copy measures "near" from its own local player only.
- **It is lockstep, so the slower copy sets the speed of both.**

## What we changed

| Problem | Cause | Fix | Check |
|---|---|---|---|
| Error 8 after minutes of play | Several small differences: a swimming player's height, the camera, the lock-on target, crowd timing | Each copy owns its local player. Just before the checksum it publishes that player's state in shared memory, and the other copy takes it if its own version differs ([source](https://github.com/Mitchell-Monte/crackdown-xbox360-recompiled/blob/coop-edition/src/coop_resync.cpp)) | Turned player 2 by 0.3 rad and moved them 0.5 m on one copy only: both corrected on the next step, no error 8 |
| Error 8 came back once, 41 minutes into a run | The other copy hitched for longer than the resync's 100 ms wait, on a step that had drifted | The wait is now 5 s | 65-minute run: no error 8, no crash |
| About 15,000 corrections in 21,000 steps when the players split up | Each copy put the other copy's player to sleep, so that player simulated differently there | Player characters are never put to sleep in co-op, and the resync also carries the character's rotation | Same seed and settings: 0 corrections in 15,600 steps |
| The remote player aimed somewhere else | Each copy picked its own lock-on target for them | The owner's target is sent and linked to the same entity on the other copy | 14,500 steps: 0 corrections |

## QA

- **How:** two copies of the game on one PC. A script in the port's test settings works the menus, hosts and joins, then
  a bot walks, locks on, fires and throws grenades. Each copy logs every correction and the pacing every 10 seconds.
- **What passes:** no error 8, no crash, and the number of corrections.
- **Last run (2026-12-23, on port v1.1.0):** about 3 minutes at 30 FPS and 3 minutes at 60 FPS, 128 cars: 0 corrections
  and 0 network errors on both copies. The long runs above were on the v0.6.2 base.
- **Not tested:** a full campaign, online or two-PC play with this fork, and Linux.

## How to play

You need your own Xbox 360 disc and your own Title Update 6 package. No game files are included. Get the zip from the
[releases page](https://github.com/Mitchell-Monte/crackdown-xbox360-recompiled/releases). `HOW TO PLAY.txt` inside has
the steps.

## Known issues

- Co-op runs at 30 FPS by default. On a Ryzen 7 5700G with a GTX 1080, 60 FPS co-op ran at about half speed, because
  neither copy could hold 60.
- With the car limit at 255 and a very large crowd, 30 FPS co-op dropped to about 70% speed on the same PC.
- The resync covers the two players only. Pedestrians and cars can differ between the two screens.
- After a split forced on purpose, the remote player can keep needing corrections for the rest of the run.

## Next steps

- Play the whole campaign in co-op and write up what breaks.
- Sync the movement and contact state, so a copy recovers fully after a forced split.

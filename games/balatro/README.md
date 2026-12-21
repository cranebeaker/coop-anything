# Balatro (2024)

| | |
|---|---|
| Engine | LÖVE 11 (fused exe: `love.exe` + a zip of Lua sources), LuaJIT, luasteam |
| Versions tested | Steam, appid 2379780, build 17459173, version 1.0.1o-FULL, `Balatro.exe` SHA-256 `0d75fe164accf3312734d4b37ac98788dd15f0b8e4f9bb8b7f90c4e59de93f47`, Windows 10 x64 |
| Projects | [Balatro Duo](https://github.com/dobrodeetel/balatro-duo) (2-4 players on one PC and/or over the network, release 0.8.2), directory entry "Balatro Duo"; [BalatroCoop](https://thunderstore.io/c/balatro/p/GUANZHUTAFEI/BalatroCoop/) (LAN, same run), directory entry "BalatroCoop" |
| QA level | automated (bot clients, 16 scenarios incl. crashes, restarts, tag stacks, boss rerolls, a paused score count, ante vouchers and a second run in one session, plus per-feature runs for 3 players over LAN, giving, shared bank, the view and Steamodded) plus playtests to ante 8 (2 players) and with 3 players over Radmin VPN |
| Last updated | 2026-12-21 |

## Where things stand

Two to four people can play Balatro together with Balatro Duo: windows on one PC, players
joining the host by IP over a VPN or LAN, or both. Each player has their own run, the blind
score is shared, the host picks blinds. Players can give each other jokers, consumables and
playing cards, buy a shop joker for someone else, share one bank (optional), and watch a
live copy of another player's screen. It works alone (Lovely) or with Steamodded. Continuing
after a crash or restart works.

Playtesters played several 2-player sessions to ante 8 with a mouse and a DualSense, and
3-player sessions with two windows on one PC and a third player over Radmin VPN. A gamepad
in the window without focus is not covered by tests.

## Existing work

- [BalatroCoop](https://thunderstore.io/c/balatro/p/GUANZHUTAFEI/BalatroCoop/) 0.2.2 alpha
  (2026-10-13): two players in the same run, combined blind score, shared shop, separate
  decks, LAN over TCP 22122 (or a tunnel). Needs Steamodded and Lovely. No source repo or
  license listed.
- [BalatroMultiplayer](https://github.com/Balatro-Multiplayer/BalatroMultiplayer) (GPL-3): PvP
  (attrition, showdown, survival), not co-op. Needs Steamodded and Lovely.
- Balatro Duo (this write-up) is a different design: each player keeps their own run and only
  the blind is shared.

## How the game works (for co-op)

- `Balatro.exe` is a fused LÖVE exe; the Lua sources open with any zip reader.
  [Lovely](https://github.com/ethangreen-dev/lovely-injector) (`version.dll`) patches them at load
  time with pattern patches and can append whole files to `main.lua`.
- Score: `G.FUNCS.evaluate_play` computes `hand_chips*mult` at once and queues a non-blocking
  ease of `G.GAME.chips` behind the card-by-card animation (`state_events.lua` ~1044).
  Win check: `G.GAME.chips - G.GAME.blind.chips >= 0` in `update_hand_played` and
  `end_round`.
- Blind screen: `Game:update_blind_select` builds `G.blind_select` from
  `G.GAME.round_resets.blind_states`; `create_UIBox_blind_select` recomputes `blind_on_deck`
  from the states. The select and skip buttons are `one_press` (one click disables them).
- The next ante's boss is rolled at cash out (`reset_blinds`), so it is known from the shop on.
- Tags: pack tags fire on `new_blind_choice` in a loop that stops at the first tag that fires
  and runs again when the pack closes (`end_consumeable`). Two packs at once crash on close.
- Saves: `save_run` serialises `G.GAME` (plain tables kept) at nearly every state change;
  Continue calls `Game:start_run({savetext = ...})`, the same function as a new run.
- Secret hands become visible when played; their planets are "softlock" and only in the pool
  once the hand was played (`common_events.lua` ~2009).
- No netcode. The game uses SDL2 for gamepads; LÖVE follows `APPDATA` for the save folder,
  Lovely does not (pass `--mod-dir`).

## What we changed

All in [Balatro Duo](https://github.com/dobrodeetel/balatro-duo): `lovely.toml` (pattern
patches) and `duo_lang.lua` + `duo.lua` appended to `main.lua`; `BalatroDuo.json` + `smods.lua`
only give it an entry in Steamodded's Mods list. Details, root causes and every bug the tests
found: [NOTES.md](NOTES.md).

- 2-4 players, TCP 22123, one text line per message. The host listens; every other window
  or network player is a guest with one connection, and the host relays guests' messages
  (each carries its sender's id). Windows 2-4 on the same PC have their own save identity
  (`BalatroDuo/P2..P4`). Gamepads are split between windows on one PC (SDL background
  events), and an unfocused window ignores the mouse. A network player types the host's
  address in a join dialog (the game's own text field turns `0` into `O`).
- Shared blind score: own points go to the partner only after they counted into the own
  total. A won round waits for a partner hand that is still counting. Out of hands: wait for
  the partner without locking input.
- Host decides blinds. The guest follows skips by state and the host's boss from the shop on.
  Guest select/skip presses show on the host's screen as a wish.
- Boss rerolls on both sides (Director's Cut / Retcon button, Boss Tag): the one who rerolls
  pays, the partner takes the same boss (`boss` message), so both always face one boss.
- The ante is shared: Hieroglyph / Petroglyph on either side move both back (`ante` message).
- The blind screen shows the partner's skip tags under the own ones (sent in `sy`, with the
  Orbital Tag's hand).
- The score count: the game writes a hand's score with an ease whose end value is fixed when
  the hand is scored. Partner points are held back until the own ease has left the event
  queue, and points added during an ease shift its end value, so none are overwritten.
- Pack tags open one at a time on both sides: received tags go through the game's own
  `new_blind_choice` loop, and the guest follows a skip only once the game is idle.
- Options: shared hand levels (planets or all upgrades), both skip tags to both, shared
  secret hands (their planets enter the partner's pool).
- Continue after a crash: the co-op state is in `G.GAME.duo` (run id, current round score
  split, partner's secret hands). Each side sends its whole run position (`sy`). The side
  further along wins: the one behind catches up on its blind screen or joins the blind the
  partner is already in. A dead guest window is reopened by the host.
- Secret hand messages carry the run id, so a hand from the previous run cannot reach the
  next one.
- Giving: drag a joker, consumable or playing card (from the hand or from the deck window)
  and hold it over another player's plate. The card leaves the giver only once the receiver
  confirms, so a dropped connection neither loses nor doubles it. A shop joker can be bought
  for another player the same way. Host settings decide what may be given.
- Shared bank (off by default): `ease_dollars` is the only place the game changes money; each
  change goes to the others, and the host's total corrects drift once no money event is
  still queued.
- Viewing (Tab / gamepad Select): the own table is hidden and a copy of the other player's
  table stands in the same places, built with the game's own HUD, shop, blind screen and
  pack builders over a stand-in `G.GAME`, with all buttons cut. Cards are kept between
  snapshots so the engine animates their moves.
- Steamodded: modded decks, its booster state and scoring line are handled; players' mod
  lists are compared on connect.
- Long sessions: removed objects are taken out of `G.STAGE_OBJECTS` and `G.MOVEABLES`
  every 10 s (the game searches those lists linearly), which fixed a frame drop.
- Text in all 15 game languages (`duo_lang.lua`), using the game's own terms.

## QA

- `tools/run_all.ps1` in the mod repo: 14 scenarios, each two bot clients playing real games to
  the end of ante 2, logs compared by `tools/check_logs.ps1`. It checks selections, skips,
  targets, equal totals in every round, score sent only after counting, tags, levels and
  wishes.
- Scenarios: shop lag + planets, host shop lag + secret hands, tag stack (Double + Charm on
  both), guest wishes + slow guest, own decks, host killed at 110 s, guest killed at 45 s,
  both killed at 130 s, guest killed and reopened by the host, tag stack with bots sitting 6 s
  in each pack, boss rerolls on both sides, host paused 30 s while its hand counts, ante
  vouchers on both sides, a second run in one session. Any run also fails on `ERR two packs
  at once`.
- 0.6.0 (2026-10-27): 9/9 passed (46, 46, 41, 44, 39, 20, 25, 17, 25 checks).
- 0.6.1 (2026-10-29): scenarios 1-2 (46/46 each); a wish run (47/47); language screenshots
  (`tools/lang_test.ps1`, 15/15).
- 0.6.2 (2026-11-04): tag stack with slow packs 41/41, boss rerolls 46/46 (host at ante 1,
  guest at ante 2 paying $10; same boss on both at selection), scenario 1 46/46, host killed
  20/20. The two-packs detector fired on the 0.5.0 tag behaviour (`-OldNbc`) as a check.
- 0.6.3:
  - 2026-11-07: 13/13 passed (46, 46, 41, 48, 39, 20, 30, 17, 20, 41, 46, 40, 73 checks).
    The paused-count scenario with the 0.6.2 handling (`-OldEase`) fails 9 checks, e.g.
    host 171 vs guest 236.
  - 2026-11-12, after later changes: 12/13. The failure was the wish check (a wish sent
    while the host was still in the shop was dropped). After the fix, the wish scenario
    passed 4 runs in a row (48/48); the full suite was not run again.
- 0.6.4 (2026-11-16): second run in one session 44/44, secret hands 46/46.
- 0.6.5 (2026-12-02): 16/16 passed (46, 46, 41, 48, 39, 20, 30, 17, 25, 41, 46, 40, 73, 44,
  43, 41 checks). The full suite was not rerun after that.
- 0.7.x-0.8.2 (2026-12-02 to 12-11), per feature:
  - 3 players, the third joining over the LAN IP with its own save folder: 63/63;
  - joker, consumable and card giving 46/46;
  - shared bank with 3 players over the network 72/72;
  - shared bank with $3 landing 5 s late 50/50 (with the 0.8.1 behaviour it fails with
    `BANK fix` lines);
  - view of a pack 41/41 with a screenshot check;
  - Steamodded with view 39/39;
  - with a fast-scoring mod 39/39 (2 and 3 players, twice each).
- `tools/lang_test.ps1`: menu screenshots in all 15 languages.
- Long sessions are checked in the logs: `PERF` (fps, ms per frame, memory, object
  counts), `MOVE` (census of `G.MOVEABLES`), `PROF` (sampling profiler when the game
  update is slow), `LEAK` (UI elements taken out of the update).

## How to play

Download the zip from the [releases](https://github.com/dobrodeetel/balatro-duo/releases), run
`Install.cmd`, start Balatro from Steam, main menu -> CO-OP -> Play together (N windows).
Host: mouse and keyboard; other windows: one gamepad each.

Over the network: everyone with their own copy of the game and the same mod version joins
one VPN network ([Radmin VPN](https://www.radmin-vpn.com) was used in playtests) or a LAN.
The host turns on "Players from other PCs" and allows the firewall prompt; the others use
"Join by address" with the host's VPN address.

Without a second copy of the game: stream the guest window to a friend with a game streaming tool such as
[Parsec](https://parsec.app) (free for personal use) or
[Sunshine](https://github.com/LizardByte/Sunshine) + [Moonlight](https://moonlight-stream.org);
the friend's gamepad shows up on the host's PC and drives the guest window. Only the host needs
the game. Balatro has no Steam Remote Play Together (not among its Steam features).

## Known issues

- Frame drop in the gamepad window, fixed in 0.6.3.
  - Cause: in gamepad mode the game leaves the UI elements of removed boxes in
    `G.MOVEABLES`, mostly the Buy / Sell / Use buttons it builds under the focused card
    (`Card:hover` -> `card_focus_ui`). The game updates that whole list every frame: up to
    8000 entries, 40-60 ms a frame.
  - The mod takes them out every 10 s. A 107-minute playtest afterwards stayed at 60 fps.
  - Bots in gamepad mode did not reproduce it.

- Gamepad presses in the window without focus are not covered by tests.
- Steamodded over the network was bot-tested on one PC only; every player needs the same
  mods.
- A hand-level desync was reported once in a 0.8.1 playtest and not reproduced (likely Space
  Joker or Burnt Joker levels, which are shared only with `levels=all`).
- Continue and catch-up were bot-tested on antes 1-2 only.
- A side that continued an older save replays that round alone (the partner already finished it).
- Starting a second window from Steam while one runs opens it with the host's profile.

## Next steps

- Bot scenarios for higher antes.
- Joining without a VPN: Balatro's `luasteam.dll` has no networking (only overlay, rich
  presence and user stats), so Steam P2P would mean calling `steam_api64.dll` through FFI.
- Showing each player's cursor in the view; giving money.

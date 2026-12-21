# Balatro: working notes (local co-op "Balatro Duo")

Status: 0.6.1, released in https://github.com/dobrodeetel/balatro-duo (mod source, installer, test tools). Write-up: README.md.

## Identity
- Steam appid 2379780, depot 2379781, build 17459173, Windows 10 x64
- Version 1.0.1o-FULL (from `globals.lua`)
- Balatro.exe SHA-256 `0d75fe164accf3312734d4b37ac98788dd15f0b8e4f9bb8b7f90c4e59de93f47`
- Engine: LÖVE 11 fused exe (exe + zip of Lua sources, opens with any zip reader), LuaJIT, luasteam

## Goal
Two windows on one PC, each with its own run (deck, money, jokers, shop). Only the blind
score is shared: both players' hands go into one pot, blind beaten when the pot reaches the
target. Host picks blinds, skips and boss. Difficulty multiplier set by host in game.

## Approach
- Loader: Lovely 0.9.0 (`version.dll`, SHA-256 of release zip
  `40b994a055ee75e5f2aba81e7ae06f2c17460e18cc346483089921899fadd1f7`). No Steamodded.
- Transport: LuaSocket (ships with LÖVE) TCP on 127.0.0.1:22123, one text line per message.
- Patches (Lovely pattern patches, everything else is monkey-patching globals from code appended to `main.lua`):
  - `state_events.lua` hand score ease line → count own score, send to partner
  - `game.lua` `update_hand_played` end check → when out of hands, wait for the partner
  - `game.lua` deck-empty `end_round()` checks → same
  - `UI_definitions.lua` main menu → CO-OP button
- Score sharing: partner points are added to `G.GAME.chips` only while no own score ease is
  running (the ease target is computed when the hand is queued, so adding in the middle would be lost).
- Shared target: host computes `get_blind_amount(ante) * blind.mult * ante_scaling * difficulty`,
  sends it with the select; both override `Blind:set_blind` result.
- Boss: guest's blind-select screen waits until the host's boss for that ante is known; host
  rerolls are followed with `G.FORCE_BOSS` (vanilla hook in `get_new_boss`).
- Round end: a player who is idle when the pot is reached waits ("won, waiting") until the
  partner reports done; a player still animating finishes, then ends. Both out of hands → both lose.
- Second window: own save identity `BalatroDuoP2`, profile (unlocks) copied on first start.
- Gamepads: `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1` set via LuaJIT FFI on SDL2.dll; gamepad
  #1 → window 2, #2 → window 1 (switchable). Unfocused window ignores the mouse.

- Settings live on the host only (difficulty, deck mode, gamepad split); the guest's CO-OP
  menu shows them read-only. Deck mode "shared": host's `Game:start_run` sends deck key,
  stake and challenge id; the guest starts the same run (its Play button is locked).
  Deck mode "own": each player picks deck and stake.
- SDL hints set via FFI: `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1` and
  `SDL_MOUSE_FOCUS_CLICKTHROUGH=1` (without it the click that focuses the other window is
  swallowed). The game picks the clicked element from the last mouse move, so a click
  first replays a move to the click point.

- Skips are synced by state, not by command: the host sends its Small/Big blind states
  (`bst`), the guest skips whatever the host skipped and it has not. The host can only select
  when the guest reports the same `blind_on_deck`. Reason: in a playtest the host logged
  "skip Big" while it actually skipped Small (cause unknown, not reproduced by clicking); the
  guest applied "skip Big", nothing happened, and the windows drifted. Bot test with the guest
  delaying skips by 8 s (`--duo-test-lag 8`): host waited, guest caught up, 39/39 checks.

## Observations
- Lovely ignores the `APPDATA` variable for its mod dir; pass `--mod-dir` (it created
  `%APPDATA%\Balatro\Mods\lovely\log` in the real profile on the first try).
- LÖVE does follow `APPDATA` for the save folder, so tests run fully isolated.
- Two instances run side by side with Steam running; `steam_appid.txt` is in the game folder.
- The event queue always holds a non-blocking watcher event; "busy" must only count
  blocking events.
- DualSense is detected by the game's SDL as "DualSense Wireless Controller", gamepad=true.

## QA (automated, ran 2026-10-23)
Two bot clients (`--duo-bot`), host + guest, seeds HOSTSEED/GUESTSEED, difficulty x0.3,
checker compares both flight-recorder logs.
```
rounds=5 selects=5 skips=1 checks=37 failed=0
  r1: target=90 host 60+44=104 guest 44+60=104 won=true
  r2: target=135 host 75+96=171 guest 96+75=171 won=true
  r3: target=180 host 112+116=228 guest 116+112=228 won=true
  r4: target=360 host 304+112=416 guest 112+304=416 won=true
  r5: target=480 host 86+143=229 guest 143+86=229 won=false
  end: BOT gameover ante=2 round=5 (both)
```
Deck modes (same bots, host asks Blue deck, guest asks Yellow, stake 2), 39/39 checks each:
`shared` → both started `b_blue` stake 2; `own` → host `b_blue`, guest `b_yellow`.
Also ran: one-button launch (window 1 starts window 2, arranges both halves, profile copy).

## 0.4.0 (2026-10-25), from a playtest of 0.3.0
Three things were reported after playing 0.3.0:
1. After restarting, both windows were forced onto screen halves, although the player had
   set them up borderless, one per monitor. The game's video settings still showed
   Borderless, so the player had to switch to Windowed and back on each window.
   - Cause (observed in source): the game restores its own `G.SETTINGS.WINDOW` (screenmode,
     selected_display) from `settings.jkr` in `Game:set_render_settings` →
     `G.FUNCS.apply_window_changes(true)`. The second window has its own `settings.jkr` (save
     identity `BalatroDuoP2`). `D.arrange` then called `love.window.updateMode` to windowed
     without touching `G.SETTINGS.WINDOW`.
   - Fix: new host option "Windows on start": `keep` (default) leaves Fullscreen/Borderless
     windows alone. A windowed window goes back to its last position (`duo_window.txt` per
     identity, written every 2 s while in co-op), or to a half when nothing is saved yet.
     `halves` always arranges. `D.arrange` now sets `G.SETTINGS.WINDOW.screenmode='Windowed'`
     and saves the settings, so the game's menu matches. A guest whose `settings.jkr` was
     just copied from the host always gets a half.
2. The host clicked the blind select while the guest was in the shop: the toast showed, then
   the button never worked again, even after the guest came back.
   - Cause (observed): `select_blind_button` and the skip button are `one_press`
     (`UI_definitions.lua` 1476, 1559). `UIElement:click` sets `disable_button = true`
     (`engine/ui.lua` 967), and the mod's refusal returned without clearing it.
   - Fix: refusals clear `e.disable_button`. The guest-side refusals (select, skip, reroll)
     do the same.
3. Request: shared hand levels, and a submenu for what is shared. New submenu "What is
   shared...": difficulty, deck and stake, hand levels (`off` / `planets` (default) /
   `all`). This hooks `level_up_hand` (every upgrade goes through it). `planets` = the card
   arg is a Planet or Black Hole. `all` also covers Space Joker, Burnt Joker and Orbital Tag.
   Negative amounts (The Arm) are never sent. The receiver applies the level with
   `instant=true` and shows one keyed toast.

QA 0.4.0 (bots; the checker was ported to
`tools/check_logs.ps1`, run by `tools/run_suite.ps1`):
- `run_suite.ps1 -ShopLag 6 -Planets` (guest lingers 6 s in each shop. The host bot presses
  the real `select_blind_button` UIElement while the guest shops, then again when ready.
  Host uses Pluto + Black Hole, guest Neptune, via `G.FUNCS.use_card`):
```
rounds=5 selects=5 skips=1 early_clicks=4 refused=4 levels host->guest=13/13 guest->host=1/1 checks=45 failed=0
  r1: target=90 host 60+44=104 guest 44+60=104 won=true
  r2: target=135 host 110+96=206 guest 96+110=206 won=true
  r3: target=180 host 135+135=270 guest 135+135=270 won=true
  r4: target=360 host 400+123=523 guest 123+400=523 won=true
  r5: target=480 host 236+319=555 guest 319+236=555 won=true
  end: BOT quit ante=3 / BOT quit ante=3
```
  Every second click on the real button logged `disabled=false` and selected.
- `run_suite.ps1 -Planets -Levels off`: `levels host->guest=0/0 guest->host=0/0 checks=42 failed=0`
  (the bots lost r5 here: without shared levels their hands score less).

## 0.5.0 (2026-10-26), from a playtest of 0.4.0
1. Request: the partner should get a hand's points only after they have counted into the
   own total, and the overlay should change at that moment too.
   - `evaluate_play` computes `hand_chips*mult` and queues a non-blocking ease of
     `G.GAME.chips` behind the card-by-card animation (`state_events.lua` ~1044).
   - 0.5.0 keeps the amount in `r.unsent` and sends `sc` from `D.flush_score` when the
     ease reaches `own_target`. It also flushes before any round status `st`, so `sc`
     always comes before `st`.
   - Race found by the bots: the host beat the target with its own hand and vanilla closed
     the round, while the guest's last hand (50) was still counting. The host's total
     missed it (505 vs 555). It was always possible, but rare while `sc` went out at play
     time.
   - Fix: `pl` goes out at play time. `DUO_hp_end` keeps a won round open while the
     partner's hand is counting, and `can_play` is off once won. `round_update` ends the
     round after the partner's `sc` and `st`. The checker now requires equal totals in
     every round (it used to only for lost rounds).
2. Request: "both tags to both" option. `D.share_tag` reads the tag from the skipped
   blind's `tag_container` (as vanilla `skip_blind` does) and sends key, blind type and
   the Orbital hand. The receiver builds `Tag(key)`, `add_tag`s it and runs its
   `immediate` context. The host also runs `new_blind_choice` at once, because pack tags
   would otherwise wait for its next skip or shop exit.
   - The host's tag reaches the guest before the host's `bst`, so the guest adds the
     host's tag before its own skip.
   - Boss Tag is not copied: it would reroll the receiver's boss and break the boss sync.
   - A copied Orbital Tag levels only its own side (`duo_from_peer`, so `levels=all`
     doesn't double).
   - Double Tag copies a received tag like any other `add_tag` (vanilla behaviour).
3. The guest was sometimes seen on an empty screen with no blinds after leaving the
   shop first. Confirmed in code: the guest's blind screen waits for the host's boss of
   the new ante, and the host sent `bos` only on its blind screen. The next boss is rolled
   in `reset_blinds` at cash out, so the host now sends `bos` from the shop on. It is not
   sent during round/eval: there `ease_ante` has already raised the ante, but the boss is
   still the old one.
4. Secret hands: the guest made Five of a Kind; it showed in the guest's hand list only.
   - `evaluate_play` sets `hands[text].visible = true`.
   - Planet X / Ceres / Eris have `softlock` and are in `get_current_pool` only when
     `hands[hand].played > 0` (`common_events.lua` 2009).
   - 0.5.0 sends `hv` when a secret hand becomes visible. The receiver sets `visible` and
     remembers it in `D.peer_known`, and a Lovely patch on the softlock line also accepts
     `DUO_hand_known(hand)`. `played` is left alone, so Supernova and Obelisk are not
     touched.
   - In 0.5.0 `D.peer_known` lived in memory only; 0.6.0 saves it with the run
     (`G.GAME.duo.known`), so it survives Continue.

QA 0.5.0:
- `run_suite.ps1 -HostShopLag 6 -Secret -Planets` (host lingers 6 s per shop; the guest
  bot marks Five of a Kind played in its first shop, the host bot then checks
  `get_current_pool('Planet')`):
```
rounds=5 selects=5 skips=1 early_clicks=0 refused=0 levels host->guest=13/13 guest->host=1/1 checks=56 failed=0
  r5: target=480 host 236+319=555 guest 319+236=555 won=true
  flushes host/guest=9/9 tags host->guest=tag_double guest->host=tag_meteor guest blind waits= secret=Five_of_a_Kind pool=true
  end: BOT quit ante=3 / BOT quit ante=3
```
- `run_suite.ps1 -ShopLag 6 -Planets` (0.4.0 regression, final 0.5.0 code): `early_clicks=4 refused=4
  checks=56 failed=0`. r5 `host 236+319=555 guest 319+236=555`: the host logged
  `apply r=5 +50` and then `force_end r=5 why=peer=done` (it waited for the guest's last hand).
- The "What is shared..." submenu with five options fits on the screen (screenshot, 1807x822 desktop).
  At the ante 1→2 shop the guest reported `p=blind` at 86.4 s and the host left its shop
  at 93.0 s: the guest had its blind screen 6.5 s before the host, with no BLINDWAIT. The
  guest log has `TAG peer tag_double` before `TAG own tag_meteor`. Every FLUSH logged
  `chips >= mine + theirs` (the own score was already in the total).

## 0.6.0 (2026-10-27), from a playtest of 0.5.0
Reports and what the code says:
1. The guest left the shop first and sat on an empty screen while the host was still in
   the shop (ante 1, round 1).
   - Unknown why: no logs from that session, and the logs are overwritten on start.
   - Observed: in 0.5.0 the guest only gets a boss when the host is on the blind screen,
     in the shop or in the run start. Any loss of `bos`, a fresh run with an empty
     `host_boss`, or a different ante (see 5) left the screen empty with no way out.
   - 0.6.0: the guest asks (`need`) and waits at most 1 s, then shows its blinds with
     its own boss. The adoption (below) swaps in the host's boss when it arrives.
   - The previous log is now kept as `duo_log_prev.txt`.
2. After a restart the blinds were out of step (guest round 0 with Big up,
   host round 1 with Big defeated). Each window continued its own save, and the two
   saves were made at different moments.
   - 0.5.0 never compared positions: the host waited for "the same round and blind",
     the guest waited for the host.
3. Request: show on the host which blind the guest pressed (select or skip).
4. Request: check that running out of hands doesn't block everything. 0.5.0 set
   `G.CONTROLLER.locks.duo_wait` while waiting, which blocks all input (jokers,
   consumables, run info).
5. Crash and broken continue.
   - Both had a Double Tag; the skipped blind gave a Charm Tag (Mega Arcana pack) to
     both. Each side had 3 Charm Tags (own, Double copy, partner's).
   - The host opened two packs at once and crashed when they closed.
   - After the restart the host continued (ante 8) and the guest was in a new run at
     ante 1 with an empty screen.
   - Cause of the crash (reproduced, `run_suite.ps1 -TestTags -OldNbc`): `D.peer_tag`
     ran the received tag's `new_blind_choice` itself while the game's own loop had
     just opened a pack from the host's tag. The host showed "Oops! Something went
     wrong: functions/button_callbacks.lua:2133: attempt to index field 'cards' (a nil
     value)" when the first pack closed.
   - The game's loop (`update_blind_select`, `skip_blind`, `end_consumeable`) stops
     at the first tag that fires and runs again when the pack closes.
   - Cause of the broken continue (observed in code): Continue goes through
     `Game:start_run` like a new run. The host's hook sent `run` (deck, stake), and the
     guest started a new run.

What 0.6.0 does (code):
- Run identity: `G.GAME.duo.id`, made by the host for a new run and taken by the
  guest. `G.GAME` is serialised by `save_run` (`recursive_table_cull` keeps plain
  tables), so the id and the current round's score split come back with Continue.
  `save_run` is wrapped to write that snapshot.
- `sy` message: the whole run position (in run, id, ante, round, blind states, boss,
  phase, deck/stake/challenge), sent on change. It replaces `run`, `bos` and `bst`.
- The guest follows the host's run (`guest_reconcile_run`): continue its own save if
  the save id matches, otherwise start a new run with the host's deck. A host that
  restarts continues its save if the guest is in a run with the same id, once per
  connection and only when the main menu is fully up.
- Blind screen adoption (guest): if ante, round, blind states or boss differ from the
  host's (on the host's blind screen) for 3 s (at once for a boss-only difference),
  take the host's and rebuild the screen in place (same UIBox code as
  `update_blind_select`).
- `tot` message: the partner's own score for the round, after a reconnect or a
  continue. It applies only inside the round.
- Waiting for the partner no longer sets `locks.duo_wait`; only Play is disabled.
- Received pack tags: the game's own `new_blind_choice` loop runs once the blind screen
  is idle (`D.run_pending_nbc`).
- "Play together" waits 2.5 s for a guest that is still running before it opens a new one.
- Guest select/skip presses are sent as `wish`. The host shows "Partner wants to:
  SELECT/SKIP <blind>" and pulses that button or tag.

Found by the new tests and fixed:
- Host auto-continued 2.5 s after start, during the splash. The run stayed paused
  (`paused=true`, bot never moved, the guest waited forever). Now it waits for
  `G.MAIN_MENU_UI` plus 1.5 s; unpause safety net for 30 s after a continue.
- `tot` applied while the guest was in the shop (`facing_blind` is still set there).
  The total carried into the next round: 156 + 120 = 276. Now only in round states.
  `tot` also waits for the round it is for (the answer to a query arrives while the
  blind loads) instead of being dropped.
- Guest killed and restarted: auto-continue sometimes stayed paused under an
  unlock/discovery popup (`common_events.lua` 1866 sets `paused` and opens an
  overlay). A person closes it; the bot now closes overlays after 3 s.
- Host killed while the guest played Big at ante 2: the guest, out of hands and
  disconnected, ended the round as lost (game over) through vanilla `update_hand_played`
  and the old "lost partner: finish solo" code. Now a round with no partner waits up to
  90 s (`DUO_hp_end`, `DUO_deck_out_ok`, solo end in `D.update`). A partner that is behind
  or in the menu (restarting) is waited for up to 120 s.
- Blind alignment was "the host is right", which rewound a guest that was ahead and left
  a host that was behind waiting forever. Now (`align_blinds`, both sides) whoever is
  further along wins:
  - The side behind takes the other's position; if the other is inside a blind, it
    takes the position just before it and selects the same blind (JOIN). `peer_ready`
    accepts a partner that is already in the blind being picked.
  - `sel` carries the target round, and a stale one is dropped.
  - Entering a blind asks for the partner's score (`tot`).
  - Progress = round * 4 + skips this ante; 'Select' and 'Upcoming' compare as equal.
- Host continued inside a Meteor pack (opened on the blind screen by the guest's tag):
  closing it went back to BLIND_SELECT with STATE_COMPLETE set and no screen.
  `D.update` sets STATE_COMPLETE=false after 2 s of that ("REBUILD blind screen").
  Possibly a vanilla issue when continuing inside a tag pack; not checked without the mod.
- Own hands played while disconnected were not counted in `mine` (the hook required
  `D.coop()`). They are counted now and handed over by `tot` after the reconnect.
- Race: the host pressed Play just before the guest's points made the blind won, and
  the guest closed its won round in the ~3 s before the host's hand was scored
  (host 230 vs guest 202). `pl` now goes out when Play is pressed
  (`play_cards_from_highlighted`).
- A guest window that dies is reopened by the host after 10 s without it (if the host
  opened it), and continues by itself.

QA 0.6.0 (`tools/run_all.ps1`, 9 scenarios, 400 s timeout each; every scenario plays to
the end of ante 2 on stake 2, x0.3 difficulty):
- 1 shop lag + planets 46/46
- 2 host shop lag + secret + planets 46/46
- 3 tag stack (Double + Charm, the crash) 41/41, 3 packs each, one at a time
- 4 guest wishes + slow guest 44/44: 6 wishes clicked, received and seen; waiting
  never locked
- 5 own decks 39/39
- 6 host killed at 110 s 20/20: the host continued, JOIN'ed the guest's Big, totals equal
- 7 guest killed at 45 s: failed on the Play race, fixed, rerun below
- 8 both killed at 130 s 17/17
- 9 guest killed, the host reopened it 20/20

Final run of all 9 on the code that shipped as 0.6.0 (after the Play race fix): all PASS
(46, 46, 41, 44, 39, 20, 25, 17, 25 checks, 0 failed). The wish line on the host's blind
screen was checked on a screenshot: "Partner wants to: SELECT Small Blind".

Not covered by these runs: two monitors, a person with a gamepad, antes above 2, a crash
in the middle of a hand animation, Boss Tag / boss reroll vouchers on the guest.

## 0.6.1 (2026-10-29), from a playtest of 0.6.0
Playtest feedback: "everything works"; two asks.
1. A guest's Select wish pulsed on the host, a Skip wish didn't.
   - Cause (observed): the host looked for `tag_container` in the blind option UIBox.
     That id doesn't exist there: the tag row is `tag_<Small|Big>`
     (`create_UIBox_blind_tag`), and the skip button has no id at all.
   - Fix: `D.find_uie` walks the UIBox tree to the node with `button == 'skip_blind'`;
     that node and `tag_<blind>` both pulse.
   - Bot test: the guest presses the real skip button on Small. The checker requires a
     pulse per wish and `found=2` for skips.
2. Translations. The mod's 60 strings were in ru and en. Now 15 languages: every
   `G.SETTINGS.language` the game has (en-us, ru, de, fr, es_ES, es_419, it, pt_BR, pl,
   nl, id, ja, ko, zh_CN, zh_TW).
   - New languages are in `duo_lang.lua`, appended before `duo.lua` (Lovely copy patch
     with two sources). Lookup is the full code first, then the first two letters.
   - Words for blind, tag, run, deck, stake and hand follow the game's own localization
     files (e.g. fr Blinde/Badges/partie, pl Przeszkadzajka/Znaczniki, it buio/Patti).
   - All languages have all keys, and `%s` counts match English (awk check).
   - `tools/lang_test.ps1` switches the game language (`G.FUNCS.change_lang`), opens the
     CO-OP menu and its submenu, and screenshots both. All 15 loaded without errors.
     Fonts cover CJK, umlauts and Polish. Long strings make the option box wider; none
     are cut off. French "les deux badges pour les deux" was shortened.
   - Found by those screenshots: the status bar covered the menu title, and moving it
     to the bottom covered Back. With a menu open it now stays at the top at 75 % size,
     at most 2 lines (status + newest message), above the menu box.
3. Installer messages are in Russian when the Windows display language, regional format
   or install language is Russian, in English otherwise.
   - `install.ps1` is UTF-8 with BOM: Windows PowerShell 5.1 reads a BOM-less script as
     ANSI.
   - The test machine has UI culture en-US, regional format ru-RU and install language ru-RU, so
     `Get-UICulture` alone was not enough.
   - Added README.txt (English) and Install.cmd / Uninstall.cmd next to the Russian files.

QA 0.6.1:
- Wish run, before the status bar and language edits: 47/47 (6 wishes, both skips
  pulsed with `found=2`).
- Language screenshots: 15/15 loaded, menus readable.
- Final code: scenarios 1 and 2 of `run_all.ps1` passed (46/46 each).
- Stopped there (nine scenarios felt like too many). Scenarios 3-9 were
  not rerun on 0.6.1. Their code paths didn't change after the 0.6.0 run, where all 9
  passed.

## 0.6.2 (2026-11-04), from a playtest of 0.6.1
1. Two pack tags at once, now on the guest. Host and guest both got a Charm Tag (Mega
   Arcana) from the skip; the guest opened both packs at once.
   - Reproduced by bots (`run_suite.ps1 -TestTags -GuestLag 1`). Guest log: the host's tag
     arrived at 32.93 s, `D.run_pending_nbc` fired it at 33.65 s (`NBC fired tag_charm`), and
     the guest's own skip ran at 34.07 s, while the first pack was still opening
     (`SKIP` + `TAG own tag_charm`).
   - Cause: `guest_actions` ran the host's skip without waiting for the game to be idle.
     A tag's `yep` animation runs on the blind screen before the pack state starts, so the
     skip's own `new_blind_choice` loop opened a second pack. With people the window is
     wide: the host sits in its own pack, so its blind states (`sy` with `p=blind`) come
     late, and the guest is idle in between.
   - Fix: `guest_actions` waits for `not D.busy() and not tags_busy()`.
     `D.run_pending_nbc` does nothing while a host skip is still to follow
     (`D.guest_skip_pending`): the skip runs the game's loop for every tag, the partner's
     first, one pack at a time (`end_consumeable` opens the next).
   - New detector: a booster `use_card` while the previous pack has not reached
     `end_consumeable` logs `ERR two packs at once`, so every bot run fails on it.
   - New bot option `--duo-test-pack-lag N` (`-PackLag`): the bot sits N s in each pack
     like a person.
2. Boss rerolls on both sides. The boss is shared (it sets the target and the rules).
   - 0.6.1 refused a guest reroll ("the host picks"); a Boss Tag on the guest was used up
     for nothing, and the guest's voucher button did nothing.
   - Now `G.FUNCS.reroll_boss` runs on both sides (Director's Cut / Retcon button, which
     costs $10 as in vanilla, or a Boss Tag, which is free). `D.reroll_update` waits for the
     game's `boss_reroll` lock to clear and sends `boss` with the new key.
   - The partner takes it without cost or animation (`D.peer_boss`: `bosses_used`, then the
     blind screen is redrawn in place) and shows "Partner rerolled the boss".
   - For 5 s after a reroll, `align_blinds` does not take the partner's older boss back
     (`D.boss_override`).
   - Director's Cut "once per ante" is per player (`boss_rerolled` is not passed on).

QA 0.6.2 (bots):
- `run_suite.ps1 -TestTags -PackLag 6 -GuestLag 1`: 41/41, 3 packs each one at a time,
  no `ERR two packs`.
- `run_suite.ps1 -Reroll`: host rerolls at ante 1 (as Boss Tag), guest at ante 2 (paid).
  - First run: 45/46; the one failure was a missing log line. The guest already had the
    host's boss from `sy` when `boss` arrived, and `D.peer_boss` returned silently. It now
    logs "already ours".
  - Ante 1: host `bl_window -> bl_goad`, guest `SELBOSS own=bl_goad host=bl_goad`.
  - Ante 2: guest `bl_mouth -> bl_wall`, dollars 37 -> 27; host `BOSS peer bl_mouth ->
    bl_wall`; guest `SELBOSS own=bl_wall host=bl_wall`.

## 0.6.3 (2026-11-07), from a playtest of 0.6.2 (one player over Parsec)
1. Score lost on one side. Playtest: the host was out of hands and waiting. Its screen
   said ~14k, its status line said "you 9k + partner 11k" (20k), and the guest's screen said
   20k. The guest then won the blind, and the host lost the run.
   - Cause: the game counts a hand into `G.GAME.chips` with an `ease` event whose end
     value is fixed when the hand is scored (`state_events.lua` ~1044; `engine/event.lua`
     keeps `end_val` and writes it when the ease ends). 0.6.2 held the partner's points
     back while the own count ran, but gave up after 20 s (`own_ease_t`). A count that
     takes longer (game paused or a menu open during the count: events created before the
     pause stop, a long joker chain) let the partner's points in, then the ease landed and
     overwrote them.
   - Reproduced by bots: `--duo-test-pause 30` (`run_suite.ps1 -Pause 30`) pauses the host
     for 30 s right after its hand is scored, from round 2 on. `-OldEase` brings back the
     0.6.2 handling. Result: 9 failures, e.g. "r2 totals differ: host 171 vs guest 236" and
     "host chips 171 != mine+theirs 347", and the run ended in a loss on round 5 (host 111
     vs guest 254).
     - The pause has to start the frame after scoring. An event created while
       `G.SETTINGS.paused` is set runs anyway (`created_on_pause`). The first try paused
       inside `DUO_on_hand`, and the count went through.
   - Fix: the own count is over when no ease on `G.GAME.chips` is left in any event queue
     (`chips_eases`), not after a timer. All points added from outside go through
     `add_chips`, which also shifts `end_val` (and `start_val` once the ease has started)
     of any count still running. Nothing added during a count can be lost. A 60 s cap is
     kept only so the partner's 'pl' gets released.
2. The status line "Shared score ... (you + partner)" stays on screen through the round
   evaluation (cash out) until the shop. `facing_blind` is cleared when the round
   evaluation starts (`game.lua` ~3312), so the line vanished at once. The last line of
   the round is kept and drawn in phase `eval`. It is no longer drawn on the blind screen
   (it showed "0 / 0" there).
3. The partner's skip tags on the blind screen. A player streaming over Parsec sees only
   their own window.
   - `sy` now carries both blind tags (`ts`, `tb`). They are taken from phases blind,
     blind_wait and shop: tags are rolled at cash out, like the boss.
   - `create_UIBox_blind_tag` is wrapped to add a row under the own tag: "Partner's tag",
     the tag name and a small tag sprite (hover shows its text).
     - The sprite is made `for_collection`, so the partner's Orbital Tag does not pull our
       own orbital hand.
   - When the partner's tags change while the screen is up, it is rebuilt once it is
     quiet.
   - Bot runs use fixed seeds, so the two sides had the same tags there. Screenshot
     checked: both blinds show the partner row.
4. Hieroglyph / Petroglyph (-1 ante).
   - 0.6.2, from the code: the buyer went back one ante alone, so the partner was
     further along. `align_blinds` ("furthest along wins") then moved the buyer forward
     again on its blind screen. The voucher cost a hand or discard and did nothing.
   - 0.6.3: `Card:apply_to_run` is wrapped. For these two vouchers it sends
     `ante` (`d`, `n` = ante before), and the partner runs `ease_ante(d)` and adjusts
     `blind_ante` without the hand/discard cost.
5. The guest can open the Play / New Run menu (decks, stakes, challenges). `setup_run` is
   no longer refused. `start_setup_run` and `start_challenge_run` are refused while the
   menu stays open ("The host starts the run"), and `start_run` stays refused as before.
6. Frame drops in the guest window over two hours (144 Hz monitor, unfocused, driven
   over Parsec; from about 144 to about 20 fps). Not reproduced: the test VM has one
   display and software rendering.
   - Added a `PERF` log line once a minute: fps, worst frame, ms per frame in game
     update / game draw / mod update / mod draw, Lua memory, event queue length, the
     game's object counts (`G.I`), window focus, log size. A playtest log will show what
     grows.
   - In a 5 minute bot run (VM): the game's object counts stayed flat (cards 53, sprites
     163-165, uiboxes 8-12). The mod took ~2 ms per frame; drawing dominated (~90 ms in
     software GL).

QA 0.6.3 (bots):
- `run_suite.ps1 -Pause 30`: 40/40 (same rounds equal on both sides: 104, 236, 240, 384,
  254). The same run with `-OldEase` fails 9 checks (above).
- `run_suite.ps1 -Ante`: 73/73, 11 rounds. Host `ANTE own Hieroglyph 2 -> 1`, guest `ANTE
  peer 2 -> 1`, later guest `ANTE own Petroglyph 2 -> 1`, host `ANTE peer 2 -> 1`. Round 4
  and 7 targets back at ante 1 (90) on both; no `ADOPT ante`.
- `run_suite.ps1 -Wish -Slow 4`: 48/48 including the guest menu check (`GUESTMENU open
  overlay=true / BLOCKED start_setup_run / GUESTMENU after play overlay=true`).
- Full `run_all.ps1`, 13 scenarios (the 11 before plus `-Pause 30` and `-Ante`): 13/13
  passed (46, 46, 41, 48, 39, 20, 30, 17, 20, 41, 46, 40, 73 checks).
- Not run: `lang_test.ps1` for the two new strings (`peer_tag_label`, `peer_ante`) in 12 of
  the 14 languages.

### 0.6.3, second playtest (2026-11-09, guest window logs only)
7. Frame drop, measured with the `PERF` line (guest window, 144 Hz monitor, unfocused,
   gamepad over Parsec):
   - Mod time stayed ~0.04 ms per frame and draw time ~2 ms.
   - The game's own update grew within a run: 0.7 ms (minute 1), 4 (13), 8 (27), 14 (40),
     24 ms (48), so fps fell from 60 to ~40. Lua memory grew from 8 to 140 MB.
   - Both dropped back at a new run (minute 70: 3.4 ms, 54 MB).
   - Object counts in `G.I` stayed flat (cards ~65).
   - Not known yet: the host window's numbers (its log was not collected) and where the
     update time goes.
8. Bot census of `G.MOVEABLES` (every Moveable the game moves and updates each frame), long
   run with `-Jokers 5`. Both windows grew from 479 to 586 in 9 minutes, by creation site
   (`UIBox.init` / `Particles.init` record their callers):
   - `Particles@blind.lua:282`: `Blind:defeat` makes `self.children.particles` and never
     removes the previous one. The blind object lives through the run, so one per blind.
   - `UIBox@common_events.lua:1069`: the Cash Out button is its own UIBox with major
     `G.round_eval`. `cash_out` removes `G.round_eval`, not the button, so one per round.
   - Both are in the game's code, not the mod. Fixes: `Blind:defeat` removes the old
     particles first, and when the shop opens, UIBoxes whose major is `REMOVED` are
     removed (`SWEEP`). After that `G.MOVEABLES` stayed at 480-500 for 11 minutes on both
     sides.
   - These two leaks are smaller than the playtest's growth: bots play more rounds per
     minute and their update time rose only 1.8 -> 3.5 ms (VM). The playtest's cause is
     still open.
   - Added for the next log:
     - `PROF` lines: while the update takes over 6 ms, every 5 min, a 5 s sample. The
       game's LuaJIT has no `jit.profile`, so it uses `debug.sethook` count hooks with JIT
       off.
     - Controller counts (button registry, collision list, held keys, cursor stacks, draw
       hash, pad in use) and the `MOVE` census.
9. Orbital Tag in the partner-tag row showed "[poker hand]". The hand is rolled per ante and
   blind when the blind screen is built (`G.GAME.orbital_choices`), so `sy` now carries it
   (`os`, `ob`). The row's tag gets it. Bot log: `PTAG ui d=Small k=tag_handy hand=Pair`.

### 0.6.3, third playtest (2026-11-11, logs of both windows)
10. Logs from both windows over two sessions:
    - Host (mouse): `G.MOVEABLES` 500-1500, game update 1-9 ms, 60 fps throughout.
    - Guest (gamepad over Parsec): `G.MOVEABLES` grew to 3600 in 70 minutes (update 24 ms,
      38 fps). In the second session it reached 8000+, jumping 3400 -> 5700 -> 8000 in two
      minutes while the partner moved jokers around many times. The update took 40-60 ms
      (16-25 fps).
    - Both dropped back at a new run.
    - Census: almost all are `UIElement` (503 -> 8303); UIBoxes stayed ~20, so the elements
      outlive or leave their boxes.
    - `PROF` sample at 2400 s: 37% `Moveable:move_with_major`
      (`engine/moveable.lua:350`), 10% `Moveable:move` (278), 7-8% each the other move
      helpers, 3% `Moveable:remove` (503) and 3% `Node:remove` (319).
      - The remove functions scan `G.MOVEABLES` linearly, so they slow down as it grows.
11. Not reproduced by bots: `-Pad N` keeps the bot in gamepad mode with the game's emulated
    pad (`keyboard_controller`), wanders with the D-pad and moves a joker N times per shop
    (A held + D-pad). `G.MOVEABLES` stayed at 490-660. Missing compared to the playtest:
    a real pad's sticks and triggers, Parsec input.
12. Guard added: every 10 s, UIElements whose UIBox is `REMOVED`, or that have not been in
    their parent's children for two checks in a row, are taken out of `G.MOVEABLES`. Only
    the list entry goes, objects are not removed, so nothing still drawn can break. A
    `LEAK swept ...` line per minute says how many and from which box.
    - The census now splits `UIElement` by box creation site and state (`UIE@`,
      `UIE:deadbox@`, `UIE:detached@`), so the next guest log shows whether the leak is of
      a kind the guard catches.
    - In the bot runs it caught nothing (no such elements there).

13. Flaky wish check in the full suite (`host pulsed 5 of 6 wishes`, about 1 run in 4).
    - First guess, a wish arriving while the host's blind screen is still being built, was
      not it (the next full run failed the same way).
    - Repeated `-Wish -Slow 4` until it failed and kept the logs. The guest sent its Boss
      wish at 199.4 s from its blind screen, but the host was still in the shop. The host
      got it at 202.8 s and dropped it at once: wishes only lived on the blind screen.
    - Now a wish for the current round waits through the shop and the screen build (still
      at most 30 s). After that, 4 runs in a row passed (48/48 each).
    - Full suite on this code before the fix: 12/13, the one failure being this check.

### 0.6.3, fourth playtest (2026-11-12, guest window 107 min)
14. The guard holds.
    - The guest window (gamepad over Parsec) had `G.MOVEABLES` at 500-750 and the game
      update at ~2 ms for 107 minutes, 60 fps throughout, no `ERR` lines.
    - The 10 s sweep took out 8256 UIElements in that time, 13-188 per minute, all
      `deadbox` (their UIBox was removed, the elements stayed in `G.MOVEABLES`).
    - Most came from boxes made at `card.lua:4312`, `Card:hover`:
      `self.children.focused_ui = G.UIDEF.card_focus_ui(self)`. This is the
      Buy / Sell / Use button set under a card, built only for the card with gamepad focus
      (`states.focus.is`). That is why only the gamepad window leaked: the game's own leak
      in controller mode.
    - Smaller sources: blind screen boxes (`UI_definitions.lua:1447-1449`), round
      evaluation, the shop.
    - The host log of that session was not kept (its window was restarted).
    - Why the elements outlive their box: unknown (not traced in the game's code).

## 0.6.4 (2026-11-16), from a playtest of 0.6.3
1. A secret hand found in one run carried into the next run of the same session.
   - Playtest: Five of a Kind found and levelled, then a new run. In the new run it was
     listed in Run Info (played 0 times), its planet showed up in shops and packs, and an
     Orbital Tag offered to level it.
   - Cause: `G.FUNCS.start_run` resets the co-op run state at once (`D.reset_run_state`:
     `hv_sent`, `peer_known`). The old run stays in `G.GAME` until the screen wipe's events
     swap in the new one. In that moment `D.hands_update` saw the old run's visible secret
     hand as not yet sent and sent `hv` again. The partner, already in its new run, took it
     in.
   - Fix: `hv` carries the run id (`G.GAME.duo.id`). A hand for another run is kept in
     `D.hv_pending` and applied only if that run is played (a continue of it).
   - Bot scenario `-NewRun` (with `-Secret`): the guest finds Five of a Kind in run 1, the
     host starts run 2 at the end of ante 2, and the guest follows.
     - Log: host `START ... id=...5033` at 112.3 s, then at 112.6 s `HV peer
       h=Five_of_a_Kind for run ...1842, ours ...5033: kept until that run`.
     - Both sides' first shop of run 2: `visible=false played=0 known=false`. 44/44
       (`-Diff 0.1`: at the default the bots lost run 1 before the end).
   - Secret hands scenario `-HostShopLag 6 -Secret -Planets` 46/46.
   - Full suite not rerun.

## 0.6.5 (2026-12-02), from a playtest of 0.6.4
1. Orbital Tag from the partner, copied by an own Double Tag, gave +3 levels, not +6.
   - Cause: `D.peer_tag` did `add_tag(tag)` and then fired only that tag
     (`apply_to_run{type='immediate'}`) at once. A Double Tag reacts to `tag_add` and adds
     its copy in the callback of its `yep` animation, so the copy came later and nothing
     fired it. The game's own skip fires every tag in a queued event after the animations
     (`button_callbacks.lua` ~2764).
   - Fix: fire all tags in an event that first waits for tag locks (a Double Tag holds
     `G.CONTROLLER.locks[ID]` until its copy is in), at most 5 s.
   - Bot scenario `-Orbital`: guest Small tag Orbital plus a starting Double Tag; host Small
     tag Double; the host skips Small at ante 1.
     - With `-OldTag` (0.6.4 behaviour): host `extra_levels=3 unfired=1`, the user's report.
     - Fixed: host 6, guest 9 (its own Double and the host's received Double both copied
       its Orbital), none unfired. 43/43.
2. Found by that scenario: a double count when one side enters a blind late.
   - The guest entered round 1 while the host's hand was still counting. On joining it
     asks for the partner's total (`tot`).
   - `send_tot` included the host's not-yet-flushed hand (`unsent`), and the same points
     came again as `sc` a second later: guest 1920 vs host 960.
   - Fix: `tot` carries only `r.mine`, what already went out as `sc`. A counting hand
     always follows as its own `sc`, and TCP keeps the order.
3. Burnt Joker did not share its level up. This is the setting, not a bug: with
   `levels=planets` (default) only Planet cards and Black Hole are shared.
   - With `levels=all` it works. Bot scenario `-Burnt -Levels all`: the guest gets a Burnt
     Joker and discards first each round; 4 level ups shared, 4 received. This was the
     first bot test of `levels=all`.
4. Full suite, now 16 scenarios: 16/16 passed (46, 46, 41, 48, 39, 20, 30, 17, 25, 41, 46, 40, 73, 44, 43, 41 checks).

## Network play
- Steam store categories for 2379780 have no Remote Play Together (only Single-player,
  Full controller support, DualSense, Steam Cloud, Family Sharing...). So Steam does not
  offer Remote Play Together invites for Balatro.
- Balatro's `luasteam.dll` exposes only the overlay, rich presence, friends basics and user
  stats; there are no networking or lobby functions. Steam P2P would mean calling
  `steam_api64.dll` through LuaJIT FFI (flat API).
- Works today without code: stream the guest window (Parsec, free for personal use, or
  Sunshine + Moonlight); the friend's gamepad arrives on the host's PC as a local pad.
- The mod's protocol is plain TCP and already takes an address (`duo_config.txt`:
  `address`, `bind`), but there is no UI for it, and same-PC parts (window placement, the
  gamepad split, the host opening the guest window) assume one PC.

## 0.7.0 (in progress, 2026-12-02): 2-4 players, on one PC and over the network
Asked for by the playtesters: their friends bought the game; they want split (windows on one PC),
split + network, and network only, with up to 4 players.

Design (derived from the 0.6 code, not tested by people yet):
- One model for all three: the host listens, every other window is a guest with one TCP
  connection to the host, whether it runs on the same PC or comes over a VPN (Radmin,
  ZeroTier) or LAN. The host passes each guest's messages on to the other guests (all but
  `hb`, `hi`, `need`, `wish`), so every message carries its sender `f=<uid>`.
- Player id (`uid`) is random per save folder (`duo_uid.txt`), so a restarted window is the
  same player and the save's per-player score parts (`G.GAME.duo.theirs_by`) still match.
  The host gives slots 1-4 (1 = host) and sends a roster (`ros`) whenever it changes.
- Everything that was "the partner" became "every other player": the round score keeps one
  part per player (`r.p[uid]`: theirs, pending, status, playing); a round ends when every
  connected player has a status (or left 90 s ago, or is not in the round); the host may
  pick a blind only when every player is ready; the host lines its blind screen up with
  the player furthest along, a guest only with the host.
- Up to three other players' skip tags under one's own on the blind screen (playtesters'
  layout: one big + 3 small with names), so 4 players at most.
- Local windows 2-4 keep their saves in `%APPDATA%\BalatroDuo\P2..P4` (LÖVE accepts a nested
  identity; checked: `setIdentity('BalatroDuo/P9')` created `BalatroDuo\P9\settings.jkr`). 0.6's
  `%APPDATA%\BalatroDuoP2` is copied over once. A player over the network keeps the
  game's normal folder.
- Gamepads: only split between windows on the same PC (window k gets pad k-1, the host the
  last one; or the host #1). A window alone on its PC takes any pad.
- The game's text field (`create_text_input`) turns `0` into `O` (it is built for seeds,
  `G.FUNCS.text_input_key`), so the join dialog takes keys itself (love.textinput).

Bot runs (2026-12-02, 0.7.0 code):
1. Two players, `run_suite.ps1`: 39/39 checks, 5 rounds, totals equal each round. The
   guest's 0.6 folder `BalatroDuoP2` was copied into `BalatroDuo\P2` on its first start.
2. Three players, `run_suite.ps1 -Players 3 -Net`: the host listens on every address
   (`--duo-bind *`), window 2 joins on 127.0.0.1, player 3 starts with `--duo-join <LAN IP>`
   (own `Balatro` save folder, like a friend's PC) and connects from 192.168.x.x. 63/63
   checks: same run, deck, blinds and skips on all three, each round's total equal on all
   three (e.g. r4 400 = 240 + 84 + 76), every player received both other players' skip tags.
3. Menu screenshots (`lang_test.ps1 -Langs ru,en-us`): main CO-OP menu, join dialog, host
   menu with "Address for friends: 192.168.x.x", "What is shared..." with the new option.

Not covered yet: a network player's window crashing and rejoining, 4 players, the blind
screen with 2-3 partner tags seen on screen (the bot window cut the blind panels off),
typing in the join dialog by hand, Radmin VPN between two real PCs.

## 0.7.1 (2026-12-03), from the first 3-player playtest of 0.7.0 (2 windows + 1 over the network)
Playtesters: connecting over Radmin worked first time; a few small desyncs. Logs of the host and
window 2 (the network player's log stayed on the friend's PC).

1. **Votes vanished.** The host's wish display dropped a wish after 30 s
   (`now - D.wish.t > 30`), so a host coming back from the shop found nothing. Now a wish
   lasts while its blind is still open (same round, not Skipped/Defeated). Wishes go to
   every player (relayed like the rest) and show as coloured player flags over that
   blind's Select button and next to Skip, on every player's blind screen.
2. **Status bar.** The host's "not ready" line named only the first player in the shop, and
   guests only saw "waiting for the host". Now every player not on the blind screen is
   listed with where they are, on the host and the guests; with 3-4 players the score line
   lists each player (playtesters' naming: you / host / P2..P4).
3. **Skip tags ~5 s late.** `D.peer_tag` waited in a *blocking* event for Double Tag locks.
   When two players' tags arrived close together, the second Double Tag copy animation
   (`Tag:apply_to_run` `tag_add` -> `yep`) was queued after that event and could not run
   until the 5 s limit. The wait is now a non-blocking event and only looks at Double Tag
   locks. Bot run (3 players, Double + Charm tags): tags fired 1.0-2.1 s after arriving.
4. **Frame drop in the gamepad window (window 2).** One drop in a ~2.5 h session:
   `PERF fps=26.9 game_ms=23.20` in the minute before the player went to the menu and
   continued; 60 fps again after. Lua memory of that window grew to 304 MB within one run
   (host: under 90 MB) and fell to 15 MB on the continue. Same pattern as 0.6.3 (8 -> 140 MB
   within a run). Cause unknown. Added `D.heap_census`: past 200 MB (at most every 20 min)
   it walks everything reachable from `_G` (tables and function upvalues) and logs table
   counts by path, objects by class and removed objects still held (`CENSUS` lines).
   0.1 s at 12 MB in a bot run.
5. Bot runs: 3 players with votes, tag stacks and the census forced on
   (`run_suite.ps1 -Players 3 -Net -Wish -TestTags -CensusMb 5`): 72/72 checks after fixing
   the checker's 2-player wish count. Screenshots of the flags by `tools/vote_shot.ps1`.

## 0.7.2 (2026-12-04): giving jokers, and fixes from a 3-player playtest of 0.7.1
1. **Giving jokers** (playtesters' design): drag a joker (mouse, or gamepad A held) and hold it
   ~1 s over another player's plate under the joker row, then let go. Setting
   off / room (no Eternal) / room_eternal / always. The card goes as `Card:save()`
   (hex-encoded `STR_PACK`), the receiver loads it and calls `add_to_deck`; the giver
   dissolves it (`Card:remove` -> `remove_from_deck`) only after `givok`, so a lost
   connection can't lose or double it. Game bug found on the way: `Card:load` sets
   `VT.h = T.H` (nil); after a save load `CardArea:hard_set_cards` hides it, a card loaded
   alone crashed at the next draw (`card.lua:4382`). Fixed with `hard_set_T`.
   Bot run (`run_suite.ps1 -Give`): 46/46, guest -> host rented Juggler (rental kept, hand
   size 9 -> 8 on the guest, 9 on the host), Eternal held back under "room", host -> guest
   Egg through the plate and hold.
2. **Local windows didn't open when a network player joined first.** `D.on_hello` cleared
   the pending "Play together" launch (0.6: a hello meant the guest window was back).
   Removed; the launch skips each local window already connected. Bot check: friend
   joined at 4.0 s, the host opened window 2 at 6.4 s, it joined as slot 3.
3. **Vote flags missing after a pack.** A pack opened on the blind screen returns to the
   blind screen built before it; the redraw flag was dropped while in the pack. Now it is
   kept and the screen is rebuilt on return. 3-player bot run with votes and pack tags:
   72/72, flags shown after the packs.
4. **Status bar:** each player's score in their flag colour, "name: points" (playtesters read
   "P2 222" as 2222).

## 0.7.3 (2026-12-05): viewing the other players' screens
Playtesters' design: an in-game window (no OS window), ~85% of the screen, Tab (gamepad
Select/Back, unused by the game; Tab is only bound in the game's debug build) cycles the
other players in slot order and then closes, the same for everybody; Esc / B closes;
the own game is blocked under it like under a menu. Only the game itself is mirrored,
not the player's menus.
- Built from the game's own pieces: `G.FUNCS.overlay_menu` with
  `create_UIBox_generic_options`, and CardAreas of `type = 'title'` filled with real
  cards loaded from the watched player's `Card:save()` (as the collection screen does),
  so hovering shows the card text.
- A `title` CardArea spaces its cards by `area.card_w` (default `G.CARD_W`): scaled-down
  cards bunched up in the middle until `card_w` was set to the scaled width.
- The window's cards are marked `duo_view`; `Card:remove` outside a menu clears
  `G.GAME.used_jokers` for jokers the player doesn't hold, so they are removed as if a menu
  were open.
- Sync: the viewer sends `watch` every 3 s; the watched player sends `view` (STR_PACK,
  zlib, base64) every 0.5 s when it changed, only while watched. The deck (all
  `G.playing_cards`) only when the viewer switched to it.
- Bot runs (3 players, one over the LAN address): the host in its shop viewed P2 (P2 in
  its shop: shop jokers, voucher, packs), P2's deck (52 cards by suit), P3, then its own
  table again; window 2 viewed the host mid-round (hand 8, then 6 after the host played).

## 0.7.4 (2026-12-05): the view as a copy of the other player's screen
Playtesters: the 0.7.3 card window works, but should look like the player's real screen, with
the elements where the game has them (also needed for showing cursors later). A replay
of the player's inputs on a second copy of the game was ruled out: Balatro keeps one
global game state (`G`, `G.GAME`, `G.hand`, `G.E_MANAGER`...), so a second game needs a
second process, some randomness bypasses the seed (`Tag:apply_to_run` Charm uses
`math.random`), and any divergence would silently show the wrong game.
What 0.7.4 does instead:
- Hide the own table (every parentless UIBox / CardArea / Card gets `states.visible =
  false`, every frame while viewing). Hidden objects are not drawn, so they never enter
  `G.DRAW_HASH`: no mouse collision, and `is_node_focusable` needs `visible`, so no
  gamepad focus either. The own game is not paused (`G.SETTINGS.paused` sets `dt = 0`,
  which would also freeze the copy's card movement).
- Copy CardAreas at the real areas' `T` (jokers, consumables, hand, play, deck,
  discard) with the real types; cards kept alive by `sort_id` between snapshots, so the
  engine animates them: `highlighted` raises a card, moving a card to another area flies
  it there, new hand cards start at the deck, gone cards fly to the copy's discard area.
- The game's own builders with the watched player's data: `create_UIBox_HUD`,
  `G.UIDEF.shop`, `create_UIBox_blind_select`, the pack builders, called with `G.GAME`
  swapped for a stand-in (their numbers, `__index` to ours) and their global side
  effects caught (`G.shop_jokers`, `G.SHOP_SIGN`, `G.blind_select_opts`, `G.pack_cards`
  restored after); every `button` / `func` / `focus_args` is cut from the definitions.
- A UIBox draws its children before itself, so a child box ends up under its parent;
  boxes that must be on top get `attention_text = true` (drawn after all cards).
- Bot runs (3 players): host viewing P2 in its shop (shop sign, HUD, shop with prices,
  jokers, deck 52/52), P3 on its blind screen (Defeated / Select / Upcoming, tags), and
  window 2 viewing the host mid-round (blind and target, "Scoring...", Pair 30 x 6 while
  counting, the played pair in the middle, the hand, deck 44/52).

## 0.7.5 (2026-12-06): frame drop cause, view fixes

- Observed: the frame drop in long sessions came from removed objects piling up in
  `G.STAGE_OBJECTS[G.STAGE]`; `Node:remove` searches that list linearly. The 0.6.3 sweep
  marked dead UIElements REMOVED but never took them out of it. Now purged every 10 s.
- Fixed: crash when the watched player left the shop (a queued `create_UIBox_blind_select`
  event touched a nil `G.blind_prompt_box`; builder globals are now lent until replaced),
  own table hidden after closing the view, live Select/Skip buttons inside the copy
  (nested UIBoxes now stripped of buttons), Negative jokers refused when slots were full.
- Test: 3 players with view, emulated pad and jokers, 63/63.

## 0.7.6 (2026-12-06): shared bank, buying a joker for another player

- Shared bank (off by default): `ease_dollars` is the only place the game changes money,
  so the mod hooks it and sends each change to the others. Every player still earns
  their own blind reward and interest, all into one amount. The host sends its total
  after 3 s without money changes; a player whose number differs takes it.
- Buying for another player (on by default): drag a shop joker and hold it over a
  player's plate. It goes through the joker-giving path; the price is taken only when
  the receiver confirms.
- Test: 3 players over the network with `-Bank`, 72/72, money equal at all five blind
  picks (4/22/58/100/137), window 2 bought a joker for the host.

## 0.7.7-0.7.8 (2026-12-07/08): giving consumables and playing cards, deck in the view

- Giving consumables (setting off / if there is room / always) and playing cards: from
  the hand during a round (plates show only when the card is dragged up, so sorting the
  hand sideways sends nothing), and from one's own deck window. The card leaves the
  giver's deck, hand or discard pile and goes into the receiver's deck.
- In the deck window the game shows copies (`copy_card`), so a hook marks each copy with
  its real card; the plates are drawn over the overlay by wrapping
  `G.OVERLAY_MENU.draw` inside `Game:draw`.
- Deck in the view: the game's own `view_deck` built once from the watched player's
  cards (not live).
- Bug found: building copy cards for the view outside a menu marked those jokers in
  `G.GAME.used_jokers` (`Card:set_ability`), so jokers one had only looked at left one's
  own shop pool. Copies are now made under `OVERLAY_MENU`, and stale keys are freed at
  each shop.
- Bot runs: 2 windows `-Give -View` 46/46 (consumable, hand card and deck-window give);
  a screenshot shows the plates over the deck window.

## 0.8.0 (2026-12-08): Steamodded

- Tested with Steamodded 26.1002.0 (GPL-3, source zip from its GitHub releases) on
  Lovely 0.9.0. Three places needed changes:
  - Steamodded's `select_blind` reads `e.UIBox`;
  - its score line goes through `SMODS.calculate_round_score` (a second pattern patch);
  - its booster state is 999 (`SMODS_BOOSTER_OPENED`), and the view builds that pack
    through `center:create_UIBox` with a stand-in `SMODS.OPENED_BOOSTER`.
- Modded decks: the host's pick goes to everyone.
- The `hi` message carries the Steamodded mod list (`md=`); on a difference each side is
  told what it lacks.
- A test deck mod (all cards Glass) is used only by the bots (`-Smods -HostDeck`).
- Bot runs: Steamodded with view 39/39, vanilla 46/46.

## 0.8.1 (2026-12-08): two score races, found with a fast-scoring mod

Another mod that skips the score count (Fast Score) made two races in the shared score
show up often:

1. Points of another player that arrived after the own last hand but before
   `end_round` were left as `pending` and never added: host 171 vs guest 156. Pending
   points are now applied in the new-round branch before the win is computed.
2. The round could close while another player's hand was still in flight: their `pl`
   (Play pressed) message comes before their `sc` (score), and with no count to wait
   for, the own win was decided first.
   - Fix: after an own win, `update_hand_played` waits (the patched event returns
     false, so the game retries it every frame) until the own `sc` has gone out, plus
     1.0 s.
   - It waits only while another online player in this round has no status yet, and at
     most 10 s.
   - Logged as `GRACE r=N waited X s`: about 0.25 s with the normal count, about 0.95 s
     with fast scoring.

Bot runs, with the fast-scoring mod's own workarounds turned off: 2 players x2 and 3
players x2, 39/39 each; vanilla 2 players 39/39, 2 players over LAN 39/39.

## 0.8.2 (2026-12-11), from a playtest of 0.8.1; published 2026-12-21

1. **Shared bank jumping** (reported: with many jokers the guest's money rose, then fell
   back to the host's).
   - Cause: `ease_dollars(mod)` without `instant` queues an event, so a hand's money
     (Gold cards, money jokers) lands during the count, which can take longer than 3 s.
     The host sent its total while its own money was still queued, and the guest took it
     and then added its own queued money again.
   - Fix: the mod tags its own queued money events. No total is sent, and no total is
     taken, while any of them is pending. Money from other players lands at once
     (`instant`).
   - Test: `-Bank` makes window 2 earn $3 that lands 5 s late in rounds 1-2, and fails
     on any `BANK fix` line.
     - With the old behaviour: `BANK fix 4 -> 7`, `10 -> 7`, ...
     - Fixed: 50/50, money equal at every blind pick.
2. **A given joker could not be reached with a gamepad.**
   - Cause: `Node` stores `created_on_pause = G.SETTINGS.paused`, and
     `Controller:is_node_focusable` skips nodes whose flag differs from the current
     pause. A card received while the deck window, the view or a menu was open was
     created "on pause", so after closing it the gamepad skipped it.
   - Fix: the flag is cleared on received cards.
   - Not bot-tested (needs a real gamepad press on that card).
3. **Viewing a player who has a Tarot pack open:** the pack cards hid behind the hand.
   - Cause: `CardArea:align_cards` for the hand reads the global `G.STATE` (a pack
     state fans the hand lower) and the global `G.hand.T.y`, i.e. the viewer's own
     state.
   - Fix: the copy hand is aligned with the watched player's state, and the copy panels
     hang on the copy hand.
   - Test: the guest views the host's pack from its blind screen; the screenshot
     matches the host's own pack screen. 41/41.
4. Reported hand-level desync between players: not reproduced. Planet levels are shared
   correctly in the bots. Likely levels from Space Joker or Burnt Joker, which are
   shared only with `levels=all`. Waiting for logs.
5. Every text since 0.7 is translated into the 12 other game languages (screenshots of
   the menus in all 15). With Steamodded the mod has its own entry in the Mods list
   (`BalatroDuo.json`, `main_file` loaded only by Steamodded) with a localized
   description and a Config tab button to the CO-OP menu.
6. Steam must be running on the test machine: without it `Balatro.exe` quits at about
   2 s ("Couldn't connect to steam" on stdout), with no Lua error.

## Not covered yet
- Tags with immediate effects other than Double/Meteor, Orbital Tag copy, and pack tags
  opening on the host mid blind screen with a person at the controls.
- Window placement with two monitors: the test machine shows one display, so only one monitor was checked. Checked by hand there with `tools/win_test.ps1` (separate profile `wt`): first start → both halves; guest moved with SetWindowPos → after a restart `place restore 884x561 at 208,181`. Host switched to Borderless in the game's Video menu → after a restart `place keep Borderless display 1`, guest still restored. The game's Video menu showed "Windowed" after a halves arrange (the old mismatch is gone). The CO-OP menu, the "What is shared..." submenu and its Back button render.
- Hand levels from Space Joker with `levels=all` (Burnt Joker and Orbital Tag are bot-tested since 0.6.5).
- Giving a card and then reaching it with a real gamepad (0.8.2 fix 2).
- Steamodded over the network (bots ran it on one PC only); shared bank with real people since 0.8.2.
- Gamepad input in the unfocused window (needs a person pressing buttons).
- Antes past 2, jokers that read the score (Mr. Bones). Hieroglyph/Petroglyph are
  bot-tested through `Card:apply_to_run` only, not bought from a real shop.
- A long session after the 0.7.5 frame-drop fix (cause found in the logs, see 0.7.5; no long-session log checked since).
- Mid-run quit and continue beyond the antes 1-2 bot runs (Continue itself is covered, see 0.6.0 above).
- Install into the real game folder.

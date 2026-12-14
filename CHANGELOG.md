# Changelog

## 0.4.0 (release candidate 1, not released yet)

- Two to four players by design: the launcher shows P1 to P4, assigns each controller with A, never gives one controller to two players (a taken controller swaps places), tests vibration player by player, and shows what each of the four players uses in game. Players 2 to 4 join with START. Three- and four-player sessions are not tested yet.
- The swap button is gone: assigning a controller that another player holds swaps them.
- TwinPort speaks English, French, Spanish, German, Italian, Brazilian Portuguese, Russian and Simplified Chinese, chosen automatically or in Options > Language. Translations live in `lang/` and are open to corrections.
- Player colours, map blips, edge arrows with distance, a distance warning, and Smart and Aerial camera styles next to the classic one.
- Player 2 jumps and vaults reliably, interacts without shoving passers-by, and reloads on RB.

## 0.3.1 (not released yet)

TwinPort follows VODKA 0.7.3. VODKA 0.7.1 and 0.7.2 are no longer supported.

- VODKA 0.7.3 core with the same co-op patch (controller routing, ScriptHook VI start, shared camera, deferred external mods).
- Clear message if your VODKA folder lacks some of VODKA's shader binding files (an older updater can skip them).
- License texts added for `fast-bcpack` (new in VODKA 0.7.3) and `iced-x86`.
- The co-op menu opens with F8 or L3 + R3 only: RB + D-Pad Left is left to Kerosene.
- Buttons still held when the co-op menu closes no longer reach the game or the other players.

## 0.3.0 (2026-12-14)

TwinPort becomes what it was made for: local co-op for GTA VI on VODKA 0.7.1. VODKA 0.7.0 is no longer supported.

- Install in three steps: unzip into the VODKA folder, click Play, player 2 presses START.
- Drop-in: a free controller pressing START joins as the next player, and the shared camera turns on.
- First launch completes the install from the user's VODKA folder and downloads the pinned ScriptHook VI native table, all checked by SHA-256.
- The launcher always opens on Co-op, keeps the "click Play in VODKA" hint in view, and runs its scripts even from a downloaded ZIP (Mark of the Web).
- English messages throughout. "Load external mods" keeps your VODKA mods in co-op (Kerosene not verified with 0.3.0 yet).
- The console demo leaves the download; the generic kit moves to `kit/`.
- Punk accent: red lightning bolts in the banner, new social preview.

## 0.1.0 (2026-12-14)

First public version.

- TwinPort.exe: Player 1 and Player 2 assignment (press A, or Auto), Swap Players, live pad view, vibration test, game link status.
- twinport.h: single C/C++ header to read the choice and report the devices in use, with unit tests.
- minimal-game.exe: console demo that follows the choice live.
- File formats `twinport-v1` and `twinport-live-v1`, described in INTEGRATION.md.

# How TwinPort works

## What the download holds

`TwinPort.exe`, a patched VODKA 0.7.5 core (`payload\0.7.5\vodka-coop.exe`), a patched ScriptHook VI core, the co-op plugin, the install scripts (`app\`) and the licenses. No game file, no save and no file from the VODKA release.

## The first Play

TwinPort completes itself the first time you click Play, and checks every file against a fixed SHA-256:

- it copies VODKA's own shader replacements and graphics runtimes from your VODKA folder;
- it takes the ScriptHook VI native table (1.2 MB) from an earlier TwinPort payload, or from the `TwinPort\natives` folder where you put it.

If a check fails or the table is missing, VODKA stays in Solo.

## What it changes

One setting of the VODKA launcher: which core it starts (`paths.larpExe` in `launcher-config.json`). Solo points it to your own `vodka.exe`, Co-op to TwinPort's core. Your saves, settings, caches and mods stay where they are.

TwinPort only accepts the official VODKA 0.7.5 `vodka.exe`, recognised by its SHA-256, and the game build its co-op core was made for. Anything else is refused before the game starts.

## Up to four players

Two different things are counted here, and only one of them is four.

- **What the game sees.** GTA VI on VODKA has one native player and one controller context: VODKA gives the title one gamepad and one keyboard. TwinPort does not add contexts. It chooses which physical controller feeds that single gamepad: player 1's.
- **What TwinPort reads.** VODKA's input layer reads four host controllers (the four XInput slots). TwinPort's core shares all four with the co-op plugin, which drives players 2 to 4 as characters of its own through game tasks. So four is the ceiling: one player 1 plus three companions, and a fifth controller has no XInput slot to appear in.

A Parsec guest's virtual controller takes one of the same four slots. One player can use the keyboard instead of a controller.

Assignment: **Test & Configure** writes `coop-input.cfg` (player 1 to 4: automatic, none, keyboard or controller 1 to 4). A controller is never given to two players: choosing a taken one swaps the two players, and a file that names one twice leaves the later player on automatic. In game, the plugin writes what each of the four players really uses to `coop-input-live.txt`, which the launcher shows in its *In game* column.

## Updating VODKA

The VODKA launcher updates the folder of the core it is set to start. Choose **Solo** in TwinPort before updating VODKA, so the update goes to your VODKA folder. A new VODKA version needs a new TwinPort.

If TwinPort says "VODKA version not supported" right after an update, check that `vodka.exe` in your VODKA folder is the one from the official 0.7.5 release. If it is not, unzip the official `vodka-win64.zip` over your VODKA folder: your settings and saves live in `%APPDATA%\app.skuza.vodka` and are not touched.

## Files

| Where | What |
|-------|------|
| `TwinPort\versions.json` | Fingerprint of the supported `vodka.exe` |
| `TwinPort\payload\0.7.5\` | Co-op core, ScriptHook VI, plugin, and what the first Play copies |
| `TwinPort\coop-input.cfg` | Controller assignment written by Test & Configure |
| `TwinPort\coop-input-live.txt` | What the plugin sees in game, for players 1 to 4 |

## This repository

| Folder | What | License |
|--------|------|---------|
| `launcher/` | `TwinPort.exe` | MIT |
| `plugin/` | The co-op plugin, a port of 4PlayersCoop | GPL-3.0-or-later |
| `patches/` | Changes to VODKA, ScriptHook VI and MinHook | GPL-3.0-or-later |
| `package/` | Install, check and switch scripts, release staging | GPL-3.0-or-later |
| `kit/` | The generic controller kit from TwinPort 0.1 | MIT |
| `docs/` | This page and the [build guide](BUILD.md) | |

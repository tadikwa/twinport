<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op for GTA VI on VODKA" width="720"></p>

<h3 align="center">Local co-op for GTA VI on VODKA. Two controllers, one couch.</h3>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/latest"><b>Download TwinPort-0.3.0-win64.zip</b></a> ·
  <a href="#install">Install</a> ·
  <a href="#controls">Controls</a> ·
  <a href="THIRD_PARTY_NOTICES.md">Credits</a>
</p>

TwinPort adds a second player to [VODKA](https://github.com/skuza-oss/vodka), the PC runner for GTA VI. Player 2 grabs a controller, presses START and joins your game. No network, no split screen: both players share the screen with a camera that follows them both.

**You need** VODKA 0.7.1, already installed and working, and two controllers. TwinPort is an independent mod: it is not made by the VODKA authors.

## Install

1. Unzip the `TwinPort` folder into your VODKA folder (the one with `vodka.exe`).
2. Open `TwinPort\TwinPort.exe` and click **Play**, then click **Play** in VODKA.
3. In game, player 2 presses **START** on the second controller to join.

That's it. Open the VODKA launcher once before, so it knows your game folder. TwinPort is not code-signed: if SmartScreen warns, click **More info**, then **Run anyway**.

<p align="center"><img src="assets/screenshots/launcher.png" alt="TwinPort launcher after clicking Play, in Co-op mode, on VODKA 0.7.1"></p>

## Compatibility

| VODKA | Status |
|-------|--------|
| 0.7.1 | Supported |
| 0.7.0 and other versions | Refused: TwinPort checks the fingerprints of `vodka.exe` and of the game build before it starts |

| With | Status |
|------|--------|
| Kerosene 0.11.0 | Tested: tick **Load external mods**. F4 opens Kerosene, F8 opens co-op |
| Kerosene 0.11.1 | Not tested |
| Players 3 and 4 | In the co-op menu, not tested yet |
| Parsec (remote player 2) | Not tested yet |
| Another camera mod | Use one camera mod at a time |

## What happens the first time

TwinPort completes itself the first time you click Play, then checks every file against a fixed SHA-256 fingerprint:

- it copies VODKA's own shader replacements and graphics runtimes from your VODKA folder;
- it downloads the ScriptHook VI native table (1.2 MB) from a pinned commit of [scripthook-vi](https://github.com/modpapi/scripthook-vi).

It changes one setting of the VODKA launcher: which core `vodka.exe` it starts (the original one in Solo, TwinPort's in Co-op). Your saves, settings and mods stay where they are.

## Controls

**F8** or **L3 + R3** opens the co-op menu: add or remove a player, character, weapons, camera. **Test & Configure** in TwinPort shows each controller live, swaps players and tests vibration.

<p align="center"><img src="assets/screenshots/controllers.png" alt="TwinPort controller test window"></p>

Player 2 on an Xbox controller:

| Input | Action |
|-------|--------|
| Left stick | Move, or steer a vehicle |
| A (hold) | Sprint |
| X | Jump |
| Y | Enter or leave a vehicle |
| B | Pick up an item, break free from a close attack |
| LT, right stick | Aim |
| RT | Attack, or accelerate in a vehicle |
| LB | Change weapon |

## Back to solo, uninstall

Choose **Solo** in TwinPort, then **Play**: VODKA starts exactly as before. To uninstall, use **Tools > Restore Solo and uninstall**, then delete the `TwinPort` folder.

## What's in this repository

| Folder | What | License |
|--------|------|---------|
| `launcher/` | TwinPort.exe, the retro launcher | MIT |
| `plugin/` | The co-op plugin, a port of 4PlayersCoop | GPL-3.0-or-later |
| `patches/` | Changes to VODKA, ScriptHook VI and MinHook | GPL-3.0-or-later |
| `package/` | The scripts that check, complete and switch the install | GPL-3.0-or-later |
| `kit/` | The generic controller kit from TwinPort 0.1 (`twinport.h`, demo) | MIT |

The download holds TwinPort.exe, the patched VODKA 0.7.1 core, the patched ScriptHook VI core, the co-op plugin and the licenses. It holds no game file, no save and no file from the VODKA release. Each release comes with the matching source archive, and [BUILD.md](BUILD.md) explains how to rebuild every binary from it.

## Credits

TwinPort stands on [VODKA](https://github.com/skuza-oss/vodka) by skuza and contributors, [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by vyksav, its [VODKA port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) by ToxiCreep, and [ScriptHook VI](https://github.com/modpapi/scripthook-vi). Full credits and licenses: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Not affiliated with Rockstar Games, Take-Two Interactive or the VODKA project. GTA VI is a trademark of its owners.

<p align="center"><img src="assets/screenshots/about.png" alt="About TwinPort" width="330"><br><sub>A little experiment by Tadikwa.</sub></p>

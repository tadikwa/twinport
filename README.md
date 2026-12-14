<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op for GTA VI on VODKA" width="720"></p>

<h3 align="center">Local co-op for GTA VI on VODKA 0.7.1.<br>Two controllers, one world.</h3>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/latest"><img src="assets/download.svg" alt="Download TwinPort 0.3.0 for VODKA 0.7.1" width="420"></a>
</p>

TwinPort is a mod for [VODKA](https://github.com/skuza-oss/vodka), the PC runner for GTA VI. It adds a second player on the same PC: pick up another controller, press **START**, and you are in. No network and no split screen: you share the screen, and the camera follows you both.

**You need** VODKA **0.7.1**, already installed and working, and two controllers.

## Install

1. Unzip the `TwinPort` folder into your VODKA folder, next to `vodka.exe`.
2. Open `TwinPort\TwinPort.exe`, click **Play**, then click **Play** in VODKA.
3. In game, player 2 presses **START** on the second controller.

TwinPort is not code-signed. If SmartScreen warns, click **More info**, then **Run anyway**.

<p align="center"><img src="assets/screenshots/launcher.png" alt="TwinPort launcher in Co-op mode on VODKA 0.7.1, after clicking Play" width="560"></p>

## Player 2 joins with START

Player 1 starts the game as usual. When player 2 presses **START** on a free controller, a second character appears, driven by that controller, and the shared camera turns on. Player 2's START never pauses the game.

**F8** or **L3 + R3** opens the co-op menu: add or remove a player, change character, weapons, camera.

## Controllers

**Test & Configure** in TwinPort shows every controller live, swaps player 1 and player 2, and tests vibration.

<p align="center"><img src="assets/screenshots/controllers.png" alt="TwinPort controller test window" width="560"></p>

<details>
<summary>Player 2 controls (Xbox layout)</summary>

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

</details>

## Kerosene and other mods

Tick **Load external mods** in TwinPort to keep your VODKA mods in co-op. Kerosene 0.11.0 was tested this way: **F4** opens Kerosene, **F8** opens co-op. Use one camera mod at a time.

## Compatibility

| | Status |
|--|--------|
| VODKA 0.7.1 | Supported |
| Other VODKA versions | Refused: TwinPort checks `vodka.exe` before it starts |
| Kerosene 0.11.0 | Tested |
| Kerosene 0.11.1 | Not tested yet |
| Players 3 and 4 | The goal. In the co-op menu, not tested yet |
| Parsec (remote player 2) | Not tested yet |

## Solo, updates, uninstall

- **Back to solo:** choose **Solo** in TwinPort, then **Play**. VODKA starts exactly as before.
- **Updating VODKA:** choose **Solo** in TwinPort first, then update from the VODKA launcher.
- **Uninstall:** **Tools > Restore Solo and uninstall**, then delete the `TwinPort` folder.

Your saves, settings and mods stay where they are. More details: [how TwinPort works](docs/HOW-IT-WORKS.md).

## Credits

TwinPort stands on [VODKA](https://github.com/skuza-oss/vodka) by skuza and contributors, [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by vyksav and its [VODKA port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) by ToxiCreep, and [ScriptHook VI](https://github.com/modpapi/scripthook-vi). Full credits: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Launcher: MIT. Co-op plugin, patches and scripts: GPL-3.0-or-later. Every release ships its complete source archive ([build guide](docs/BUILD.md)).

TwinPort is an independent mod. It is not made by the VODKA authors and is not affiliated with Rockstar Games or Take-Two Interactive. GTA VI is a trademark of its owners. TwinPort contains no game file.

<p align="center"><img src="assets/screenshots/about.png" alt="About TwinPort" width="330"><br><sub>A little experiment by Tadikwa.</sub></p>

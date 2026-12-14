<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op for GTA VI on VODKA" width="720"></p>

<h3 align="center">Bring couch co-op back.</h3>

<p align="center"><b>GTA VI · <a href="https://github.com/skuza-oss/vodka">VODKA</a> 0.7.3</b></p>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/download/v0.3.1/TwinPort-0.3.1-win64.zip"><img src="assets/download.svg" alt="Download TwinPort 0.3.1 (Windows x64, 9.1 MB)" width="420"></a><br>
  <sub><a href="https://github.com/tadikwa/twinport/releases/tag/v0.3.1">Release notes, sources and SHA-256</a></sub>
</p>

## Quick start

1. Extract the `TwinPort` folder next to `vodka.exe`.
2. Open `TwinPort\TwinPort.exe`, click **Play**, then **Play** in VODKA.
3. Players 2, 3 and 4 press **START** in game.

You need VODKA 0.7.3 and one controller per player. TwinPort is not code-signed: if SmartScreen warns, click **More info**, then **Run anyway**.

<p align="center">
  <img src="assets/screenshots/launcher.png" alt="TwinPort launcher, Co-op mode on VODKA 0.7.3" width="49%">
  <img src="assets/screenshots/controllers.png" alt="TwinPort controller manager" width="49%">
</p>

## In game

- Players 2 to 4 press **START** on their own controller: their character appears and the camera keeps everyone in view. That START never pauses the game.
- **F8** or **L3 + R3** opens the co-op menu. RB + D-Pad Left stays free for Kerosene.
- **Test & Configure** in TwinPort shows the four player slots and every controller live. Assign a controller to P1 to P4 with A; a controller already taken swaps places, so no two players ever share one.
- **Back to solo:** choose **Solo**, then **Play**. **Uninstall:** Tools > Restore Solo and uninstall.

Your saves, settings and mods stay where they are.

## Status

| | |
|--|--|
| Two players on VODKA 0.7.3 | Being tested |
| Players 3 and 4 | Supported by the design, not tested yet |
| Other VODKA versions | Refused |
| Kerosene and other mods (**Load external mods**) | Not verified with 0.3.1 yet |
| Parsec | Not tested yet |

## Credits and licences

Built on [VODKA](https://github.com/skuza-oss/vodka) by skuza and contributors, [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by vyksav and its [VODKA port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) by ToxiCreep, and [ScriptHook VI](https://github.com/modpapi/scripthook-vi). Full list: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Launcher: MIT. Co-op plugin, patches and scripts: GPL-3.0-or-later. Each release ships its complete source archive. [How it works](docs/HOW-IT-WORKS.md) · [Build guide](docs/BUILD.md)

TwinPort is an independent mod, not made by the VODKA authors and not affiliated with Rockstar Games or Take-Two Interactive. It contains no game file.

<p align="center"><sub>A little experiment by Tadikwa.</sub></p>

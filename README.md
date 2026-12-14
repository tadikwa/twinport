<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op for GTA VI on VODKA" width="720"></p>

<h3 align="center">Bring couch co-op back.</h3>

<p align="center"><b>GTA VI · <a href="https://github.com/skuza-oss/vodka">VODKA</a> 0.7.3</b></p>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/download/v0.4.1/TwinPort-0.4.1-win64.zip"><img src="assets/download.svg" alt="Download TwinPort 0.4.1 (Windows x64, 9.3 MB)" width="420"></a><br>
  <sub><a href="https://github.com/tadikwa/twinport/releases/tag/v0.4.1">Release notes, sources and SHA-256</a></sub>
</p>

## Install

1. Extract the `TwinPort` folder next to `vodka.exe`.
2. Open `TwinPort\TwinPort.exe`, click **Play**, then **Play** in VODKA.
3. Players 2, 3 and 4 press **START** in game.

You need VODKA 0.7.3 and one controller per player. TwinPort is not code-signed: if SmartScreen warns, click **More info**, then **Run anyway**.

**Updating from 0.3.x:** close TwinPort and VODKA, extract the new `TwinPort` folder over the old one and replace the files. Your saves, settings, caches and mods are not touched. Tick **Load external mods** again if you used it.

<p align="center"><img src="assets/screenshots/controllers.png" alt="TwinPort controller manager with four player slots" width="60%"></p>

## In game

- Players 2 to 4 press **START** on their own controller to join. That START never pauses the game.
- **F8** or **RB + D-Pad Right** opens the TwinPort menu: players, weapons, character, camera. RB + D-Pad Left stays Kerosene's.
- **Test & Configure** shows every controller live and assigns them to P1 to P4 with A.
- TwinPort speaks English, French, Spanish, German, Italian, Brazilian Portuguese, Russian and Simplified Chinese.
- **Back to solo:** choose **Solo**, then **Play**. **Uninstall:** Tools > Restore Solo and uninstall.

## Status

| | |
|--|--|
| Two players on VODKA 0.7.3 | Tested |
| Players 3 and 4 | Supported by the design, not tested yet |
| Other VODKA versions | Refused |
| Kerosene (**Load external mods**) | Loads once the game is on screen when the box is ticked; shortcuts kept apart, not fully verified yet |
| Parsec | Not tested yet |

Known limitations: jumping for players 2 to 4 is unreliable. The jump button is X, as in 0.3; A is sprint and only makes small hops. It will be reworked in a later version. Teammates are not shown on the map. ViceMenu also uses RB + D-Pad Right. PlayStation controllers (DualShock 4, DualSense) are not read natively in co-op: TwinPort reads controllers as Xbox (XInput) controllers. A tool that presents them as Xbox controllers, such as DS4Windows, may work but is not tested. Players 3 and 4 are not tested yet.

## Credits and licences

Built on [VODKA](https://github.com/skuza-oss/vodka) by skuza and contributors, [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by vyksav and its [VODKA port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) by ToxiCreep, and [ScriptHook VI](https://github.com/modpapi/scripthook-vi). Full list: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Launcher: MIT. Co-op plugin, patches and scripts: GPL-3.0-or-later. Each release ships its complete source archive. [How it works](docs/HOW-IT-WORKS.md) · [Build guide](docs/BUILD.md)

TwinPort is an independent mod, not made by the VODKA authors and not affiliated with Rockstar Games or Take-Two Interactive. It contains no game file.

<p align="center"><sub>A little experiment by Tadikwa.</sub></p>

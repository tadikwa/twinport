<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op for GTA VI on VODKA" width="720"></p>

<h3 align="center">Bring couch co-op back. One screen, or a friend on another PC.</h3>

<p align="center"><b>GTA VI · <a href="https://github.com/skuza-oss/vodka">VODKA</a> 0.8.1</b></p>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/download/v0.8.0-beta6/TwinPort-0.8.0-beta6-win64.zip"><img src="assets/download.svg" alt="Download TwinPort 0.8.0 Beta 6 (Windows x64, 65.6 MB)" width="420"></a><br>
  <b>Joining a friend?</b> <a href="https://github.com/tadikwa/twinport/releases/download/v0.8.0-beta6/TwinPort-Remote-Client-0.8.0-beta6-win64.zip">Download the Remote client only</a> (52.5 MB, no game needed)<br>
  <sub><a href="https://github.com/tadikwa/twinport/releases/tag/v0.8.0-beta6">Release notes, sources and SHA-256</a></sub>
</p>

<p align="center"><img src="assets/screenshots/launcher.png" alt="TwinPort main window with its modes" width="70%"></p>

## Choose how you play

| | **Split screen** | **Remote Play** (experimental) | **Shared camera** |
|--|--|--|--|
| Players | 2 | 2 | up to 4 |
| Where | One PC, one screen | Two PCs on the same local network | One PC, one screen |
| Picture | Each player has their own camera and HUD: top/bottom, or left/right (experimental) | Player 2 has their own view, full screen, on their PC | One camera that follows the group |
| Player 2 needs | A controller | A controller and the [Remote client](#remote-play): no GTA VI, no VODKA, no TwinPort | A controller |
| Tested | In game on one PC | In game, host and client on one PC; not yet between two PCs | In game on one PC, up to 4 controllers |

In split screen and Remote the game draws the world twice: about 13 to 21 images per second for each player depending on the scene and settings (13 measured in 4K with ray tracing in heavy rain).

## Install

1. Extract the `TwinPort` folder next to `vodka.exe`.
2. Open `TwinPort\TwinPort.exe`, choose the mode (Remote is in **Options**), click **Play**, then **Play** in VODKA. TwinPort remembers the mode.
3. Players 2, 3 and 4 press **START** in game.

New in Beta 6: VODKA 0.8.1, real ammo for players 2 to 4, a rare freeze fixed and a separate Remote client. Full list: [CHANGELOG.md](CHANGELOG.md).

You need VODKA 0.8.1 and one controller per player. TwinPort is not code-signed: if SmartScreen warns, click **More info**, then **Run anyway**.

**Updating from an older TwinPort:** update VODKA to 0.8.1 first (TwinPort 0.8.0 Beta 6 refuses 0.7.7 and older), close TwinPort and VODKA, extract the new `TwinPort` folder over the old one and replace the files. Your saves, settings, caches and mods are not touched. Tick **Load external mods** again if you used it.

## Split screen

Choose **Co-op - split top/bottom (2 players)**, click **Play**. The screen splits as soon as player 2 presses START: player 1 on top, player 2 below, each with their own camera, HUD and markers. The in-game menu (**Camera & display > Split screen**) switches to left/right and back.

## Remote Play

Your friend joins from their own PC as player 2, with their own view and controller. They only need a Windows PC on the **same local network**, an Xbox controller and the Remote client: nothing to install.

| Host | Friend |
|--|--|
| 1. In TwinPort: **Options > Co-op - Remote (experimental)**, **Play**, then **Play** in VODKA | 1. Extract the [Remote client ZIP](https://github.com/tadikwa/twinport/releases/download/v0.8.0-beta6/TwinPort-Remote-Client-0.8.0-beta6-win64.zip), open `TwinPortClient.exe` |
| 2. When TwinPort shows `TwinPort Remote ready`: **Options > Copy the Remote invitation**, send it privately (valid 3 minutes) | 2. Click **Rejoindre** (join), paste the invitation, click **Rejoindre** again |
| 3. Load your game | 3. Press **START** on the controller |

| On the host's PC: the mode and the invitation | On your friend's PC: the game appears by itself |
|--|--|
| <img src="assets/screenshots/remote-options.png" alt="TwinPort Options menu: Remote mode checked and Copy the Remote invitation" width="420"> | <img src="assets/screenshots/remote-client-home.png" alt="Remote client, home page: a game was found on the network" width="420"> |
| **First time: paste the invitation** | **Settings: host, picture rate, controller** |
| <img src="assets/screenshots/remote-client-join.png" alt="Remote client, join page: invitation and optional address" width="420"> | <img src="assets/screenshots/remote-client-settings.png" alt="Remote client, settings page: host, video and controller state" width="420"> |

The invitation is only for the first time: the PC is then remembered. Limits today: same local network only (not over the Internet, not through a VPN), no sound in the client (use a voice call), 1280x720, client in French. **[Full guide, requirements and troubleshooting](docs/REMOTE.md)**.

## Controllers

**Test & Configure** shows every controller live, assigns them to players 1 to 4 with A and tests vibration.

<p align="center"><img src="assets/screenshots/controllers.png" alt="TwinPort controller manager with four player slots" width="60%"></p>

## In game

- Players 2 to 4 press **START** on their own controller to join. That START never pauses the game.
- **F8** or **RB + D-Pad Right** opens the TwinPort menu:
  - **Players**: one sheet per player with their controller, weapon and character; add, revive or remove them.
  - **Revive players** and **Regroup team**: one press each.
  - **Camera & display**: classic, Smart or Aerial camera, health bars, markers.
  - **Co-op rules**: friendly fire (off by default), real or unlimited ammo for players 2 to 4, manual or automatic revive, aim of players 2 to 4 (automatic, assisted, free).
  - **Options** (language, shortcuts, advanced) and **About & credits**.
- English, French, Spanish, German, Italian, Brazilian Portuguese, Russian and Simplified Chinese.
- **Back to solo:** choose **Solo**, then **Play**. **Uninstall:** Tools > Restore Solo and uninstall.

## Status

| | |
|--|--|
| Two players on VODKA 0.8.1 | Tested with virtual Xbox controllers (automated runs); physical controllers confirmed on VODKA 0.7.3 |
| Four players | Tested with four virtual Xbox controllers (automated runs); not yet with four physical controllers |
| Co-op rules and the new menu | Tested in game (automated runs) |
| Friendly fire, down and teammate revive | Tested in game (automated runs) |
| Player 1 aim | Tested in game at 3 m and 14 m (automated runs), checked again with 0.7.0 |
| Free aim and reticle of players 2 to 4, passenger seats | Tested in game (automated runs) |
| Aim modes of players 2 to 4, target switch, colour frame | Tested in game against up to twelve test enemies in a street (automated runs), played by the author; not yet in a mission |
| A real install | 0.7.0 played with physical controllers and confirmed by the author on VODKA 0.7.5; 0.8.0 Beta 6 started on VODKA 0.8.1 from the release ZIP in split screen, shared camera and Solo (automated runs); Alpha 1 and the Beta 3 candidate split screen played by the author with physical controllers |
| Other VODKA versions | Refused |
| Kerosene (**Load external mods**) | Loads once the game is on screen when the box is ticked; Kerosene checked on VODKA 0.7.6 (automated run), not yet on 0.8.1, not every mod verified |
| Split top and bottom (two players, one screen) | Tested in game on one PC (automated runs): picture stability, HUD and markers of each player |
| Split left/right, whole 16:9 views on 32:9 | Tested in game on one PC (automated runs), experimental |
| TwinPort Remote | Host and client tested on one PC (automated runs), not between two PCs: experimental |
| Vehicles in split screen | Driving, passenger seats both ways and getting out tested in game (automated runs); not confirmed with two physical controllers |
| Player 2 weapon wheel, leaving and joining again, Jason and Lucia | Tested in game (automated runs) |
| Parsec | Not tested yet |

Known limitations:

- Video memory, same test: the game uses about 10.1 GB in Solo, 9.9 GB with the shared camera and 11.4 GB in split screen (VODKA 0.7.7; about 0.1 GB more in split screen on 0.8.1). Add what Windows and other programs use (about 2 GB on this PC). Other cards and settings will differ.
- Split screen: some flicker of the scenery can remain, and nearby pedestrians can still switch to simplified geometry. Sound: left and right follow player 2's camera, so player 1 can hear sounds coming from the wrong side.
- Remote: same local network only, no sound in the client, one remote player. Details in the [Remote guide](docs/REMOTE.md#current-limits).
- Unlimited ammo applies to players 2 to 4 only; player 1 keeps the game's own ammo.
- Real ammo for players 2 to 4 was tested with four weapons of player 2 (automated runs), not with every weapon.
- Leave VODKA's experimental Frame Warp off with TwinPort (not tested with the co-op cameras).
- While player 1 aims, the view follows player 1 only, so other players can leave the screen until the trigger is released; the switch is a cut, not a blend.
- Aiming at a teammate shows the game's own prompts for that person (for example rob); ignore them.
- Players 2 to 4 jump, climb and swim as in 0.5.1: the game's own jump does not lift them off the ground yet.
- Teammates are not shown on the map.
- DualShock 4 and DualSense controllers work as player controllers since Beta 5, tested with virtual ones only. Switch Pro and older DirectInput controllers do not work in Co-op yet. In doubt: Tools > **Controller diagnostic**.

## Credits and licences

Built on [VODKA](https://github.com/skuza-oss/vodka) by skuza and contributors, [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by vyksav and its [VODKA port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) by ToxiCreep, and [ScriptHook VI](https://github.com/modpapi/scripthook-vi) with its NativeDB (CC BY 4.0, included unmodified). Full list: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Launcher: MIT. Co-op plugin, patches and scripts: GPL-3.0-or-later. Each release ships its complete source archive. [How it works](docs/HOW-IT-WORKS.md) · [Build guide](docs/BUILD.md)

TwinPort is an independent, free, non-commercial mod, not made by the VODKA authors and not affiliated with or endorsed by Rockstar Games or Take-Two Interactive. It contains no game file.

<p align="center"><sub>A little experiment by Tadikwa.</sub></p>

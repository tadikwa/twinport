<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op for GTA VI on VODKA" width="720"></p>

<h3 align="center">Play GTA VI together: on one screen, or with a friend on another PC.</h3>

<p align="center"><b>Only one PC runs the game.</b> Free, open-source co-op mod for GTA VI on <a href="https://github.com/skuza-oss/vodka">VODKA</a> 0.8.1.</p>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/download/v0.9.2/TwinPort-0.9.2-win64.zip"><img src="assets/download.svg" alt="Download TwinPort 0.9.2 (Windows x64, 65.6 MB)" width="400"></a>
  <a href="https://github.com/tadikwa/twinport/releases/download/v0.9.0/TwinPort-Remote-Client-0.9.0-win64.zip"><img src="assets/download-remote.svg" alt="Download the Remote client for the friend who joins (Windows x64, 52.5 MB, no game needed)" width="400"></a><br>
  <sub><a href="https://github.com/tadikwa/twinport/releases/tag/v0.9.2">Latest release: notes and SHA-256</a> · <a href="https://github.com/tadikwa/twinport/releases">All releases</a> · <a href="CHANGELOG.md">Changelog</a></sub>
</p>

<p align="center"><a href="#remote-play">Remote Play</a> · <a href="#modes">Modes</a> · <a href="#features">Features</a> · <a href="#install">Install</a> · <a href="#how-to-play">How to play</a> · <a href="#known-limitations">Known limitations</a> · <a href="#roadmap">Roadmap</a> · <a href="#credits-and-licences">Credits</a></p>

> **Works with VODKA 0.8.1, its latest version.** TwinPort is still in its alpha phase: it follows VODKA closely with small, regular releases, and things can break. Always use the latest release, the one on this page. What does not work yet is listed under [Known limitations](#known-limitations).

## 0.9.2: fixes

- **Players 2 to 4 no longer stop every half second while running or sprinting**: on the test PC, player 2's median sprint went from 1.9 to 6.5 m/s.
- **Switch Pro and 8BitDo controllers in co-op**, read through VODKA's own `SDL3.dll` (tested with virtual controllers only).
- Still open: player 2's camera turning on its own, and moving after joining inside a building. Not reproduced, not fixed.

## Fixed in 0.9.1

- **No more freeze and crash** after players 2 to 4 get in and out of vehicles ([issue 1](https://github.com/tadikwa/twinport/issues/1)).
- **Left/right split screen fills a 32:9 screen** with two 16:9 views, VODKA's Ultrawide on or off.
- **Split screen**: the minimap no longer blinks, each player keeps their own image history at any resolution, and Frame Generation is off while the screen is split.

## New in 0.9.0: Drive Together

- **Drive together**: players 2 to 4 aim and shoot at the wheel, turn the shared camera themselves and feel the car in their own controller.
- **Remote Play with sound and vibration**: your friend hears the game and feels it on their own PC (same local network).
- **Smoother split screen**: about 10 % more images per second standing still and 4 % walking, and the slowest 1 % of images come 11 % faster (measured on one PC: RTX 5070 Ti, 4K, ray tracing; NVIDIA cards with Reflex only).

Everything else, fixes included: [changelog](CHANGELOG.md). What does not work yet: [known limitations](#known-limitations).

## Remote Play

**One game, two PCs.** You run GTA VI. Your friend joins as player 2 from their own PC, with **their own full-screen view, the game's sound and their own controller**, vibration included (new in 0.9.0). They need no GTA VI, no VODKA and no TwinPort: only the small [Remote client](https://github.com/tadikwa/twinport/releases/download/v0.9.0/TwinPort-Remote-Client-0.9.0-win64.zip), with nothing to install.

| On your PC: choose Remote, copy the invitation | On your friend's PC: the game appears by itself |
|--|--|
| <img src="assets/screenshots/remote-options.png" alt="TwinPort Options menu: Remote mode checked and Copy the Remote invitation" width="420"> | <img src="assets/screenshots/remote-client-home.png" alt="Remote client, home page: a game was found on the network" width="420"> |

| | Host | Friend |
|--|--|--|
| 1 | In TwinPort: **Options > Co-op - Remote (experimental)**, **Play**, then **Play** in VODKA | Extract the Remote client ZIP, open `TwinPortClient.exe`, plug in an Xbox controller |
| 2 | When TwinPort shows `TwinPort Remote ready`: **Options > Copy the Remote invitation**, and send it privately (valid 3 minutes, first time only) | Click **Join**, paste the invitation, click the big **Join** button |
| 3 | Load your game | Press **START** on the controller |

> **Remote Play is experimental.** Both PCs must be on the **same local network**: not over the Internet, not through a VPN yet. One remote player, 1280x720 picture. We tested it with host and client on one PC, **not yet between two PCs**.

**[Full Remote guide: requirements, pictures of each step, troubleshooting and security](docs/REMOTE.md)**

## Modes

| | Solo | Shared camera | Split screen | Remote Play (experimental) |
|--|--|--|--|--|
| Players | 1 | Up to 4 | 2 | 2 |
| Where | One PC | One PC, one screen | One PC, one screen | Two PCs on the same local network |
| Picture | The original VODKA, without the co-op mod | One camera that follows the group | Each player has their own camera and HUD: top/bottom, or left/right (experimental) | Player 2 has their own full-screen view on their PC |
| Each extra player needs | - | A controller | A controller | An Xbox controller and the Remote client |
| Speed on the test PC* | About 42 images per second | About 38 | About 14 for each player | Two views are drawn: expect split-screen speed |

<sub>* RTX 5070 Ti, 4K, DLSS Quality, ray tracing, heavy rain: a demanding scene. Up to about 21 for each player in lighter ones. A lower resolution or ray tracing off runs faster.</sub>

<p align="center"><img src="assets/screenshots/launcher.png" alt="TwinPort main window with its modes" width="676"></p>

## Features

- **Join at any time**: players 2 to 4 press START. It never pauses the game. Player 2 can leave and come back.
- **Own character**: player 2 can play Jason or Lucia when the story makes them available.
- **Own weapons**: real ammo for players 2 to 4, or unlimited, and a weapon wheel for player 2 in split screen.
- **Aim that fits you**: automatic, assisted or free for players 2 to 4.
- **Look after each other**: health, down and revive, one press to regroup the team, friendly fire off by default.
- **Vehicles**: drive together, as driver or passenger. **New in 0.9.0**: whoever drives can aim and shoot, turn the shared camera with their own stick, and feel the car in their own controller. In split screen, player 2's view stands further back in a vehicle and turns with it.
- **Cameras** for the shared screen: classic, Smart or Aerial.
- **Controller manager**: see every controller live, assign it to a player, test vibration. Xbox, DualShock 4 and DualSense.
- **Eight languages**: English, French, Spanish, German, Italian, Brazilian Portuguese, Russian and Simplified Chinese (TwinPort and its in-game menu).
- **Your game stays yours**: saves, settings and mods are not touched. Solo is one click away.

<p align="center"><img src="assets/screenshots/controllers.png" alt="TwinPort controller manager with four player slots" width="600"></p>

## Install

You need GTA VI running on **VODKA 0.8.1**, Windows 10 or 11 (64-bit) and one controller per player.

1. Download [TwinPort](https://github.com/tadikwa/twinport/releases/download/v0.9.2/TwinPort-0.9.2-win64.zip) and extract its `TwinPort` folder next to `vodka.exe`.
2. Open `TwinPort\TwinPort.exe` and choose a mode. Remote is in **Options**.
3. Click **Play**, then **Play** in VODKA.

TwinPort is not code-signed: if SmartScreen warns, click **More info**, then **Run anyway**.

**Update:** update VODKA to 0.8.1 first (older versions are refused), close TwinPort and VODKA, then extract the new `TwinPort` folder over the old one. Tick **Load external mods** again if you used it.

**Back to the original game:** choose **Solo**, then **Play**. **Uninstall:** Tools > Restore Solo and uninstall.

## How to play

1. **Test & Configure** gives each controller a player, with **A**.
2. Once the game is on screen, players 2 to 4 press **START** on their own controller. In split screen, the screen splits at that moment.
3. **F8** or **RB + D-Pad Right** opens the TwinPort menu: players, revive, regroup, camera and split layout, co-op rules, language.

| Players 2 to 4 (Xbox names) | |
|--|--|
| Left stick | Move, steer |
| A (hold) | Sprint |
| Y | Enter or leave a vehicle |
| LT, right stick | Aim |
| RT | Attack, or accelerate |
| LB | Change weapon; hold for player 2's wheel (split screen, on foot) |
| **At the wheel** | RT accelerates, LT brakes |
| LB (hold) + right stick, RB | Aim and shoot while driving; X changes weapon |
| RB alone | Handbrake |
| Right stick, R3 | Turn the shared camera, look behind (Smart and Aerial cameras) |
| B | Pick up an item, break free |
| X | Jump (small hops for now) |

Something wrong? Tools > **Messages and errors**, **Open TwinPort log** and **Controller diagnostic** can be copied into a [bug report](https://github.com/tadikwa/twinport/issues). Read them first: logs can contain your PC's name.

## Known limitations

- **Remote Play**: experimental, same local network only, one remote player. [Details](docs/REMOTE.md#current-limits).
- **Speed**: split screen and Remote draw the world twice. See the table above.
- **Video memory**: about 11.5 GB for the game in split screen on the test PC, in the same scene, plus what Windows uses.
- **Sound in split screen**: left and right follow player 2's camera, so player 1 can hear sounds from the wrong side. The Remote client plays the same sound as the host.
- **Picture in split screen**: some scenery flicker can remain, and nearby pedestrians can switch to simplified geometry. Some game prompts show in player 2's half. Frame Generation is off while the screen is split. In top and bottom on a screen wider than 16:9, other players' name tags can sit slightly off.
- **Startup**: VODKA sometimes stops a few seconds after Play with `0x80000003`, in Solo too. Click **Play** again.
- **Controllers**: Switch Pro and 8BitDo are read through SDL only when TwinPort starts the VODKA launcher, and were tested with virtual controllers only. Older DirectInput pads do not work in Co-op yet. DualShock 4 was tested with virtual pads only; no DualSense was tested. Remote needs an Xbox (XInput) controller.
- **Shared camera**: while player 1 aims, the view follows player 1 only.
- **Players 2 to 4**: their jump does not really lift them off the ground yet, and they are not shown on the map.
- **Other mods**: Kerosene (**Load external mods**) is not yet checked on VODKA 0.8.1. Leave VODKA's Frame Warp off. Parsec is not tested.

<details><summary><b>What was tested, and how</b></summary>

"Automated" means real runs of the game, driven by virtual Xbox controllers on one PC.

| | |
|--|--|
| 0.9.2 from its release ZIP: split screen, shared camera, four players, Solo, Remote on one PC, driving | Automated, on VODKA 0.8.1 |
| Physical controllers | Played by the author on 0.7.0, 0.8.0 Alpha 1 and the Beta 3 candidate; not yet on 0.9.2 |
| Remote Play | Automated, host and client on one PC; not between two PCs |
| Real ammo | Automated, four weapons of player 2: 146 shots, 146 rounds; not every weapon |
| Player 2's wheel, leaving and joining again, Jason and Lucia, vehicles | Automated |
| Co-op rules, friendly fire, down and revive, aim modes | Automated; not yet in a mission |
| Left/right, whole 16:9 views on a 32:9 screen (5120x1440, VODKA's Ultrawide on and off) and at 7680x2160 | Automated on a real 5120x1440 screen; 7680x2160 rendered on that screen, no 7680x2160 screen tried |
| Issue 1: players 2 to 4 getting in and out of cars | Automated: 60 times in a row per run, shared camera and split screen, no freeze (0.9.0 froze within a few times) |
| Kerosene | Automated on VODKA 0.7.6 only |

</details>

## Roadmap

TwinPort grows by small, regular releases that follow VODKA. These are being worked on separately and never hold a release back; no date, no promise:

1. **Remote Play over the Internet**, without a VPN or router settings. We are studying [Tailcat](https://github.com/tailscale/tailcat) for it.
2. **Faster split screen**: with ray tracing, the game rebuilds part of its data each time the view changes.
3. **Correct left and right sound** for each player in split screen.

Ideas and bug reports are welcome in the [issues](https://github.com/tadikwa/twinport/issues).

## Credits and licences

TwinPort stands on the work of others. Thank you to:

- [VODKA](https://github.com/skuza-oss/vodka) by skuza and contributors, which runs the game;
- [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by **vyksav**, the base of the co-op plugin, and its [VODKA port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) by **ToxiCreep**;
- **ScriptHook VI** by its contributors, and its NativeDB (CC BY 4.0, included unmodified). Its repository is offline today; its sources are in our source archive.

Full list: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Launcher: MIT. Co-op plugin, patches and scripts: GPL-3.0-or-later. Each release ships its complete source archive. [How it works](docs/HOW-IT-WORKS.md) · [Build guide](docs/BUILD.md)

TwinPort is an independent, free, non-commercial mod, not made by the VODKA authors and not affiliated with or endorsed by Rockstar Games or Take-Two Interactive. It contains no game file.

<p align="center"><sub>A little experiment by Tadikwa.</sub></p>

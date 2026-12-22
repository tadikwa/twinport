<p align="center"><b>English</b> · <a href="README.fr.md">Français</a></p>

<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op for GTA VI on VODKA" width="720"></p>

<h3 align="center">Play GTA VI together: on one screen, or with a friend on another PC.</h3>

<p align="center"><b>Only one PC runs the game.</b> Free, open-source co-op mod for GTA VI on <a href="https://github.com/skuza-oss/vodka">VODKA</a> 0.9.0.</p>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-1.0.0-win64.zip"><img src="assets/download.svg" alt="Download TwinPort 1.0.0 (Windows x64, 65.7 MB)" width="400"></a>
  <a href="https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-Remote-Client-0.9.0-win64.zip"><img src="assets/download-remote.svg" alt="Download the Remote client for the friend who joins (Windows x64, 52.5 MB, no game needed)" width="400"></a><br>
  <sub><a href="https://github.com/tadikwa/twinport/releases/tag/v1.0.0">1.0.0: notes and SHA-256</a> · <a href="https://github.com/tadikwa/twinport/releases">All releases</a> · <a href="CHANGELOG.md">Changelog</a></sub>
</p>

<p align="center"><a href="#remote-play">Remote Play</a> · <a href="#modes">Modes</a> · <a href="#features">Features</a> · <a href="#install">Install</a> · <a href="#how-to-play">How to play</a> · <a href="#known-limitations">Known limitations</a> · <a href="#roadmap">Roadmap</a> · <a href="#credits-and-licences">Credits</a></p>

> **TwinPort 1.0.0 is the first stable version. It works with VODKA 0.9.0 only**: update VODKA first, 0.8.1 and older are refused. Remote Play and the left/right split are still experimental, and some points are not verified yet: they are all listed under [Known limitations](#known-limitations).

## TwinPort 1.0 at a glance

- **Four ways to play**: Solo, shared camera for up to four, split screen for two, or [Remote Play](#remote-play) with a friend on another PC.
- **Direct Play**: in **Options**, choose **Play starts the game directly**, without the VODKA launcher window, or **Play opens the VODKA launcher** as before.
- **TV mode**: `TwinPort.exe --tv` opens a full-screen menu for the couch, in TwinPort's retro look, used entirely with a controller.
- **Steam and Big Picture**: add `TwinPort.exe` to Steam with `--play` or `--tv`. Steam follows the game, and TwinPort closes with it. [How](#steam-and-tv).
- **Updates from GitHub**: TwinPort shows a newer release at the bottom left and installs it in place. Settings, saves and mods are kept, every file is checked, and **Tools** brings back the previous version.
- **More controllers in the launcher**: Switch Pro, 8BitDo and other controllers read by VODKA's SDL are listed with their real names, tested and assigned in **Tools > Game Controllers**. Steam Input's virtual controller is no longer counted next to the real one.
- **DLSS, FSR and XeSS in co-op**, with one image history for each player in split screen. FSR and XeSS were tried on an NVIDIA card only: reports from AMD and Intel owners are welcome.
- **A faster split screen**: TwinPort draws only the part of each view you can see. On the test PC (4K, ray tracing, DLSS Quality), about 10 % more images per second in top/bottom and 13 % in left/right than without it.

**New since 1.0.0 RC 2**

- **VODKA 0.9.0**: the co-op game is built on the new VODKA. Its Smooth frame pacing and held Ray Reconstruction picture are left out while two views are drawn, because they are made for one view.
- **Steadier players**: the shared camera no longer turns by itself, player 2's view keeps its direction after being downed, and a player who pushes the stick without moving gets a fresh walk after about a second.
- **A first Play that works**: when VODKA refuses it while checking the NVIDIA driver, TwinPort waits and sends it again by itself.

<p align="center"><img src="assets/screenshots/tv-mode.png" alt="TwinPort TV mode: a big Play button, the mode, external mods and how to launch, made for a controller" width="640"></p>

Everything, fixes included: [changelog](CHANGELOG.md).

## Remote Play

**One game, two PCs.** You run GTA VI. Your friend joins as player 2 from their own PC, with **their own full-screen view, the game's sound and their own controller**, vibration included. They need no GTA VI, no VODKA and no TwinPort: only the small [Remote client](https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-Remote-Client-0.9.0-win64.zip), with nothing to install.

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
| Speed on the test PC* | About 42 images per second | About 38 | About 14 to 17 for each player | Two views are drawn: expect split-screen speed |

<sub>* RTX 5070 Ti, 4K, DLSS Quality, ray tracing, heavy rain: a demanding scene. Up to about 21 for each player in lighter ones. A lower resolution or ray tracing off runs faster.</sub>

<p align="center"><img src="assets/screenshots/launcher.png" alt="TwinPort main window with its modes" width="676"></p>

## Features

- **Join at any time**: players 2 to 4 press START. It never pauses the game. Player 2 can leave and come back.
- **Own character**: player 2 can play Jason or Lucia when the story makes them available.
- **Own weapons**: real ammo for players 2 to 4, or unlimited, and a weapon wheel for player 2 in split screen.
- **Aim that fits you**: automatic, assisted or free for players 2 to 4.
- **Look after each other**: health, down and revive, one press to regroup the team, friendly fire off by default.
- **Vehicles**: drive together, as driver or passenger. Whoever drives can aim and shoot, turn the shared camera with their own stick, and feel the car in their own controller. In split screen, player 2's view stands further back in a vehicle and turns with it.
- **Cameras** for the shared screen: classic, Smart or Aerial.
- **Controller manager**: see every controller live, assign it to a player, test vibration. Xbox, DualShock 4 and DualSense.
- **Eight languages**: English, French, Spanish, German, Italian, Brazilian Portuguese, Russian and Simplified Chinese (TwinPort and its in-game menu).
- **Your game stays yours**: saves, settings and mods are not touched. Solo is one click away.

<p align="center"><img src="assets/screenshots/controllers.png" alt="TwinPort controller manager with four player slots" width="600"></p>

## Install

You need GTA VI running on **VODKA 0.9.0**, Windows 10 or 11 (64-bit) and one controller per player.

1. Download [TwinPort](https://github.com/tadikwa/twinport/releases/download/v1.0.0/TwinPort-1.0.0-win64.zip) and extract its `TwinPort` folder next to `vodka.exe`.
2. Open `TwinPort\TwinPort.exe` and choose a mode. Remote is in **Options**.
3. Click **Play**, then **Play** in VODKA. With **Options > Play starts the game directly**, the game starts without the VODKA window.

TwinPort is not code-signed: if SmartScreen warns, click **More info**, then **Run anyway**.

**Update:** from 1.0 on, TwinPort offers each new release itself (bottom left, or **Tools**), from its GitHub release only. Update VODKA to 0.9.0 first (older versions are refused). From 1.0.0 RC 1 (its updater has known defects), 0.9.2 or older (no updater), by hand once: close TwinPort and VODKA, then extract the new `TwinPort` folder over the old one. Tick **Load external mods** again if you used it. To stop the daily check, write `off` in `TwinPort\update-check.txt`.

### Steam and TV

In Steam: **Games > Add a Non-Steam Game to My Library**, choose `TwinPort\TwinPort.exe`, then in its **Properties**, under **Launch options**, write:

- `--play` to start the game directly with your last TwinPort settings: Steam shows the game as running until it closes;
- `--tv` for TwinPort's TV menu, made for Big Picture and a controller. It comes back after the game.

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

- **VODKA 0.9.0 only**, with the game build it runs. VODKA 0.8.1 and older are refused; a newer VODKA needs a new TwinPort.
- **Updates**: do not use the built-in updater **of 1.0.0 RC 1**: if a file is locked or the update is cut, the previous-version backup or a file you changed can be lost. Install this version by hand; the updater of RC 2 and later is fixed and tested by script, but its button has not been tried on a real update yet.
- **TV mode**: the menu listens to controllers only while it is in front. If it does not react, bring it to the front once (Alt+Tab or a click). `--tv` sent to a classic TwinPort window that is already open only brings that window to the front.
- **Remote Play**: experimental, same local network only, one remote player. [Details](docs/REMOTE.md#current-limits).
- **Speed**: split screen and Remote draw the world twice. See the table above. In a new place, the game can freeze for about a second while VODKA 0.9.0 prepares its shaders; it does not come back the next time.
- **Video memory**: about 11.5 GB for the game in split screen on the test PC, in the same scene, plus what Windows uses.
- **Sound in split screen**: left and right follow player 2's camera, so player 1 can hear sounds from the wrong side. The Remote client plays the same sound as the host.
- **Picture**: nights are darker than on VODKA 0.8.1, mostly in the shadows; VODKA alone shows the same. In Solo and shared camera, its Smooth frame pacing shows fewer but evenly spaced images; it can be turned off in VODKA's settings (F10).
- **Picture in split screen**: some scenery flicker can remain, and nearby pedestrians can switch to simplified geometry. Some game prompts show in player 2's half. Frame Generation is off while the screen is split; in shared camera, FSR and XeSS have it, DLSS does not in co-op. In top and bottom on a screen wider than 16:9, other players' name tags can sit slightly off.
- **Startup**: VODKA sometimes stops a few seconds after Play with `0x80000003`, in Solo too. Click **Play** again. Right after its window opens, VODKA can answer that the installation is already in use while it checks the NVIDIA driver settings: TwinPort waits for that check to end and sends **Play** again by itself, one time only.
- **VODKA 0.9.0's Rain Fix**: this VODKA option, on by default, resumes your game on a fixed view. Player 1 touches a stick to take control; the other players then press START.
- **Controllers**: Switch Pro and 8BitDo are read through SDL only when the game is started by TwinPort's Play, and were tested with virtual controllers only. Older DirectInput pads do not work in Co-op yet. A controller plugged in while the game runs shows in TwinPort after the game. DualShock 4 was tested with virtual pads only; no DualSense was tested. Remote needs an Xbox (XInput) controller.
- **Shared camera**: while player 1 aims, the view follows player 1 only.
- **Players 2 to 4**: their jump does not really lift them off the ground yet, and they are not shown on the map.
- **Reported, never reproduced on the test PC**: player 2's camera turning on its own in split screen, and moving after joining inside a building. If you see either, `shvi.log` and a short video help a lot.
- **Other mods**: Kerosene (**Load external mods**) is not yet checked on VODKA 0.9.0. Leave VODKA's Frame Warp off. Parsec is not tested.

<details><summary><b>What was tested, and how</b></summary>

"Automated" means real runs of the game, driven by virtual Xbox controllers on one PC.

| | |
|--|--|
| 1.0.0 from its release ZIP, on VODKA 0.9.0: first start, split screen (both layouts), four players, shared camera, Solo, driving, Direct Play, TV mode, Remote on one PC | Automated |
| Split screen speed on VODKA 0.9.0 | Automated, on the same game files as 1.0.0: 1 to 4 % below RC 2, at rest and walking, with and without ray tracing, in DLSS Quality and Performance; FSR and XeSS load and keep the same speed. NVIDIA card only |
| 1.0 launcher: Direct Play, TV mode, Steam Big Picture with `--play` and `--tv` | Automated, with a virtual controller |
| Updates | Off-game tests (bad downloads, dangerous paths, a simulated cut at each step, cleanup failures, rollback) and the way from the published RC 2 ZIP to 1.0.0 and back, with player files kept. A real download from GitHub was tried by script, from RC 1 to RC 2. **The update button itself has not been tried** |
| FSR and XeSS in co-op, RC 2 | Automated, in game: split screen and shared camera, with and without Frame Generation, NVIDIA card only. **Not tested on AMD or Intel** |
| Split screen speed, RC 2 | Automated: the same game with the change on and off every 10 seconds, at rest and walking, NVIDIA card only |
| Physical controllers | Played by the author on 0.7.0, 0.8.0 Alpha 1 and the Beta 3 candidate; no recorded test on 0.9.2 or 1.0 |
| Remote Play | Automated, host and client on one PC; not between two PCs |
| Real ammo | Automated, four weapons of player 2: 146 shots, 146 rounds; not every weapon |
| Player 2's wheel, leaving and joining again, Jason and Lucia, vehicles | Automated |
| Co-op rules, friendly fire, down and revive, aim modes | Automated; not yet in a mission |
| Left/right, whole 16:9 views on a 32:9 screen (5120x1440, VODKA's Ultrawide on and off) and at 7680x2160 | Automated on a real 5120x1440 screen; 7680x2160 rendered on that screen, no 7680x2160 screen tried |
| Issue 1: players 2 to 4 getting in and out of cars | Automated: 60 times in a row per run, shared camera and split screen, no freeze (0.9.0 froze within a few times) |
| Kerosene | Automated on VODKA 0.7.6 only |

</details>

## Roadmap

TwinPort follows VODKA with small, regular releases. What comes next, without date or promise:

1. **Remote Play checked between two PCs**, then **over the Internet**, without a VPN or router settings. We are studying [Tailcat](https://github.com/tailscale/tailcat) for it.
2. **The update button checked** on real updates, now that a newer release exists to update to.
3. **An easier TV mode**: always in front and ready for the controller, however it is started.
4. **An even faster split screen**: with ray tracing, the game rebuilds part of its data each time the view changes.
5. **Correct left and right sound** for each player in split screen.
6. **More real hardware**: AMD and Intel cards, Switch Pro, 8BitDo and DualSense controllers. Your reports help the most here.

Ideas and bug reports are welcome in the [issues](https://github.com/tadikwa/twinport/issues).

## Credits and licences

TwinPort stands on the work of others. Thank you to:

- [VODKA](https://github.com/skuza-oss/vodka) by skuza and contributors, which runs the game;
- [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) by **vyksav**, the base of the co-op plugin, and its [VODKA port](https://github.com/ToxiCreep/4PlayersCoopVodka0.6.0) by **ToxiCreep**;
- **ScriptHook VI** by its contributors, and its NativeDB (CC BY 4.0, included unmodified). Its repository is offline today; its sources are in our source archive.

Full list: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Launcher: MIT. Co-op plugin, patches and scripts: GPL-3.0-or-later. Each release ships its complete source archive. [How it works](docs/HOW-IT-WORKS.md) · [Build guide](docs/BUILD.md)

TwinPort is an independent, free, non-commercial mod, not made by the VODKA authors and not affiliated with or endorsed by Rockstar Games or Take-Two Interactive. It contains no game file.

<p align="center"><sub>A little experiment by Tadikwa.</sub></p>

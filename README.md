<p align="center"><img src="assets/social-preview.png" alt="TwinPort: local co-op kit" width="720"></p>

<h3 align="center">Two controllers. One world.</h3>

<p align="center">
  <a href="https://github.com/tadikwa/twinport/releases/tag/v0.1.0"><b>Download 0.1.0</b></a> ·
  <a href="INTEGRATION.md">Integration guide</a> ·
  <a href="LICENSE">MIT License</a>
</p>

TwinPort is a small local co-op kit for Windows games:

- **TwinPort.exe**, a retro control panel where two players see their controllers, press A to claim one, swap seats and test vibration.
- **twinport.h**, a single C/C++ header your game includes to read that choice and report what it really uses.

They share two small text files in a folder. No injection, no hooks, no driver, no network, no installer.

<p align="center"><img src="assets/screenshots/main.png" alt="TwinPort main window with two pads linked to a running game"></p>

## Why

Local co-op code tends to rebuild the same small things: who holds which pad, what happens when one is unplugged, how to swap two players without restarting. TwinPort keeps that in one place, with a player-facing window and a plain file format any engine can read.

## Try it in one minute

1. Download `TwinPort-0.1.0-win64.zip` from the [0.1.0 release](https://github.com/tadikwa/twinport/releases/tag/v0.1.0) and unzip it anywhere.
2. Start `TwinPort.exe`, then `minimal-game.exe` from the same folder.
3. The panel shows **Linked**. Press **Swap Players** or open **Pads**: the demo switches players within a second and prints each button press per player.

The demo is a console program of about 100 lines in `examples/minimal_game.c`.

## Add it to your game

```c
#define TWINPORT_IMPLEMENTATION
#include "twinport.h"

twinport_config cfg;
twinport_default(&cfg);                          /* everyone on auto until the app saves a choice */

/* once a second */
twinport_read_config("twinport.cfg", &cfg);

/* every frame: which XInput pad drives player 1? */
int pad = twinport_pad_for(&cfg, 0, connected);  /* 0-3, or -1 */
```

Optionally write `twinport-live.txt` when your devices change, so the panel can show **in game**, and remove it on exit. [INTEGRATION.md](INTEGRATION.md) has the file formats, the rules and snippets for other languages.

## The Pads window

Each player sees their own pad live: sticks, triggers and buttons. The table shows what Windows detects, which player TwinPort assigned, and what the game reports it really uses.

<p align="center"><img src="assets/screenshots/controllers.png" alt="TwinPort Game Controllers window with Pad 1 and Pad 2 assigned and confirmed in game"></p>

## Features

- Player 1 and Player 2 assignment: press A on a pad to claim it, or leave Auto to take the first free pad. The file format also has Keyboard and None for your own tools.
- Swap Players in one click, applied live by the game.
- Live view of every pad: sticks, triggers, buttons, vibration test.
- A pad that is unplugged keeps its seat; Refresh hands the seat back to auto.
- Game link status from the game's own report, checked against the running process.
- Windows 95 style drawn pixel by pixel, sharp at any display scale.
- One exe, about 260 KB, no runtime to install. Portable: it writes only next to itself, or in the folder you pass: `TwinPort.exe "D:\Games\MyGame"`.

## Status

| What | State |
|------|-------|
| Header unit tests (C and C++) | Pass |
| App + demo on Windows 11, two XInput pads | Tried: link, swap, unlink after a crash |
| Windows 10 | Not tested |
| Bluetooth pads, Parsec, Steam Input | Not tested |
| Keyboard player in a real game | Up to the game: TwinPort only stores the choice |
| Players 3 and 4 | In the file format and header; the panel shows players 1 and 2 |

TwinPort reads XInput pads (Xbox-style, up to four). Other pads work when a tool exposes them as XInput.

## Build

Visual Studio Build Tools with the C++ workload, then:

```powershell
powershell -ExecutionPolicy Bypass -File tools\build.ps1
```

It builds `build\TwinPort.exe`, `build\minimal-game.exe` and the tests, then runs the tests. `python tools/make-icon.py` redraws the icon from the pixel art in `src/art.h`.

## License

MIT, see [LICENSE](LICENSE). Made by Bird TADIKWA. TwinPort ships no third-party code. The interface uses the MS Sans Serif and Fixedsys fonts that come with Windows; they are not included.

<p align="center"><img src="assets/screenshots/about.png" alt="About TwinPort" width="330"><br><sub>A little experiment by Tadikwa.</sub></p>

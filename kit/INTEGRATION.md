# Integration guide

TwinPort and your game share one folder and two text files. The app writes the players' choice; the game reads it, and may report back what it really uses.

| File | Written by | Read by |
|------|------------|---------|
| `twinport.cfg` | TwinPort app | your game |
| `twinport-live.txt` | your game (optional) | TwinPort app |

The folder is the app's folder by default. To use your game's folder, start the app with it: `TwinPort.exe "D:\Games\MyGame"`.

## Device values

| Value | Meaning |
|------:|---------|
| -1 | Auto: the first free connected pad |
| 0 | None: this player has no device |
| 1 | Keyboard: your game decides what that means |
| 2 to 5 | XInput pad 0 to 3 (the user index passed to `XInputGetState`) |

## twinport.cfg

ASCII, one value per line: a header, then players 1 to 4.

```
twinport-v1
3
2
-1
-1
```

Here player 1 uses pad 1 (XInput index 1), player 2 uses pad 0, players 3 and 4 are on auto.

Rules for readers:

- No file, or a file that does not parse, means: keep what you had (start with everyone on auto).
- Reject the file if the header is not exactly `twinport-v1`, a value is missing, or a value is outside -1 to 5.
- The app replaces the file atomically, so you never read half of it. Reading it once a second is enough.
- Apply a change at once, without a restart: that is what makes Swap Players feel instant.

### Auto

A player on auto takes the first connected pad (lowest index) that no other player holds explicitly and that no lower-numbered auto player already took. A player assigned to a pad keeps it while it is unplugged; the seat stays empty until the pad comes back.

`twinport_pad_for` implements this; reuse its logic in other languages.

## twinport-live.txt (optional)

What your game really uses, after resolving auto, and its process id:

```
twinport-live-v1
6912
3
2
0
0
```

The values are resolved devices: a pad (2 to 5), keyboard (1) or none (0); never auto. Write it when the devices change, and delete it when the game exits. The app shows the game as linked only while that process id is running, so a crash does not leave a false "linked" state. A crashed game still leaves its file behind; Windows can reuse the process id much later, so delete the file on start too if you want to be strict.

## C and C++: twinport.h

Copy `include/twinport.h` into your project. In exactly one source file:

```c
#define TWINPORT_IMPLEMENTATION
#include "twinport.h"
```

Everywhere else, include it without the define. Paths are UTF-8; on Windows they are converted, so folders with accents or other scripts work.

| Function | Use |
|----------|-----|
| `twinport_default(&cfg)` | Every player on auto |
| `twinport_read_config(path, &cfg)` | 1 if read and valid; on failure `cfg` is left untouched |
| `twinport_write_config(path, &cfg)` | What the app does; for your own tools |
| `twinport_pad_for(&cfg, player, connected)` | XInput index 0-3 for player 0-3, or -1 |
| `twinport_write_live(path, pid, &in_use)` | Report the resolved devices |
| `twinport_read_live(path, &pid, &in_use)` | What the app does |
| `twinport_clear_live(path)` | Call on exit |

A game loop, as in `examples/minimal_game.c`:

```c
twinport_config cfg, used;
twinport_default(&cfg);
for (;;) {
    int connected[4];
    XINPUT_STATE pads[4];
    for (int i = 0; i < 4; i++)
        connected[i] = XInputGetState(i, &pads[i]) == ERROR_SUCCESS;

    if (one_second_passed()) twinport_read_config("twinport.cfg", &cfg);

    for (int p = 0; p < TWINPORT_PLAYERS; p++) {
        int s = twinport_pad_for(&cfg, p, connected);
        used.device[p] = s >= 0 && connected[s] ? TWINPORT_PAD0 + s
                       : cfg.device[p] == TWINPORT_KEYBOARD ? TWINPORT_KEYBOARD : TWINPORT_NONE;
    }
    if (devices_changed(&used)) twinport_write_live("twinport-live.txt", GetCurrentProcessId(), &used);

    /* player p reads pads[used.device[p] - TWINPORT_PAD0] when used.device[p] >= TWINPORT_PAD0 */
}
twinport_clear_live("twinport-live.txt");
```

XInput answers slowly for empty slots. A real game checks empty slots about once a second and connected pads every frame.

## Other languages

The files are plain text, so a few lines are enough. Python:

```python
def read_twinport(path):
    try:
        lines = open(path, encoding="ascii").read().split()
    except (OSError, UnicodeDecodeError):
        return None
    if len(lines) < 5 or lines[0] != "twinport-v1":
        return None
    try:
        devices = [int(x) for x in lines[1:5]]
    except ValueError:
        return None
    return devices if all(-1 <= d <= 5 for d in devices) else None
```

C# (Unity, MonoGame, Godot .NET):

```csharp
// using System; using System.IO; using System.Linq;
static int[] ReadTwinPort(string path) {
    try {
        var l = File.ReadAllLines(path);
        if (l.Length < 5 || l[0] != "twinport-v1") return null;
        var d = l.Skip(1).Take(4).Select(int.Parse).ToArray();
        return d.All(v => v >= -1 && v <= 5) ? d : null;
    } catch (Exception) { return null; }
}
```

Engines that do not expose XInput user indexes (Unity Input System, SDL, Godot) may number pads differently. Map them to the XInput index if your engine gives it, otherwise check the order on your setup.

## Versioning

The headers `twinport-v1` and `twinport-live-v1` change only if the format does. A reader that sees another header ignores the file.

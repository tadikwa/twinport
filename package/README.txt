TwinPort 0.8.0 Alpha 1 - Independent Views - local co-op for GTA VI on VODKA
===========================================================================

ALPHA: the independent views and TwinPort Remote are new and tested on one
PC only. Classic co-op (one shared camera, up to four players) is unchanged.

1. Unzip this TwinPort folder into your VODKA folder (the one with vodka.exe).
2. Open TwinPort\TwinPort.exe and click Play, then click Play in VODKA.
3. In game, players 2, 3 and 4 press START on their controller to join.

TwinPort is not code-signed: if Windows SmartScreen warns, click
"More info" then "Run anyway".

Works with VODKA 0.7.5 only, with the game build VODKA already runs.
Open the VODKA launcher once before, so it knows your game folder.

The first time, TwinPort copies the shader files from your VODKA folder and
checks them against fixed SHA-256 fingerprints. Nothing is downloaded.

The ScriptHook VI native table for game build 1794606036 is included
(TwinPort\payload\0.7.5\shvi\natives\1794606036.json, unmodified):
GTA VI NativeDB from ScriptHook VI, CC BY 4.0, see licenses\ and
THIRD_PARTY_NOTICES.md. SHA-256:
4CF36D398780C4BC669EB61CEBBCDF2D92EB7C75423119FA1D4561264198F4F7

Independent views (alpha, two players)
- Before Play, in Co-op mode, choose the view in TwinPort's Options menu:
    View: shared camera        classic co-op, one camera (default)
    View: split top and bottom player 1 on top, player 2 below
    View: split side by side   player 1 on the left, player 2 on the right
    View: Remote               player 2 on another Windows PC of the same
                               network, with TwinPortClient.exe
- In a split view, F11 switches top/bottom and left/right. Each player has
  their own HUD: player 1 keeps the game's minimap; player 2 gets their own
  badge, weapon and marker arrows, computed from their own camera (a marker
  is hidden rather than drawn at a wrong place).
- The views render one after the other: expect about 15 to 20 images per
  second in each view, less with ray tracing on. Ray tracing stays as you
  set it in VODKA.
- Choose View: shared camera again to go back to classic co-op.

TwinPort Remote (alpha)
1. Choose Options > View: Remote, then Play as usual.
2. When the game starts, TwinPort starts the Remote host by itself.
   Windows may ask to allow TwinPortClient.exe on the network: allow it on
   private networks only.
3. Options > Copy the Remote invitation, then send it to player 2.
4. Player 2 opens TwinPortClient.exe (no install, nothing to configure), the
   game appears by itself on the same network; the first time, Rejoindre
   (Join) and paste the invitation. Player 2 plays with their own controller
   on their PC. Esc shows the menu, F11 switches full screen.
- The invitation is valid for 3 minutes and pairs that PC once. Closing the
  game stops the host. The client's texts are in French in this alpha.
- The portable client is also inside this package:
  TwinPort\payload\0.7.5\remote\TwinPortClient.exe

Controllers
- One controller per player, up to four. Player 1 plays with the first
  controller, the others join with START.
- Test & Configure in TwinPort shows the four controllers live, assigns a
  player with A (a controller already taken swaps places) and tests
  vibration player by player.
- Three and four players are supported by the design, not tested yet.
- In game, F8 or RB + D-Pad Right opens the TwinPort menu: players (each
  with their controller, weapon and character), revive, regroup, camera,
  co-op rules and options. RB + D-Pad Left stays Kerosene's. ViceMenu uses
  RB + D-Pad Right too.

Co-op rules (in-game menu, saved for the next session)
- Friendly fire between players: off by default.
- Aim of players 2 to 4: Automatic (default: LT locks the best enemy, a
  flick of the right stick switches target), Assisted (the right stick
  aims, pulled toward a nearby enemy) or Free (no help). A frame of the
  player's colour shows each target. Never a teammate.
- Ammo for players 2 to 4: real (shots use their stock) or unlimited.
- Revive: stand beside a downed teammate for 3 seconds to stand them up.
  The rule adds the menu (manual) or an automatic revive 5 seconds after going
  down. Downed teammates also come back when player 1 respawns.
- Health bars: in a corner, above heads, both, or off.

Players 2 to 4 on an Xbox controller
  Left stick       move, or steer a vehicle
  A                sprint (hold while moving)
  X                jump (unreliable: A only makes small hops)
  Y                enter or leave a vehicle
  B                pick up an item, break free from a close attack
  LT, right stick  aim
  RT               attack, or accelerate in a vehicle
  LB               change weapon

Update from an earlier TwinPort
- Close TwinPort and VODKA, then unzip this TwinPort folder over the old
  one and replace the files. Saves, settings, caches and mods stay as they
  are. The first Play prepares the VODKA 0.7.5 files once. Tick "Load
  external mods" again if you used it. The old 0.7.1 or 0.7.2 folder in
  TwinPort\payload is no longer used and can stay.

Other mods
- Tick "Load external mods" in TwinPort to load your VODKA mods folder in
  co-op. Kerosene is not fully verified with TwinPort yet.
- Use one camera mod at a time.

Language
- TwinPort follows the Windows display language (English, French, Spanish,
  German, Italian, Brazilian Portuguese, Russian, Simplified Chinese).
  Options > Language chooses another one. The in-game menu uses the same
  choice, or the game's language when the choice is automatic.

Back to solo or uninstall
- Choose Solo, then Play: VODKA starts as before.
- To uninstall, use Tools > Restore Solo and uninstall, then delete the
  TwinPort folder. Your saves and settings stay where VODKA keeps them.

Licences and sources: THIRD_PARTY_NOTICES.md and the licenses folder.
Sources: https://github.com/tadikwa/twinport
Not affiliated with Rockstar Games, Take-Two or the VODKA project.
TwinPort contains no game files.

A little experiment by Tadikwa.

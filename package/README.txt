TwinPort 1.0.0 - local co-op for GTA VI on VODKA
================================================

First stable version. Its automated tests ran on one PC with virtual
controllers; the known limits are listed below and in the release.

1. Unzip this TwinPort folder into your VODKA folder (the one with vodka.exe).
2. Open TwinPort\TwinPort.exe, choose the mode, click Play, then click
   Play in VODKA:
     Solo                                the original VODKA, no co-op
     Co-op - shared camera               classic co-op, up to four players
     Co-op - split top/bottom (2 players)   player 1 on top, player 2 below
     Co-op - split left/right (experimental)
                                         side by side; on a 32:9 screen
                                         each player gets a whole 16:9 view
     Co-op - Remote (experimental)       player 2 on another PC
   TwinPort remembers the mode for the next time.
3. In game, players 2, 3 and 4 press START on their controller to join.
   In split screen, the screen splits as soon as player 2 presses START.

TwinPort is not code-signed: if Windows SmartScreen warns, click
"More info" then "Run anyway".

Launch options (1.0)
- In Options, "Play starts the game directly" opens no VODKA launcher
  window; "Play opens the VODKA launcher" works as before.
- TwinPort.exe --play starts the game directly with your last settings and
  closes with it: use it for a Steam shortcut (Add a Non-Steam Game, then
  add --play to its launch options). Steam follows the game.
- TwinPort.exe --tv opens a full-screen menu made for a TV and a
  controller (Play, mode, external mods, launch, update, quit).

Updates (1.0)
- TwinPort checks GitHub once a day at most for a newer public release and
  shows it at the bottom left (and in Tools). One click downloads it from
  the official GitHub release, checks its size and SHA-256, and replaces
  TwinPort's own files only: your settings, saves and mods stay. If the
  update fails, or the PC stops in the middle, TwinPort finishes it or
  puts the previous version back, at the latest at its next start.
  Tools > Go back to TwinPort (previous version) undoes the last update.
- To turn the check off, write off in TwinPort\update-check.txt.
- From 1.0.0 RC 1, do not use its updater (it has known defects), and
  0.9.2 and older have none: unzip this version over them by hand once.

Works with VODKA 0.9.0 only (not 0.8.1), with the game build VODKA already runs.
Open the VODKA launcher once before, so it knows your game folder.

The first time, TwinPort copies the shader files from your VODKA folder and
checks them against fixed SHA-256 fingerprints. Nothing is downloaded.

The ScriptHook VI native table for game build 1794606036 is included
(TwinPort\payload\0.9.0\shvi\natives\1794606036.json, unmodified):
GTA VI NativeDB from ScriptHook VI, CC BY 4.0, see licenses\ and
THIRD_PARTY_NOTICES.md. SHA-256:
4CF36D398780C4BC669EB61CEBBCDF2D92EB7C75423119FA1D4561264198F4F7

Split view (beta, two players)
- Before Play, choose a split mode in TwinPort's main window. In game,
  player 2 presses START: the screen splits at once. In the in-game menu,
  Camera & display > Split screen (A) switches top/bottom and left/right;
  TwinPort keeps the choice.
- Each player has their own HUD: player 1 keeps the game's minimap;
  player 2 gets their own badge, weapon and marker arrows, computed from
  their own camera (a marker is hidden rather than drawn at a wrong place).
- The two views render one after the other: expect about 14 to 17 images
  per second in each view in 4K with ray tracing on our test PC (RTX 5070
  Ti), more in light scenes, at a lower resolution or without ray tracing.
  Ray tracing stays as you set it in VODKA.
- Each view keeps its own auto exposure (Beta 4): player 1's half now
  hardly changes when player 2 turns toward a brighter or darker place.
- Characters stay detailed when the players move apart (Beta 5).
- Player 2's weapon wheel (Beta 5): hold LB, aim with the right stick,
  release to equip. A short press on LB takes the next weapon.
- Player 2 can be removed from the menu and join again with START.
- Choose Co-op - shared camera again to go back to classic co-op.
- Known limits: some game prompts show in player 2's half; a third
  player in a two-seat car shows through the bodywork; a story character that the
  story hides (Lucia early on) is refused for player 2. Some flicker of the
  scenery can remain in split screen, and nearby pedestrians can still
  switch to simplified geometry. Left and right
  in the sound follow player 2's camera, so player 1 can hear
  sounds coming from the wrong side.
  Top and bottom on a screen wider than 16:9: other players' name
  tags can sit slightly off. Frame Generation is off while the screen
  is split.

TwinPort Remote (experimental): player 2 on another PC
- Your friend needs no GTA VI, no VODKA and no TwinPort: only the Remote
  client, a separate ZIP on the release page (or this file of yours:
  TwinPort\payload\0.9.0\remote\TwinPortClient.exe).
- Both PCs on the same local network. Not over the Internet, not through
  a VPN yet.
- You: Options > Co-op - Remote, Play, then Play in VODKA. When TwinPort
  says "TwinPort Remote ready": Options > Copy the Remote invitation
  (valid 3 minutes, once per PC). Send it privately.
- Your friend: opens the client, clicks Join, pastes the
  invitation, then presses START once your game is on screen.
- They hear the game (M or the sound button mutes it) and feel the
  vibration in their controller. Use a headset if you also talk: the
  client plays the same sound as your PC. Tested on one PC only.
- Guide: https://github.com/tadikwa/twinport/blob/main/docs/REMOTE.md

Controllers
- One controller per player, up to four. Player 1 plays with the first
  controller, the others join with START.
- Test & Configure in TwinPort shows the four controllers live, assigns a
  player with A (a controller already taken swaps places) and tests
  vibration player by player.
- Three and four players: tested with virtual controllers only.
- Nintendo Switch Pro, 8BitDo and other SDL controllers (1.0): TwinPort
  now lists them with their real names, like the co-op game, through
  VODKA's own SDL3.dll, and ships community controller mappings
  (SDL_GameControllerDB, zlib). Steam Input's virtual controller is no
  longer counted twice. Tools > Controller diagnostic saves
  controller-diagnostic.txt (no names, paths or serial numbers) to attach
  to a bug report. A VODKA launcher you open yourself gives the co-op
  game Xbox-style (XInput) controllers only. Tested with virtual
  controllers only.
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
- Ammo for players 2 to 4: real or unlimited. With real ammo, each shot now
  leaves their own stock and an empty weapon stops firing (Beta 6).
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
  LB               change weapon; hold for player 2's weapon wheel
                   (split screen, on foot)

At the wheel (players 2 to 4)
  RT, LT           accelerate, brake and reverse
  LB held          aim with the right stick, RB fires, X changes weapon
  RB alone         handbrake
  Right stick      turn the shared camera (Smart and Aerial cameras), or
                   player 2's own view in split screen
  R3               look behind
  The driver's own controller vibrates with the car.

Update from an earlier TwinPort
- Close TwinPort and VODKA, then unzip this TwinPort folder over the old
  one and replace the files. Saves, settings, caches and mods stay as they
  are. The first Play prepares the VODKA 0.9.0 files once. Tick "Load
  external mods" again if you used it. The old 0.7.1 or 0.7.2 folder in
  TwinPort\payload is no longer used and can stay.

VODKA 0.9.0
- Its Rain Fix option, on by default, resumes your game on a fixed view:
  player 1 touches a stick to take control, then the others press START.
- The game can freeze for about a second the first time you meet a new
  place or effect, while VODKA prepares its shaders again.
- Fewer but evenly spaced images in Solo or shared camera: that is VODKA's
  Smooth frame pacing. It can be turned off in VODKA's settings (F10).

Other mods
- Tick "Load external mods" in TwinPort to load your VODKA mods folder in
  co-op. Kerosene is not yet checked on VODKA 0.9.0.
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

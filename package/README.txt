TwinPort 0.3.1 - local co-op for GTA VI on VODKA
================================================

1. Unzip this TwinPort folder into your VODKA folder (the one with vodka.exe).
2. Open TwinPort\TwinPort.exe and click Play, then click Play in VODKA.
3. In game, player 2 presses START on the second controller to join.

TwinPort is not code-signed: if Windows SmartScreen warns, click
"More info" then "Run anyway".

Works with VODKA 0.7.2 only, with the game build VODKA already runs.
Open the VODKA launcher once before, so it knows your game folder.

The first time, TwinPort copies the shader files from your VODKA folder and
downloads the ScriptHook VI native table from GitHub (about 1.2 MB). Both are
checked against fixed SHA-256 fingerprints.

Controllers
- Player 1 plays with the first controller, player 2 with the next one.
- Test & Configure in TwinPort shows each controller live, lets you swap
  players and tests vibration.
- In game, F8 or L3 + R3 opens the co-op menu (more players, weapons,
  character, camera, remove a player). RB + D-Pad Left stays free for
  Kerosene.

Player 2 on an Xbox controller
  Left stick       move, or steer a vehicle
  A                sprint (hold while moving)
  X                jump
  Y                enter or leave a vehicle
  B                pick up an item, break free from a close attack
  LT, right stick  aim
  RT               attack, or accelerate in a vehicle
  LB               change weapon

Other mods
- Tick "Load external mods" in TwinPort to load your VODKA mods folder in
  co-op. Kerosene is not verified with TwinPort 0.3.1 yet.
- Use one camera mod at a time.

Back to solo or uninstall
- Choose Solo, then Play: VODKA starts as before.
- To uninstall, use Tools > Restore Solo and uninstall, then delete the
  TwinPort folder. Your saves and settings stay where VODKA keeps them.

Licences and sources: THIRD_PARTY_NOTICES.md and the licenses folder.
Sources: https://github.com/tadikwa/twinport
Not affiliated with Rockstar Games, Take-Two or the VODKA project.
TwinPort contains no game files.

A little experiment by Tadikwa.

# Changelog

## 1.0.0

**First stable version, for VODKA 0.9.0 only.** It is release candidate 3, which was never published, with its final version number: `TwinPort.exe` is rebuilt for that number only and the text file `README.txt` is updated. Every other file of the download is byte for byte the tested candidate. That is why `vodka-coop.exe` still gives `1.0.0-rc3+vodka.0.9.0` as its build ID in the logs.

If you come from 1.0.0 RC 2, everything under **1.0.0 RC 3** below is new to you.

- Update VODKA to 0.9.0 first, then TwinPort: from RC 2 with its own updater, from RC 1, 0.9.2 or older by hand.
- The Remote client is still that of 0.9.0, byte for byte, and is a separate download of this release.
- Not verified: Remote Play between two PCs, the update button on a real update, physical controllers, AMD and Intel cards, Kerosene and other mods on VODKA 0.9.0, Parsec.

## 1.0.0 RC 3

Never published on its own: it became 1.0.0.

Now on **VODKA 0.9.0** (0.8.1 is no longer supported by this version; the game build is the same). Update VODKA first. `vodka-coop.exe` is rebuilt (build ID `1.0.0-rc3+vodka.0.9.0`), as are the plugin and `TwinPort.exe`. `shvi_core.dll` is that of 0.9.1, the NativeDB table and the Remote client those of 0.9.0.

From VODKA 0.9.0

- Everything VODKA 0.9.0 changes in its own core comes with it: see [its release notes](https://github.com/skuza-oss/vodka/releases/tag/v0.9.0). Its shaders are prepared again at the first start, which takes longer once.
- With two views (split screen, Remote), two of its new features stay off because they are made for one view: **Smooth frame pacing**, which would time the two players' pictures as one, and the held **Ray Reconstruction** picture, which could show one player's picture to the other. Both work as in VODKA in the shared camera and in Solo.
- `vodka-coop.exe` is now compiled for the same processors as VODKA's own `vodka.exe` (x86-64-v3, AVX2, which VODKA already requires). Earlier versions were compiled for any 64-bit processor. No measurable gain in split screen on the test PC, where the graphics card is the limit.

Fixed

- The first Play could do nothing: VODKA refuses it while it checks the NVIDIA driver settings, just after its window opens. TwinPort now runs the new core once before opening VODKA, so that this check stays short, and if Play is still refused it waits for the end of the check and sends Play again, one time only and never while a game runs.
- The shared camera no longer drifts by itself: the small push that keeps the game's idle camera away is now taken back at once.
- Split screen: player 2's view keeps its direction when it stops and comes back (player 2 downed, player 1 not in control), instead of starting again from player 1's.
- A player 2 to 4 who pushes the stick for more than a second without moving gets a fresh walk. The TwinPort log says so ("walk restarted").
- Leaving a vehicle entry or breaking free no longer clears at once the tasks of a player who is falling, which can crash the game (found by [FasterMP](https://github.com/traidy2222/FasterMP), see THIRD_PARTY_NOTICES.md).

Speed

- Split screen runs at the speed of RC 2, 1 to 4 % below it, measured with the same scenes and settings on the test PC (RTX 5070 Ti, 4K). VODKA 0.9.0 brings no gain there.
- Solo and the shared camera can show fewer images per second than on VODKA 0.8.1, but evenly spaced: that is VODKA's new Smooth frame pacing, on by default. It can be turned off in VODKA's settings (F10).

Known limitations

- The first time you meet a new effect or place, the game can freeze for about a second while VODKA 0.9.0 prepares its shaders again. It does not come back the next time.
- Night scenes are darker than on VODKA 0.8.1, mostly in the shadows (about 10 to 25 % on the test scenes). VODKA alone, without TwinPort, shows the same change.
- Ray Reconstruction keeps one image history for both views in split screen, as in RC 2.
- VODKA 0.9.0's Rain Fix, on by default, resumes the game on a fixed view: player 1 touches a stick to take control, then the other players press START.
- VODKA's launcher log can say that this custom `vodka.exe` has no matching stamp for `shader-replace`. The two do come from the same VODKA release: the line can be ignored.
- Those of RC 2 otherwise.

## 1.0.0 RC 2

Still on **VODKA 0.8.1**. `vodka-coop.exe` is rebuilt (build ID `1.0.0-rc2+vodka.0.8.1`), as are `TwinPort.exe` and the update script. The plugin is that of 0.9.2, `shvi_core.dll` that of 0.9.1, the NativeDB table and the Remote client those of 0.9.0.

**From 1.0.0 RC 1, install this version by hand**: the update would be run by the updater of RC 1, which has the defects fixed here.

Faster

- **Split screen draws only what you see.** Each view shows half of a full picture; TwinPort now limits the heaviest screen passes to that half, plus a margin. Measured on the test PC (RTX 5070 Ti, 4K, ray tracing, DLSS Quality), in the same game, the change on and off every 10 seconds: top/bottom from 15.6 to 17.2 images per second for each player (**+10 %**), left/right from 13.6 to 15.3 (**+13 %**). No seam and no visible edge in the recorded picture. The shared camera, Solo, Remote's full-screen view and screens of 32:9 and wider in split screen are not concerned. It needs DLSS, FSR or XeSS on, as VODKA's settings have by default. To turn it off, set the environment variable `TWINPORT_PARTIAL=0`.

Fixed (game)

- **FSR and XeSS now work in co-op.** VODKA looked for their files next to TwinPort's co-op program, did not find them, and the game silently kept its own upscaler whatever you had chosen. TwinPort now uses the ones VODKA installed. In split screen each player has their own image history, as with DLSS already. With them, the change above takes top/bottom from 14.5 to 16.0 images per second for each player (FSR) and from 14.2 to 15.4 (XeSS). Their Frame Generation works in the shared camera, and stays off in split screen. Tried on an NVIDIA card only, never yet on AMD or Intel.

Fixed (updater)

- The four defects of RC 1 found by an independent review: a locked file or a cut at the wrong moment could lose the backup of the previous version or a file you had changed, or report a half-updated copy as finished.
- **Recovery after a cut works again.** TwinPort repairs an interrupted update at its next start, but the running `TwinPort.exe` was itself one of the files to put back, and Windows refused: Play stayed blocked for good. It is now put back while it runs, and TwinPort restarts by itself.
- A damaged `last.json` no longer blocks every later update: only the return to the previous version is lost.
- "Already up to date" no longer closes TwinPort.
- After a cut, the next start finishes the update or puts the previous version back before anything else runs. Player files (controllers, saves of settings, view files) are never replaced.

Fixed (launcher)

- Play works when VODKA's folder has square brackets in its name.

If RC 1 stays blocked after an interrupted update

- Close TwinPort, delete the file `TwinPort\updates\transaction.json`, then extract this version over the old one.

Known limitations

- FSR and XeSS in co-op have only run on an NVIDIA card: reports from AMD and Intel owners are welcome.
- The updater's fixes are tested off game, from the published RC 1 ZIP to this one and back. An automatic second review found the recovery defect above, now fixed; the original reviewer has not seen the final code, and no update from GitHub has run yet: the first will be from this version to the next.
- Those of RC 1 otherwise.

## 1.0.0 RC 1

Still on **VODKA 0.8.1**. Only the launcher side changes: `TwinPort.exe`, its scripts, translations and notices, and a new controller mappings file. `vodka-coop.exe` (build ID `0.9.1+vodka.0.8.1`), `shvi_core.dll`, the plugin, the NativeDB table and the Remote client are those of 0.9.2: everything 0.9.2 does in game stays the same.

New

- **Direct Play.** In Options, **Play starts the game directly** (no VODKA launcher window) or **Play opens the VODKA launcher** as before. `TwinPort.exe --play` starts the game with your last settings and closes with it: made for a Steam shortcut, and Steam follows the game. A `--play` sent to a TwinPort that is already open is handed to it and still follows the game.
- **TV mode.** `TwinPort.exe --tv` opens a full-screen menu made for a TV, in TwinPort's retro look, usable entirely with a controller (any controller VODKA's SDL reads, or XInput), keyboard or mouse: Play, mode, external mods, launch, update, quit. It comes back to the menu after the game. Tried through Steam Big Picture.
- **Updates from GitHub.** TwinPort checks the official GitHub releases once a day at most (`off` in `update-check.txt` turns this off) and shows a newer version at the bottom left, in Tools and in the TV menu. The update is downloaded from the GitHub release only, its size and SHA-256 are checked, dangerous paths and player files are refused, and only TwinPort's own files are replaced, in one journaled transaction. Your settings, saves and mods are kept; a file you changed that the new version drops is kept aside, not deleted. If the update fails or the PC stops in the middle, TwinPort finishes it or puts the previous version back, at the latest at its next start. Tools can go back to the previous version. 0.9.2 and older have no updater: install 1.0 by hand once.
- **Native controller support in the launcher.** TwinPort reads controllers the way the co-op game does, through VODKA's own SDL: Nintendo Switch Pro, 8BitDo and other SDL controllers are listed with their real names, can be tested in Tools > Game Controllers (buttons, vibration) and assigned to players 1 to 4. A filtered copy of SDL_GameControllerDB (zlib) is shipped and given to the game; nothing is downloaded.
- **Steam Input.** Steam's virtual controller is no longer counted next to the real one. In 0.9.2, with Steam Input on, assigning a player from the launcher could point to the wrong controller in game.
- **Controller diagnostic** (Tools) also saves `controller-diagnostic.txt`, without user names, folder paths or serial numbers, to attach to a bug report.

Known limitations

- Release candidate: the update manager is still waiting for an independent review. It is first used for the update after this one.
- Physical controllers (Switch Pro, 8BitDo, Steam Input with a real controller): tested with virtual controllers and the real SDL library only.
- A controller plugged in while the game runs is listed by TwinPort only after the game closes (the game sees it).
- Starting the VODKA launcher by hand, not through TwinPort's Play, gives the co-op game XInput controllers and no controller mappings.
- `--tv` sent to a classic TwinPort window that is already open only brings it to the front.
- Those of 0.9.2 otherwise.

## 0.9.2

A fix release, still on **VODKA 0.8.1**. The plugin, TwinPort.exe and the mode script change. `vodka-coop.exe` (build ID `0.9.1+vodka.0.8.1`), `shvi_core.dll` and the NativeDB table are those of 0.9.1, the Remote client that of 0.9.0.

Fixed

- **Players 2 to 4 no longer stop every half second while running or sprinting.** Their walk target sat 4.5 m ahead and was renewed every 450 ms: a running character braked to arrive before each renewal. The target now lies further ahead the faster they go. On the test bench, the median sprint speed of player 2 went from 1.9 to 6.5 m/s; walking is unchanged.
- **Nintendo Switch Pro and 8BitDo controllers in co-op.** The co-op game sits in `TwinPort\payload` and did not find VODKA's `SDL3.dll`, so it read Xbox-style (XInput) controllers only. TwinPort now points it to the `SDL3.dll` of your VODKA folder, as the original VODKA does. If the VODKA launcher is already open when you click Play in a co-op mode, TwinPort closes it and starts it again so the game gets that setting; if it does not close, TwinPort asks you to close it.

Known limitations

- **Player 2's camera can still turn on its own** in split screen: reported, not reproduced on the test bench, not fixed.
- **Moving after joining inside a building** can still go wrong: reported, not reproduced on the test bench, not fixed. TwinPort now writes the building and room of each joining player in its log (`shvi.log`) to help.
- Switch Pro, 8BitDo and other physical controllers: tested with virtual controllers only.
- A VODKA launcher you open yourself, not through TwinPort's Play, gives the co-op game XInput controllers only.
- Remote Play between two PCs: not tested again.
- Those of 0.9.1 otherwise.

## 0.9.1

A fix release, still on **VODKA 0.8.1**. `vodka-coop.exe` (build ID `0.9.1+vodka.0.8.1`), `shvi_core.dll` and TwinPort.exe change. The plugin, the Remote client and the NativeDB table are those of 0.9.0.

Fixed

- **The game no longer freezes and closes after players 2 to 4 get in and out of vehicles.** TwinPort's per-image work could end a character's task while another game thread was ending it too: the same memory was freed twice, a lock stayed held, the game froze for 20 seconds and stopped. TwinPort now does that work at the moment of the game's image where it cannot happen. Reported in issue 1.
- **Left and right split screen fills a 32:9 screen.** With VODKA's Ultrawide, or with the resolution VODKA picks by default on a 5120x1440 screen, the two views came out too wide, with black bars. For that mode TwinPort now asks VODKA for two whole 16:9 views: 2560x1440 each on a 5120x1440 screen, 3840x2160 each on 7680x2160. Your VODKA settings are not changed; Ultrawide is only left out of these runs.
- **Each player keeps their own image history at any resolution.** When the game's picture was not 16:9, the two views shared the textures that carry the previous images, which adds flicker and ghosting.
- **The minimap and the interface no longer blink in split screen**: each half shows its own player's interface at every image.
- **Frame Generation is off while the screen is split**, and comes back when it is not. It worked from one player's camera and motion only, while the screen showed both players.

Known limitations

- Top and bottom split screen on a screen wider than 16:9: other players' name tags can sit slightly off.
- Those of 0.9.0 otherwise.

## 0.9.0 "Drive Together"

Still on **VODKA 0.8.1**, its latest version. `vodka-coop.exe` (build ID `0.9.0+vodka.0.8.1`), `shvi_core.dll`, the plugin, TwinPort.exe and the Remote client and host change. The NativeDB table is the Alpha 1 file. From now on TwinPort uses plain version numbers: no more "0.8.0 Beta n".

New at the wheel, for players 2 to 4

- **Aim and shoot while driving.** Hold LB and aim with the right stick, RB fires, X changes weapon; RB alone stays the handbrake. A driver with empty hands draws a gun. With real ammo, every round leaves their reserve.
- **The driver turns the shared camera** with their own right stick and looks behind with R3, with the Smart and Aerial cameras.
- **The driver feels the car**: engine, impacts and gunfire reach the controller of whoever holds the wheel, instead of player 1's only.
- In split screen, **player 2's view stands further back in a vehicle**, turns with it, comes back behind it on the move, and looks behind with R3.

Smoother split screen

- **About 10 % more images per second** standing still and 4 % walking on the test PC, and steadier: the slowest 1 % of images come 11 % faster. With NVIDIA Reflex, the driver's wait before each image was set by the other player's image and left the card idle; TwinPort now sets that wait itself. The delay between a press and its image stays the same within 2 ms (57 to 58 ms from the game's step to the finished image). Two runs of each, RTX 5070 Ti, 4K, ray tracing. NVIDIA cards with Reflex only; Remote Play keeps its own pace.

New in Remote Play (same local network)

- **The game's sound** reaches the friend's PC. Only the game is captured, nothing else that plays on the host. **M** or the sound button mutes it.
- **Vibration** reaches the friend's Xbox controller: engine, impacts and gunfire. It stops by itself if the connection drops.
- The client's window is **in English**, or in French when Windows is in French.
- A Beta 6 client still joins a 0.9.0 host, and the reverse, with the picture only: both need 0.9.0 for sound and vibration.

Fixed

- A player whose boarding takes too long keeps the seat they reached.
- A driver who steps out gets the wheel back when player 1 is still a passenger.
- Driving orders are renewed before they lapse: a long drive no longer drops the throttle.
- A passenger's aim ends cleanly when they change seat or vehicle.
- Remote Play: the friend's controller no longer drops out for an instant, a few times a minute. The game took a state being written for a missing controller; this was there since Beta 5.
- **The F8 menu and TwinPort's display no longer go missing for a whole session.** It happened in about one start in five on the test PC during the last night of tests; a spare hook that found no room in memory switched the whole display off.

Known limitations

- A third player in a two-seat car shows through the bodywork.
- Those of Beta 6 otherwise: left and right in the sound follow player 2's camera in split screen, some flicker of the scenery can remain, nearby pedestrians can still switch to simplified geometry, and split screen still draws the world twice (about 14 images per second for each player on the test PC in 4K with ray tracing).
- Tested with virtual controllers; not yet with physical ones. Remote tested on one PC only, same local network only, with the sound and the vibration read back by the test tools, not yet on a friend's PC.
- Remote Play: if the host PC freezes for more than a quarter of a second, the friend's controller is put at rest for an instant, on purpose.

Many of the vehicle changes come from [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) 2.1.0 by vyksav, adapted to TwinPort.

## 0.8.0 Beta 6 "Real Ammo"

Now on **VODKA 0.8.1**; 0.7.7 and older are refused. `vodka-coop.exe` (build ID `0.8.0-beta6+vodka.0.8.1`), the plugin and TwinPort.exe change; `shvi_core.dll` is the Beta 5 file, the Remote client the Beta 3 file, the NativeDB table the Alpha 1 file.

- Real ammo now counts for players 2 to 4. Every round they fire leaves their reserve, a reload never holds more rounds than they have left, and an empty weapon stops firing. Until now the reserve stayed the same. **Unlimited ammo** in the co-op rules works as before.
- Each player keeps their own stock, even with the same type of ammo. Measured on four weapons of player 2: 146 shots, 146 rounds. Both players firing the same type at the same instant is not tested yet.
- A rare freeze is fixed. In split screen, Remote and with the Smart camera, the game could stop for good while a co-op camera checked for walls. The check now waits for the game's own physics step.
- The **Remote client is also a separate download**, for the friend who joins: one program, no GTA VI, no VODKA, no TwinPort, nothing to install. New [Remote guide](docs/REMOTE.md). The client itself is unchanged.
- VODKA 0.8.1 itself brings no measurable gain or loss to co-op on the test PC.

Known limitations

- Those of Beta 5 otherwise, except the ammo one. In split screen, left and right in the sound still follow player 2's camera, some flicker of the scenery can remain, and nearby pedestrians can still switch to simplified geometry.
- Performance: as Beta 5. About 13 images per second for each player in split screen on the test PC (RTX 5070 Ti, 4K, DLSS Quality, ray tracing, rain), against about 42 in Solo and 38 with the shared camera.
- Tested with virtual controllers; not yet with physical ones. Remote tested on one PC only.

## 0.8.0 Beta 5 "Two Characters, Two Views"

Still on VODKA 0.7.7. `vodka-coop.exe` (build ID `0.8.0-beta5+vodka.0.7.7`), `shvi_core.dll`, the plugin and TwinPort.exe change; the Remote client is the Beta 3 file, the NativeDB table the Alpha 1 file.

Split screen picture

- Characters stay detailed when the players move apart. Past a few dozen metres, both characters used to turn into smooth dummies, even in their own player's half, because the game judged them with the other player's camera. Each view now takes into account that the other one sees them. Measured at about 65 m: detail level 2 instead of 4 (0 is the finest), and steady.
- Scenery keeps one detail level for both views, the nearer one. Flicker at fixed places when the players are apart drops from 0.70 % to 0.25 % of player 1's picture and from 0.28 % to 0.02 % of player 2's, with no measurable cost.

Player 2

- Weapon wheel: hold LB, aim with the right stick, release to equip. It opens in player 2's half, even while player 1 uses their own wheel. A short press on LB still switches to the next weapon. On foot, in split screen.
- Removing player 2 from the menu and joining again with START works, without restarting the game.
- Player 2 can become Jason or Lucia from the menu, when the story makes them available, and switch back.
- Driving: player 2 keeps the wheel when player 1 gets in as a passenger. Smoother steering, and player 2 goes for a seat in player 1's car first.
- Walking speed follows the stick.
- Smart Combat spends a round only when a shot is really sent to the game. The reserve of players 2 to 4 still does not go down (see below).

Controllers

- DualShock 4 and DualSense pads now get a player place by default, alone, two together, or next to an Xbox pad; they used to need a hidden setting. Unplugged and plugged in again, a pad gets its player back. Tested in game with virtual DualShock 4 pads, not yet with real ones. Looked into after a report by Sparky, whose own pads are still to be confirmed.
- Not supported in Co-op yet: pads that Windows shows neither as Xbox nor as PlayStation pads (Switch Pro, older DirectInput pads). The controller diagnostic says so.

Launcher

- Errors stay on screen and can be read in full: the console keeps them until your next action, **Messages and errors** (Tools) shows the whole text in a window you can enlarge and copy, and the main window can be maximised. Reported by TheRing, whose "unexpected DLL in the game folder" message was cut off.
- That error now names the file and the folder, and says what to do. The check itself has not changed: a foreign DLL in the game folder still stops Co-op, not Solo.
- Tools > **Open TwinPort log** shows the log. Tools > **Controller diagnostic** lists every controller Windows sees, says which ones Co-op can use, and can be copied into a bug report.

Under the hood

- TwinPort checks the game build and the exact code bytes before it uses a fixed engine address. If they differ, that one feature stays off instead of risking a crash.
- The menu overlay keeps its graphics memory and the graphics card in step, and no longer sends empty work while the title screen loads. In game it draws in every frame as before: no frame rate gain.

Many of these changes come from [4PlayersCoop](https://github.com/vyksav/4PlayersCoop) 2.0.2 by vyksav, adapted to TwinPort. The table in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists each one.

Known limitations

- Sound: in split screen, left and right follow player 2's camera, so player 1 can hear sounds coming from the wrong side.
- Some flicker of the scenery can remain, mostly in player 2's half when the players stand close together. Nearby pedestrians can still switch to simplified geometry.
- Real ammo still does not limit players 2 to 4: the magazine empties and reloads, the reserve stays the same.
- Tested with virtual controllers; not yet with physical ones.
- Performance: split screen draws the world twice. Measured on the test PC (RTX 5070 Ti, 4K, DLSS Quality, ray tracing, heavy rain, same spot): about 13 images per second for each player, against about 40 in Solo and 37 with the shared camera. Lighter scenes, 1080p or ray tracing off run faster. The graphics card is the limit.
- Video memory, same test: the game uses about 10.1 GB in Solo, 9.9 GB with the shared camera and 11.4 GB in split screen. Add what Windows and other programs use (about 2 GB on this PC). Other cards and settings will differ.
- Those of Beta 4 otherwise. Remote tested on one PC only.

## 0.8.0 Beta 4 "Independent Exposure"

Still on VODKA 0.7.7. `vodka-coop.exe` (build ID `0.8.0-beta4+vodka.0.7.7`) and TwinPort.exe change; `shvi_core.dll`, the plugin and the Remote client are the Beta 3 files, the NativeDB table the Alpha 1 file.

- Split screen: each view now keeps its own auto exposure. The game adapts the picture's brightness from one image to the next, and the two views, drawn one after the other, used to share that history: when player 2 turned toward a brighter or darker place, player 1's half darkened or brightened with it. `vodka-coop.exe` now gives each view its own copy of those two small textures (option `TWINPORT_ROUTE_PAIRS`, on by default).
- Measured on the test PC, player 1 standing still while player 2 turns: the median shift of player 1's half drops from about 5 to 8 levels (out of 255) to about 2, in 1080p and in 4K.
- This is one step toward a stable split-screen picture, not the last one: some flicker of the scenery can remain and is still being analysed.

Known limitations

- Some flicker of the scenery can remain in split screen.
- Those of Beta 3 otherwise: the two main characters and nearby pedestrians can still switch to simplified geometry when far apart, sound can misbehave while both views run, about 17 to 21 images per second for each player, Remote tested on one PC only.

## 0.8.0 Beta 3 "Cleaner Split Screen"

Still on VODKA 0.7.7. `shvi_core.dll`, the plugin, TwinPort.exe and the Remote client change; `vodka-coop.exe` is the Beta 2 file (build ID `0.8.0-beta2-twinport+vodka.0.7.7`), the NativeDB table the Alpha 1 file.

- Split screen: each view now asks the game for the detail level of the two players' characters with that view's own camera. Player 1 and player 2 keep their detailed models in the other player's view instead of dropping to the far, simplified model past about 35 m.
- TwinPort Remote: clean stops (the host stops within about 2 s), reliable reconnection, and player 2 can press START before the first picture arrives.

Known limitations

- The two main characters are usually detailed, but can still switch to simplified geometry when they move farther apart. Nearby pedestrians show the same defect in split screen.
- Sound can misbehave while both views run (seen by the author with physical controllers, not yet analysed).
- Those of Beta 2 otherwise: about 17 to 21 images per second for each player in split screen, some prompts in player 2's half, vehicles with two physical controllers not confirmed, Remote tested on one PC only.

## 0.8.0 Beta 2 "VODKA 0.7.7 Compatibility"

A compatibility beta: TwinPort moves to VODKA 0.7.7, with no new feature. Update VODKA to 0.7.7 first: Beta 2 refuses VODKA 0.7.6 and older, and Beta 1 refuses 0.7.7.

- `vodka-coop.exe` is rebuilt from VODKA 0.7.7 with the Beta 1 TwinPort changes (build ID `0.8.0-beta2-twinport+vodka.0.7.7`). It keeps VODKA 0.7.7's own changes (copy slabs, compacted ray-tracing structures, per-stick response curves). The official `vodka.exe` is also tuned with profile-guided optimisation, whose profile is not published: `vodka-coop.exe` has the same code without that extra step.
- Two compatibility fixes in the TwinPort changes: the memory-pool lookup follows VODKA 0.7.7's new API, and a compacted ray-tracing structure is never kept as a rehydrate (that TwinPort option stays off by default).
- VODKA 0.7.7's launcher profiles keep working: TwinPort only switches the core path (`paths.larpExe`), which stays outside the profiles.
- TwinPort.exe, its README and the install scripts now target VODKA 0.7.7. `shvi_core.dll`, the plugin and the Remote client are the Beta 1 files, the NativeDB table is the Alpha 1 file.
- The first start after the update rebuilds VODKA's shader and pipeline caches once: it takes longer and the first minutes are less smooth. That is a one-time cost.

Known limitations: those of Beta 1, unchanged.

## 0.8.0 Beta 1

The first beta of the split view, on VODKA 0.7.6. Classic co-op (one shared camera, up to four players) and Smart Combat are unchanged. `vodka-coop.exe` (build ID `0.8.0-beta1-twinport+vodka.0.7.6`), `shvi_core.dll`, the plugin and TwinPort.exe change; the NativeDB table is the Alpha 1 file.

- The second view no longer shows player 2's hair and head offset: view 2 now prepares the scene with its own camera.
- Split direction: TwinPort's main window offers **Co-op - split top/bottom (2 players)** and **Co-op - split left/right (experimental)**. In game, Camera & display > Split screen (A) switches between the two at once, and TwinPort keeps the choice.
- On a 32:9 screen (at least 3:1), left/right gives each player a whole 16:9 view, without cropping or stretching, with the game's HUD drawn in each half.
- Player 2's camera stops in front of walls and glass instead of going through them, and player 2 aims where their camera looks.
- A story character that the story keeps hidden (for example Lucia early in the story) is refused for player 2, with a message, instead of leaving player 2 invisible.
- TwinPort Remote (player 2 on another PC) is back as an experimental mode, **Co-op - Remote (experimental)**: TwinPort reports it ready only once it listens, names the program that holds port 8776 or 8777, and reports when it stops. The client, `TwinPortClient.exe`, is in the download.

Known limitations

- The two views render one after the other: about 17 to 21 images per second for each player, less with ray tracing on (ray tracing costs about 18 % in split screen). The graphics card is the limit.
- Left/right is experimental on 16:9 screens: each view is a cropped band of the image.
- Some prompts and notices of the game are drawn for player 1 only and can show in player 2's half.
- Vehicles with two physical controllers are not confirmed. When player 1 gets in as passenger of a car that player 2 drives, the game may move player 1 to the wheel and pull player 2 out.
- A story character hidden by the story stays refused for player 2.
- Remote is tested on one PC only, not between two PCs.
- Two players only in split screen: players 3 and 4 stay in the shared camera.

## 0.8.0 Alpha 3 "VODKA 0.7.6 Compatibility"

A compatibility alpha: TwinPort moves to VODKA 0.7.6, with no new feature. Update VODKA to 0.7.6 first: Alpha 3 refuses VODKA 0.7.5 and older, and Alpha 2 refuses 0.7.6.

- `vodka-coop.exe` is rebuilt from VODKA 0.7.6 with the same TwinPort changes as Alpha 2 (build ID `0.8.0-alpha3-twinport+vodka.0.7.6`). It keeps VODKA 0.7.6's own improvements; TwinPort adds no optimisation of its own.
- One compatibility fix: when DLSS ray reconstruction takes over, VODKA 0.7.6 frees the unused DLSS upscaler; the second view's upscaler is freed the same way.
- TwinPort.exe, its README and the install scripts now target VODKA 0.7.6. `shvi_core.dll`, the plugin and the NativeDB table are the Alpha 1 files.
- The three modes (Solo, Co-op - shared camera, Co-op - split screen), the in-game menu, the HUD and markers of each view and the separate DLSS history of each view are unchanged.
- Side by side and TwinPort Remote stay out of the download.

## 0.8.0 Alpha 2

A corrective alpha: the split screen was only in the Options menu, and hard to find. Only TwinPort.exe, its README and its language files change; `vodka-coop.exe`, `shvi_core.dll`, the plugin and the NativeDB table are the Alpha 1 files.

- The three modes are in TwinPort's main window: **Solo**, **Co-op - shared camera** and **Co-op - split screen (2 players)**. Choose one, click Play, and that is all. In split screen, the screen splits as soon as player 2 presses START.
- TwinPort remembers the mode between launches, Solo included (before, it always opened in Co-op).
- The Options menu lists the same three modes.

## 0.8.0 Alpha 1 "Independent Views"

An alpha: the split view is tested on one PC. It runs on VODKA 0.7.5 only. Classic co-op and Smart Combat (0.7.0) are unchanged. `vodka-coop.exe` is rebuilt with the views (build ID `0.8.0-alpha1-twinport+vodka.0.7.5`), and `shvi_core.dll`, the plugin and TwinPort.exe change.

- Two players, two cameras: TwinPort's Options menu gets a view choice. **Shared camera** is the classic co-op and stays the default. **Split top and bottom** gives each of the two players their own camera on the same screen, player 1 on top.
- The two cameras render one after the other in the same game. Each camera keeps its own graphics history (DLSS and the frame-to-frame effects), so the scenery stays still when one player turns.
- Each player has their own HUD. Player 1 keeps the game's minimap. Player 2 gets their own badge, weapon and marker arrows, projected with their own camera. A marker that cannot be placed correctly is hidden instead of being drawn at a wrong place.
- TwinPort's menu bar works like a Windows menu bar: moving the mouse along the bar opens each menu in turn, the arrow keys move between and inside the menus, Esc or a click elsewhere closes them.
- The mode label at the bottom right reads "Active mode: Co-op" or "Active mode: Solo" in the eight languages.
- If the VODKA launcher stays invisible after Play, TwinPort says so and tells how to start it again, instead of reporting success.

Known limitations

- The views render one after the other, so expect about 15 to 20 images per second in each view, less with ray tracing on.
- Two players only: players 3 and 4 have no view of their own and stay in the shared-camera mode.
- The side-by-side split and TwinPort Remote (player 2 on another PC) are not stable enough yet and wait for Alpha 2.

## 0.7.0

TwinPort 0.7.0 "Smart Combat" reworks the aim of players 2 to 4. It runs on VODKA 0.7.5 only; `vodka-coop.exe`, `shvi_core.dll` and the NativeDB table are the 0.6.0 files, only the plugin and TwinPort.exe change.

- Three aim modes for players 2 to 4, in the Co-op rules (Aim, players 2-4):
  - Automatic (default): hold LT and the aim takes the most relevant enemy around the player: one fighting them, close and in sight, standing rather than on the ground, even behind the shared camera. RT fires at it. The right stick is only needed to switch on purpose: flick it toward another enemy. When the target goes down, the aim moves on by itself to another enemy in sight.
  - The lock holds: it does not hop to another enemy while its target stands in sight. It changes only when the target goes down, stays hidden for 1.5 s, or when a teammate stays in the line of fire for 0.7 s (then an enemy with a clear line is taken, if there is one). Let go of LT and press it again within 2 s: the same target.
  - Each of players 2 to 4 picks their own target, and several can fire at the same enemy. With two equally good enemies, the group spreads over them.
  - Assisted: the right stick aims as in 0.6.0; the aim is pulled toward an enemy close to it, and a shot that nearly touches one lands on it.
  - Free: the right stick aims, with no help.
- Each locked or corrected target gets a frame and a label of the player's colour, so every player sees who aims at whom. Labels of players on the same enemy, or on two enemies side by side, stack instead of overlapping.
- Shots on a held target go to the chest of a standing enemy and to the head of one lying on the ground, read from the enemy's skeleton. When a low wall or a car covers the chest, the shot goes to the head if it is clear; otherwise the aim looks for an enemy in the open, unless the player picked this enemy (flick, or LT pressed again): then the aim stays on it.
- Shots on a held target follow the real line from the gun: a teammate standing on it holds the shot (Teammate in the way is shown), whatever the friendly fire rule.
- Only enemies of the team are ever targeted: a person who hurt a player, is in combat with one, or hates player 1. Passers-by and the other players never are.
- The 0.6.0 Aim assist choice is kept: Off becomes Free, Light becomes Assisted, Strong becomes Automatic.
- Player 1 aims exactly as in 0.6.0.

Known limitations

- The aim was checked with virtual controllers, four players against waves of six to twelve armed enemies (passers-by made hostile by a test build) in an ordinary street, standing and on the move, not yet in a story mission. The author played the release candidate with physical controllers before release.
- The aim mode is one rule for players 2 to 4 together, not a choice per player.
- The shot to the head over a low wall or a car, and a target picked by a flick kept while it is behind cover, were not singled out in a test run.
- The aim was checked mostly within 25 m: beyond that, only a few shots were measured.
- The 0.6.0 limitations still apply, except the one about the aim assist never having been seen on a real enemy.

## 0.6.0

TwinPort 0.6.0 runs on VODKA 0.7.5 only: update VODKA to 0.7.5 first, TwinPort refuses 0.7.3. `vodka-coop.exe` is rebuilt from VODKA 0.7.5 with the TwinPort patch (build ID `0.6.0-twinport+vodka.0.7.5`); `shvi_core.dll` is the 0.4.0 binary.

- VODKA 0.7.5: TwinPort keeps VODKA's own launcher, optimisations, shader cache and settings; only the co-op runner is TwinPort's.
- Players 2 to 4 aim freely with the right stick: hold LT, push the right stick where you want to shoot, the aim turns that way and stays there when you let go. Each player has their own reticle, drawn where the aim line meets the first solid thing, and the shots follow the same line.
- New Co-op rule: Aim assist (players 2-4), Off, Light (default) or Strong. The assist only bends the aim toward someone fighting the team: a person who has hurt a player, is in combat with one, or hates player 1. Passers-by, mission companions who are not fighting you and the other players are never pulled in.
- The aim of players 2 to 4 no longer locks onto another player. Since 0.3.0 TwinPort mistook every person in the world for a teammate (or none of them), because it compared only half of the game's reference; it now compares the whole reference.
- The aim assist looks at every person in the world (the game holds about 290), not only the first 128.
- Players 2 to 4 walk to a free passenger seat when the driver's seat is taken, open the door and sit down, instead of appearing in the seat. If the walk does not finish in five seconds, they are seated directly.
- Player 1 aims exactly as in 0.5.1.
- The ScriptHook VI native table is now included in the download (unmodified, CC BY 4.0, see THIRD_PARTY_NOTICES.md). TwinPort downloads nothing at first launch any more: the old download address is offline, which made a new install stop with Failed, code 1, before the VODKA launcher.

Known limitations

- The aim assist was checked in an ordinary street only. With no fight around, it stays quiet, which is what it should do; it has not yet been seen holding on to a real enemy during a gunfight or a mission.
- Jump, climb, vault and swim of players 2 to 4 are unchanged from 0.5.1. TwinPort 0.6.0 tried the game's own jump and climb tasks and a push upward; none of them made the character leave the ground, so the 0.5.1 behaviour stays.
- Remove this player is still refused by the game for players who joined with START: the player stays until the game is restarted.
- Real ammo does not limit players 2 to 4 yet: in our tests on VODKA 0.7.3 and 0.7.5 their reserve did not go down when they fired (since 0.5.0). Unlimited ammo works.
- Leave VODKA's Reflex 2 Frame Warp (experimental, off by default) off when playing with TwinPort: it predicts the view from player 1's right stick, while TwinPort's Smart and Aerial cameras follow the whole team. Not tested with TwinPort.
- VODKA's View + Menu shortcut (overlay, new in VODKA 0.7.4) only answers player 1's controller with TwinPort. Not tested in game.
- The 0.5.0 limitations still apply, except the two about the auto-aim (mission companions, locking onto another player).

## 0.5.1

TwinPort 0.5.1 fixes the 0.5.0 download only. Same plugin, runner and features as 0.5.0.

- Play no longer stops with "Missing or incompatible file: ...story_probe.asi" (Failed, code 1). The 0.5.0 download listed the fingerprint of an earlier build of the plugin in `payload\0.7.3\hashes.json`, so TwinPort refused the plugin it shipped and never opened the VODKA launcher.
- To update, extract the 0.5.1 ZIP over your TwinPort folder (or into a new one) and click Play. Saves, settings, mods and caches are not touched.

## 0.5.0

TwinPort 0.5.0 runs on VODKA 0.7.3 only. It changes the launcher and the in-game plugin; `vodka-coop.exe` and `shvi_core.dll` are the 0.4.0 binaries.

- New in-game menu: Players, Revive players, Regroup team, Camera & display, Co-op rules, Options (with an Advanced page) and About & credits. Each player has a sheet with their controller, weapon and character; frequent actions sit on the first level. Black and Matrix green, with red keys.
- Co-op rules, saved in `coop-rules.ini` for the next session: friendly fire between players (off by default), real or unlimited ammo for players 2 to 4, manual or automatic revive (5 seconds after going down), health bars in a corner, above heads, both or off, and team markers.
- Revive a downed teammate by standing beside them: three seconds on foot within three metres stands them up on the spot, with REVIVING P2 40% over their head. Player 1 or any other player can do it; the menu and the automatic revive still work.
- When player 1 dies or is arrested and comes back, downed teammates come back with them, beside player 1.
- Player 1 takes damage from other people normally again once every other player has left.
- Players 2 to 4 no longer turn a story mission character into an ordinary one.
- Plugging in a second controller no longer lets its START open the game's pause menu when that player joins.
- Players 3 and 4 join on the first try again when they press START right after the previous player: a refused creation is now tried again on the next tick, where the game accepts it.
- A key press or mouse click in another window no longer lets player 2's START open the game's pause menu: keyboard activity only counts while the game is in front, and with the keyboard route the other controllers stay with their own players.
- The shared camera is on by default, in the Smart style, as soon as a second player joins; Classic and Aerial stay in Camera & display. Turning it off or picking a style is remembered in `coop-rules.ini`.
- Player 1 aims as in solo: while player 1 aims or shoots, the screen switches to the game's own aim camera, so the crosshair, the stance and the bullets agree, close up and at range. The shared camera comes back a moment after the trigger is released. The scripted lock-on of earlier versions no longer steers player 1's shots. Players 2 to 4 keep their assisted aim, with a small crosshair where each of them aims when no target is locked.
- A player who joins with START keeps that controller: with more controllers plugged in than players, TwinPort no longer hands the new player to another, idle controller a second after they join.
- The menu footer shows the controller buttons next to the keys (Enter / A, Backspace / B), and the Revive rule explains that a teammate revives a downed player by standing next to them.

Known limitations

- Unlimited ammo applies to players 2 to 4 only; player 1 keeps the game's own ammo.
- While player 1 aims, the view follows player 1 only, so other players can leave the screen until the trigger is released; the switch is a cut, not a blend.
- Aiming at a teammate shows the game's own prompts for that person (for example rob); ignore them.
- The auto-aim of players 2 to 4 may still target mission companions.
- With friendly fire on, the assisted aim of players 2 to 4 can lock onto another player, player 1 included.
- Remove this player is refused by the game for players who joined with START (as in 0.4.1): the player stays until the game is restarted.
- While a second controller is plugged in and nobody else has joined, the keyboard does not move player 1 if player 1 is set to a controller.
- The 0.4.0 limitations still apply.

## 0.4.1 (2026-12-14)

TwinPort 0.4.1 runs on VODKA 0.7.3 only. It only changes the in-game menu's identity; everything else is as in 0.4.0, known limitations included.

- The in-game menu is now TWINPORT LOCAL CO-OP, signed by Tadikwa, with a Credits page for 4PlayersCoop (vyksav and contributors), its VODKA port (ToxiCreep), VODKA and ScriptHook VI. Players are named Player 1 to Player 4 in all eight languages.

## 0.4.0 (2026-12-14)

TwinPort 0.4.0 runs on VODKA 0.7.3 only.

- Two to four players by design: the launcher shows P1 to P4, assigns each controller with A, never gives one controller to two players (a taken controller swaps places), tests vibration player by player, and shows what each of the four players uses in game. Players 2 to 4 join with START. Three- and four-player sessions are not tested yet.
- The swap button is gone: assigning a controller that another player holds swaps them.
- TwinPort speaks English, French, Spanish, German, Italian, Brazilian Portuguese, Russian and Simplified Chinese, chosen automatically or in Options > Language. Translations live in `lang/` and are open to corrections.
- Player colours, edge arrows with distance, a distance warning, and Smart and Aerial camera styles next to the classic one.
- Players 2 to 4 interact without shoving passers-by and reload on RB.
- The TwinPort menu opens with F8 or RB + D-Pad Right. L3 + R3 is left to the game, which shows the stamina gauge with it; RB + D-Pad Left stays Kerosene's.
- The launcher reminds the menu shortcut when the game starts.

Known limitations

- Jumping for players 2 to 4 is unreliable: the jump button is X, as in 0.3; A is sprint and only makes small hops. It will be reworked in a later version.
- Teammates are not shown on the map: map markers froze the game when a player joined, so they are off until they can run safely.
- ViceMenu also opens with RB + D-Pad Right.
- PlayStation controllers (DualShock 4, DualSense) are not read natively in co-op: TwinPort reads controllers as Xbox (XInput) controllers. A tool that presents them as Xbox controllers, such as DS4Windows, may work but is not tested.
- Three- and four-player sessions, Parsec and Kerosene in co-op are not fully verified yet.

## 0.3.1 (not released, folded into 0.4.0)

TwinPort follows VODKA 0.7.3. VODKA 0.7.1 and 0.7.2 are no longer supported.

- VODKA 0.7.3 core with the same co-op patch (controller routing, ScriptHook VI start, shared camera, deferred external mods).
- Clear message if your VODKA folder lacks some of VODKA's shader binding files (an older updater can skip them).
- License texts added for `fast-bcpack` (new in VODKA 0.7.3) and `iced-x86`.
- The co-op menu opens with F8 or L3 + R3 only: RB + D-Pad Left is left to Kerosene (0.4.0 moves it to RB + D-Pad Right).
- Buttons still held when the co-op menu closes no longer reach the game or the other players.

## 0.3.0 (2026-12-14)

TwinPort becomes what it was made for: local co-op for GTA VI on VODKA 0.7.1. VODKA 0.7.0 is no longer supported.

- Install in three steps: unzip into the VODKA folder, click Play, player 2 presses START.
- Drop-in: a free controller pressing START joins as the next player, and the shared camera turns on.
- First launch completes the install from the user's VODKA folder and downloads the pinned ScriptHook VI native table, all checked by SHA-256.
- The launcher always opens on Co-op, keeps the "click Play in VODKA" hint in view, and runs its scripts even from a downloaded ZIP (Mark of the Web).
- English messages throughout. "Load external mods" keeps your VODKA mods in co-op (Kerosene not verified with 0.3.0 yet).
- The console demo leaves the download; the generic kit moves to `kit/`.
- Punk accent: red lightning bolts in the banner, new social preview.

## 0.1.0 (2026-12-14)

First public version.

- TwinPort.exe: Player 1 and Player 2 assignment (press A, or Auto), Swap Players, live pad view, vibration test, game link status.
- twinport.h: single C/C++ header to read the choice and report the devices in use, with unit tests.
- minimal-game.exe: console demo that follows the choice live.
- File formats `twinport-v1` and `twinport-live-v1`, described in INTEGRATION.md.

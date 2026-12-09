# Known issues

The port is at a very early stage; this lists what is known to be missing or wrong, not everything that is.

## Not there yet

- **Menus: the start and the forms between missions.** The original's main menu (`I76SHELL.DLL`) is rebuilt with all
  its buttons, and from it NEW TRIP and TRAINING start a mission, which returns to it when it ends; `-missionselect`
  adds the original's hidden mission list. Between T.R.I.P. missions the field salvage screen, the notice before
  mission 13 and the build and repair form (its parts and specials, DONE) lead to the next mission, played with the
  car the shell hands over (vppt01.vcf from NEW TRIP on). SAVE BOOKMARK / LOAD BOOKMARK, OPTIONS with Play Options
  and the exit question, I76PLYR.DEF, the melee set-up (map or scenario, the number of opponents) and the melee's
  STANDINGS are there too (shell3). Not rebuilt: choosing and repairing parts on the form, the van, damage carried
  between missions (vehscn.vsf), Controls / Modem / Credits (Graphic Detail and Audio are there), the melee set-up's car,
  variant, chassis and name choices, the car choice before mission 17, multiplayer and the ending (`src/shell.h`,
  ASSUMPTIONS.md). A mission named on the command line skips the menu as before.
- **Bookmarks** are the port's own .cmp files (an original game's save%3.3d.cmp cannot be loaded; savegame.dir and
  I76PLYR.DEF are the original's format): they go in the game folder, or a per-user folder when that is read-only
  (`src/bookmark.h`). No damage or repairs are carried between missions.
- **Cameras:** every view of the original is rebuilt (`src/dash.c`: the cockpit with its glances, binoculars, the
  twelve presets, the death camera, the rear-view mirror, the steering wheel), checked in `i76sim -view` frames
  only. The driver's arms come out of the side windows on the glances (`src/hands.c`) and fire their hand guns
  with weapon_fire (`src/handgun.c`; the player's car only). Missing: the dashboard's damage states, the cockpit sounds, the mirror's cheaper mode and
  the mirror in the 2D gauges. The cockpit now rests 13 degrees up, as the original's default glance state reads.
- **Weapons:** turrets aim only at a radar target, as in the original: the player picks it with the radar keys
  (T nearest enemy, E next, Q frontal, Y reset; prev_target has no key in the shipped INPUT.MAP and, as in the
  original's code, does not step back - radar.h). Computer drivers' turrets never aim in single player, as in the
  original. The specials' keys (special1 - 3: radar jammer, nitrous oxide, X-Aust brake;
  `src/special.c`) work, and so do the passive specials (Blower, Heated Seats, Structo Bmpr, Curb Feelers, Mud
  Flaps, Cup Holders) on every car, the specials panel on the dashboard and the add-ons' damage. Weapons take
  damage as the car's components (a broken one does not fire, clicks, is cycled away from; a turret turns slower)
  and their diodes show it; the damage diagram's engine / suspension / brakes / tyre labels still do not. The radar camera (W with a target and a
  turret gun; `src/radarcam.c`) is drawn; the radar's sounds are not played.
- **Effects:** explosions, hit effects and car smoke are in (`src/fx.c`); damage skins, wheels and debris thrown off
  wrecks and destroyed structures, hit chunks and muzzle flashes too (`src/debris.c`), and the flame stream's picture
  (`src/flame.c`). A weapon thrown off a wreck (the port draws no guns on cars) is not. Explosions and muzzle flashes
  give no light by night. At 30 ticks a second a flamethrower's stream stays two points long (a segment): it grows
  only by the shots of each frame, as the original's does (docs/DECOMP.md "Frame timing").
- **The drivers:** collision avoidance is in (rows 17 - 19), but a car that cannot climb out of a hollow can sit
  backing out for a long time, and backing out can roll it; the look ahead does not watch projectiles (0x4163d0).
- **Multiplayer** is not there. **Single-player melee** is (`src/melee.h`: INSTANT MELEE and a melee map on the
  command line - the player's car and computer opponents at spawn points, waves, regen points) with its set-up
  screen (the map, 0 - 7 opponents with random cars; the player's car is always I76CAR.DEF's first, valepre1). Kills
  and score are kept (0x4072e0) and shown on the STANDINGS after the game; in the game SCORE_TOGGLE prints the score
  line to the console - the original's score window (0x4632c0, a "courier" text window) is not drawn.
- **Renderer:** software rasteriser only (640 x 480 scaled up). The frame is painted in the original's depth-bucket
  order (roads, lots and rubble over the terrain, the headlight masks, effects and smoke where the original puts
  them), with the original's shadows (`src/shadow.c`) and each world object's faces in its own face tree
  (`src/facetree.c`), but a depth buffer still decides between overlapping objects; the bucket links that put touching
  objects into one tree are not there. Detail levels, the ground scatter and the Graphic Detail options are obeyed
  ("detail"), but not the in-game options menu (Esc still leaves the mission), the mirror's Low mode or the screen
  resolution.
- **Controls**: INPUT.MAP's functions that the port has no feature for yet (lights, poetry) do
  nothing, and most GAMEKEY.MAP keys only print their name. The
  shipped INPUT.MAP drives on the **keypad** (the original's "UpArrow" is keypad 8); the port swaps keypad and arrow
  keys by default (`-keypad` restores the original). Joysticks and gamepads have been tried only with SDL's virtual gamepad, not real hardware.
- **Sound:** tyres, horns, the starter and the music (from a rip of the CD's tracks, WAV only - FOLDER_SETUP.md) are
  in; the wheels' damage states now play "tblow.wav"; "tflat.wav" is not wired. The music's
  level next to the effects is a guess (ASSUMPTIONS.md); nobody has listened to any of it on real speakers yet.
- **Headless test runs:** the `scripts/*.sh` runs were each tuned against the game as it stood, and 0.14.0's game
  changes (route links, helicopters, the computer cars firing every weapon family, weapons and add-ons as components,
  the hpLesser fix) change how the fights go. With 0.14.0 as merged: T04, T08, T09, T10, T11, T15, T16, T17, A01 and
  S02 win; T02, T03, T05, T06, T07, T13, T14, S01, S03, S04 and S07 lose or run out of time (each won on its own
  branch); T12, S05 and S06 have never been won. The runs are being re-tuned for the merged game. The game is
  played the same way whatever the runs do: they are test drivers, not part of it.
- **Scenarios:** see "Headless test runs" above; S05 and S06 are not won yet.
- **The computer's drivers' routes** cross bridges and take the short way round closed roads now, but the route
  search still gives up after 1,000 cells (0x58dcf0) and the port then ends the route where it stopped: in
  T05 a driver sent west from far along road 7 can be led to the canyon's edge short of the bridge and fall in
  (`build/routetest`, CHANGELOG "routes"). **T01's `-chase taurus` objective 1 comes at 167.00 / 165.93 / 169.27 s at
  20 / 30 / 60 fps: at 30 fps it is 0.07 s under the 166 - 170 window.** Taurus's own drive decides it (the script's
  isArrived on his goto, then the player within 90 - the harness's car is always there): with the routes he is 10
  mph faster along z 38050 at 96 - 102 s and arrives 1.07 s earlier than in 0.13.0 (167.00 s); not traced to a port
  bug (CHANGELOG "routes3", "land").
- **Drivers locked in row 18.** A computer driver near the camera that starts from a standstill re-enters row 18
  (back out) at 30 ticks a second: the tyres take under 0.1 of the throttle until the car passes about 1 unit a second
  (0x474bf0 does not divide the engine's push by a speed under 1), and 0x4189c0's four readings, one a frame, come
  at 0, 0.3, 0.6 and 0.9 units a second. A car pinned from behind does it every 4 s. This is the original's own
  per-frame logic at that frame rate (DECOMP.md "The vehicle steps, the drivers' frame and the traction ring"): the
  original ran it at whatever rate the machine drew, and at 20 frames a second the fourth reading comes at about 1.4
  units a second (routes2).
  Far cars (beyond 873.5 of the camera) skip the grip search in the original (0x42b810); the port does not have that
  test or the coarse step that goes with it (ASSUMPTIONS).

## Untested

- The windowed game (`i76`) has been built for every platform but run only with SDL's off-screen and dummy drivers on
  Linux. Window, keyboard, sound output and cutscene playback on a real desktop have not been checked.
- The release packages (`.deb`, `.rpm`, the Windows zip, the macOS app) are built by GitHub Actions and have not
  been installed on real machines yet.
- **Robustness (the "sweep" pass, CHANGELOG):** every mission has been played 600 s under AddressSanitizer / UBSan
  with every INPUT.MAP function, every camera view and every weapon pressed in turn, the shell has been driven through
  every screen and the whole T.R.I.P., and damaged or missing files (a truncated or damaged I76.ZFS, DATABASE.MW2,
  missions, bookmarks, cutscenes, music) have been tried. A damaged I76.ZFS or a mission whose player car will not load
  now stops with a message; other damage inside the archive's files is mostly survived but not reported. Not tried:
  a real desktop (window, sound device, gamepads), a game folder on a case-insensitive or network drive, and
  a full disk while saving.
- Only the retail CD 1 (version 1.0, 16 March 1997) has been tried. Other editions, patches (1.1 and later), the
  Nitro Pack, Arsenal and the Gold edition are unknown.

## Different from the original on purpose

- **Damaged files:** a mission whose player car cannot be made (a damaged or missing .VCF / .VDF / model) is refused
  with a message - the original goes on without the car in a melee (its "cannot load vehicle" line goes to an empty
  debug function) - and an I76.ZFS whose directory is cut short or whose files run past its end is refused when the
  game folder is opened (ASSUMPTIONS.md).

- **Game speed:** the original ran its logic once per drawn frame, so it played differently on faster PCs. The port
  runs in fixed 1/30 s steps (README, "Game speed"; ASSUMPTIONS.md), and the window draws one frame per step, in
  step with the display; a machine too slow for real time plays slower (at most four steps a frame).

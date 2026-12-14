# Known issues

The port is at a very early stage; this lists what is known to be missing or wrong, not everything that is.

## Not there yet

- **The launcher** (the CD's SPLASH.EXE, `tools/i76splash.c`) was checked off-screen on Linux only: the macOS app
  and the Windows zip are built by the workflow but not yet started on those systems. I'76 HELP shows README.TXT, not
  the original's WinHelp file; INSTALL, UNINSTALL, ELECTRONIC REGISTRATION and the demos only explain themselves.
- **Menus: the start and the forms between missions.** The original's main menu (`I76SHELL.DLL`) is rebuilt with all
  its buttons, and from it NEW TRIP and TRAINING start a mission, which returns to it when it ends; `-missionselect`
  adds the original's hidden mission list. Between T.R.I.P. missions the field salvage screen, the notice before
  mission 13 and the build and repair form (its parts and specials, DONE) lead to the next mission, played with the
  car the shell hands over (vppt01.vcf from NEW TRIP on). SAVE BOOKMARK / LOAD BOOKMARK, OPTIONS with Play Options
  and the exit question, I76PLYR.DEF, the melee set-up (map or scenario, the number of opponents) and the melee's
  STANDINGS are there too (shell3). The car's damage is carried from one T.R.I.P. mission to the next (vehscn.vsf:
  the parts' and weapons' conditions, the mission's field salvage from its .FSI and the wrecks), with the van, repairs
  (SELECT REPAIRS: whole again after the next won mission), installing an engine, suspension or brakes from the van, and
  the car choice before mission 17 (carry); the intro and credits movies play at the start. The form's weapons and
  droppers boxes (labels from the car's hardpoints), its tires, weapons, droppers and specials pickers, taking parts
  off, the repair order in the order the parts went in, its scrolling and REPAIR TIME bar, and the turret checks on DONE
  are there (fidshell); the melee set-up reads and writes user.mel (fidshell). Not rebuilt: the form's defense (armour
  / chassis) box, its total weight and the car's damage picture; armour and chassis are not carried (as read, the
  original's file would leave three sides at 0 - ASSUMPTIONS.md); Modem / Credits pages, the melee set-up's car,
  variant, chassis and name choices, multiplayer and the ending (`src/shell.h`, ASSUMPTIONS.md). A mission named on the command line skips the menu as before.
- **Bookmarks** are the port's own .cmp files (an original game's save%3.3d.cmp cannot be loaded; savegame.dir and
  I76PLYR.DEF are the original's format): they go in the game folder, or a per-user folder when that is read-only
  (`src/bookmark.h`). They carry the parts' conditions, the van and the repair order (carry).
- **Cameras:** every view of the original is rebuilt (`src/dash.c`: the cockpit with its glances, binoculars, the
  twelve presets, the death camera, the rear-view mirror, the steering wheel), checked in `i76sim -view` frames
  only. The driver's arms come out of the side windows on the glances (`src/hands.c`) and fire their hand guns
  with weapon_fire (`src/handgun.c`; the player's car only). The damage diagram shows the engine, suspension, brakes
  and tyres with their warning sounds, the outside views have their wind, the mirror its cheaper objects-only mode
  (the Low option) and the 2D gauges their mirror (cockpit work). The cockpit now rests 13 degrees up, as the original's
  default glance state reads.
- **Weapons:** turrets aim only at a radar target, as in the original: the player picks it with the radar keys
  (T nearest enemy, E next, Q frontal, Y reset; prev_target has no key in the shipped INPUT.MAP and, as in the
  original's code, does not step back - radar.h). Computer drivers' turrets aim at their order target and the
  class-8 guns' at the player's car (0x420170, as in the original), and their radar missiles home. The specials' keys (special1 - 3: radar jammer, nitrous oxide, X-Aust brake;
  `src/special.c`) work, and so do the passive specials (Blower, Heated Seats, Structo Bmpr, Curb Feelers, Mud
  Flaps, Cup Holders) on every car, the specials panel on the dashboard and the add-ons' damage. Weapons take
  damage as the car's components (a broken one does not fire, clicks, is cycled away from; a turret turns slower)
  and their diodes show it, as do the damage diagram's engine / suspension / brakes / tyre labels. The radar camera (W with a target and a
  turret gun; `src/radarcam.c`) is drawn; the radar beeps for each blip its sweep lights and growls when contacts appear.
- **Effects:** explosions, hit effects and car smoke are in (`src/fx.c`); damage skins, wheels and debris thrown off
  wrecks and destroyed structures, hit chunks and muzzle flashes too (`src/debris.c`), and the flame stream's picture
  (`src/flame.c`). The guns are drawn on the cars (turrets and fixed guns; "glitch") and thrown off wrecks; explosions
  and muzzle flashes light the night (fidrender), flame streams do not. At 30 ticks a second a flamethrower's stream stays two points long (a segment): it grows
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
  (`src/facetree.c`), with no depth buffer and with the bucket links that put touching objects into one tree
  (fidrender) - effects on a holder (0x48d450) are not linked. Detail levels, the ground scatter and the Graphic Detail options are obeyed
  ("detail"), and the in-game menu sets them ("igmenu"), the mirror's Low mode too (cockpit), but not the screen resolution.
- **In-game menu** ("igmenu", Esc in a mission): drawn with the CD's Lee font and the system's Arial Bold (Liberation
  Sans Bold where there is no Arial) by the port's own TrueType drawing, without the fonts' hinting, so the letters
  can differ by a pixel from Windows'. The sounds stop while it is up (the engines play on, the radio holds its
  place) and the page after a lost mission or a cheater's win (Replay / Reconfigure / Abort Mission / Exit Game) is
  there ("fixes"); the network game's Replay is not. The save-point page (0x4d97b0, savpnt1) is never opened by the
  retail EXE, so it is not in the port either.
- **Control Configuration** (OPTIONS, "igmenu"): a right click on a line and a key, mouse button or gamepad button
  rebinds it and DONE writes INPUT.MAP (with INPUT.DEF), as the original; the left click's list of channels
  (0x1000c020) and CALIBRATE (Windows' joystick panel) are not there. As in the original, the page keeps one binding
  per function, so DONE with the CD's INPUT.MAP (which has joystick lines after the keyboard ones) leaves the keyboard
  without steering and fire - press RESTORE first (KEYBOARD.MAP) for a keyboard set. A gamepad connected before the
  shell opens reaches the page; one plugged in while the shell is up, only after a mission.
- **Controls**: INPUT.MAP's functions that the port has no feature for yet (lights, poetry) do
  nothing, and most GAMEKEY.MAP keys only print their name. The
  shipped INPUT.MAP drives on the **keypad** (the original's "UpArrow" is keypad 8); the port swaps keypad and arrow
  keys by default (`-keypad` restores the original). Joysticks and gamepads have been tried only with SDL's virtual gamepad, not real hardware.
- **Sound:** tyres, horns, the starter and the music (from a rip of the CD's tracks: WAV, FLAC, MP3 or Ogg Vorbis - FOLDER_SETUP.md) are
  in; the wheels' damage states now play "tblow.wav"; "tflat.wav" is not wired. The music's
  level next to the effects is a guess (ASSUMPTIONS.md); nobody has listened to any of it on real speakers yet. The
  sample-rate conversion is measured, not listened to (audioqa: music 86 - 90 dB THD+N from 32 - 96 kHz rips, the
  effects' interpolation images below -66 dB). The game plays at the sound device's own rate; the latency grows by
  itself on a machine that cannot keep up (up to 0.4 s) - checked with SDL's disk and dummy drivers and a simulated
  device loss, not with real headphones being unplugged. How DirectSound3D panned a sound (its stereo law) is not in
  the EXE: the port's is its own.
- **Headless test runs:** with 0.18.0's harder enemies (the original's clear line and radar targets), 22 of 24 runs
  win at 30 fps (`scripts/*.sh`). T02 - T06, T08, T09, T12, T15, T16, A01 and S02 win with the mission's own car;
  T07, T10, T11, T13, T14, T17, S01, S03, S04 and S05 only with turret weapons given to the player's car by the
  harness (as T.R.I.P. salvage would; each marked LAST RESORT). S06 (the chasing police's Hades turrets) and S07 (the
  escorts' turrets) are not won. The runs are test drivers, fragile, and tuned to this build.
- **Scenarios:** see "Headless test runs" above; none is won since aiclear2 (not re-tuned yet).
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
  Far cars (beyond 873.5 of the camera at zoom 1) skip the grip search (0x42b810) and take the coarse step, as in the
  original (far.c), so they do not lock; the camera is the one the front end draws (ASSUMPTIONS).

## Untested

- The windowed game (`i76`) has been built for every platform but run only with SDL's off-screen and dummy drivers on
  Linux. Window, keyboard, sound output and cutscene playback on a real desktop have not been checked. The window
  pass's full screen, 4:3 bars, whole-multiple scaling, kept size and place, the pause while the window is away and
  the cutscenes in and after a mission were checked that way only (tools/wintest.c and I76_TEST_WINDOW, CHANGELOG
  "window"); Retina scaling, Cmd+F (macOS-only code, not compiled here), a real focus change and a second monitor
  have not been seen. The missions' own cutscenes (int*, out*, ang05f01, ang06f01) are not on the disc image
  tried (its CUTSCENE holds INTROF01 and CREDF01 only): the mid-mission and end movies were played with a stand-in.
  The cutscene looks (`videos=` / `video_fit=`, CHANGELOG "vidfx") were checked on INTROF01's frames through SDL's
  off-screen renderer (an OpenGL target read back) only - not on a real display, a GPU renderer's upload time or a
  Retina screen.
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

# Interstate '76 (Windows, 1997) - native port

> **Very early days.** This is a work in progress at an early stage, not a playable game yet. One mission (T01) runs
> from start to finish in the headless test harness; the windowed game starts, loads a mission and lets you drive,
> but has only part of the menus, bookmarks of the port's own format, and has hardly been played on real hardware.
> Expect missing features, rough edges and crashes. The release downloads are for following along and testing, and
> reports are welcome.

A native reimplementation of Interstate '76, rebuilt module by module from the retail `I76.EXE` (16 March 1997
build, version 1.0) the same way as the [MechWarrior 2 port](https://github.com/BatMahn/MW2-Port): the two games share
an engine lineage, down to the BWD chunk files. The port builds on Linux, Windows and macOS. You need your own copy
of the game; no game data is in this repository. [Game folder setup](FOLDER_SETUP.md)

## Status

**Pre-alpha.** GitHub Actions builds tagged releases for Linux x86-64 (`.zip`, `.deb`, and an `.rpm` for Fedora),
Windows x64 and Apple Silicon macOS. [Latest release](https://github.com/BatMahn/I76-Port/releases/latest) ·
[Changelog](CHANGELOG.md) · [Known issues](KNOWN_ISSUES.md) · [Assumptions](ASSUMPTIONS.md)

What works, in short: the game's files and formats all load; the mission scripts, the computer's drivers (with
their collision avoidance), the vehicle dynamics, collisions, weapons and weapon groups, turrets, damage and placed
sound run as the original's code says; it is drawn through the original's palette, lighting and translucency rules,
with explosions, smoke, headlights by night, the in-car 3D dashboard and the 2D gauges, radar, notepad and map, and
it reads the original's INPUT.MAP and GAMEKEY.MAP for keyboard, mouse and gamepad. The original's main menu starts
the T.R.I.P. and training; tyres, horns and the CD music (from your own rip) play. What doesn't yet: the rest of the
menus, saving, multiplayer, and testing beyond the headless runs. The details follow.

### Where it is: eighteenth milestone - the drivers fight as the original's do

Every story mission (T01 - T17), the training (A01) and five of the seven scenarios are won headless by the test
drivers of `i76sim` at 30 frames a second (`scripts/*.sh`) - since 0.18.0 several only with turret salvage given to
the test car (KNOWN_ISSUES.md, "Headless test runs"). The runs are test drivers, not part of the game, and fragile.

Not the game yet, but the first mission now plays through to its end the way the original's code plays it: the
opening shots with both cars rolling down the highway under the script's control, your partner leading you to
Seagraves along the right-hand lane, the fireworks shack going up under your machine gun, and then a running fight
at the Wagon Wheel Diner in which the enemies attack, take damage, flee and die - every car driven, aimed and fired
by the original's own driver code, every hit and death worked out by its damage code, heard where it happens and
drawn through the original's palette and lighting rules, with its dashboard, radar and notepad.

- **Files and formats:** `I76.ZFS` and its PAK archives, loose files in `ADDON/`, `MISSIONS/`, `CUTSCENE/`; models,
  textures, structures, vehicles (paint sets, wheels, component tables), missions, terrain, fonts, sounds, Smacker
  cutscenes (the MechWarrior 2 port's decoder, unchanged).
- **Vehicle dynamics** rebuilt from `I76.EXE` function by function (`src/dyn.c`): engine and automatic gearbox,
  wheelspin and brake lock, steering limits, sliding, rolling resistance and drag, slopes, jumps and landings,
  weight transfer, wheel travel, body pitch, roll and tipping, per-surface friction, the keyboard's ramps.
  Cars collide with the terrain (banks, canyon walls), with each other and with structures part by part - boxes,
  faces (trees, open frames) and poles (signs) (`src/col.c`). Bridges, overpasses and ramps are driven on (`src/ground.c`, 0x477290). Not rebuilt: a part knocked down
  by damage still stands in the way.
- **The computer's drivers** rebuilt from `I76.EXE` (`src/ai.c`): the behaviour table and its dispatcher, the speed
  and steering controllers, skills, and the behaviours goto, follow, sit, guard, hide, evade and race, plus the two that recover a car rolling
  backwards or without traction - with the
  route search (A* over the terrain's surface types, a hundred nodes a frame) and the passes that lay a found
  route along the roads' right-hand lanes, across bridges and the short way round closed roads (`src/route.c`). Combat (`src/ai_combat.c`): `attack` and the original's one combat
  row with its moves table, chasing, charging and coming alongside, handbrake turns, waiting a turn, and firing
  with the original's lead and line-of-sight tests. Also the behaviours that see a collision coming (17 - 19, see
  below). Not in this release: a few corners of the route code (`src/ai.h` lists
  them).
- **Mission scripts:** the original's stack machine and action table. Implemented from the original's action
  switch: arithmetic, timers, objectives, mission end, distance tests, the driving orders (`goto`, `follow`,
  `sit`, `guard`, `hide`, `evade`, `race`, `isArrived`, `isAtFollow`, `setSkill`, `setAgg`, `setAvoid`, ...), the
  radio queue, the cinematic cameras, `isKeypress`, `isDead`, `isEqualId`, `setId`, and from the combat ones
  `hpLesser`, `isShot`, `isAttacked`, `whoShot`, `destroy`, `allBlgDead`, `allEnemyDead`, `attack`, `nearestEnemy`,
  `setSiren`, `isWithinEnemy`.
- **Damage and weapons** (`src/combat.c`): structures' parts lose hit points and are destroyed, cars' armour and
  chassis wear by the side hit, then their insides (engine, brakes, suspension, wheels, driver) until a car dies; destroyed structure parts take their wrecked models, knocked signs fly off; the player's machine guns and
  cannons fire with the original's burst and reload timing and hit what they meet; rockets, heat-seeking and radar
  missiles, mortars, cluster bombs, the flame weapons, oil slicks, mines, blox and fire droppers fly and hurt as
  the original's projectile code says (`src/proj.c`, `src/wreck.c`); damaged cars show their dented and burnt
  models and paint, wrecks and destroyed buildings throw wheels and debris, and guns flash (`src/debris.c`).
- **Sound** (`src/snd.c`, `src/sfx.c`): radio clips and the objective chime; every car's engine and every
  collision, landing, weapon, explosion and siren placed where it happens - the original's voices, priorities,
  ranges and sound objects, mixed in stereo with DirectSound's distance and pan rules standing in for Windows'.
  Tyres (skids, turns, rolling on dirt, sand and gravel), horns, the starter's ignition samples and the projectiles'
  hit sounds (`src/vsnd.c`); the CD's music from your own rip of its tracks (`src/music.c`, WAV, FLAC, MP3 or Ogg
  Vorbis files in a `music` folder - FOLDER_SETUP.md; the compressed ones decoded by miniaudio, `src/musicdec.c`).
- **Picture** (`src/scene.c`, `src/swr.c`): drawn by the original's rules - every pixel a palette index lit
  through the mission's LUM table, the time of day choosing the light and the sun or moon; terrain as a quadtree of
  tiles with three detail textures, coarser with distance; roads textured by type from the mission's .RTM; the sky,
  its horizon band and the sun or moon; models shaded per vertex, with transparent texels; all of it painted in the
  original's depth-bucket order (`src/bucket.c`). Still a software rasteriser. Over it, the original's in-car gauges, radar, notepad and map (`src/hud.c`).

**Checked against the retail CD1** (`make check`): all 6,888 models, 7,170 textures and texture tables, 284
structures, 34 vehicles with 280 configurations and 79 paint sets, 70 wheel sets and 40 missions load; every mission
object finds its definition; all 797 script machines run inside their stack and code; missions play headless with
every script entity resolved. The seventeen story missions, the training mission, two scenarios and a melee map
were each played for 200 seconds under address and undefined-behaviour sanitizers with no findings.

**T01, measured in `i76sim`:** the opening runs under the script (the player's car on `goto`, Taurus on `follow`
beside it); Taurus reaches his place ahead and the first objective appears at 21.5 s; he then drives the 29 points
of his path to Seagraves. With the test autopilot following him (`-chase taurus`, a driver told to `follow`),
"Follow Taurus to Seagraves" is completed at 2 min 47 s and the next objective appears - within three seconds of
that at 20, 30, 45 and 60 frames a second. With a scripted gunner (`-release 168 200 -aim 4215 38690 60 -fire
"185-195:4"`), the 50cal fires ten rounds a second; the 19th hit of 25 takes the shack's 450 points and "Blow up
the Fireworks shack" is done at 3 min 7.5 s. Objective 3 appears at 3 min 17 s and the script runs its next
cutscene. From 4 min 35 s the three enemies attack the diner, Taurus and the player. How the fight goes depends on
everything in it - the drivers, the explosions' damage, the scripted gunner's aim, which is not the game's - and
it changed with this release: with `-aim 4215 38691 60` (one unit off the earlier command) the mission is won at
20 frames a second ("mission over: success" at 9 min 11 s), 25 (10 min 21 s) and 30 (12 min 13 s); at 40 the
player's car is rolled and destroyed, at 45 Taurus dies late in the fight. (With the route links and the
helicopters - CHANGELOG "land" - it is won at 25 (12 min 15.8 s) and 30 (10 min 51.9 s); at 20 Taurus dies at 8 min
50 s - 0.13.0 already lost it at 20: "Don't treat Taurus like that!" at 6 min 38.5 s.)

**T02, T03, T04 and T05** are won headless by the test drivers of `i76sim` at 30 frames a second
(`sh scripts/missions_t02_t05.sh <gamedir>`; CHANGELOG, "missions2"): "mission over: success" at 11 min 53 s,
20 min 21 s, 10 min 59 s and 20 min 31 s. The earlier commands stopped winning with the explosions and avoidance
because the follow driver the harness gave the player swerves at bends (T02, T03) and the fights go differently;
T05's car landed short of its second jump because the harness braked on the ramp. **T06, T07 and T08** are won the
same way (`sh scripts/missions_t06_t08.sh <gamedir>`; CHANGELOG, "missions3"): 13 min 48 s, 16 min 52 s and 23 min
51 s - T07 needed the script's gates (triggerGate), the others only the harness's routes over the jumps and its
attack driver. **T10 and T11** are won the same way (`sh scripts/missions_t09_t13.sh <gamedir>`; CHANGELOG,
"missions4"): 8 min 07 s (the lure up the dirt road, then Taurus escorted to Tatum) and 11 min 35 s (off the
island in the Pecos down its ridge, the riverbed, the bridge to the west bank, Taurus on 380 West). **T09, T12 and
T13 are not won yet** (the same script shows how far they get): T09's Calisto out-shoots the chasing car and the
gas launcher's stream - the weapon that reaches past his armour - stays two points long at 20 - 30 frames a second;
T12's lead car turns over at 30 frames a second, before the helicopter (objective 2) comes into it; T13's ten
raiders outlast the scripted gunner's armour and ammunition.

**Scenarios S01, S02, S03 and S07** are won the same way (S04 won on its own branch but loses now that shots can meet trees, signs, ramps and bridges) (`sh scripts/scenarios.sh <gamedir>`; CHANGELOG,
"scen"): 15 min 56 s, 11 min 29 s, 13 min 51 s, 13 min 17 s and 3 min 27 s. S03 and S04 needed the script's entity
table to grow as the original's does (nearestBlg, nearestEnemy, whoShot & co. add what it lacks: `src/stab.c`) - the
wrecking cars had attacked the player instead of the buildings. Re-tuned for 0.14.0 (CHANGELOG "tune4") all seven
win at 30 frames a second: S01 16 min 37 s, S02 7 min 9 s, S03 8 min 9 s, S04 7 min 30 s, S05 9 min 20 s (the jump
across the canyon at road 9's end saves the bridge), S06 5 min 34 s (the shot-down grain hopper is the ramp over the
border fence), S07 4 min 32 s.

With the drivers' route links across bridges and the helicopters' flight in (CHANGELOG "routes3", "heli"), the
runs above were re-tuned - the harness only, the game unchanged for them (CHANGELOG "land") - and win at 30 frames a
second at: T02 11 min 16 s, T03 20 min 19 s, T04 15 min 52 s, T05 10 min 23 s, T06 17 min 24 s, T07 13 min 51 s,
T08 6 min 5 s, T10 7 min 28 s, T11 11 min 39 s, T14 5 min 43 s, T15 5 min 41 s, T16 2 min 30 s, T17 6 min 46 s, A01
10 min 7 s, S01 14 min 34 s, S02 9 min 6 s, S03 7 min 51 s, S07 3 min 16 s.

**T14, T15, T16, T17 and A01** (training) are won the same way (`sh scripts/missions_t14_t17.sh <gamedir>`;
CHANGELOG, "missions5"): 5 min 43 s, 5 min 42 s, 2 min 28 s, 8 min 53 s and 10 min 7 s. T16 needed shots that meet
the water tower and the tower's fallen model as a ramp (the original rebuilds a destroyed structure's drivable
surfaces); T15 is the maze's roads and the canyon jump.

**Collision avoidance (avoid4):** rows 17 - 19 of the behaviour table and the look-ahead predictor 0x416a80.
The earlier attempts were held back because the look ahead saw the canyon rim at the bend before Seagraves; the
cause was two arguments swapped in the route rows' push test (0x418ee0): in the original a car on a route on a road
looks only at the cars ahead of it, not at the terrain. T01's first leg ends at 166 - 170 s at 20 - 60 frames a
second as before, and a ramming test drops from 75 contacts in 3 minutes to 19 (T08, at 30). The scripted-gunner win
run's aim had to move by one unit (above).

**Game speed:** the original runs its game once per drawn frame with no frame limiter, and much of its logic is
per frame, so on a fast machine it plays differently (mortars fall short, flame streams thicken; docs/DECOMP.md
"Frame timing"). The port's `i76` runs the game in fixed 1/30 s ticks whatever the display's rate, and `i76sim` at
its fixed `-fps`; the 30 is an assumption. `i76` draws a frame after each tick (the picture only changes with one),
shown in step with the display, with the drawing shared over the processor's cores (`I76_THREADS=n` to choose); on
a machine too slow for real time it plays slower rather than skip (at most four ticks a frame).

**Barely run with a window:** `i76` and `i76view` are built against the real SDL3 (3.4) on every platform, and `i76`
has been started with SDL's off-screen video and dummy audio drivers on Linux - it finds the game folder, loads T01
and runs its script - but nobody has yet played it on a screen, with a keyboard and speakers. Everything above was
verified through `i76sim`, which runs the same game code without a window and writes PNG frames and a WAV of the
sound mix.

**Not done yet:** most of the menu shell (`I76SHELL.DLL`), saving, multiplayer, the hand guns and
specials, the flame stream's picture, the driver's hands in the cockpit, choosing and repairing parts between missions
and the rest of the menus. [Known issues](KNOWN_ISSUES.md) has the list and [Assumptions](ASSUMPTIONS.md) every placeholder.

## System requirements

Any 64-bit machine from the last fifteen years. The picture is drawn by the port's own software rasteriser (as
the original's software mode) and shown through SDL3's 2D renderer, so no particular graphics card or API is needed.

| System | Release download | Notes |
|---|---|---|
| Linux x86-64 | `linux-x86_64.zip` (any distribution with glibc 2.35+), `.deb` (Debian 12+ / Ubuntu 22.04+), `.rpm` (Fedora) | X11 or Wayland; PulseAudio, PipeWire or ALSA. The zip and the `.deb` carry their own `libSDL3.so.0`; the `.rpm` uses Fedora's `SDL3` |
| Windows 10 / 11 x64 | `windows-x64.zip` | Start `I76.exe`, the launcher; the game is `i76game.exe` beside it, with `SDL3.dll`. A console window opens with the game: the script's messages go there |
| macOS 14 (Sonoma) or newer, Apple Silicon | `macos-arm64.zip` | `I76-Port.app` (it opens the launcher; the game is inside it) plus the command-line tools. The app is not signed (see "macOS: the app is not signed") |

## Build

Needs a C99 compiler, make and, for the game and the viewer, pkg-config and SDL3 3.2.0 or newer (development
files). The command-line tools need nothing beyond the C library; the music's decoders (miniaudio, stb_vorbis) are
in `third_party/` and built with the rest.

    macOS:                              xcode-select --install; brew install sdl3 pkgconf
    Linux (Fedora 42+):                 sudo dnf install gcc make pkgconf-pkg-config SDL3-devel
    Linux (Debian 13 / Ubuntu 25.04+):  sudo apt install build-essential pkg-config libsdl3-dev

    make                 # build/i76tool, i76shot and i76sim - no dependencies
    make i76             # build/i76 (the game), build/i76splash (the launcher) and build/i76view - SDL3
    make check I76_DIR=/path/to/I76-game
    sudo make install    # /usr/local/bin and /usr/local/share/doc/i76-port (PREFIX=, DESTDIR=)

Older Linux releases (Ubuntu 24.04 and earlier) have no SDL3 package: build it from the release source
(https://github.com/libsdl-org/SDL/releases, `SDL3-<version>.tar.gz`) with CMake - `cmake -S SDL3-<version> -B build
-DCMAKE_INSTALL_PREFIX=$HOME/sdl3 && cmake --build build && cmake --install build` - then `make i76 SDL3_DIR=$HOME/sdl3`
(`SDL3_DIR` = the prefix whose `lib/pkgconfig` holds `sdl3.pc`). The release workflow does the same on Ubuntu 22.04.

Windows (64-bit) cross-compiles from Linux with MinGW-w64 and the SDL3 MinGW development package
(`SDL3-devel-<version>-mingw.tar.gz`), as the release workflow does:

    make all i76 WINDOWS=1 CC=x86_64-w64-mingw32-gcc SDL3_DIR=/path/to/SDL3-<version>/x86_64-w64-mingw32

That gives `build/*.exe`; put `SDL3.dll` (the package's `x86_64-w64-mingw32/bin/SDL3.dll`) beside them. In MSYS2's
UCRT64 or MINGW64 shell, with that environment's `sdl3` package installed, a plain `make all i76` works too. Run
`make clean` when switching between a Windows and a native build.

Packages: `scripts/package_linux.sh` (zip and `.deb`), `packaging/i76port.spec` (`.rpm`) and `scripts/macos_app.sh`
(the `.app`) are what `.github/workflows/build.yml` runs. It builds every platform on each push and publishes a
GitHub release when a `v*` tag is pushed (the notes are that version's section of CHANGELOG.md).

## Setting up the game folder

The port reads the original game's files from one folder (called `I76-game` below): **a copy of your Interstate '76
CD** - the whole disc copied as it is. What the port uses from it:

    I76-game/
      I76.ZFS      REQUIRED - the game's archive (models, textures, sounds, vehicles, ...)
      MISSIONS/    REQUIRED - the missions (*.MSN) and their terrain (*.TER)
      CUTSCENE/    optional - the Smacker cutscenes (*.SMK); without it the missions start without their intros
      ADDON/       optional - loose replacement files, read before the archive
      music/       optional - your rip of the CD's music tracks as Track02.wav (or .flac, .mp3, .ogg), ... (FOLDER_SETUP.md)

Names are found whatever their case. The rest of the disc (the Windows installer, DirectX, help files, `I76.EXE`) is
not used but does no harm. **See [FOLDER_SETUP.md](FOLDER_SETUP.md)** for the full listing of a working folder and
where the game looks for it.

The game finds the folder by itself if it is called `I76-game` and sits in the current folder, beside the program
(beside `I76-Port.app` on macOS), in your home folder or in your Documents folder. Or set `I76_DIR`, or give the path
as the first argument. If none is found it says so in a message box.

## Playing

The packages start with **the launcher** (below): the CD's own start screen, from which PLAY starts the game. The game
can also be started directly:

    i76 [I76-game]                                  # the original's main menu: TRIP -> NEW TRIP or TRAINING
    i76 [I76-game] [mission] [-nomovies] [-keypad]   # straight into a mission, after its intro cutscene
    i76 [I76-game] -movie introf01.smk     # play a cutscene
    ... -fullscreen | -windowed, -integer | -smooth   # the window (kept for next time, below)

Missions: `t01`-`t17` the T.R.I.P. story, `s01`-`s07` scenarios, `a01` training, and `m01`-`m15` the melee maps,
played as the original's single-player INSTANT MELEE (the player's car and a computer opponent at the map's spawn
points; `src/melee.h`). Without a mission the game opens the original's main menu
(mouse, or the port's arrow keys / Enter / Esc); a won T.R.I.P. mission goes to the field salvage screen and the
build and repair form (DONE plays the next mission, in the T.R.I.P.'s own car), and Esc in a mission opens the
original's in-game menu (Spanner's Cafe: Abort Mission - Replay, Reconfigure, Abort, Exit Game -, Play Options,
Graphic Detail, Audio Control; mouse only, Esc closes it). OPTIONS' Control Configuration rebinds a function: right
click its line, then press the key or button. `-missionselect` adds the developers' hidden mission list. Or name a mission on the command
line (on Windows, a shortcut's target or a command prompt; on macOS, `I76-Port.app/Contents/MacOS/i76 t03`).

The controls are the game folder's own `INPUT.MAP` and `GAMEKEY.MAP`, read and run as the original does
(`src/input.h`). With the shipped files:

| Key | Does |
|---|---|
| Up / Down arrows | throttle / brake and reverse |
| Left / Right arrows | steer |
| keypad arrows | in the car: glance left / right / back / up (the outside cameras: turn round the car) |
| Page Up / Down, End | binoculars' zoom, the outside cameras' distance, the overview's height |
| Insert | in the car: look at the radar's target |
| B | binoculars (from the in-car view) |
| Z | emergency brake |
| `.` / `,` | gear selector up / down |
| Tab | reverse direction |
| Space, left mouse button | fire the selected weapon group (weapon_fire) |
| Enter, right mouse button | next weapon group (weapon_cycle) |
| L | link / unlink the weapons of the selected group's kind (weapon_link) |
| 1 - 5 | fire hardpoint 1 - 5 (front guns first, droppers last: `src/wgroup.h`) |
| F1 | in-car view; again: switch between the 3D dashboard and the 2D gauges |
| F2 | chase camera |
| F3, F9, F4 / F5, F6, F7 / F8, F10, F11 | the other presets: in front, front quarter, behind the car / the target, the hood, beside the car, overhead, the last missile |
| `` ` `` | rear-view mirror on / off |
| V | back to the last view chosen (toggle_cmbt_view) |
| N | notepad (objectives) |
| M | map |
| Pause | pause |
| Ctrl+P, F12 | save a screenshot (PNG) |
| Esc | the in-game menu (again: close it) |
| Alt+Enter (macOS also Cmd+F) | full screen on / off - anywhere, menus and cutscenes too (the port's own) |
| V / F (in a cutscene) | the cutscene's look / shape - see "Cutscene looks" (the port's own) |

A cutscene stops on Esc or the left mouse button, as in the original (other keys do nothing - but the port's V and
F, "Cutscene looks" below; Pause holds it), or on any gamepad button. Besides the mission's intro, the scripts' own
cutscenes (T05, T06) play in the mission while the game waits, and a won mission's end cutscene plays after it - when
their files are in the game folder (`CUTSCENE/`).

In the original's key names "UpArrow" ... are the **keypad's** keys, so the shipped `INPUT.MAP` drives on the keypad
and looks around with the arrow keys. The port swaps the two by default, so that keyboards without a keypad (most
laptops) can drive; `-keypad` keeps the original's layout. The game starts in the in-car view with the 3D
dashboard, as the original does on the fastest machines. A gamepad (or joystick) is the
original's joystick 1: with the shipped `INPUT.MAP` the left stick drives and steers, South (A / cross) fires and
East (B / circle) cycles the weapons; the rest of the sticks, triggers, buttons and the d-pad can be bound in
`INPUT.MAP` as `joystick1` `Throttle`, `Rudder`, `5thAxis`, `6thAxis`, `Button1` - `Button11` and `HatUp` ...
(tools/i76.c lists the layout). The game runs in fixed 1/30 s steps whatever the screen's rate (see "Game speed"
above).

### The launcher

`i76splash` (`I76.exe` in the Windows zip, what `I76-Port.app` and the Linux menu entry open) is the CD's autorun
program, `SPLASH.EXE`, rebuilt from its code (`tools/i76splash.c`, docs/DECOMP.md "SPLASH.EXE"): its fiery start
screen, buttons that flare up while held, the looping music, all read from your game folder (the CD's `SP256` folder,
`MUSIC.WAV`, `AVI`, `SPLASH.EXE`'s own resources). As on the CD: **PLAY**, then **FULL SCREEN** or **WINDOW**, starts
the game (on its main menu) full screen or in a window - the launcher waits hidden and closes with the game. **MORE**
shows the rest: **PREVIEWS** plays the CD's three trailers (Dark Reign, A-10 Cuba, Heavy Gear; a click or Space stops
one), **ABOUT ACTIVISION** shows 1997's support numbers, **ACTIVISION WEBPAGE** opens the browser, **I'76 HELP** opens
the CD's `README.TXT` (the WinHelp file the original opened cannot be shown today). **INSTALL**, **UNINSTALL**,
**ELECTRONIC REGISTRATION** and the other games' **DEMO**s are there as on the CD but only say why the port does not run
them (it installs nothing; the registration service and the Windows 95 demos are gone). **EXIT** quits.

Under PLAY, small and apart from the original's art, **PORT SETTINGS** is the port's own: the game folder (change it),
whether a music folder was found, whole-multiple scaling, the cutscenes' look and shape (the game's `I76PORT.CFG`,
below) and whether the launcher itself is full screen. Like the original it fills the screen (black around the
picture); Alt+Enter (Cmd+F on macOS) puts it in a window. If it finds no game folder (where the game looks, or the one
chosen last time), it asks for one with a folder chooser and remembers it (`launcher_game_folder=` in the per-user
`I76PORT.CFG`: `%APPDATA%\I76Port`, `~/Library/Application Support/I76Port`, `~/.local/share/i76port`).

    i76splash [I76-game] [-windowed | -fullscreen]

### The window

The game's 640 x 480 picture keeps its 4:3 shape in any window, with black bars beside or above it. `-integer`
scales it by whole multiples only (sharp, larger bars), `-smooth` any size. The window's size, place and full-screen
state are kept in `I76PORT.CFG`, a small text file beside `I76PLYR.DEF` (see "Bookmarks and options"), and come back
next time; delete it for the defaults (a 4:3 window 85 % as tall as the screen, centred). Its lines: `window=WxH`,
`position=X,Y`, `fullscreen=0/1`, `integer_scale=0/1`, and the cutscene looks' `videos=` / `video_fit=` (below). Full screen uses the desktop's own resolution. On a Retina
Mac the picture is scaled to the screen's real pixels. While the window is not in front, a mission waits (as the
original did when switched away from) with its sound held; the mouse pointer is hidden over a mission.

### Cutscene looks

The cutscenes (the intro, the scripts' own movies and the end movies) can be shown in a different look and shape - a
port presentation option, not the original game's behaviour, brought over from the MechWarrior 2 port (FMV ORIGINAL
etc. there). While a cutscene plays, **V** steps the look and **F** the shape (the choice is named on the picture
for two seconds and kept); or in `I76PORT.CFG`, or on the command line as `-videos=...` / `-video_fit=...`:

- `videos=original|smooth|scanlines|crt|crt_curved` - **FMV ORIGINAL** (the default) is the movie as the port has
  always shown it. **SMOOTH** filters the picture (Mitchell-Netravali). **SCANLINES** draws each of the movie's 480
  lines as a narrow beam with dark gaps between. **CRT** adds a glow and an aperture grille (brighter lines bloom
  wider). **CURVED CRT** bends the picture like a tube's face, with soft black edges.
- `video_fit=4:3|fill|stretch` - **FMV 4:3** (the default) shows the whole picture at 4:3 with black bars; **FILL**
  keeps 4:3 and fills the window, cropping the picture's top and bottom (or sides); **STRETCH** fills the window and
  stretches the picture.

The looks other than ORIGINAL are drawn at the window's real pixel size (Retina / 4K included), so the scanlines and
the grille are sharp; the work is shared over the processor's cores, and if a slow computer can't keep up the picture
is drawn smaller for the rest of that movie and scaled up. A window smaller than the movie's 640 x 480 pixels shows
the plain picture. Why keys and not an OPTIONS entry: the original's OPTIONS / Graphic Detail pages are its own order
pads with its own rows, and the original ignores every key but Esc and Pause during a cutscene, so V and F take
nothing away from it.

### macOS: the app is not signed

The release app is not signed or notarised, so macOS refuses to open it the first time. Either right-click (or
Control-click) `I76-Port.app`, choose Open and confirm, or clear the quarantine flag in Terminal:

    xattr -dr com.apple.quarantine /path/to/I76-Port.app

### Bookmarks and options

SAVE BOOKMARK (on the screens between T.R.I.P. missions) and LOAD BOOKMARK (TRIP, or OPTIONS) keep the original's
`savegame.dir` and write one `save%3.3d.cmp` per bookmark; OPTIONS -> Play Options writes `I76PLYR.DEF`. They go in
the game folder when the port can write there, else in `%APPDATA%\I76Port` (Windows), `~/Library/Application
Support/I76Port` (macOS) or `$XDG_DATA_HOME/i76port` / `~/.local/share/i76port`; `I76_SAVE_DIR` overrides both. The
port's .cmp is its own (an original game's bookmarks are listed but cannot be loaded): `src/bookmark.h`.

## Tools

    build/i76tool <gamedir> list | extract <name> | msn <mission> | fsm <mission> | check
    build/i76shot <gamedir> t01 town.png 3900 14 38600 70 -8
    build/i76shot <gamedir> -vcf vppirna1 car.png
    build/i76sim <gamedir> t01 60 frame_ 5 -chase taurus -wav mix.wav   # no window: messages, PNGs, the sound mix
    build/i76sim <gamedir> t01 300 -script -watch taurus -fps 60         # the script's calls, one car's state
    build/i76sim <gamedir> t01 600 -chase taurus -release 168 200 -aim 4215 38691 60 -fire "185-195:4"   # T01 won, headless (20 - 30 fps)
    build/i76sim <gamedir> t01 50 -keys "25-27:weapon_fire 27.5-27.6:weapon_cycle 28-30:weapon_fire"   # INPUT.MAP's functions
    make build/inputtest && build/inputtest -check <gamedir>                # the control maps parsed and checked
    build/i76view <gamedir> m01                   # fly around a map

## Layout

    src/i76fs   archives and file lookup        src/msn    missions, terrain, script tables
    src/bwd2    chunk files                     src/fsm    the script interpreter
    src/geo     models                          src/scene  a mission as drawable things
    src/tex     textures and palettes           src/swr    reference software rasteriser
    src/defs    structures, vehicles, wheels    src/game   a mission being played
    src/dyn     vehicle dynamics                src/snd    samples, radio queue, engine loop
    src/ai      the computer's drivers          src/col    objects running into one another
    src/ai_combat  the drivers' fighting        src/ground bridges, ramps, overpasses
    src/combat  damage and weapons              src/proj   rockets, mortars, flames, droppers
    src/wreck   cars' insides, deaths, wrecks   src/sfx    placed sounds
    src/vsnd    tyres, horns, starter sounds    src/music  the CD music from a folder of rips (musicdec: FLAC/MP3/OGG)
    src/hud     dashboard, radar, notepad, map  src/route  roads and bridge links for the drivers' routes
    src/fnt     bitmap fonts                    src/smk    Smacker decoder (shared with MW2-Port)
    src/vidfx   cutscene looks (from MW2-Port)  tools/i76movie  the cutscene looks and fits on the screen
    tools/      i76 (game), i76sim (headless), i76view, i76shot, i76tool
    tools/i76splash  the launcher (the CD's SPLASH.EXE)  tools/i76avi  its previews' AVI / Cinepak decoder
    third_party/  miniaudio and stb_vorbis, unmodified (the music's decoders; THIRD_PARTY.md)
    docs/DECOMP.md   what has been read out of I76.EXE, by address

Each header documents its file format and names the `I76.EXE` function it was read from.

## Licences

The port's own source is GPL-2.0-or-later (LICENSE), as the MechWarrior 2 port. The release builds include SDL3
(zlib licence), and miniaudio and stb_vorbis (public domain; THIRD_PARTY.md) are built in. Interstate '76 is a trademark of Activision; this project is not affiliated with or
endorsed by Activision, and none of the game's data is included - you need your own copy of the game.

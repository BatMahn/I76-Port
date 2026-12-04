# Interstate '76 (Windows, 1997) - native port

> **Very early days.** This is a work in progress at an early stage, not a playable game yet. One mission (T01) runs
> from start to finish in the headless test harness; the windowed game starts, loads a mission and lets you drive,
> but has no menus, no save games, no 3D dashboard, no explosions, and has hardly been played on real hardware.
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

What works, in short: the game's files and formats all load; the first mission's script, the computer's drivers,
the vehicle dynamics, collisions, weapons, damage and placed sound run as the original's code says; it is drawn
through the original's palette and lighting rules with its dashboard gauges, radar, notepad and map. What doesn't
yet: the menus (`I76SHELL.DLL`), saving, the 3D in-car dashboard, explosions and smoke, turret aiming, multiplayer,
the drivers' collision avoidance, and most testing beyond T01. The details follow.

### Where it is: ninth milestone - T01 can be won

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
  route along the roads' right-hand lanes. Combat (`src/ai_combat.c`): `attack` and the original's one combat
  row with its moves table, chasing, charging and coming alongside, handbrake turns, waiting a turn, and firing
  with the original's lead and line-of-sight tests. Not in this release: the behaviours that see a collision coming
  (rebuilt, but held back - see below), so cars avoid nothing; a few corners of the route code (`src/ai.h` lists
  them).
- **Mission scripts:** the original's stack machine and action table. Implemented from the original's action
  switch: arithmetic, timers, objectives, mission end, distance tests, the driving orders (`goto`, `follow`,
  `sit`, `guard`, `hide`, `evade`, `race`, `isArrived`, `isAtFollow`, `setSkill`, `setAgg`, `setAvoid`, ...), the
  radio queue, the cinematic cameras, `isKeypress`, `isDead`, `isEqualId`, `setId`, and from the combat ones
  `hpLesser`, `isShot`, `isAttacked`, `whoShot`, `destroy`, `allBlgDead`, `allEnemyDead`, `attack`, `nearestEnemy`,
  `setSiren`.
- **Damage and weapons** (`src/combat.c`): structures' parts lose hit points and are destroyed, cars' armour and
  chassis wear by the side hit, then their insides (engine, brakes, suspension, wheels, driver) until a car dies; destroyed structure parts take their wrecked models, knocked signs fly off; the player's machine guns and
  cannons fire with the original's burst and reload timing and hit what they meet; rockets, heat-seeking and radar
  missiles, mortars, cluster bombs, the flame weapons, oil slicks, mines, blox and fire droppers fly and hurt as
  the original's projectile code says (`src/proj.c`, `src/wreck.c`).
- **Sound** (`src/snd.c`, `src/sfx.c`): radio clips and the objective chime; every car's engine and every
  collision, landing, weapon, explosion and siren placed where it happens - the original's voices, priorities,
  ranges and sound objects, mixed in stereo with DirectSound's distance and pan rules standing in for Windows'.
- **Picture** (`src/scene.c`, `src/swr.c`): drawn by the original's rules - every pixel a palette index lit
  through the mission's LUM table, the time of day choosing the light and the sun or moon; terrain as a quadtree of
  tiles with three detail textures, coarser with distance; roads textured by type from the mission's .RTM; the sky,
  its horizon band and the sun or moon; models shaded per vertex, with transparent texels. Still a software
  rasteriser. Over it, the original's in-car gauges, radar, notepad and map (`src/hud.c`).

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
cutscene. From 4 min 35 s the three enemies attack the diner, Taurus and the player; the first dies at 5 min 2.5 s
(objective 3), the two that flee at 8 min 1 s and 8 min 10 s (objective 4), and the mission is won: "mission over:
success" at 8 min 23.5 s (8 min 25.5 s at 20 frames a second). At 45 frames a second one fleeing enemy outlives a
15-minute run, and at 60 the scripted gunner's burst hits the building beside the shack (as in 0.8.0) - outcomes
of the fight and of the test gunner's aim, which is not the game's.

**Held back from this release:** the drivers' collision avoidance (rows 17 and 19 of the behaviour table and the
look-ahead predictor 0x416a80) is rebuilt but not merged. With it, cars do avoid each other (a ramming test drops
from 22 contacts in 90 s to 8), but T01's first leg finishes at only two of eight frame rates (a third attempt still fails at 30): at the bend
before Seagraves the look-ahead sees the canyon rim beside the road and steers cars off it.

**Game speed:** the original runs its game once per drawn frame with no frame limiter, and much of its logic is
per frame, so on a fast machine it plays differently (mortars fall short, flame streams thicken; docs/DECOMP.md
"Frame timing"). The port's `i76` runs the game in fixed 1/30 s ticks whatever the display's rate, and `i76sim` at
its fixed `-fps`; the 30 is an assumption.

**Barely run with a window:** `i76` and `i76view` are now built against the real SDL3 (3.4) on every platform, and `i76`
has been started with SDL's off-screen video and dummy audio drivers on Linux - it finds the game folder, loads T01
and runs its script - but nobody has yet played it on a screen, with a keyboard and speakers. Everything above was
verified through `i76sim`, which runs the same game code without a window and writes PNG frames and a WAV of the
sound mix.

**Not done yet:** the drivers' avoidance (held back), turret aiming, explosions and smoke, the 3D in-car dashboard,
tyre sounds and horns, the menu shell (`I76SHELL.DLL`), multiplayer, and parts of the renderer (translucency,
night lights). [Assumptions](ASSUMPTIONS.md) lists every placeholder.

## System requirements

Any 64-bit machine from the last fifteen years. The picture is drawn by the port's own software rasteriser (as
the original's software mode) and shown through SDL3's 2D renderer, so no particular graphics card or API is needed.

| System | Release download | Notes |
|---|---|---|
| Linux x86-64 | `linux-x86_64.zip` (any distribution with glibc 2.35+), `.deb` (Debian 12+ / Ubuntu 22.04+), `.rpm` (Fedora) | X11 or Wayland; PulseAudio, PipeWire or ALSA. The zip and the `.deb` carry their own `libSDL3.so.0`; the `.rpm` uses Fedora's `SDL3` |
| Windows 10 / 11 x64 | `windows-x64.zip` | `SDL3.dll` sits beside `i76.exe`. A console window opens with the game: the script's messages go there |
| macOS 14 (Sonoma) or newer, Apple Silicon | `macos-arm64.zip` | `I76-Port.app` plus the command-line tools. The app is not signed (see "macOS: the app is not signed") |

## Build

Needs a C99 compiler, make and, for the game and the viewer, pkg-config and SDL3 3.2.0 or newer (development
files). The command-line tools need nothing beyond the C library.

    macOS:                              xcode-select --install; brew install sdl3 pkgconf
    Linux (Fedora 42+):                 sudo dnf install gcc make pkgconf-pkg-config SDL3-devel
    Linux (Debian 13 / Ubuntu 25.04+):  sudo apt install build-essential pkg-config libsdl3-dev

    make                 # build/i76tool, i76shot and i76sim - no dependencies
    make i76             # build/i76 (the game) and build/i76view - SDL3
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

Names are found whatever their case. The rest of the disc (the Windows installer, DirectX, help files, `I76.EXE`) is
not used but does no harm. **See [FOLDER_SETUP.md](FOLDER_SETUP.md)** for the full listing of a working folder and
where the game looks for it.

The game finds the folder by itself if it is called `I76-game` and sits in the current folder, beside the program
(beside `I76-Port.app` on macOS), in your home folder or in your Documents folder. Or set `I76_DIR`, or give the path
as the first argument. If none is found it says so in a message box.

## Playing

    i76 [I76-game] [mission] [-nomovies]   # default t01, after its intro cutscene (any key skips it)
    i76 [I76-game] -movie introf01.smk     # play a cutscene

Missions: `t01`-`t17` the T.R.I.P. story, `s01`-`s07` scenarios, `a01` training, and `m01`-`m15` the multiplayer
melee maps (spawn points only: no player car, no script). There is no menu yet: the mission is chosen on the
command line (on Windows, a shortcut's target or a command prompt; on macOS, `I76-Port.app/Contents/MacOS/i76 t03`).

| Key | Does |
|---|---|
| Up / Down | throttle / brake and reverse |
| Left / Right | steer |
| Z | emergency brake |
| `.` / `,` | gear selector up / down |
| Tab | reverse direction |
| 1 - 5, Space | fire weapon 1 - 5, all weapons (the port's own keys: the original's weapon groups are not rebuilt) |
| N | notepad (objectives) |
| M | map |
| F12 | save a screenshot (PNG) |
| Esc | quit |

The other keys are the original `INPUT.MAP`'s defaults; the rest of its functions are not rebuilt yet. The game runs
in fixed 1/30 s steps whatever the screen's rate (see "Game speed" above).

### macOS: the app is not signed

The release app is not signed or notarised, so macOS refuses to open it the first time. Either right-click (or
Control-click) `I76-Port.app`, choose Open and confirm, or clear the quarantine flag in Terminal:

    xattr -dr com.apple.quarantine /path/to/I76-Port.app

## Tools

    build/i76tool <gamedir> list | extract <name> | msn <mission> | fsm <mission> | check
    build/i76shot <gamedir> t01 town.png 3900 14 38600 70 -8
    build/i76shot <gamedir> -vcf vppirna1 car.png
    build/i76sim <gamedir> t01 60 frame_ 5 -chase taurus -wav mix.wav   # no window: messages, PNGs, the sound mix
    build/i76sim <gamedir> t01 300 -script -watch taurus -fps 60         # the script's calls, one car's state
    build/i76sim <gamedir> t01 600 -chase taurus -release 168 200 -aim 4215 38690 60 -fire "185-195:4"   # T01 won, headless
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
    src/hud     dashboard, radar, notepad, map
    src/fnt     bitmap fonts                    src/smk    Smacker decoder (shared with MW2-Port)
    tools/      i76 (game), i76sim (headless), i76view, i76shot, i76tool
    docs/DECOMP.md   what has been read out of I76.EXE, by address

Each header documents its file format and names the `I76.EXE` function it was read from.

## Licences

The port's own source is GPL-2.0-or-later (LICENSE), as the MechWarrior 2 port. The release builds include SDL3
(zlib licence; THIRD_PARTY.md). Interstate '76 is a trademark of Activision; this project is not affiliated with or
endorsed by Activision, and none of the game's data is included - you need your own copy of the game.

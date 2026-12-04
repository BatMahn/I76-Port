# Known issues

The port is at a very early stage; this lists what is known to be missing or wrong, not everything that is.

## Not there yet

- **No menus.** The original's shell (`I76SHELL.DLL`: the main menu, mission select, the garage, saving and loading)
  is not rebuilt. The game starts straight into a mission named on the command line (default `t01`).
- **No save games**, no mission-to-mission story progression, no salvage or garage between missions.
- **The 3D in-car dashboard** is not drawn; the 2D gauges, radar, notepad and map are.
- **No explosions, smoke or fire** pictures; things that blow up just take their wrecked models.
- **Turrets** do not aim; the weapon keys are the port's own (1 - 5, Space), not the original's weapon groups.
- **The drivers' collision avoidance** is held back (README), so the computer's cars drive into one another and
  into you more than they should.
- **Multiplayer** is not there. The melee maps (`m01` - `m15`) load with no player car.
- **Renderer:** no translucency, no night lights, software rasteriser only (640 x 480 scaled up).
- **Joystick and mouse** are not read; keyboard only.
- **Tyre sounds and horns** are missing.
- Only **T01** has been played through and checked in detail. The other missions load and run their scripts, but
  many script actions are still unimplemented (`i76sim` lists them per mission).

## Untested

- The windowed game (`i76`) has been built for every platform but run only with SDL's off-screen and dummy drivers on
  Linux. Window, keyboard, sound output and cutscene playback on a real desktop have not been checked.
- The release packages (`.deb`, `.rpm`, the Windows zip, the macOS app) are built by GitHub Actions and have not
  been installed on real machines yet.
- Only the retail CD 1 (version 1.0, 16 March 1997) has been tried. Other editions, patches (1.1 and later), the
  Nitro Pack, Arsenal and the Gold edition are unknown.

## Different from the original on purpose

- **Game speed:** the original ran its logic once per drawn frame, so it played differently on faster PCs. The port
  runs in fixed 1/30 s steps (README, "Game speed"; ASSUMPTIONS.md).

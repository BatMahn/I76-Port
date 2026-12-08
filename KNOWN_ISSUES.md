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
  between missions (vehscn.vsf), Graphic Detail / Audio / Controls / Modem / Credits, the melee set-up's car,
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
  `src/special.c`) work; the passive specials (Blower, Structo Bmpr, Curb Feelers, Mud Flaps, Cup Holders), the
  specials panel on the dashboard and the add-ons' damage are not there. The radar camera (W with a target and a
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
  objects into one tree, the ground scatter (0x42edc0) and detail levels are not there.
- **Controls**: INPUT.MAP's functions that the port has no feature for yet (lights, poetry) do
  nothing, and most GAMEKEY.MAP keys only print their name. The
  shipped INPUT.MAP drives on the **keypad** (the original's "UpArrow" is keypad 8); the port swaps keypad and arrow
  keys by default (`-keypad` restores the original). Joysticks and gamepads have been tried only with SDL's virtual gamepad, not real hardware.
- **Sound:** tyres, horns, the starter and the music (from a rip of the CD's tracks, WAV only - FOLDER_SETUP.md) are
  in; the wheels' damage states now play "tblow.wav"; "tflat.wav" is not wired. The music's
  level next to the effects is a guess (ASSUMPTIONS.md); nobody has listened to any of it on real speakers yet.
- **T01 - T08, T10, T11, T14 - T17 and A01** win headless with `i76sim`'s test drivers (README; `scripts/missions_t02_t05.sh`, `scripts/missions_t14_t17.sh` (T14 is lost at 60 fps),
  `scripts/missions_t06_t08.sh`, `scripts/missions_t09_t13.sh`). T09, T12 and T13 do not yet: T09's gas launcher
  stream stays two points long at 20 frames a second and more (it grows at 19 and below) and never reaches Calisto,
  whose rear machine gun beats the chasing car's; T12 needs the helicopters' flight (objective 2), and its lead car
  (vfcoupe3: 727 kg, 194 kW) is sent backing out again and again by the four-frame "no traction" test (0x4189c0)
  from a standstill at 30 frames a second and turns over at 17.8 s (at 15 - 25 frames a second it gets away); T13
  is lost in the fights (six of ten raiders at best). Every script action the missions use now has a case, but: the helicopters' flight
  (0x4314a0 / 0x431de0) is not rebuilt - setHeliHeight is kept and they still drive (and roll) as cars; destroy on a
  sign (class 4) does only the explosion; playMovie's movie
  is named in the log but not played; the control queue (T12) has not been reached in a run yet.
- **Scenarios:** S01, S02, S03 and S07 win headless (S04's run, which won before shots could meet trees, signs, ramps and bridges, now loses) with `i76sim`'s test drivers (`scripts/scenarios.sh`). S05
  cannot be won while the drivers' routes have no links across bridges: the school bus drives off the side of the
  bridge at (3930, 50520) and falls (4 min 48 s). S06: the keys reach the state line, but the border fence and the
  police roadblock behind it stop the car and the police kill it; the way across was not found; the helicopters are
  not rebuilt. Shots are not tested against structures of classes 3, 4, 11 and 12 (trees, signs, ramps, bridges,
  the S06 grain hopper), which the original's lists hold (0x46b480, faces 0x479070).
- **The computer's drivers' routes** have no links across bridges (0x4100a0) and walk a closed road the long way
  round (0x4110f0): in T05 they drive off the road into the canyon beside the bridge, in T04 the racers drive extra
  laps; S05's bus, S04's intro goto and S01's runner drive off their bridges.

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

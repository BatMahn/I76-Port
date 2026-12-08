# Changelog

## 0.13.0 - bookmarks and options, shadows, hand guns and specials, most of the story won headless

Six pieces of work done side by side and merged (below). Still a very early work in progress (README).

- The shell: SAVE / LOAD BOOKMARK (savegame.dir in the original's format; the port's own .cmp), OPTIONS and Play
  Options, I76PLYR.DEF read and written, the melee set-up screen, STANDINGS and the melee score.
- The picture: shadows (structures and cars, by the sun or the moon) and the models' own face tree.
- The driver's hand guns out of the window, the specials (radar jammer, nitrous oxide, X-Aust brake) and the radar
  camera.
- Shots now meet every structure class the collision lists hold (trees, signs, ramps, bridges), and a destroyed
  structure's drivable surfaces are rebuilt; the script's entity table grows (nearestBlg, nearestEnemy, whoShot).
- Won headless with the test drivers: T01 - T08, T10, T11, T14 - T17, A01, S01 - S03, S07. Not yet: T09, T12, T13,
  S04 (it won on its own branch; the shot change above turns its fight), S05, S06.
- Held back: the drivers' route links (a third pass: the vehicle steps now split a frame as the original does, and
  the harness's car is stepped after the drivers - but with the links several test runs lose) and the helicopters'
  flight (rebuilt: they fly, follow, fire and crash - but T05's and T08's test runs then lose). Both need the test
  runs re-tuned; next.

### Shadows and the models' face tree (shadows)

- `src/shadow.c`: the world objects' shadows as I76.EXE draws them (0x424b90's type 11 / 3 records, 0x4a3c20,
  0x4a36f0 / 0x4a3a80, 0x4a3870, 0x4a35c0, 0x452480, 0x451a30): each part's ray from its middle 128 away from the
  light, halved down to the ground, the ground's plane there, and the part's faces that look away from the light
  flattened onto it; painted in the shadow's bucket by darkening each pixel through 0x5c0350 once a frame (0x442a70).
  The light is the sun by day; by night the moon, or the strongest visible light when it beats 1.5 x the moon's
  strength (0x43b050). 0x5c0350 is built from the palette as 0x43b690 does (HSV value + 0.35, at most 0.95, less 0.6).
  Helicopters (class 9) draw their non-translucent faces' shadows in flat colour 0xfe (0x4a3a80).
- `src/facetree.c`: a world object's faces are painted in the original's face tree order (0x4356f0 / 0x434a40 /
  0x435b90): one node per face by its eye-space plane and middle, faces whose plane has the eye inside not drawn
  (back faces seen through a model - T06's headlight glass from behind - are gone), the faces over the object's own
  pixels without the depth test. The depth buffer still decides between objects.
- Read, not rebuilt: the bucket links (0x48d530 / 0x48d400 / 0x48d450: a mover whose box overlaps a structure is drawn
  in the structure's tree; never the shadows) and 0x42edc0, which DECOMP.md called the shadows but is the ground
  scatter (type 4, option 0x5e14d2). docs/DECOMP.md "Shadows", "The models' face tree".
- Hooks: `swr_paint` gets `tag`, `dark` and `once`; `scene_object_class` (game.c passes the OBJ class).

### Bookmarks, OPTIONS, I76PLYR.DEF, the melee set-up and score (shell3)

- **Bookmarks** (`src/bookmark.c`, new; `shell.c`): SAVE BOOKMARK on the field salvage screen, the notice and the
  build and repair form (0x1001ad30 / 0x1001aea0 / 0x1001b390: DATABASE 11, the name typed with its "Scene %d."
  label, the list with its arrows, picking a bookmark to write over, "Overwrite an existing bookmark?") and LOAD
  BOOKMARK from TRIP or OPTIONS (0x100029c0 / 0x10002a40: DATABASE 12, "(No Games available)"), and loading one
  (0x10002d80: back to the field salvage screen, the notice, or on to mission 17, with 0x1008e9f4's "no first-mission
  questions"). savegame.dir is the original's format; each bookmark's save%3.3d.cmp is the port's own (the car as a
  .VCF and the part list with where each part is - bookmark.h says exactly what differs from the original's car-record
  image). "trip4.spc" is written to and read from the save folder in the same format.
- **Where files go**: the game folder when the port can write there, else a per-user folder (%APPDATA%\I76Port,
  ~/Library/Application Support/I76Port, $XDG_DATA_HOME/i76port or ~/.local/share/i76port); `I76_SAVE_DIR` overrides.
- **OPTIONS** (0x1000cc40, DATABASE 6, the three item tables), **Play Options** (0x10021860: the six flag boxes, the
  "You have chosen an option ..." question for 0x1c, Done / Cancel), the exit question ("Are you gonna leave me,
  Sweetheart ?", 0x100334b0), Exit Trip. Graphic Detail, Audio, Controls, Modem and Credits print a line.
- **I76PLYR.DEF** read and written (0x10039e20 / 0x10039f30; the original's 0x58 bytes): salvage management (flag 2)
  drives the shell, arcade physics (flag 1) the player's car (0x10000), the detail byte +8 the 3D dashboard at the
  mission's start; `i76` writes the dashboard back after a mission (I76.EXE 0x44d7b0).
- **Melee set-up** (0x10013040, DATABASE 24 / 25): the map list or the scenario list with their arrows, the A.I.
  drivers' - / + (up to 7 opponents, each a random name of the 53 and a random I76CAR.DEF car, 0x100160f0's way), the
  car panel (make / model, variant, weapons, engine / suspension / brakes), ENTER AREA hands the cars to melee.c
  (`shell_melee_cars`), CANCEL. After an instant melee the **STANDINGS** (0xc025, DATABASE 28) list NSCR.DAT, written
  as I76.EXE's 0x463670 does through `shell_melee_result`.
- **Melee score** (`melee.c`): kills and score kept as 0x4072e0 does (score + 1000 x the victim's mass / the player's
  car's), counted when the killing damage names the player's car (hook in `wreck.c`); `melee_score_text` is 0x463350's
  line; `i76` prints it on SCORE_TOGGLE, `i76sim` at the end.
- Tools: `shell_char` and SHELL_KEY_BACK (typed names; `i76` turns on SDL text input in the shell), `shell_script`'s
  "t:text" ('~' = space) and "k:back"; i76sim prints the new screens' names.
- Verified: `i76shot -shell` pictures of every new screen; a save -> quit -> load -> continue chain (i76sim: T01 won,
  a part moved to field salvage, bookmarked, the program ended; a new run loads it and plays T02 with that car);
  trip4.spc found on disk by a fresh run; the three save-folder choices; melee kills and score (m02, vgoon1 against
  vcvan1: 2 kills, 2,166); T01's objective 1 at 167 s; `make check` 12 x "interpreter errors: 0"; ASan / UBSan clean.

### Hand guns, specials, the radar camera (handgun)

- `src/handgun.c`: the driver's hand guns (I76.EXE 0x433e40): two weapons on the player's car at the VDF's class
  0x2b / 0x2c places (groups 6 and 5), ".45 Handgun" with every value from 0x433e40's code (kind 18, 120 a second,
  3 shots a second, damage 1 of type 2, spread 0.2, h45ch.wav, the ground / car / building hit effects). While an arm
  is out of the window (a glance) weapon_fire fires that hand's gun instead of the selected groups (0x4577c0), each
  shot plays the arm's shot frames (0x433b70 -> `hands.c`). Verified in `i76sim t01 -view cockpit -keys`: 16 shots
  in 5 s from the right hand (0.33 s apart), the arm's row-1 frames, hits on bfsince1 near Seagraves.
- `src/special.c`: the specials (0x4821e0): the car's SPEC chunks become add-ons (0x42d410 / 0x42d8f0); special1 - 3
  run the radar jammer (0x421f30: 5 uses, 8 s, the player's own radar jammed, radar missiles aimed at the car lose it:
  0x421e30), the nitrous oxide (0x475d50: 3 uses, 15 s of five times the engine's force) and the X-Aust brake
  (0x4821e0: braking doubled from then on). Wired through `input.c` in `i76` and `i76sim -keys`.
- `src/radarcam.c`: the radar camera (0x4210b0): with a target held, radar_camera_toggle and a turret gun, the radar
  shows the world through the turret gun (field of view 2.35619 zoomed 8, far 500) in the radar's greens under
  zradmask.map.
- `i76sim -keys` prints the arms' records, the specials and the radar camera as they change.

### Scenarios (scen)

Scenarios S01, S02, S03, S04 and S07 won headless with i76sim's test drivers (`sh scripts/scenarios.sh <gamedir>`); S05
and S06 not (below). Each scenario's script was read (`i76tool <dir> fsm s0n`, turned into a readable listing with a
throwaway decompiler, not committed) for what the player must do; one game change, traced to I76.EXE, the rest harness.

- **The script's entity table grows** (new `src/stab.c` / `stab.h`; DECOMP "The script's entity table"): nearestBlg
  (0x40b190), nearestEnemy (0x409590) and whoShot / whoAttacked / whoRammed (0x40a770 / 0x40a870 / 0x40a670) add an
  object the mission's table lacks as its next row and give the variable that row's number (0x40b248 .. 0x40b2b6 - the
  variable is written in the add path too: `[esp + 0x54]` there is read before the stack is put back, so it is the
  variable's argument). They left the variable as it was, so in S03 and S04 the wrecking cars' `attack(self, nearest
  building)` attacked whatever the local held (row 0, the player) and the oil wells stood; whoShot & co. were counted
  as not implemented. Rows past the mission's own count in `g->nscript` (game.h); every bound check of a script entity
  number (game.c, sact.c, ai_combat.c, combat.c, missions.c) uses it.
- **i76sim** (harness only): `-aimspeed v` (the -aim / -aimat gunner closes in at up to v, firing on the way),
  `-aimsafe d` (-aimclear, and no fire while a structure stands within d behind the mark - the oil wells, the post
  office), `-aimclose mask d` (weapons fired only within d), `-anykey t` (a key at t s: the script's isKeypress, to
  skip an intro), `-aimat "a,b;c,d"` (groups in turn: the trailers, then the creepers), and `-combat` now also traces
  proj.c (explosions, the flame stream).
- **Won** at 30 frames a second (`scripts/scenarios.sh`; "mission over: success"):
  - S01 15 min 56.2 s: the keys round the long way (roads 36, 34, 25, 26, 24, 4) and over the bridge at (960, 49530)
    into the trailer park (it stands inside a ditch), the gunner at the ten trailers (objective 1 at 11 min 21.5 s),
    then at the creepers (objective 2 at 15 min 41.2 s). The runner ("hate") never gets away: his race route has no
    link across the same bridge and he drives into the ditch (KNOWN_ISSUES, route links).
  - S02 11 min 29.3 s: the race on the keys along roads 9, 11 and 8 (won at 4 min 2.8 s; Taurus is stuck in the hills
    in rows 17 / 18 and the script brings him to the burger joint), then the gunner, holding fire while a building is
    in the line (it had put 4,239 of the MondoBurger's hit points into it before).
  - S03 13 min 50.8 s: roads 20, 21, 22 and 26 to the northern jump at (615, 51100) - lined up on the ramp's middle
    line, z 51100: aaramp5's origin is its corner and its side rails (class 2 boxes, 4.8 either side of the middle)
    stop a car 5 off it - at 38 units a second, then roads 29 and 8 (objective 1 at 1 min 47 s), then the gunner at the
    nearest of the five, holding fire while a building stands within 40 behind the mark (it had shot 4 oil wells).
  - S04 13 min 16.8 s: a key skips the intro (its goto drives the car off the bridge at (3635, 50610) into the canyon:
    route links again), the keys over the bridge and on into Seminole, the gunner at the nearest of the wrecking crew
    (the fifth kill at 13 min 3.8 s; the post office falls 4 s later).
  - S07 3 min 26.6 s: road 15 to the convoy, the gunner runs the munitions truck down at up to 60 units a second
    (destroyed at 1 min 28.5 s), then the escorts one by one with the 50cal held, the oil slick and the gas launcher
    (it faces backwards) behind. The helicopter escort (s06vu01) still drives as a car and is destroyed at 49.8 s -
    this run will change with the helicopters rebuilt.
- **Not won:**
  - S05: the bus (goto along `school1`) drives off the side of the bridge at (3930, 50520) at 4 min 48 s and falls -
    its route has no link across the bridge (0x4100a0, held back, KNOWN_ISSUES). With the held-back route work
    (work/routes2's route.c) applied to a scratch copy the bus drives onto the deck instead (3932, 50501 at 194 s -
    in that run too early: enemy3 had blown the bridge at 191 s). Without the links nothing the player does gets the
    bus across. What the script asks: the ambushers kept off the bus (ambush1 empties its rear
    armour in 20 s from 48 s), the jump at (3080 -> 3205, 49920) taken before the bus or the player comes within 60
    of the bridge (path `nobridge`: else enemy3 blows the bridge), enemy3 - 6 and Plato dead, the player within 40 of
    the bus at the school.
  - S06: the keys reach the state line (roads 4, 36, the dirt roads of `pMaze`, the fenced chicane at (4335 - 4390,
    44105 - 44165) - in at z 44132, round the middle fence at z 44150, out at z 44130 - roads 5 and 41) at 5 min 6 s,
    but the border at x 3035 - 3040 is fenced shut (afence4 pieces, 1000 hit points, 1.3 high, and afence5 with a
    class-7 gate no script triggers) with a police roadblock behind it. The gunner 100 east of the fence puts 2 shots
    into it; the police's fire takes one piece down (5 min 46.3 s) and kills the player (5 min 48.6 s). How the
    original's player is meant to cross was not found (a grain hopper, bcrhopr1, "Grain hopper", stands beside the
    road at (3085, 44045): its destroyed model is a tipped bin; shots never reach it in the port - below). The
    helicopters are another agent's.
- **Found, not changed** (the report has the details):
  - shots (combat.c 0x46a9b0 and its flame / line-of-fire twins) are tested against structures of classes 2, 7 and 10
    only; the original's lists hold every object 0x46b480 gives a kind (classes 3, 4, 11, 12 too: trees, signs,
    ramps, bridges), with faces (0x479070) for kind 0x3000 parts and the sphere for 0x4000 / 0x5000;
  - isKeypress (0x480720) is set by one key's code (0x20 through 0x4806a0's table) and stays set until 0x480870 /
    0x480250 clear it; the port takes any key, for one tick;
  - the guns on roof hardpoints sit above the box tops of most cars (the Piranha's 50cal muzzle 1.53 over the
    car's origin, s03cg01's box 0.26 - 1.31; 0x47a810 / 0x494720 read again, as dyn.c has them), so on level ground
    level shots fly over a car of the same height - true to the reading, and why the gunner's hits come on slopes.
- Unchanged: T01's objective 1 at 166.20 / 167.00 / 169.32 s at 20 / 30 / 60 fps; `scripts/missions_t02_t05.sh` and
  `missions_t06_t08.sh` win all seven at the same times as 0.12.0; `make check` twelve "interpreter errors: 0".

### T10 and T11 won (missions4)

T10 and T11 won headless with `i76sim`'s test drivers; T09, T12 and T13 read and tried, not won
(`scripts/missions_t09_t13.sh <gamedir> [t09|t10|t11|t12|t13]`). The game is not changed; `tools/i76sim.c` is.

- **Won** at 30 frames a second (times of "mission over: success"):
  - T10 8 min 06.7 s: road 2 west to the roadblock (objective 1, within 50 of a policeman, 47.6 s), road 5 north to
    the script's "road" point (4235, 48490): the fence opens and Taurus leaves for Tatum (objective 2, 112.0 s);
    then the original's follow driver on Taurus with its attack driver on any policeman within 80, and from 420 s
    the scripted gunner on the policemen left. Objective 3 wants Taurus in Tatum and no enemy within 1000 of him
    or the player. The same command with the gunner from 440 / 460 / 480 / 500 / 520 s wins too (598, 1108, 1255,
    677, 555 s).
  - T11 11 min 35.0 s: road 2 onto the first bridge to the island in the river, down the island's ridge road (road
    11: the "crash" point that blows the bridges is never reached), the riverbed roads past the guns, up road 17 and
    across the bridge "ramp" to the west bank (objective 1, 488.4 s), road 18 and road 13 to Taurus on road 0
    (objective 2, 687.0 s). The four helicopters drive as cars and turn over on their own (their flight is not
    rebuilt); with the flight in, this run will change.
- **Not won** (what stops them; KNOWN_ISSUES.md):
  - T09: Calisto must be disabled (0x40af00 hpLesser 32: any damaged component, 0x40aae0) and not killed, within
    450. Followed along his track (-pursue), his rear 7.62 mm (gmheavy, 20 rounds a second on a rear hardpoint of
    vdlight.vdf) out-shoots the Piranha's guns at his 4000 rear armour; once a component is gone a computer car dies
    to the next blow at 2.5 x damage against roll x share (0x42bf90), so the one run that broke his wheel (73 s)
    killed him a second later. The gas launcher (gfmedium: 30 a shot, 20 a second, flame damage type 4 past the
    armour) would do it, but its stream stays two points long at 20 frames a second and more (shots on every other
    frame, 0x46d300 takes two segments off a frame without one); at 15 - 19 it grows, but no run brought it to
    Calisto.
  - T12: objective 2 is "Take out the helicopter", which flies off on setHeliHeight 45 and fails the mission 30 s
    later - it needs the helicopters' flight (being rebuilt separately). Before that, the car to be tailed
    ("speedy", vfcoupe3: 727 kg with its engine, brakes and suspension - 0x4856b0 / 0x487e50 add nothing else -
    and 194 kW) takes only 0.078 of the throttle without wheelspin from a standstill (0x474eb0 -> 0x474bf0, as the
    port has them), so the four-frame "no traction" test (0x4189c0) pushes behaviour 18 within 0.13 s each time it
    stops; at 30 frames a second it never gets above 1.1 m/s in four frames, backs and turns until it rolls over
    (17.8 s). At 15, 20, 24 and 25 frames a second it gets away and drives its paths.
  - T13: the ten raiders (objective 1 at seven deaths, objective 3 at ten; the two "kamikaze" cars blow up at the
    "nukeme" point - destroy on the truck stop takes 100 a call, so it stands - and ENEMY7 goes for the truck stop
    once its health is under 50). The best staged run kills six (ENEMY10, ENEMY1, ENEMY4 - 6) and is then out of
    armour or ammunition; the fights are sensitive to every parameter.
- **i76sim** (harness only): `-stage "cond[@delay]; action; ..."` (repeatable: conditions "at t", "obj n", "dead
  names", "near x z r"; actions "via", "aimat", "aim", "aimfire", "aimrange", "aimground", "aimclear", "aimlead",
  "holdfire", "pursue", "attack names" (the original's attack driver at the nearest live one), "keepout", "keys",
  "auto"); `-pursue name[,name...] speed gap` (the keys follow the target's track and match its speed);
  `-holdfire h` (hold fire once the target's health, 0x40aae0, is under h); `-aimrange r`; `-aimground` (no fire
  while the ground is in the way); `-aimlead v` (the gunner leads its mark); `-keepout x z r` (brake short of a
  mission's exit zones); `-watchfine` (the -watch line every frame with height, heading, pitch and roll); `-combat`
  now also traces the projectiles (flames' burns, explosions, shots fired).
- ASSUMPTIONS.md: the "far cars" rows said the original skips the grip searches and the fine dynamics for cars "more
  than 25 from the camera"; 0x4042c0(car, 25) compares with 25 + the camera record's +0x18, which 0x43ca60 sets to
  600 x zoom x sqrt(1 + c^2) (some 850 units at zoom 1) - corrected (the port still runs them for every car).
- Unchanged: T01's objective 1 at 167.00 s (30 fps); `scripts/missions_t02_t05.sh` and `scripts/missions_t06_t08.sh`
  win at the same times as 0.12.0 (712.97, 1220.67, 659.07, 1231.47; 828.00, 1012.00, 1431.27 s); `make check`
  twelve "interpreter errors: 0".

### T14 - T17 and A01 won; shots meet every structure class (missions5)

T14, T15, T16, T17 and A01 (training) won headless with `i76sim`'s test drivers (`sh scripts/missions_t14_t17.sh
<gamedir> [t14|t15|t16|t17|a01]`). Two game bugs traced to the original's code fixed; the rest is the harness. No
mission-specific code in the game.

- **Shots meet every fixed object in the collision lists** (`combat.c`, `col.c`): 0x46a9b0 walks the same lists as
  the collisions (0x46b480 puts classes 2, 7, 10 / 3, 11, 12 / 4 on them), but `projectile_hits` and `combat_sweep`
  (the flame) only tried classes 2, 7 and 10 - water towers, ramps, bridges, trees and signs were not hit. Each part
  is now tested by its collision kind as 0x4768c0 does (new `col_shot_part`, from 0x476610 -> 0x476870 with no
  extra radius and faces on): the path against the sphere round the part's centre (radius x 0.75 for kind 0x5000,
  0x46a1d0), then kinds 0x4000 / 0x5000 hit at the nearest approach, kind 0x3000 by the first face the point goes
  in through (0x479070, col.c's `through_mesh`), the rest by the part's box as before. T16's water tower can be shot
  down.
- **A destroyed structure's drivable surfaces are rebuilt** (`ground.c` `ground_rebuild`, hook in `wreck.c`
  `wreck_part_rebuild`): 0x46b280, which runs after a part's state changes (0x430900 ...), frees the object's
  surface list (0x4775c0) and builds it again from the new models (0x4774e0); the port kept the intact models'
  faces. T16's water tower now falls into a ramp (aw1abas1: 1.5 above the ground in front of the fort's wall).
- **i76sim** (harness only): `-viapass r` (a missed `-via` point counts once the car is past it, within r - no
  circling back at sharp bends), `-viadamp d` (the `-via` driver steers on the heading error less d x the yaw rate:
  the bang-bang keys kept a slide going - T15's car fishtailed at 30 mph from its first sharp bend on), `-aimat`
  marks "#x:z" (the structure standing nearest (x, z)), `-thenvia 0@delay` (once every `-aimat` mark is dead).
- **Won** at 30 frames a second (times of "mission over: success"; all five also win at 20 fps; at 60 fps T14 is
  lost):
  - T14 5 min 42.8 s: the gunner at the police round the truckstop with `-aimclear` (without it the gunner shot
    through the truckstop at the cops behind it, and the script destroys Taurus when the truckstop falls with him
    within 100); Taurus drives the van to the county line.
  - T15 5 min 42.5 s: the maze on the roads (25, 24, 12, 8, 9, 3), the canyon jump off the ramp aaramp3 at full
    speed to road 2, roads 1, 6, 7, the two bridges and road 4 to the overlook, where the script's goto takes over.
  - T16 2 min 28.5 s: road 0 down from the mesa and round at 45 units a second (the opening goto leaves the car
    coasting at 60 towards the mesa's edge: the harness takes the keys at 7 s), the gunner at the two tanks and the
    water tower, then a run at the fallen tower from the south-south-west, clear of the tanks' wrecks: airborne over
    the wall within 20 of `jump1` (`successAll`). Lines with 0.18 - 0.24 units of x per unit of z and 40 - 55 units a
    second all win.
  - T17 8 min 53.4 s: the gunner at Malocchio and his three, staying within the chicken path's 1000.
  - A01 10 min 7.0 s: once Jade's tape has started, the gunner at the drones; the script waits for a kill and then
    the tape's 320 s.
- The helicopters were left alone (another piece of work): T16's helicopter (enemy6) is not needed for the win.
- Unchanged: T01's objective 1 at 167.00 s (30 fps), the T01 win (README command) at 12 min 13.2 s; `missions_t02_t05`
  at 11 min 53.0 s, 20 min 20.7 s, 10 min 59.1 s, 20 min 31.5 s; `missions_t06_t08` at 17 min 5.0 s (was 13 min
  48.0 s with the 0.12.0 game; the fight with the creepers goes differently with the shots' new tests - how, not
  followed), 16 min 52.0 s, 23 min 51.3 s.

## 0.12.0 - salvage between missions, melee, depth buckets, the flame stream, T06 - T08

Five pieces of work done side by side and merged (below). Still a very early work in progress (README).

- The T.R.I.P. between missions: field salvage and the build and repair form (I76SHELL.DLL), and the shell's car
  handed to the game (NEW TRIP plays in the Piranha the original gives you, not the mission file's car).
- Single-player melee: INSTANT MELEE and `i76 <gamedir> m05` put you and computer opponents at the map's spawn
  points, with waves and regen points.
- The picture is painted through the original's depth buckets (roads, decals, smoke, headlight patches as the
  original orders them) at its default terrain detail; the flame stream is drawn; car bodies take their paint
  ("V1 BO DY"); the driver's arm reaches out of the window when glancing.
- Every script action the missions use has a case now (gates, artillery, structure destroy, cameras, ...): T01 - T08
  win headless with the test drivers (`scripts/missions_t02_t05.sh`, `scripts/missions_t06_t08.sh`).
- Still held back: the drivers' route links (see 0.11.0) - a second pass fixed two discrepancies but the T01 /
  T02 / T03 / T05 test runs still fail with it; at 30 ticks a second a car pinned from behind keeps re-entering
  backing out (row 18), which the original's per-frame logic does too.

### The original's depth buckets (buckets)

- `src/bucket.c`: I76.EXE's depth buckets (0x48db50, 0x48d0c0, 0x48d2a0, 0x48d670, 0x48d820): 4096 one-unit buckets
  from -300, the records' types and keys, the roads' ranges that move what stands over a road to the road's bucket,
  the order within a bucket, painted far to near. `scene_draw` now fills them - the terrain by each polygon's deepest
  corner, the roads by their nearest, the objects by their sphere's nearest depth (structures, then vehicles), the
  headlight masks by their car's key (the cockpit car's own mask too, at -5), the effects, the flying pieces and the
  smoke from fx.c - draws the sky, band and sun, then paints the buckets over them.
- What the ground holds is painted over by whatever comes later, as the original's buckets do without a depth buffer:
  roads no longer fight the terrain, flat structures at ground level (T01's filling-station lot `fs_1lt_1`, rubble)
  show, the masks and the smoke are painted in their buckets' places. Gone: the roads' and the rubble's depth bias
  (`swr_decal`), the masks drawn before the models, the translucent faces kept to the end of the frame.
- The terrain's detail constant is 40, the original's default on any machine of 166 MHz or more (0x44e260's preset 3;
  docs/DECOMP.md "Depth buckets"): finer terrain, most of all under the high cameras.
- `scene_draw_smoke` (fx.c's smoke goes through it).

### The flame stream, body paint, the driver's arms (flame)

- The flame stream's picture (`src/flame.c`, 0x46ce90 and 0x46d3d0's second half): per point a triangle in the gun's
  frame (0x4dca38, flat 0x4dca60 once the stream has met something) grown 0.115 a point and stopped at the first
  meeting, three textured quads a segment and an end cap, the xfl1 / xfm1 / xfh1 frames by the segment's place
  (start, middle, far end) stepping once a laying. Hooks: proj.c's point loop, fx.c's overlay.
- Car paint: "V1 BO DY" faces show the VTF's 13th .MAP (0x487060 -> 0x487490 -> 0x487360; defs.c `vtf_resolve`),
  and a ".map" texture name loads the .VQM of that name (0x47dfc0; `tex_load`) - the VTFs' .MAP names were not
  loading at all before, so debris pieces' paint (debris.c) now loads too. Visible on e.g. the blue Marx (vmxmarx2):
  its roof and cab strip were red.
- The driver's arms in the cockpit (`src/hands.c`: 0x433810, 0x433d10, 0x433a80, 0x433af0, 0x433cb0, 0x4339d0 and
  0x4825c0's calls): glancing right (left) past 1.0123 (-0.925) rad the right (left) arm comes out of the window
  with the hand gun, 0.1 s a frame of zhr45101 / zhl45101.tmt, and goes back in after.
- Verified: PNG frames before / after (i76shot -vcf on vdstag1 - 3, vmxmarx2, vjsovrn2 / 3, vppirna2, vccameo2,
  vgoon2, norstag, normarx ...; i76sim t01 with a flamethrower at 15 fps; cockpit glances); T01 objective 1 at 167 s.

### Between T.R.I.P. missions: salvage, the repair form, the car handed over (shell2)

The shell after the main menu: the forms between T.R.I.P. missions and the car handed to the game (I76SHELL.DLL,
docs/DECOMP.md "The shell between T.R.I.P. missions").

- **The car the shell hands over is played.** NEW TRIP loads vppt01.vcf (TRAINING vppa01.vcf) and writes it as
  addon\vehscn.vcf (0x1001d6a0), kept in memory by the new `i76fs_put`; `game_new_car` (new, beside `game_new`) loads
  every vehicle with the player's flag from it as I76.EXE's 0x485030 does with 0x58dcd0. `i76`, `i76sim` use it. T01
  from the menu is now driven in the Stock (Orange) Piranha: 261ci 6 cyl, oil slick, two 30cal MGs, a FireRite rocket,
  Structo bumper. A mission named on the command line keeps its own car (0x58dcd0 starts as "vppirna1", which every
  retail mission's player object is).
- **After a won T.R.I.P. mission** (ShellMain 0x10026780.., 0x10020d30): the field salvage screen 0xc017 (0x10034eb0,
  0x100352c0) - the car's parts in the CAR / VAN INVENTORY lists with (C), in the original's handwriting font
  (DATABASE 69), parts moved to and from FIELD SALVAGE with a click, the lists' scroll arrows; ACCEPT SALVAGE, with
  "Leave without taking salvage?" after mission 1 and the save-bookmark reminder after mission 2; then the build and
  repair form 0xc00f (DATABASE 1, its PARTS and SPCL. boxes and the vehicle's name; DONE, with "Groove, anything still
  in 'Field Salvage' gotta be left behind..." after mission 1, and FIELD SALVAGE) launches the next mission. Before
  mission 13 the notice 0xc015 ("YOU ARE UNCONCIOUS", NEXT MISSION). After mission 3 the car is kept as trip4.spc
  does and brought back after mission 4. The port's arrows / Enter go round each screen's buttons and dialogs.
- Not rebuilt (ASSUMPTIONS.md): choosing and repairing parts on the form, the weapons and armour boxes, the van
  (user.rpr), damage carried over (vehscn.vsf - the game does not write it), bookmarks, options, the car choice
  before mission 17, the ending. Weapons and specials moved off on the salvage screen leave the car handed over;
  DONE refuses a car without an engine, suspension, brakes or four wheels with the original's notes (0x10007d70).
- `i76sim ... shell ... -shell "a|b|c"`: each part after a mission runs on the shell, and a mission it launches is
  played too (same options, the shell's car). `shell_script` has "o:n" (a mission ended with outcome n) so `i76shot
  -shell` can show the forms: `i76shot <dir> -shell out "c:217,311 c:185,351 o:1 p c:400,459 c:393,258 p"`.
- Verified: `i76sim <dir> shell 700 -fps 20 -chase taurus -release 168 200 -aim 4215 38691 60 -fire "185-195:4"
  -shell "c:217,311 c:185,351|c:400,459 c:393,258 c:399,459 c:393,258|"` wins T01 at 672.95 s with the shell's car,
  goes through salvage and the form and plays T02 with the same car (T02 is lost at 184.65 s - "You gotta line-up to
  race": no test driver for it here). The same command at 30 fps loses T01 (the following car turns over at 348 s).

### Single-player melee (melee)

- **Single-player melee** (`src/melee.c`, new; DECOMP "Single-player melee"): a melee map (`i76 <game> m05`, or the
  main menu's MELEE -> AUTO MELEE -> INSTANT MELEE) plays the original's instant melee. The map's "spawn" and "regen"
  objects become the two tables 0x4626f0 keeps; the player's car and each opponent are made at a spawn point picked as
  0x462820 does (random start, the first not within a car's radius + 20) as 0x462b90 makes them (team 1 / 2, flag
  0x10); every computer driver gets setSkill(3, 3) and aggression 2 (0x408f70), the player's car room for 8 attackers
  (0x40b780); every frame, where the script would run, 0x408e20 sends every live car at the player (attack) and ends
  the game 5 s after the player's car dies. A wreck is taken away when its 10 s are spent (0x42b830); when the last
  opponent is gone the same cars come again at new spawn points, a skill level better, with one attacker more allowed
  on the player (0x4073a0). Back on a regen point 30 s after the car was made (0x462dd0's timer), the player's car is
  made new at a spawn point. The set-up's defaults (0x10012d90, 0x100160f0): the first car of I76CAR.DEF (valepre1),
  one opponent of a random I76CAR.DEF car, variant 1.
- **Shell**: INSTANT MELEE and SCENARIO start a game (mode 3 / 4) with the melee set-up's first values - The Crater /
  Oil Well Well (s03) - instead of printing a line; the set-up screen itself (0x10013040) is not rebuilt.
- **Notepad** (`game.c`, 0x41e5e0 / 0x453a70 re-read): "(hidden)" and "(failure)" are matched in any case (0x496140 is
  strnicmp), white space after "(hidden)" is dropped, blank lines are passed over rather than ending the list, and
  there are at most 6 objective lines ("(failure)" among them) and 16 failure texts. Fixes S01 (its "(Failure)" made
  the failure texts objectives 5 - 8, so failAllObj had no texts) and S05 (its "(Hidden)" objective 2 was shown from
  the start); M12 now shows its three lines (a blank line ended it at one).
- For it: `combat_vehicle_reset`, `wreck_vehicle_reset`, `debris_vehicle_reset`, `fx_car_reset`, `vsnd_car_reset`
  (a car made again in its entity slot), `scene_remove`, `game_car_setup`; `i76sim -melee "player opponent ..."`,
  `-place t x z`, and `-chase` / `-attack` / `-lookat` take a car's definition name (melee maps have no script
  entities); `i76sim` prints the melee's wave, opponents left, regenerations and every car's armour at the end.

### The last script actions; T06 - T08 won (missions3)

The script actions that were still unimplemented, rebuilt from the action switch 0x40d0d0 (new `src/sact.c` /
`sact.h`, docs/DECOMP.md "Missions pass 3"); T06, T07 and T08 won headless (`scripts/missions_t06_t08.sh <gamedir>`).

- **Gates** (triggerGate, case 63 -> 0x40b600 -> 0x433130; class 7: 0x4330e0, 0x432b90, 0x432c70): a class-7 part
  keeps its SDF record's offset (+104) and time (+116); triggered, it slides to the far end a fraction (frame time /
  time) of the way each frame, stops within 0.2 and swaps its ends, so the next trigger takes it back. The scene
  model moves (and with it the collisions, the shots' and the drivers' looks ahead, which all read the scene's
  parts). A class-7 object (T12's bcaikgat) moves whole. T07's gate1 now opens at the start, closes behind the
  player and opens again with the roadblock's gate after six kills.
- **destroy on structures** (case 50 -> 0x40b110 -> 0x430750): a collision of the object's own hit points (400,
  0x4306a0) + 1 through 0x430900, which quarters it for class 2 - a building loses 100 a call and stands (T06's gas
  station at the start); classes 3, 11, 12 go with all their parts (`combat_object_destroyed`); then the SDFC's
  explosion and sound at the part flagged 0x1000000 (not for class 3). Class 4 (signs, 0x434950): only the
  explosion (not followed).
- **The class-8 guns fire** (0x428e80; setArtillery / setArtilleryRate, cases 93 / 94, set its +0x4c / +0x50): every
  live one whose artillery is on asks its first weapon's aim test at the player's car (0x413b10 with both skills 1:
  `aic_aim_skilled` in ai_combat.c) every frame at rate 1, else one frame in 2 x rate - 2, and pulls the trigger.
  S06's pillboxes now shoot (`-drive 0:1:0`, 200 s: 485 shots against 147); T11 / T12 / T15 have theirs.
- **setHeliHeight** (case 68 -> 0x40b340 -> 0x4328f0): kept, class 9 only, and a positive height clears vehicle
  flag 0x80. The helicopters' flight (0x4314a0 / 0x431de0) is not rebuilt.
- **control / controlAll / driveControl / controlDone** (cases 71 - 74, 0x41aaa0 / 0x41a900 / 0x41ab50 / 0x41abf0):
  the driver record's ring of 100 control settings, one taken a frame into steer, throttle, handbrake and direction;
  a car driven so this frame ignores the keys (the player's, 0x409bc0 / 0x505494) or is stepped without an order
  (the port's). Compiles and is called by T12's script, but no run has reached it yet.
- **nearestBlg** (case 24 -> 0x40b190), **playMovie** (case 51: the movie named in the log, `sact_movie`),
  **camPosDir / camTransDir** (0x453440: the path's straight segments, the camera easing 0.3 a frame after the
  curve, held 0.5 over the ground; the angles as camObjDir's - ASSUMPTIONS.md) and **camF12** (0x4537a0: beyond the
  first object on the line from the second, the height above; the tilt for a climbing line not rebuilt). i76sim
  lists no unimplemented action in any t / s / a / m mission over 200 s, and a static pass over all 40 scripts
  finds every action name they use handled.
- Hooks: `game.c` (sact_new / sact_free / sact_tick / sact_action / sact_camera; the keys and the computer cars'
  steps ask `sact_driven`), `game.h` (`sact`), `combat.c` / `.h` (`combat_object_destroyed`,
  `combat_structure_sound`), `ai_combat.c` / `.h` (`aic_aim_skilled`), the Makefile's GAME list.
- **i76sim** (harness only): `-thenvia n@delay "points"` (a new -via list once objective n is done and the delay
  is over), `-aimclear` (the -aim / -aimat gunner holds fire, and closes in, while `combat_blocked` finds a
  structure between it and its mark - T08's gunner had put 85 of the warehouse's hits in it).
- **Won** at 30 frames a second (`scripts/missions_t06_t08.sh`; times of "mission over: success"):
  - T06 13 min 48.0 s: from the leap north on road 15 and over the jumps (roads 14 / 6, 5 / 0 / 7 / 13 / 2, 12 /
    11 - on the accelerate key from well before each lip: 37 units a second at the first lip lands short, 41
    clears it) to the pumps (objectives revealed at 4 min 38.5 s), then the gunner at the six creepers. The same
    command wins with the 0.11.0 game: the win is the harness's.
  - T07 16 min 52.0 s: west through gate1 (open since the start) to the roadblock, the gunner at the police
    (objective 2, six dead, at 14 min 59.6 s: the script opens gateblock), then road 5 west to navblock. With the
    0.11.0 game the car stops at gate1 (x 1458).
  - T08 23 min 51.3 s: roads 13 and 8 to the warehouse, then the original's attack driver (`-attack`) at the
    creepers from 124 s; objective 1 at 9 min 21.8 s, objective 2 (the sixth kill) at 23 min 41.0 s. The gunner on the keys
    (-aimat) did not win: it dies or the warehouse falls; the attack driver's run is the one that wins (also with
    the 0.11.0 game), and it is sensitive - from 126 s or 130 s the warehouse falls.
- Unchanged: T01's objective 1 at 166.20 / 167.00 / 169.32 s at 20 / 30 / 60 fps; `scripts/missions_t02_t05.sh`
  wins all four at the same times as 0.11.0 (11 min 53.0 s, 20 min 20.7 s, 10 min 59.1 s, 20 min 31.5 s).

## 0.11.0 - the main menu, every camera, targeting, damage skins, tyres, horns and music

Six pieces of work done side by side and merged (below). Still a very early work in progress (README).

- `i76` without a mission opens the original's main menu (from I76SHELL.DLL and DATABASE.MW2): TRIP -> NEW TRIP
  plays the T.R.I.P. from T01, a won mission goes on to the next, TRAINING plays A01, Esc in a mission returns to it.
- Every camera view, the glances, binoculars, the rear-view mirror and the death camera; the radar's target keys
  (the player's turrets now aim in play) and the weapons panel following the groups; damage skins, wheels and debris
  thrown off wrecks, muzzle flashes; tyre sounds, horns, the starter, hit sounds and the CD music from a rip.
- T01 - T05 win headless with `i76sim`'s test drivers (`scripts/missions_t02_t05.sh`); T01's first objective is
  unchanged at 166 - 170 s at 20 - 60 fps.
- Held back: the drivers' route links across bridges and the closed-road walk (rebuilt from 0x4100a0 / 0x4110f0 -
  T04's racers no longer drive extra laps, T05's drivers cross the bridge) - with them the test harness's own
  following car gets stuck backing out at T01's bend at 30 frames a second, and the T02 - T05 test runs no longer win.
  That is next.

### Tyres, horns, the starter, hit sounds and the CD music (audio)

- **Tyre sounds** (`src/vsnd.c`, 0x475ee0 with its table 0x4a66e8): the player's car skids, squeals in turns and
  crunches over dirt, sand and gravel by surface type, as shared loops; the damaged brakes' grind ("fdmg1.wav").
  (DECOMP's old note pointing at 0x46e980 for these was wrong: that is the dust trails' frames.)
- **Horns** (0x476380 / 0x476440 / 0x476420 / 0x476480): by vehicle kind (VDFC +24, now read into `vdf_def.kind`);
  the honk_horn key (G), the computer drivers' horn (ai.c already asked for it), the horn stuck on when a driver is
  killed (off after 10 s but for the player's car). The engine loop now uses the kind too (tank, Moth truck,
  helicopters: 0x476310).
- **The starter** (0x42b830, 0x42d5a0, 0x476510 / 0x4764b0 / 0x476580): the start_engine key (S) turns the engine off
  and starts it again with the ignition sample for the engine's type and health and its time (0.4 - 6 s); the
  script's startCar goes through it.
- **Hit sounds** (0x45c950 -> 0x468640): a projectile's hit plays its ORDF sound with its effect, loud and fixed where
  it happened (`sfx_play_at`); a car blown up plays "vexplode.wav" (0x42c580).
- **Music** (`src/music.c`; 0x4782b0 - 0x478a90, 0x4686c0, 0x468830): the original's CD-audio logic over a folder of
  WAV tracks (`music/Track02.wav` ...; FOLDER_SETUP.md): the mission's WRLD track playing on to the end of track 14,
  then track 2 onward again after the original's once-a-minute check; the default music level's volume. Mixed by
  `snd.c`. WAV only (no FLAC / MP3 decoder without third-party code). `I76_MUSIC_LEVEL` sets the level.
- `game_input` has `horn` and `start_engine` (input.c fills them; i76sim's `-keys` passes them).

### The radar's target keys and the weapons panel (radar)

- The player's radar as the game logic sees it (new `src/radar.c` / `radar.h`, docs/DECOMP.md "The radar's target"):
  0x4202d0's contacts (every live car within 600, kept nearest first, fading; the target marked 0xff; a target that
  drops out cleared) and 0x45d4d0 / 0x46b050's frontal pick, run from `game_tick` before the weapons; the radar keys
  of 0x481d00 - `target_nearest_enemy` (0x4218a0 with 0x409420 / 0x409590 / 0x4290c0), `next_target` (0x421540),
  `prev_target` (0x421640, which as read does not step back), `frontal_target` (0x421760), `reset_target`
  (0x421840), `radar_range_toggle` / `_reset` (0x4213d0, 0x421400), `radar_camera_toggle` (0x421430), with the
  five-second key timer (0x482e50 / 0x482e80 / 0x482e40). The target goes to proj.c, so the player's turrets
  (turret.c) and radar missiles now aim at what the player picked; 0x421df0 hands the radar the turret gun's matrix.
- The radar display (`hud.c`, 0x4208f0): with a target the sweep stands at the target's bearing and the target's blip
  is yellow; the range key switches the picture to 100 units.
- The weapons panel (`hud.c`, 0x4561f0 / 0x4569b0): a row per weapon group in the groups' order (so row k is
  hardpoint<k+1>_fire), housings only for those rows, the "_on" label on the selected (and linked) groups, redrawn as
  weapon_cycle / weapon_link change the selection, and turret labels (`30cal_trt_on` ...).
- Hooks: `game.c` / `game.h` (`radar_tick`, the `radar` pointer, `radar_free`), `turret.c` (`radar_gun`), `wgroup.c`
  (`wgroup_build`, factored out of `wgroup_tick` for the panel), `tools/i76.c` (`radar_keys` every tick),
  `tools/i76sim.c` (`-keys` takes the radar functions and prints every change of the target, range and flags, and
  each second the turret guns against the target; `-bind fn key` adds a key to a function the shipped INPUT.MAP
  leaves unbound; `-gdf k file` puts a weapon - a turret gun - on the player's car).

### Damage skins, debris and muzzle flashes (debris)

- **Damage skins** (`src/debris.c`, from 0x429eb0 / 0x42d010 / 0x42c4b0 / 0x482f20 / 0x47c200): a blow to a car's
  side gives it a level by the side's armour and chassis (above 0.75, 0.5, 0.25); the side's body part (VGEO class
  65 - 68) and what hangs under it take the VGEO model state (crumpled front and back, the burnt hulk at the wreck)
  and its paint slots the .TMT frame (scratched, dented, burnt). Wheels at a quarter of their hit points and every
  wheel of a wreck take the WDF's destroyed state (tblow.wav). `scene.c` got per-model texture swaps and a state
  change without the depth bias (`scene_part_swap`, `scene_part_state`).
- **Debris:** every blow with a point throws a CHUNK4 (0x45c780); a wreck runs 0x42c580's tail for 10 s (0x42b830):
  wheels flying off, its VCHK body pieces thrown (with the VTF's .MAP paint), CHUNK1 / 2 and x1_cars1 explosions
  round it; destroyed structure parts throw their SCHK pieces (0x45b0a0). All are class-53 flying pieces (0x45b760,
  0x4617e0, 0x45bca0: 150 at most).
- **Muzzle flashes** (0x454860 / 0x454940): guns whose GDF names xmuzz1.xdf show its two parts at the muzzle for
  three 0.1 s frames of its .TMT each time they fire.
- Hooks: `combat.c` (the side's skin and the chunk in 0x429eb0, the flash in 0x458710, `combat_side_share` =
  0x42d010), `wreck.c` (wheel damage, the wreck), `fx.c` (the overlay, `fx_explode_key`, structure parts), `game.c`.
- `i76sim`: a "debris:" line and each car's skin levels and wheel states at the end; `-lookat name d` points the frames'
  camera at a script entity. Read but not rebuilt: the flame stream's picture (0x46ce90, 0x46d3d0), a weapon thrown
  off a wreck, the wreck's end at +0x450 = 0 (DECOMP.md).

### Every camera view, the glances, the mirror and the wheel (cams)

- `src/dash.c`: the rest of the original's camera views, each setup and per-frame update read from I76.EXE -
  PRESET_VIEW_3 / 8 / 9 (0x405450, 0x405ee0, 0x406070 -> 0x4055e0), the hood (0x405000 -> 0x405190), beside the car
  (0x405b10 / 0x405d80 -> 0x405c70), overhead (0x406200 -> 0x406340), behind the target / the car at the radar target
  (0x406450 / 0x406950 -> 0x406560 / 0x406a60, 0x4066b0), the last missile (0x406d40 -> 0x406e80), the binoculars
  (0x4049e0 -> 0x404c60, the zoomed reticle 0x428810) and the death camera (0x406bb0 -> 0x403540, with 0x480680 and
  track_yaw_delta 8); the camera stack 0x58c4e0 the target and missile views push and pop.
- The cockpit's glances (0x481c10 -> 0x4825c0's eight-state table, 0x482380 in the binoculars, 0x4824a0 at the radar
  target): the look now rests 13 degrees up as the original's state 2 has it; the 2D gauges hide while glancing
  (0x4d4b90).
- The steering wheel turns (0x4343c0 / 0x434430, zswls101.tmt's frames) and the rear-view mirror shows the view
  behind (0x471060 / 0x471390, TOGGLE_REARVIEW 0x4712e0) in the 3D dashboard.
- `dash_input` (or dash_look / dash_track / dash_zoom / dash_glance) wires INPUT.MAP's pilot / track / zoom /
  overview axes and the glances in `i76` and `i76sim`; `i76` also takes toggle_binoculars and TOGGLE_REARVIEW.
  `input_analog_bound` (input.c) tells whether INPUT.MAP gave an analog function a record; `proj_camera_shot` /
  `proj_shot_frame` (proj.c) give the missile camera its shot.
- `i76sim`: `-view` takes `binoculars`, every PRESET_VIEW_n and TOGGLE_REARVIEW and reads INPUT.MAP for the axes;
  `-kill t` destroys the player's car, `-arm k name.gdf` changes one of its weapons, `-radar` takes script entity
  names; the frame lines print the camera's field of view, zoom, look, glance state, stack, wheel and mirror.

### The main menu (shell)

- **The start of the menu shell** (`src/shell.c`, `src/shell.h`), rebuilt from `I76SHELL.DLL` (first reading of the
  DLL: docs/DECOMP.md "The shell"): DATABASE.MW2 (0x1001a510 / 0x1001a8b0 LZSS), its PCX pictures and "1.10" shapes
  (0x10031b44, 0x1002df28), the button object (0x1003b8f0 ..) and the main menu (0x100236d0 / 0x10024c20 /
  0x100237b0) with TRIP, MELEE, OPTIONS, EXIT and every sub-menu, their highlighting and captions; NEW TRIP
  (0x100017b0) and TRAINING (0x10001680) launch t01 / a01; the mission name of the launch ("t%2.2d.msn", 0x10026d0c);
  the developers' mission list the retail DLL never shows (0x10040ed0, `-missionselect`).
- `i76` without a mission argument opens the main menu, plays the mission chosen there and comes back to the menu
  when it ends (Esc leaves a mission for the menu); mouse, plus arrows / Enter / Esc. With a mission argument it
  starts that mission as before. Test hook: `I76_SHELL_SCRIPT`.
- `i76shot <gamedir> -shell <prefix> "events"` renders the shell's screens to PNG (`-shelldb <id>` a DATABASE picture);
  `i76sim <gamedir> shell <seconds> -shell "events|events"` plays the mission the shell picks and hands the outcome back.

### T02 - T05 won again (missions2)

T02 - T05 won headless again with this release's explosions and avoidance (`scripts/missions_t02_t05.sh <gamedir>`
runs the four commands); T06 - T08 tried. No mission-specific code in the game; every change but one is to the test
harness.

- **Why the 0.9.2 commands stopped winning** (each traced in runs, `-watch` / `-tracefine` / `-combat`):
  - T03: not Taurus dying of explosion damage, as the README had it. The `-chase taurus` follow driver (row 30,
    0x418df0, which looks at the ground, avoid4) swerves into rows 17 / 18 at the first bend (18 s, at 90 mph behind
    Taurus), loses Taurus, and is not within 100 of the `radar` path when machine 8 asks (`isWithinSqNav(6, 0, 100)`,
    58 s) - objective 2 never starts and the fight never comes to the Bar-D. With the player taken there along the
    script's own paths, Taurus's farm fight is far slower than before (with the old command Taurus entered rows 7 / 16
    / 18 83 / 49 / 71 times against 24 / 27 / 0 in 0.9.2: the avoidance among the farm buildings), and in some runs Taurus rolls and is destroyed on
    its roof (0x46fe20 -> 0x42b790, re-read: a computer car has no assist). The explosions' damage was re-read
    (0x4540d0 -> 0x46a3e0(x, z, radius, ftol(damage), effect, 0), 0x46b190, 0x45d7c0): every car whose bounding circle
    reaches the radius takes the whole damage as type 2, no falloff, nobody excluded (the sixth argument, 0, is the
    one entity skipped), the effect entity as the source - as `proj.c` has it. Nothing to fix there.
  - T02: the follow driver also gets into rows 17 / 18 in the race (150 s) and never finishes it; afterwards the
    gang no longer piles up against the raised terrain (they now steer round it), and the `-aimat` gunner, firing
    from 330 s whether aimed or not, ran out of ammunition after one kill.
  - T04: the laps still finish (6 min 54 s); the player's `-attack` driver then fights for minutes without a kill.
  - T05's "lands short of the second jump": the harness. The `-via` point after the take-off asked for 25 units a
    second, so the keys braked on the ramp (throttle -1 from the ramp's foot: 129 mph -> 103 mph at the lip, landing
    at 23.0 against the far ramp's 23.7). Held on the accelerate key the car leaves the lip at 114 mph (51 units a
    second) and is 17 units past the far ramp's lip, at height 24.5, when it comes down. The take-off itself was compared with 0x473600: the step's velocity is the
    car's heading x speed, then put in the ground's plane ((n x v) x n with the normal at vehicle +0x460, read at
    0x47415b - 0x474260), as `dyn.c` does; the first frame on the ramp gives (-53.70, 15.66) from (-57.83, 0) on a
    (0.28, 0.96) face, the projection exactly.
- **Fixed** (`combat.c`): `-combat` crashed (a read before `g->ent`) on an explosion's damage: a wreck's or a
  structure's explosion has no attacker (-1) and the trace printed `g->ent[-1]`'s name. It now prints "(none)".
- **i76sim** (harness only): a car handed from a driver to the keys while backing out (mode reverse) now gets the
  reverse_direction key once (the `-via` and `-aim` drivers drove it backwards, T03's gunner into the Bar-D);
  `-aimfire mask` (the triggers held only while the `-aim` / `-aimat` gunner points within 0.05 rad of its mark and
  is within 200 units), `-aimfirst` (`-aimat` takes its first live name, not the nearest), `-viafrom t` (the `-via`
  points from t seconds on, `-aim` / `-aimat` before), `-tracefine t0 t1` (the car every frame); `-aimat` with every
  name dead now holds the car still; the player's ammunition left is printed at the end. `i76tool msn` prints every
  path point with `I76_PATHS=1` and the roads (every tenth cross-section's middle) with `I76_ROADS=1`.
- **Won** at 30 frames a second (times of "mission over: success"):
  - T02 11 min 53.0 s: objective 1 at 1 min 12.6 s, the race (on the keys through `racing1` .. `racing4` at up to 55
    units a second) at 3 min 16.4 s, the gang (the gunner along `brownfld`) at 11 min 35.0 s.
  - T03 20 min 21.4 s: the script's `fight1` / `radar` paths to objective 2 (1 min 0.2 s), then with Taurus fighting
    whoever comes within 100; objective 2 at 5 min 40.9 s, objective 3 at 18 min 45.2 s, then the gunner north of
    the Bar-D brings it down at 20 min 6.4 s.
  - T04 10 min 59.1 s: five laps of `tofinish` on the keys (objective 1 at 6 min 44.1 s), then the gunner.
  - T05 20 min 31.5 s: the gunner at enemy10, enemy11, ENEMY1 (objective 2 at 13 min 44.6 s), then the roads to
    Fisher's Field over both jumps on the keys (objectives 3 and 4 at 20 min 6.5 s; the creepers that follow are dead
    by then - how they die was not followed).
- **Not won**: T06 - the keys reach the gas station over the jumps (objective 2 at 4 min 32 s), but the gunner kills
  at best six of the seven creepers before its ammunition runs out or it dies (gblox shots, type 8, go straight to
  the chassis: 0x42bac0 re-read - its armour loop tests the record's types & 3 for each of the four amounts, as the
  port does). T07 - road 380 west is closed by the fence `gate1` (afence5 at 1455, 47900) and the bridge's fence;
  the script's `triggerGate(14)` on gate1 at the start is one of the unimplemented actions - a lead, not followed.
  T08 - the warehouse is found (1 min 52 s) but falls to the creepers' guns (t08cc02: 152 hits of 15) before the
  gunner can stop them.
- Unchanged: T01's objective 1 at 166.20 / 167.00 / 169.32 s at 20 / 30 / 60 fps; the T01 win (`-aim 4215 38691 60`)
  at 30 fps: success at 12 min 13.2 s.

## 0.10.0 - explosions, turrets, the cockpit, the original's controls, collision avoidance

Seven pieces of work done side by side and merged (below). Still a very early work in progress (README).

- The game (`i76`) now uses all of them: the original's INPUT.MAP / GAMEKEY.MAP for keyboard, mouse and gamepad,
  with the weapon groups; the in-car view with the 3D dashboard (F1, again for the 2D gauges), the chase camera (F2)
  and toggle_cmbt_view; explosions, smoke, translucency and night lights in the picture.
- The port drives on the arrow keys by default (the original's map drives on the keypad, which most laptops lack);
  `-keypad` keeps the original's layout.
- Fight outcomes changed with the explosions' damage, the avoidance and signs no longer stopping cars: T01's
  scripted-gunner run now wins with `-aim 4215 38691 60` at 20, 25 and 30 frames a second; the T02 - T04 commands
  from the missions work no longer win (README). T01's first objective is unchanged at 166 - 170 s at 20 - 60 fps.

### Controls and weapon groups (input)

- **The original's controls** (`src/input.c`, `src/input.h`): INPUT.MAP (and any `<device>.std`) and GAMEKEY.MAP are
  read by rebuilt parsers (0x47f880 / 0x47f6c0 / 0x47f550 / 0x47f1f0, 0x47fe20) onto the original's 84 control
  functions (0x4e6340) and 73 game keys (0x4e6da0), and run by its control frame (0x480290 / 0x4800a0): chords with
  `-` keys, held and pressed functions, the keyboard's latch (0x4810e0), the analog sinks with the `_plus` /
  `_minus` / `_reset` ramps and the joystick's square-law axis (0x483bb0). The keyboard's channels are the original's
  scan-code names - its "UpArrow" is the keypad's 8, the arrow block is "Grey..." - so the shipped INPUT.MAP drives on
  the keypad; `-arrows` swaps the blocks.
- **Weapon groups** (`src/wgroup.c`): the player's weapons are grouped and ordered as 0x454c20 / 0x457020 do
  (hardpointN_fire = group N: front guns first, droppers last), weapon_fire fires the selection (0x4577c0),
  weapon_cycle (0x457a30) and weapon_link (0x458030 / 0x457df0) work, with CAMMO.WAV. The port's own 1 - 5 / Space
  weapon keys are gone; `game_input.fire` stays for i76sim's `-fire`.
- **The analog throttle and steer** (0x481d77): with none of the four driving keys held, the joystick's values drive.
- `tools/i76.c`: keyboard, mouse buttons and position, and up to four joysticks / gamepads (SDL3's gamepad API) are
  reported in the original's channel terms; show_map / show_notepad, PAUSE_GAME, SAVE_SCREEN and MAIN_MENU from the
  maps. Builds against SDL3 3.4.18 and with MinGW-w64 without warnings.
- `i76sim -keys "t0-t1:fn+fn ..."` holds control functions by name through the game folder's INPUT.MAP (and
  `throttle=v` / `steer=v`), and prints the weapon groups, every selection change and the rounds each weapon used.
- `build/inputtest` (`make build/inputtest`): parses every shipped map and checks the frame's numbers
  (docs/DECOMP.md "Controls").
- ASSUMPTIONS.md: the "keys act once per press" row is now traced (shift_up / shift_down / reverse_direction are
  type-2 functions); new rows for the parts of the controls and groups that are not.

### Explosions, hit effects and smoke (fx)

- Explosions and the other .XDF effects, rebuilt from I76.EXE in the new `src/fx.c` (`fx.h`; docs/DECOMP.md
  "Effects"): the effects table keyed by the first model's name (0x493210, 0x453f50; xcarx1, xbldx1, xcars1 loaded at
  the start), 0x4540d0's start, the TMT frames one every 0.1 s and the end after the last (0x47eb50, 0x47ec60,
  0x454510), the model turned about the vertical to face the eye (flag 0x40, 0x407550's 0x58c4a0).
- Started by projectile hits and the flame stream (proj.c), bullets' hits (0x4609d0 -> 0x45c950, two units back along
  the step: `combat.c` -> `proj_bullet_hit`), a car's wreck (0x42c580: x1_carx1 with its damage, 25 within 5) and
  destroyed structures (0x430900 / 0x430e40: the SDFC's effect at the part flagged 0x1000000 when the object goes -
  T01's shack: x1_bldx2, 150 within 45 - and x1_bldx1 / x1_cars1 for parts flagged 0x400000 / 0x800000).
- The cars' damage smoke: 0x42d230 by health (white under 75 %, grey under 60 %, black under 40 %), the emitters and
  particles of 0x46e170 .. 0x46e830 (two puffs a frame, 20 frames each, the jitter table 0x451510), drawn as kind
  0x8c (0x442d90): screen squares through the mission's TBL (row 255 the identity, 0x43c100) - new `swr_sprite_tbl`.
- Hooks: `scene_set_overlay` / `scene_draw_effect` / `scene_model` / `scene_palette` (scene.c), `fx_tick` in
  `game_tick`, `proj_explode`, `proj_bullet_hit`; i76sim prints an "effects:" line.
- T01 (`-chase taurus -release 168 200 -aim 4215 38690 60 -fire "185-195:4"`): same events and times; "mission over:
  success" at 503.5 s; Taurus takes 25 more damage (a wreck's explosion).

### Translucency and night lights (render)

- Translucency through the mission's `.TBL` (WRLD +56, loaded by 0x492fd0; 0x43c100 makes its row 255 the identity):
  a model face with its third flag byte set takes kind | 0x80 (0x434a40) and is drawn by 0x443910 as
  `tbl[texel << 8 | under]` - no LUM, the transparent texel leaving the picture as it is. The retail models that
  have such faces: the headlight masks (`hdlt_msk`), the headlight glass of six car families (`hl1` / `hl3`), the
  helicopters' rotor discs (`blade101` / `blade201`) and a burnt-out wreck part (`blast`). `swr_paint` gets `blend` /
  `tbl` (both index orders, 0x443910 and 0x443320) and `over`; the port draws translucent faces after everything
  else, farthest first, depth tested and not written.
- Car lights (0x42d660, every frame from the car's frame function 0x42b830; `src/light_game.c`, called after
  `combat_tick`): the VDF parts of class 71 (headlights, vehicle +0x3a0; `xx11hlgt` and the tail lights under it)
  are drawn only while the lights are on - by night, from the start (0x429210), and while the front's armour and
  chassis are both at half or more; class 72 (`xx11blgt`, the brake lights, +0x3a4) only while the throttle is under
  -0.2 and the back is at half or more; a dead car's are off (0x42c580). By day this hides the cars' lit tail lights,
  as the original does.
- The headlight beam: by night VLOC record 0x26 (0x4857d0) puts `hdlt_msk.geo` on the ground in front of each car,
  shown while its lights are on; drawn over the terrain and the roads, under the models.
- Night lights (`src/light.c`): 0x43a1f0's light records, 0x43a4d0's visible list (24), 0x43a7c0's pick of four per
  object and 0x43aa90's night shading (the moon without haze, plus each light: 1 / (1 + d^2 / r^2) x (n . the way to
  the vertex) x 0.75 for a point light, the spot's falloff x 1.25 for a spot). Fed with the projectiles that carry a
  light (0x458f40: kinds 2, 3, 4, 5, 7, 8, 17, range 25). Night missions (hour 0, the moon): T06, T12, M04, M12.
- `scene.c`: a model record left uninitialised by `realloc` (`decal`) - some wheels came out with the decal bias,
  differently from run to run - is now cleared.
- `i76shot -vcf <name> <out> <palette> lights` shows a car's head and brake light parts; `-vcf` also loads the `.TBL`
  named like the palette.

### Turrets (turret)

- Turrets (GDFC index 10 and up), rebuilt from 0x455560 with 0x457160, 0x4863d0, 0x486db0 / 0x486b30 and 0x4089d0
  (new `src/turret.c` / `turret.h`, docs/DECOMP.md "Turrets"): the GGEO's base and gun models are drawn on the car
  (group 6, the turret hardpoint type's full detail); a "wpns" entity between them yaws and the gun pitches toward
  the car's radar target, led by when a shot would pass closest to it (0x4139f0, 0 .. 5 s) and where the target
  will be then (0x413810), aimed at its bounding-sphere centre; 1.5 rad a second (6 for class 9), pitch held under
  |up.z| 0.95 (about 72 degrees) and only while the target is within 90 degrees of the gun, none for the howitzer
  (family 3 index 13); without a target the turret turns back to rest. The shots leave from the turned muzzle (the
  gun's matrix in `combat.c` is the turret's each frame), and the drivers' aim test sees the turned gun.
- Hooks: `combat.c` (a turret per type-3 weapon, turned before the weapons fire), `scene.c`
  (`scene_object_add_model`, `scene_object_model_local`), `ai_combat.c` (`aic_closest`, `aic_predict`), `proj.c`
  (`proj_radar_target`), `tools/i76sim.c` (`-radar car target`); new test bench `tools/turrettest.c`
  (`make build/turrettest`).
- As read: in a single-player game a computer driver's car never has a radar target (only the player's keys and the
  network set one), so its turrets stay at rest and it fights as if the gun pointed ahead.

### The in-car view and the 3D dashboard (dash)

- New `src/dash.c` / `dash.h`: the original's camera views and its 3D in-car dashboard. The view codes are
  GAMEKEY.MAP's (0x4e6da0) dispatched as 0x407010 does through the setup table at 0x4a86e8; rebuilt: the cockpit
  (0x19 at the start, PRESET_VIEW_1 = F1: 0x404890 / 0x404380, update 0x404520 with the look followers and the
  acceleration sway 0x470d40) with the car left out of the scene (0x424550), F1 again in the cockpit switching the
  2D gauges and the 3D dashboard (0x5e14d8), and PRESET_VIEW_2 = F2 (0x4059a0 / 0x403be0: the slerped chase camera);
  toggle_cmbt_view (0x480940) and 0x4809b0's key bookkeeping as functions. The 3D dashboard is the player's VDF's
  VGEO group 16 at group 0's places, drawn over the picture (0x4279c0 -> 0x435be0), its panel faces showing hud.c's
  live bitmaps (radar, weapons, damage, compass, gear, specials), the other resolution's panels and the zoomed reticle
  hidden (0x426410, 0x4561f0, 0x42dc00, 0x4286e0), and the speed and rpm needles (VLOC 0x23 / 0x24, needle.geo,
  0x426eb0 / 0x426b60). Key parsing is not here; the other presets, binoculars and the death camera are not rebuilt.
- `scene.c`: `scene_hide` (one object left out of `scene_draw`) and `scene_draw_model` (one model drawn on its own,
  with a hook for live textures).
- `hud.c`: `HUD_TEXT` (the message lines without gauges, for the 3D dashboard and outside views: 0x407550 draws the
  2D gauges only in a cockpit view) and `hud_panel` (a panel's live picture).
- `i76sim -view "[t:]spec ..."`: frames from the original's views ("cockpit", "2d", "chase", a GAMEKEY.MAP name or a
  code), with a line per frame of what the dashboard drew. Without `-view` the output is unchanged.

### Missions T02 - T05 (missions)

Playing the story missions after T01 through headless; every fix traced to I76.EXE.

- **isWithinEnemy** (case 44 of the action switch 0x40d0d0 -> 0x409810) rebuilt (`src/missions.c`, a new file):
  true when a live car of another team (teams 1 - 7, the lists allEnemyDead walks) is within the distance in x and
  z. It was unimplemented, so the result flag kept its last value: in T03 Taurus's machine never saw the Bar-D's
  defenders and sat while they killed the player (T10 calls it too).
- **Signs no longer stop cars** (`col.c`): 0x42a7a0, a car's on-collide, keeps no contact record - so 0x472890 never
  answers it - when the other part is of class 4 (signs, poles), or of class 3 (trees) and destroyed (entity flag
  0x200). The port answered every structure contact as the ground (v x 0.25 head-on), so every "road ends" sign
  cost a car three quarters of its speed: T05's run-up to its jump never got above 40 mph, Taurus's T02 race
  changed. New `combat_part_destroyed` for the test. This changes T01's fight: with the harness's T01 command the
  mission is still won at 30 frames a second, objective 3 at 5 min 25.5 s and the win at 9 min 44.4 s (before:
  5 min 2.5 s, 8 min 23.5 s); at 20 frames a second one fleeing enemy now outlives a 25-minute run (before: won at
  8 min 25.5 s); at 45 a shot of the scripted gunner's hits Taurus ("Don't treat Taurus like that", 6 min 40 s); at 60
  unchanged (the gunner misses the shack). Objective 1 is unchanged at every rate (166.2 / 167.0 / 168.3 / 169.3 s).
- **i76sim** test drivers for the player's car (the original's own drivers or the keys; nothing mission-specific in
  the game): `-attack name[@t][~r]` (the driver is told to attack: row 6 chases, aims and fires the player's weapons,
  best skills), `-chase name@t` (repeatable, nearest live entry of the latest start time, `~r` only within r),
  `-goto path[@t[:speed]]` (the script's goto), `-via "x:z[:speed] ..."` and `-viapath name n` (the keys drive through
  points - for where the drivers get stuck, as they do not avoid structures yet), `-aimat "a,b,..." d` (the scripted
  gunner turns to the nearest live one of these), `-ram@t`. Hooks in `game.c`: `autopilot_attack`, `autopilot_path`,
  `autopilot_speed`.
- **T02, T03 and T04 won headless** (30 frames a second):

      build/i76sim <gamedir> t02 1000 -chase taurus -goto wtrtank@85:10 -chase taurus@110 -release 199 2000 -via "8985:44625 8985:44785 8965:44940 8835:45230 8695:45430 8605:45740 8605:46075 8605:46565 8605:46855 8625:46990 8720:47070" -aimat "ledsled,wingman1,wingman2" 40 -fire "330-1000:12"
      build/i76sim <gamedir> t03 800 -chase taurus -release 425 2000 -aim 1630 46555 50 -fire "430-800:12"
      build/i76sim <gamedir> t04 900 -release 58 428 -viapath tofinish 5 -attack patriot@428 -attack bandit@428 -attack knight@428

  T02: objective 1 at 1 min 20.9 s, the race (objective 2) at 3 min 16.4 s, the Leadsled gang dead at 8 min 24.0 s
  (objective 3), "mission over: success" at 8 min 42.0 s. The gang never reaches the school: their race route's
  straight leg to a road point (0x412030 does not test such a leg for blocked cells - read and confirmed) runs into
  a block of raised terrain at (8780 - 8850, 47180 - 47240) and they pile up against it - the original's look-ahead
  (rows 17 / 19, held back) is what would steer them round. T03: Taurus and the player kill the four defenders
  (objective 3 at 4 min 42.2 s), the scripted gunner brings down the Bar-D: success at 7 min 29.2 s. T04: four laps
  on the keys through the track's own path (objective 1 at 7 min 4.6 s), then the drivers' attack: success at
  7 min 39.7 s - Knight to the player's guns, but Bandit (4 min 3.2 s) and Patriot (5 min 42.3 s) die before the race
  is over, in crashes (Bandit into the Supertrak building, Patriot a hard ground hit), not from the player.
- **T05 not won**: objectives 1 and 2 are (`-drive "0:1:0 60:-1:0" -attack enemy10@60 -attack enemy11@60 -attack
  ENEMY1@60`: objective 2 at 11 min 7.6 s), and the keys can drive the road to Fisher's Field over the bridge, but
  the car lands short of the second jump's far ramp (aaramp4 at 6720, 43925) and is stuck in the gap - at 120 mph it
  reaches the ramp's end at height 23 and is stopped by it. Not followed further (ground.c / dyn.c). The computer's
  drivers sent there (the script's own followers, or `-goto fisher`) leave road 7 at its bend and fall into the canyon
  beside the bridge: the route search has no links across the bridge (0x4100a0, 0x411a20, not rebuilt).
- **Why T02, T09, T15, T16 and A01 ended inside a minute** with i76sim's default input (the accelerate key held, no
  steering): the player's car drives straight off the road and falls more than 35 units, which destroys it as the
  original's 0x472360 / 0x472890 do - T02 at 51.6 s (128 mph over a crest), T15 at 47.5 s, T16 at 22.6 s (the car
  coasts on at 85 mph from the opening `goto`; there is no engine braking), A01 at 42.5 s. T09 fails at 30 s by the
  script: its machine 4 ends the mission ("Calisto got away") once Calisto is more than 450 from the player, and
  nothing chases him. With no keys at all T02 fails at 2 min 24 s ("You gotta line-up to race": the player never
  reaches the water tank) and T15 and A01 run on. None of them was a script or interpreter fault.
- Found and not fixed (the drivers' code): the route walk along a road that closes on itself goes the long way round
  (0x4110f0 / 0x4111a0 / 0x411220, not rebuilt) - T04's racers drive an extra lap of the track (282 route nodes)
  whenever a route's two ends straddle the loop's seam; and a driver can stay in row 18 (backing out) for minutes on
  open ground (seen with `-attack` in T02).

### Collision avoidance (avoid4)

- The root cause of T01's bend (the three held-back attempts): 0x418ee0, the push test of the route rows (2, 3, 20 -
  23, 25 - 27), passes its flag to 0x416a80 as cars_only (seventh argument, `push ecx` at 0x418ff4) and a constant 0
  as wide (eighth, 0x418fec); avoid2 / avoid3 had them the other way round. Now, as in the original, a car on a route
  that is on a road (surfaces 2, 3, 4, 7), on a link, or on surface 6 along its leg looks only at the cars within 60
  degrees ahead of it - not at the terrain or the buildings - unless it was hurt in the last second; off the road it
  looks at the terrain, the buildings and the cars ahead. Every other caller re-read (0x418df0, 0x418e70, 0x419210,
  0x416ef0 from 0x419070 / 0x419210): cars_only 0, wide 1, as the port had them. Built on avoid3 (its diff applied
  to 0.9.2 unchanged otherwise).
- 0x415080, 0x491f00, 0x48e280 and 0x416a80's call of 0x415080 re-read instruction by instruction and compared with
  `terrain_ahead`, `msn_height` and `msn_blocked`: they match (docs/DECOMP.md "The look ahead's arguments from the
  route rows"). The terrain test has no road exemption; the exemption is 0x418ee0's cars_only.
- Measured (`i76sim ../../iso t01 300 -chase taurus -fps n`): objective 1 at 166.20 / 166.56 / 167.00 / 168.23 /
  168.49 / 169.00 / 169.32 s at 20 / 25 / 30 / 40 / 45 / 50 / 60 fps - the baseline's times exactly. Taurus no longer
  enters 17 at the bend; the `-chase` car (a follow driver, 0x418df0, which does look at the ground) enters it once
  or twice there (the two sides of the road 1.55 apart 35 units on) and goes on.
- Ramming (`t08 180 -chase enemy1 -ram`, enemy1 in combat row 6, which looks all round): 23 / 75 / 87 / 41 contacts
  at 20 / 30 / 45 / 60 fps without avoidance, 14 / 19 / 17 / 13 with it. The T01 fight (win command, aim z 38691):
  221 / 306 / 278 / 71 contacts at 20 / 30 / 45 / 60 fps -> 28 / 27 / 21 / 37. `t01 -chase taurus -ram` is unchanged
  (22 in 90 s): it rams Taurus from behind on the road, and a route driver on a road only looks ahead.
- NOT met: the T01 win command at 30 fps (`-chase taurus -release 168 200 -aim 4215 38690 60 -fire 185-195:4`) fails:
  the follow car's one swerve at the bend leaves the test gunner a few tenths of a unit off and its 0.01-radian
  turning tolerance points the burst past the shack (100 shots, 0 hits; the baseline misses the same way at 50 and 60
  fps). With aim z 38691 the shack falls at 187.5 s, but Taurus is later driven into the foot of the cliff at (3712,
  39455) (blocked cells, an 11-unit wall), sits in 16 / 17 / 18 for 40 s and rolls over backing out (19): "destroyed
  on its roof" at 495 s. Wins: aim 38690 at 20 and 40 fps, aim 38691 at 25 and 45 fps.

## 0.9.2 - builds for Linux, Windows and macOS

The first version published on GitHub. Still a very early work in progress (README).

- GitHub Actions (`.github/workflows/build.yml`) builds every platform on each push and publishes a release for each
  `v*` tag: Linux x86-64 as a zip and a `.deb` (built on Ubuntu 22.04 with SDL3 3.4 from source, shipped beside the
  programs), a Fedora `.rpm` (Fedora's SDL3), Windows x64 (cross-compiled with MinGW-w64, `SDL3.dll` beside it) and
  Apple Silicon macOS (`I76-Port.app` with SDL3 in its Frameworks, ad-hoc signed, plus the command-line tools).
- `Makefile`: `WINDOWS=1` (`.exe` names, SDL3 from the MinGW package's folder), `I76_VERSION`, and `make install`
  (`PREFIX`, `DESTDIR`). New `scripts/package_linux.sh`, `scripts/macos_app.sh`, `packaging/i76port.spec`.
- The game finds its folder by itself: the first argument when it is one, else `I76_DIR`, else a folder called
  `I76-game` in the current folder, beside the program or the app, in the home folder or in Documents; without one
  it says so in a message box (FOLDER_SETUP.md). It prints its version and the folder it uses.
- First builds against the real SDL3 (3.4.18) rather than stand-in declarations: Linux and Windows (MinGW-w64)
  compile without warnings, and `i76` starts with SDL's off-screen video and dummy audio, loads T01 and runs its
  script - from the build folder and from the installed `.deb`.
- New README layout (status, system requirements, build, game folder, playing, tools), FOLDER_SETUP.md,
  KNOWN_ISSUES.md and THIRD_PARTY.md.

## 0.9.1 - a fixed game tick

- The original steps its game once per drawn frame on the clock's time (0x450fa0: GetTickCount, kept within
  0.001 .. 0.2 s) with no frame limiter, and much of its logic is per frame - so, like other games of its day, it
  plays differently on a fast machine (mortars fall short, flame streams thicken, the drivers' timing changes). The
  game executable (`tools/i76.c`) now runs the game in fixed 1/30 s ticks from an accumulator, as many as real time
  calls for (a frame's time is capped at 0.25 s), and draws as fast as the display goes. The shift / reverse /
  any-key presses go to the first tick after them and are kept when a frame has no tick. docs/DECOMP.md "Frame
  timing" lists what in the original depends on the frame rate; the 30 is an assumption (ASSUMPTIONS.md).
- The drivers' collision avoidance (a third attempt) is still held back: T01's bend still sends cars off the road at
  30 frames a second.

## avoid3

- The drivers' collision avoidance (avoid2, held back from 0.8.0) ported onto 0.9.0: behaviour 17 (a collision
  coming: 0x419070, 0x419210, 0x419410; the choice of other controls 0x416ef0; 17 -> 18 by 0x418a50 / 0x415690) and 19
  (backing out blocked too: 0x418b60, 0x418ce0, 0x418d70, 0x418d80), the look ahead 0x416a80 (`dyn_predict` = 0x473590,
  the ground 0x415080, the cars 0x415da0, the structures 0x4158c0) and each car's reach (0x409020, `ai_frame_begin`).
- 17 is pushed from every row of the table the port has, in the original's order (re/out/ptab.txt), the combat rows
  included: 0x418e70 on 6 (between 16 and 18, before 7), 24 and 28; 0x418ee0 on 20, 21, 22, 23, 25, 26, 27; 0x418df0
  on 29 and 30. 18 pushes 19.
- The look ahead's ground stays the terrain (0x491f00, 0x48e280, 0x491bf0): 0x415080, 0x418b60, 0x409020 and 0x416a80
  never call 0x477290, so ground.c's structure surfaces are not asked there, as in the original.
- A car's "last hurt" time (+0x9d00) is set from `combat.c`'s `notify` (0x40fd8d) and goto's search frame (0x41d4c7);
  the horn before a car (0x419027) goes to `sfx_event(SFX_HORN)`; a computer-driven car at rest on its roof is
  destroyed through wreck.c's `wreck_destroy_vehicle` (0x46fe20 -> 0x42b790) instead of avoid2's own flags.
- `i76sim -cars`: every car's distance from its start, place, speed, up, surface, height over the terrain and the
  rows 16 - 19 it entered (the port's own test output).
- NOT mergeable: T01's first leg fails at 30 frames a second (the `-chase` car, a follow driver, is left in the low
  ground beside the bend near (3400, 38235); "keep up with Taurus" at 178 s) and is reached only at 25 and 40 of
  15 - 60 fps; the win run fails at 20 and 30. Taurus loses about 8 s at the bend at 30 fps, and at 20 fps, with the
  autopilot's avoidance switched off for the test, Taurus ends on its roof in the trench. docs/DECOMP.md
  ("Seeing a collision coming") has what was re-read and what the terrain there is.

## 0.9.0 - T01 can be won: fighting, deaths, the dashboard, placed sounds, bridges

Six pieces of work done side by side and merged. With them T01 plays to its end in `i76sim`: the shack falls, the
three enemies fight Taurus and the player, die, and the mission is won ("mission over: success" at 503.5 s at 30
frames a second; 505.5 s at 20). The drivers' collision avoidance is still held back (README).

### Bridges and ramps

- Drivable structure surfaces, rebuilt from I76.EXE in the new `src/ground.c` (`ground.h`): the ground query
  0x477290 (each listed structure whose circle in x and z holds the point gives the height of its first face whose
  outline holds it, 0x477620 / 0x479340 / 0x479140; the highest within 3 above or below the asked height wins, else
  the highest below it, else the terrain - which is never compared with a structure) and the list it asks (0x5773bc,
  0x477200 / 0x4774e0 / 0x477510 / 0x477570): objects of class 11 - 13 (ramps, huts, water towers, bridges), each
  part with a face list (collision kind 0x3000) giving its faces whose world normal's y is over 0.4; for a bridge
  (class 12) only its class 13 parts (decks, approach ramps).
- `game.c`'s `world_ground` (the dynamics' ground callback, signature unchanged) now asks `ground_at`; the list is
  built in `game_new` before the cars are placed (`g->ground`).
- `dyn.c`: the body points' terrain contact (0x47a8d0) asks the terrain alone, as the original does (0x491f00 /
  0x491bf0) - a new optional `terrain` callback in `dyn_world` (NULL: the ground callback, as before).
- Verified: T03's `bebridg1` - the player's car driven east along z = 48556 from x = 1040 stays on the deck at
  41.9 over the 25 of the ravine (before: airborne at x = 1115, down at 1164); the overpass `beovrps1` is driven up
  its approach (8.6 -> 14.6), across and down; T06's `aaramp5` and T02's `aaramp3` are driven up and jumped (before:
  the car was stopped at the ramp, "destroyed: aaramp5"). T01 objective 1 at 167.00 s, unchanged.
- `tools/i76ground.c` (not built by make): lists a mission's class 11 - 13 objects and their faces, samples the
  ground along a line, and drives the player's car from a given place, printing its height over the ground.

### Dashboard, radar, notepad, map

- The original's 2D in-car display (`src/hud.c`, `hud.h`; 0x4279c0 and its table 0x4d4b80): radar, weapons panel,
  damage diagram, compass, speedometer, tachometer, gear selector and specials panel at the original's places for the
  screen width (640 x 480: mode 5; 320 x 200 art below 640). The panels are painted the way the game paints them,
  from the art pieces and places the player's VDF's ETBL chunks name (0x481320, 0x481420, 0x481800, 0x4819f0): the
  speedometer and tachometer as frames of zsped101.tmt / zrpms101.tmt (mph x 0.193333, rpm x 0.003625), the damage
  diagram's eight armour and chassis parts by percentage band (0x427090), the compass as a window of its strip by
  heading (0x426b60), the gear selector's arrow, the weapons' labels, diodes and rolling ammunition counters
  (0x4561f0, 0x456cf0), the radar's sweep, fading blips and lamps (0x4202d0, 0x4208f0).
- The notepad (N) and the map (M) screens: zhpd6 with the visible objectives written on it, succeeded ones struck
  through (0x41e950, 0x41ef60, 0x453b90 - the typeface is the port's), and the mission's overview picture
  (0x44f7f0). The SDL game waits while either is up.
- `i76sim` frames are 640 x 480 and drawn with the new display (`-screen 1` notepad, `-screen 2` map); each frame's
  line on stdout gives what the gauges showed and where each radar contact was plotted. `i76` is 640 x 480 too.
- `game_hud` stays as the fallback when the art or the player's car is missing.

### Placed sounds

- `src/sfx.c` (new): the original's placed sounds - 0x468580, 0x4685d0, 0x4683c0's vehicle events, `setSiren`, and the
  sound objects behind 0x467260: GAS0 parameters with their defaults, priorities (+20 for the player's car),
  instance limits, 8 voices with take-over and waiting loops, the 600-unit range from the player's car, the
  volume table (0x467170) at the effects level 5, shared loops kept alive by asking every frame, and
  DirectSound3D's placement (listener at the camera, minimum distance 10 / 100, maximum 400, Doppler 0.8).
- Every car's engine is a placed loop at the car with the original's pitch from rpm (0x4761d0); the player's
  engine moved there from `snd_engine`. The player's landing plays "vland.wav".
- Collision, ground-hit, weapon and explosion sounds are placed at their object and no longer only the player's;
  flame and automatic guns are shared loops (0x458710); a structure whose sound is "null" now plays the stock
  explosion (0x430900: event 7) where the port played nothing.
- `snd_mix` is stereo (the original's primary buffer is 2-channel, 0x477ff0); `i76sim -wav` writes stereo and `i76`
  opens a stereo stream. `I76_SFX=1` (environment) traces the placed sounds; `I76_SFX=2` adds a line a second per
  engine with its distance, gain, pan and the level it actually reached in the mix.

### The drivers fight

- **The drivers fight** (`src/ai_combat.c`, `src/ai_combat.h`): `attack` (case 2 of 0x40d0d0) goes to the
  dispatcher with behaviour 0, whose row is always 6 (0x40cc00 returns 6). Row 6 (0x417b00, 0x417c00 -> 0x41e0d0
  with the move table at 0x4d2f20: swerve, pursue with lead 0x41d900, charge 0x41ddf0, come alongside 0x41df40 /
  0x414db0, break away, brake) with its endings clsnDmg, timeUp, termRW, and what it pushes: 7 (a handbrake slide,
  0x41a580 / 0x41a6f0 / 0x41a760), 20 / 21 (search a route to a target over 180 away: 0x419450, 0x4194f0, termTF
  0x4195a0, on goto's search and route following), 28 (the player already has its one attacker: wait your turn,
  0x4198c0 / 0x4098f0 / 0x4195f0 / 0x419730 / 0x419910) and 29 (lost to a jammer: 0x419930, 0x418220, 0x4199a0;
  never pushed - nothing sets the jammer flag). 0x413810 (where a car will be, on its turning circle).
- **The drivers fire** (0x40f410 at the dispatcher's tail, for any behaviour with a target - follow only with its
  fire flag, at the leader): the aim test 0x413b10 for guns, cannons and unguided rockets (closest approach of the
  shot and the target, jittered by the shooting skill, 3 / 6 / 10 of a car and 20 of a building, line of sight
  0x413570, no friend in the line of fire) and droppers; the trigger through `combat_pull` (0x455350) into combat.c's
  firing machine on the next frame. Mortars, guided rockets and flame do not fire yet.
- `nearestEnemy` (0x409590). `setAgg` and a new driver set the attackers allowed (+0xa948) to 1 (0x40cbb0).
- The dispatcher: combat behaviours map to row 6 at a restart and when the base row ends; the restart rule for
  them; the behaviour row's pushes are now up to 8. Rows 20 drive to the driver's own one-point path
  (`AI_OWN_PATH`).
- combat.c: `combat_guns`, `combat_pull`, `combat_blocked`, `combat_rammed`, per-shooter counters
  (`combat_shooter`); i76sim prints each fighting driver's rows entered, trigger pulls, shots, hits and damage.
- T01 now plays on past objective 2: from 274.8 s the three enemies attack the diner and then the nearest of Taurus
  and Groove; with no car able to die the counter the script waits on never moves, and at 443.0 s the diner's last
  part goes (mostly enemy1's rams and shots, some of Taurus's shots at the enemies) - mission failed.

### Wrecks: cars die, structures fall

- `src/wreck.c` (new): cars' insides and deaths. Each car gets its components (wheels, driver, engine, suspension,
  brakes: 0x4294e0, hit points from COMPNENT.CDF via 0x487e50; the player's car x 4 hit points, x 2 armour and
  chassis) and the seven regions' lists; what gets past armour and chassis goes to a random component of the region
  hit (0x42bf90, looped by 0x429eb0), wearing engine power, brakes, suspension and wheel grip (0x42f380, 0x4303f0,
  0x430580, 0x42fca0); a blow to a component already at 0 can kill the car (sum x 2.5, x 0.1 for the player, against
  rand() % 100 x the share of component hit points left). Death (0x429eb0's tail, 0x42c580): flags 0x80008000, +0x450
  = 10, 0x476020's hop and spin, isDead; the script's `destroy` (0x42b790) goes the same way. The hand gun's five
  points against a healthy car (0x429eb0) are now applied.
- `hpLesser` for cars uses the components when any is damaged (0x40aae0: 13x + 15, 8x + 5, 5x, 0.1x by how many
  are broken).
- Falls of more than 35 below the last ground stood on destroy a car (0x472360 at 0x4725a6, 0x472890 at 0x4733a7);
  driving above 7.65 m/s on a surface with damage per second wears a random side (0x48e360, 0x42a5d0).
- Destroyed structure parts take their destroyed state's model (SDF group 1, 0x47db20) and the object's collision is
  rebuilt from the new models (0x46b280 / 0x46b5a0); a part whose state is "null" is neither drawn nor hit. T01's
  fireworks shack becomes its rubble when blown up; the remaining shots of the gunner test now pass where it stood
  (19 hits of 100 instead of 93).
- Signs (class 4) hit by a car or a type-1 amount are knocked flying (0x434950 -> 0x45b760: 15 s, bouncing, 0x45bca0)
  and leave the collision lists (0x423eb0) instead of being "destroyed" in place and holding cars.
- Ground pads (class 81 parts under "world") are no longer collided with or hit by shots (0x493ed0 -> 0x48e120).
- `i76sim -wreck`: every blow to a car's components, deaths, falls, destroyed parts and knocked signs, and each car's
  components at the end. `tools/wrecktest.c`: T01's Taurus shot by the parked player until he dies.

### The other weapons

- `src/proj.c` / `proj.h`: the projectile kinds 0.8.0 fired into nothing, each from its update in I76.EXE - rockets
  (kind 2, 0x45f8b0), heat seekers (3, 0x460480: the search 0x45d420 / 0x46ae70 and the lock 0x46add0), radar
  missiles (8, 0x45fce0: the turn toward the radar target; the target is set by the harness, the port has no radar
  selection), mortars (4, 7, 0x460f40) and the cluster bomb (5, 0x461340, bomblets 0x45e4e0 / 0x45e620), the oil
  slick and fire dropper on the ground (12, 17, 0x45f100 / 0x45f260; oil takes a car's grip for 2 s, 0x42d3e0 /
  0x42b830), mines and blox (14 - 16, 0x45e720: no bounce; a car over one is thrown, 0x475db0), and the flame stream
  of the flamethrower, gas launcher and napalm (9 - 11, 0x46d090 / 0x46d300 / 0x46d3d0 -> 0x46a6d0 -> 0x45db40:
  up to 19 points laid from the muzzle each frame, every object one of them meets burnt for max(1, ftol(damage x
  frame time)) of type 4). The pull and speed easing (0x45cb60, 0x471730), the ground along a step (0x45cfd0), the
  hit effects by class (0x45c950) and the explosions' area damage (0x4540d0 -> 0x46a3e0: the XDF's damage whole to
  every car whose bounding circle reaches its radius, no falloff).
- The muzzle (0x459e40: the random turn within the GDF's spread, the nudge along the axis, droppers on the ground) and
  the start moved back by the car's velocity over the rest of the frame (0x458f40) for every kind, the bullets too;
  the car's velocity is not added to any shot (as 0x458710 / 0x458f40 do).
- Droppers (kinds 12, 17) spaced by the car's speed below 20 (0x458340).
- `combat.c`: hooks only - the dispatch to proj.c, `combat_probe` / `combat_damage` / `combat_sweep` / `combat_hurt`
  (0x46a9b0, 0x45d7c0, 0x476610, 0x45db40 for proj.c), `combat_load_weapon` for the bench. `defs.c`: ORDF's nine
  names.
- `tools/projtest.c` (`make build/projtest`): a bench that fits a weapon to the player's car, parks a target and
  prints the flight, hits and damage.

### Merge notes

- The shack now falls at 187.90 s (187.53 in 0.8.0) because shots leave with the original's spread and muzzle point.

## 0.8.0 - weapons, damage, the finer collisions, and the original's picture

Three pieces of work done side by side and merged. (A fourth, the drivers' collision avoidance, is held back: see
the README.)

### Picture

- Colours as the original makes them: every pixel is a palette index, put through the mission's LUM table
  (`lum[row << 8 | index]`, row = ceil((1 - shade) x 7936) >> 8; 0x441480, 0x43ea00, 0x43ecd0), palette entry 0
  black (0x437b40). `swr_poly_paint`, `swr_sprite` and a per-pixel index plane in `swr_target`.
- Terrain: 0x48e8d0's quadtree (split while the tile's far corner is within sqrt(16) tile sizes, 0x48f720) with the
  three detail textures 0x48e6a0 / 0x48e550 make from the surface name ('1', '3', '5'), each tile covering 2^L / 8 of
  its texture from (x mod 8, z mod 8) / 8; triangles shaded by max(0, n.light) x haze(depth) + ambient (0x48ff10),
  quads merged when their normals agree within 0.995, middle points and fans where a neighbour is finer.
- The time of day (WRLD +134, new `msn_mission.hour`) picks the light, its strength and the sun or moon from the table
  at 0x4d6858 (0x43a0d0).
- Roads: RSEG runs as 0x492d20 splits them, textures by road type from the 30 names of 0x490de0 (the mission's .RTM
  over the defaults) as the table at 0x4eb430 picks them, sections deeper than 450 left out, lit by the sun's height
  (0x491180); the road surface sits on the ground (no 0.08 lift).
- The sky's band (0x4080d0) and the sun or moon sprite (0x407b40 / 0x43df60); the sky, band and sun go behind
  everything (no longer hiding ground more than 100 units above the eye).
- Models: untextured faces take the palette entry nearest their RGB (0x43c050) through the LUM; faces shade per
  vertex from the GEO's (inward) normals by day (0x43aa90); textured flat faces are drawn unlit; texel 255 is
  transparent on faces whose second flag byte has bit 2 (0x4d6078 kinds 0x4x, 0x446700 / 0x447640); bit 1 repeats the
  texture, else texel = u x (w - 1) clamped.
- `msn.h`: WRLD +134 (`hour`) and +298 (`view`) parsed; the "backdrop" SDF is not a scenery ring (see DECOMP.md).

### Collisions

- `src/col.c`: the finer tests of a structure's parts, rebuilt from I76.EXE - faces (0x47aeb0 with 0x479070,
  0x479160, 0x479290 and its three point-in-face tests 0x479340 / 0x479600 / 0x4798c0, on the face list 0x478e70
  builds) for kind 0x3000, and the part's centre against the car's grown box (0x47b270, x 1 or x 0.75) for kinds
  0x4000 / 0x5000. Trees, open frames (class 3, 11, 12) and signs and poles (class 4) are now solid; the grain hopper
  `bcrhopr1` in A01 stops a car at its braced sides and lets it through between its legs.
- A part's kind is its own SDF flags' if it has one (0x46b830), else its object's class's (0x46b480); class 55
  parts and parts with flag bit 0 never touch. The saguaro `nsaguar1` (class 3), for one, is boxes by its flags.
- A part's sphere and box now come from its SDF record (0x494790: +64 centre, +76 radius, +80 half extents, +96
  flags), not from the model's vertices; parts with flag bit 0 are left out of an object's bounds (0x42ec00,
  0x42ea90). `defs.c` reads the four fields; `scene_object_piece` hands them out.
- A car on top of a class 11 - 13 part (ramps, bridge decks: the contact's normal more than 0.3 up) is not stopped
  and hears "vvbo1.wav" (0x469f80, 0x477600).
- Traced: 0x469db0 runs first in the game frame (0x401290 at 0x401fef), before the keys (0x480870) and every
  object's step (0x425a20) - as the port already had it.

### Weapons and damage

- `src/combat.c`: hit points and damage, rebuilt from I76.EXE. The one damage function (0x45d7c0) and its record;
  structures part by part (0x430900: hit points from the SDF part table's +100, a collision quartered for class 2,
  a destroyed part straight under the object destroys the object - 0x42e920); cars' armour and chassis by the side
  hit (0x429eb0, 0x42bac0, values from VCFC +0x5d / +0x6d). Collision damage from hard ground hits (0x472890) and
  from cars and buildings meeting (0x42a7a0, 0x4306f0 via `col.c`). Not in: cars' internal components and their
  death (0x42bf90).
- Weapons: `defs.c` decodes GDF (GDFC, GPOF, ORDF), VCF WEPN and armour, VDF HLOC; `i76tool check` loads all 43
  GDF files and the 824 weapons of the 280 configurations. Each weapon runs the original's trigger, burst, gap and
  reload machine (0x458340) and fires through 0x458710 / 0x458f40; machine guns, cannons and the hand gun fly and
  hit (0x4609d0, 0x46a9b0). The player fires with `game_input.fire` (i76sim `-fire "t0-t1:mask"`); the computer's
  drivers do not fire yet.
- Script: `hpLesser`, `isShot`, `isAttacked`, `isRammed`, `whoShot`, `whoAttacked`, `whoRammed`, `destroy` (cars),
  `allBlgDead`, `allEnemyDead`, `isGroovesFault`. T01's second objective, "Blow up the Fireworks shack on the
  corner", can now be done: 19 hits of the 50cal (25 each) take its 450-point main part.
- `i76sim`: `-fire`, `-release t0 t1`, `-aim x z d` (a scripted gunner), `-combat` (every delivery of damage), and a
  combat report; `i76tool msn` shows where each path starts.

### Merge notes

- A destroyed part still blocks cars (a knocked-down sign holds a car as before); see ASSUMPTIONS.md.
- When a car hits a part through the faces or pole test, the part's damage is worked from the car's half of the
  contact, mirrored.

## 0.7.0 - cars, buildings, and the sky

- `src/col.c`: objects running into one another, rebuilt from I76.EXE - the pair loop (0x469db0, 0x469f80), the
  swept sphere test (0x46a1d0), box against box (0x479be0, 0x47a0f0, 0x476df0) and the walk over a building's
  parts (0x479db0) - with the other half of 0x472890 in `dyn.c`: two cars share their momentum and part at no less
  than 4 units a second. Cars no longer pass through each other or through box-class buildings.
- Not in yet: the finer tests for trees, open frames, signs and poles (0x47aeb0, 0x47b270) - those stay
  drive-through - and damage.
- The sky: the mission's sky texture as the original lays it out (0x407b40) - a square 100 units overhead that
  stays put on a 1,000-unit grid, the texture twelve times across, drifting - instead of a colour gradient.
- `i76sim -ram` (with `-chase`: drive into the target), and a count of collisions in its report.

## 0.6.0 - the body against the terrain

- `src/dyn.c`: the first half of the original's collision code - 0x47a8d0, which carries the four corners of the
  car's body through the step and finds where one goes into the ground, and 0x472890's answer to it: the velocity
  mirrored in the slope and cut down, a gentle touch pushed off, the car twisted about the corner that hit. Banks
  and canyon walls now stop cars.
- The corners and the body's height come from the vehicle file's COLP chunk, as 0x494720 and 0x471df0 use it (the
  height had been a guessed 1.5).
- Not in yet: the other half of 0x472890 (another object in the way) and what finds such contacts.

## 0.5.2 - teleport

- Script: `teleport` and `teleportOffset` as the original has them (0x40f0d0): the arguments are a speed and a compass
  angle; the port had been facing the car along the path instead.

## 0.5.1 - slopes fixed, two recovery behaviours

- Fixed: the terrain normal. The original picks which half of a cell to take the slope from by comparing the world
  coordinates less the cell indices (not the position within the cell), which on the retail maps always picks the
  same half; the port had been using the other half's formula - whose slopes come out negated - across half of
  every cell, so gravity pushed cars the wrong way there. Everything climbs and coasts differently now: Taurus
  reaches Seagraves in 2 min 47 s instead of 4 min 15 s.
- Drivers: behaviour 16 (rolling backwards in a forward gear: brake, wheel to the other lock) and 18 (no traction
  for four frames: back out and swing round), pushed on top of goto, follow, evade and race as in the original's
  table.
- `failAllObj`'s second argument is the reason the mission was lost (a line of the notepad file's failure list),
  not an objective to mark failed as the port had it.

## 0.5.0 - the original's drivers

- `src/ai.c`: the computer's drivers rebuilt from I76.EXE, replacing 0.4.0's placeholder driver - the behaviour
  table's dispatcher (0x40cc10), the speed and steering controllers (0x409cc0, 0x40a130) with the grip searches
  they use (0x474eb0, 0x474fb0), the skill tables, and the behaviours goto, follow, sit, guard, hide, evade, race.
- The route search (0x412db0) and what turns its result into a route: corner points, straight legs over open
  ground, and the roads' own lane points, 2.45 units in from the right-hand edge.
- Script: `evade`, `race`, `guard`, `hide`, `isAtFollow`, `setSkill`, `setAgg`, `setAvoid`, `toggleAvoid`,
  `setMaxAttackers`, `isAirborne`, `startCar`, `setLights`; `isArrived` and `goto`'s speed as the original has
  them (the speed is in the game's own units, not mph).
- The script drives the player's car while it holds the camera (T01's opening).
- Fixed: script entities that share a model were all resolved to the first one (the instance bits run through all
  eight bytes of the name) - A01's six drones were three.
- `i76sim`: `-script` (the script's action calls), `-watch <entity>`, `-fps <n>`.

## 0.4.0 - missions start to play

- The rest of the suspension code (0x470030): weight transfer, wheel travel through the original's spring filter,
  tipping about the wheels that stay down, the snap onto the wheel plane.
- Every vehicle on the rebuilt dynamics; a placeholder driver carries out the script's goto / follow / sit /
  teleport so other cars move (not the original's AI).
- Script: radio queue actions, cinematic cameras, isKeypress.
- Sound: samples (WAV, GPW), the radio queue, the engine loop with the original's pitch formula; `i76sim -wav`.
- The game's bitmap font and a heads-up text overlay; roads drawn as decals.
- Smacker cutscenes with the MechWarrior 2 port's decoder: `i76 -movie`, and a mission's intro when its file is there.
- Wheel slots read correctly (WLOC's "fitted" flag); `i76sim -chase` test autopilot.

## 0.3.0 - the original's vehicle dynamics

- `src/dyn.c`: the per-step vehicle code rebuilt from I76.EXE - 0x472360 and the functions under it (core, flight,
  drive and brakes, steering, forces and sliding, settling), the engine and gearbox, component defaults, the
  player's keyboard ramps. Replaces 0.2.0's stand-in car.
- Terrain as the original reads it: height, per-half-cell normal, surface type; the mission's surface table decoded
  (it is what 0.1.0 listed as undecoded "lighting / weather parameters").
- Gear selector and reverse keys in `i76`; `i76sim -trace` prints speed, gear, rpm, power, flags and surface.
- Confirmed from code what 0.1.0 assumed: 5 units per terrain cell, heights x 0.1.

## 0.2.0 - a mission runs

- `i76`: the game executable - loads a mission, runs its script, drives the player's car with a chase camera.
- `i76sim`: the same without a window, with scripted controls, for testing.
- Script world actions from the original's action switch: timers, objectives, mission end, distance tests, `isDead`,
  `isEqualId`, `setId`; radio calls logged.
- The player's car takes its mass, engine power and brake strength from the game's files; its motion is a stand-in
  until the original's dynamics are rebuilt.
- Component tables (`COMPNENT.CDF`), vehicle mass and component choices decoded; object flags (player vehicle) and
  team decoded; scene objects can move.
- Corrected: `t##` missions are the T.R.I.P. story and `m##` the multiplayer melee maps (0.1.0's README had them
  the wrong way round).

## 0.1.0 - first milestone

- Archive reader (ZFS, PAK / PIX), with loose-file overrides in ADDON and MISSIONS.
- Loaders for GEO, MAP, VQM / CBK, TMT, ACT, SDF, VCF, VDF, VTF, WDF, MSN and TER, each checked against every file
  of its kind on the retail CD1.
- The mission script interpreter and action table from I76.EXE; arithmetic and comparison actions.
- Reference software rasteriser, `i76shot` (PNG renders), `i76view` (SDL3 fly-around), `i76tool` (list, extract,
  mission and script dumps, `check`).

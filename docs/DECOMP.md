# What has been read out of I76.EXE

The retail executable: `I76.EXE`, 1,019,392 bytes, PE timestamp 16 March 1997, image base 0x400000, built with Microsoft Visual C++,
software rendering through DirectDraw (imports DDRAW, DSOUND, WINMM, smackw32, anetdll). The menus live in
`I76SHELL.DLL` (exports `ShellMain`, `ShellWindowProc`): decompiled as a reading aid, not read yet.

Control-flow recovery finds 2,445 functions in `I76.EXE`; all of them have been run through a decompiler as a
reading aid. That output is machine-generated from Activision's code and is not part of this repository - the port's
source is written fresh from what it shows. Addresses below are in the retail 1.0 executable.

## File loading

| Address | What it does |
|---|---|
| 0x484410 | open a mission: `<name>.msn`; the first letter sets the game mode (0x606e24: m = 1, t = 2, s = 3) - melee maps, the T.R.I.P. story, scenarios |
| 0x483ec0, 0x484300, 0x484390 | the BWD2 chunk walker: a table of { tag, handler, flags } per file type |
| 0x494d50 | find a mission file: `Addon\`, then `Missions\`, then the CD |
| 0x492c50 | an object or part name -> file name: clears bit 7 of all 8 characters, "null" = none, adds the extension |
| 0x492660 / 0x492570 | load / release a named resource (palette, tables) |
| 0x492fd0 | WRLD: palette, luminance and translucency tables, sky, notepad, backdrop, surface, overview map |
| 0x494c10, 0x494c80 | ZMAP (80 x 80 zone map; "zone number too large" check), ZONE (the .TER file, 0x8000 bytes per zone) |
| 0x492d20 | RSEG: a road, split into runs of at most 25 cross-sections |
| 0x494170 | OBJ: class 1, 8, 9 -> .VCF (0x485030); 2, 3, 4, 7, 10, 11, 12, 80, 82, 83 -> .SDF (0x494480); "spawn" / "regen" (0x4626f0) |
| 0x493c50, 0x493ed0 | SDF part tables: 120-byte records, groups (3, 2); parents by name; 0x47d700 attaches `<part>.geo` |
| 0x493c10, 0x493c90, 0x485b80 | VDF part tables: 100-byte records, groups (7, 4) |
| 0x487060, 0x4873a0, 0x487360 | VTF: the 78 paint slots by name (`V1 FT ` + `FT/BK/RT/LF/TP/UN.map` ...) |

## Mission script

| Address | What it does |
|---|---|
| 0x408400 | the FSM chunk: creates the script heap, parses (0x40bc60), links (0x40cb40) |
| 0x40bc60, 0x40bae0, 0x40b810, 0x40b9d0 | parse actions, entities, sounds, paths, machines, variables, code |
| 0x40bf40 | action name -> number (the 96 names in `src/fsm.c`) |
| 0x40ca80 | set up each machine's stack: arguments as references to variables, a zero, the start address |
| 0x40ebb0 | the interpreter: 14 instructions, at most 1,000 per run |
| 0x40d0d0 | the action switch (6,491 bytes): `set`, `inc`, `dec` (which increments - 0x40d368), `rand`, comparisons, and every world action |
| 0x40cc10 | the AI behaviour ("tactics") table runner the driving actions hand over to; "Ptable stack overflow" at depth 49 |

### Script actions read so far (cases of 0x40d0d0)

Arguments are references to variables; an entity argument indexes the script's entity table, a path argument its
path table, a sound argument its sound table.

| Action | What the original does |
|---|---|
| `set`, `setId` | *a = *b |
| `inc`, `dec` | *a += 1 (both) |
| `rand` | *a = rand() % *b |
| `true`, `false`, `isEqual`, `isGreater`, `isLesser` | the result flag |
| `startTimer` | *a = the clock in whole seconds (0x450e80, 0x496690) |
| `timeGreater`, `timeLesser` | (*a + *b) < now + 0.5, or > |
| `success`, `fail`, `reveal` | objective *a (from 1): 0x41f130, 0x41f1e0, 0x41f0b0 - state bits 1 hidden, 2 succeeded, 4 failed; a decided objective is left alone; `cnote.wav` plays |
| `successAll`, `failAll`, `failAllObj` | the mission ends *a seconds from now (0x5054b0), won or lost (0x5054b4); 0x41f280 |
| `cb` | radio: sound table entry *a, if it is set (0x46fa70) |
| `isWithinNav`, `isWithinSqNav` | (path, entity, distance): x and z only - inside a circle (0x40b010) or a square (0x40b060) around the path record's position (doubles at +0x40 / +0x50) |
| `isWithin` | (entity, entity, distance): 3D (0x40a9e0) |
| `isDead` | entity flag 0x200 (0x40af70) |
| `isEqualId` | the two entities are the same object |
| `attack`, `sit`, `goto`, `guard`, `follow`, `evade` | hand the entity to the AI table runner 0x40cc10 with a behaviour number (attack 0, sit 31, goto 22 with path and speed, follow 30 with target, distance and offsets) |

### Cameras, radio and sound

| Address | What it does |
|---|---|
| 0x452d00, 0x452d60 | `pushCam` / `popCam`: hand the view to the script and take it back |
| 0x452f10 | `camObjObj` (from, x, y, z, at): camera at the first object less the offset (hundredths, in its axes), looking at the second; kept 0.5 above the ground |
| 0x452d90 | `camObjDir` (from, x, y, z, 3 angles in hundredths of a degree): a matrix from 0x4518e0 in the object's frame |
| 0x453060 | `camPosObj` / `camTransObj` (path, height, speed, at): from a path, standing or travelling (curve 0x4533b0), looking at an object; 0x453050 `camIsArrived` |
| 0x480720 | `isKeypress` |
| 0x46fa70 | queue a radio clip with a priority; 0x46fd20 empties the queue (`killCB`); 0x40b630 `isCBEmpty` |
| 0x476240, 0x476310, 0x4761d0 | the engine loop: sample by engine row (table 0x4ddcf0: einp1, eihp, eishp, eisv, eitank, eimarx), frequency 8268.75 x (1 + (rpm - 1050) x 0.00020202) |
| 0x4764b0 | the ignition samples by engine health (tables 0x4ddb40 / 0x4ddbd0 / 0x4ddc60, 20 bytes a row: es*1 above 2/3 health, es*2 above 1/3, es*3 below, and a float: how long the ignition takes, counted down at +0x450 by 0x42b830) - 0x476510 plays it for the player's car only; not used by the port |
| 0x467260 | play a sample by name ("cnote.wav" on objective changes; effects are .GPW in the archive) - see "Placed sounds" |

### Placed sounds (0x467260 and the objects behind it; `sfx.c`)

A sound object (0x7c bytes, 0x477f00): +4 a descriptor copied from the caller (0x2c bytes: name, +0x14 flags, +0x18
frequency, +0x1c volume, +0x20 pan, +0x24 / +0x28 / +0x2c start / per-frame / end callbacks), +0x30 the parameters
(0x1c bytes: "GAS0", priority, instances, type, volume, random pitch, rate - the same block that heads a .GPW file),
+0x54 the DirectSound buffer, +0x58 its 3D interface, +0x5c the object it is at, +0x74 the shared loop's ask count,
+0x78 its state. The device (0x5e2ec0): +8 the 3D listener, +0xc sounds in the active list, +0x10 the voice limit,
+0x14 / +0x18 the two categories' levels, +0x1c the active list (by priority, highest first), +0x20 the parked list.

| Address | What it does |
|---|---|
| 0x468580 | (name, ent, x): 0x467260(name, ent or the player's car, x, NULL) |
| 0x4685d0 | the same with parameters of type 2 (a shared loop) |
| 0x468640 | the same with descriptor flag 0x200 (loud: minimum distance 100, and left where it started) |
| 0x4683c0 | the vehicle events (jump table 0x468538): 1 engine on, 2 off, 3 horn, 4 "vland.wav", 5 "vvcoll", 6 "vbcoll", 7 "vexplode" (5 - 7 by 0x468640), 8 "vmgun", 9 "vmissile", 10 / 11 "vskid" on (looped, once) / off, 16 "vcsign"; 4, 10, 11 for the player's car (flag 0x10) only |
| 0x467260 | (name, ent, desc, params): nothing for an empty name; with parameters not of type 1, nothing beyond 600 units (0x4681b0); a type-2 sound already at the object only counts the ask (+0x74); +20 priority when the object's root is the player's car; then 0x477f00 and 0x477690 |
| 0x4681b0 | (ent, listener, r): squared distance from the player's car (0x423fc0 -> 0x4d3b64, the record of the object with flag 0x10) against r^2, r 600 by default |
| 0x477690 | start: the sample's GAS0 header to +0x30 with defaults (0x467510: priority 50, instances 1, type 0, volume 100, random 0), the caller's over it (0x467580: priority added); +0x48 = the WAV's rate; the buffer (0x14 / 0xa2 caps: static, frequency, volume; 0xb2 with 3D when placed and 3D is there, 0xe2 with pan otherwise); 0x467d80 decides |
| 0x467d80 | 5 the category's level is 0; 3 out of range; as many of the name active as +0x38 allows: take over the first of lower priority (0x468280 0x100) - 6, try again - or 2 (not played); fewer active than the limit: 1; else the last (lowest) active of lower priority is parked (0x20) - 1; else 4 |
| 0x468280 | park (0x20 no voice, 0x40 out of range, 0x80 muted, 0x100 taken over): stop, to the parked list (0x467c10, which drops the object of anything but type 1) |
| 0x466b70 | once a frame: 0x468010 (parked loops tried again while the active list is under the limit - whatever 0x467d80 answers, they go back in), 0x4680d0 (active ones beyond 600 parked 0x40; parked 0x40 loops in range started again), 0x467a60 (listener), then every active one: not yet playing -> 0x467610; type 2 with no ask since the last frame -> stopped; finished -> freed; volume = +0x40, frequency = +0x48 (not when random is 1), the per-frame callback, 0x466ea0 |
| 0x467610 | start playing: type 2 count 1; volume and frequency (x 0x4dc748[rand % 10] = 0.8 .. 1.16 when random is set), the start callback, flags 0x1e0, 0x466ea0, Play looping unless type 0 |
| 0x466ea0 | frequency when flag 0x20; volume when 0x40: 0x5e2cc0[ftol(volume x 0.1 x the category's level)] (category 4: +0x18, else +0x14); pan for unplaced ones; 0x466fa0 for placed ones |
| 0x467170 | the volume table: [0] = -10000, [i] = 400 x log2(i / 100) hundredths of a dB |
| 0x466fa0 | the 3D buffer: position and velocity of the object (0x42e6d0, 0x425be0) - or the listener's, for the player's car in a cockpit view (0x4a847c); min distance 10 (100 with flag 0x200), max 400; flag 0x200: then let go of the object |
| 0x467a60 / 0x467f70 | the listener: the camera's position (0x4a85e8) and orientation (columns of 0x4a84c8), the player's car's velocity; distance and rolloff factors 1, Doppler 0.8 |
| 0x4761d0 | the engine's per-frame callback: frequency from rpm, flags 0x160 |
| 0x476240 | an engine: its sample (0x476310), type 1, priority 79 for the player's car, descriptor flags 9, callbacks 0x4761d0 |
| 0x4763b0 / 0x476480 | engine / horn off: the active object at the car let go (0x467480) |
| 0x476440 / 0x476420 | the horn by vehicle kind (table 0x4ddd6c: vhorn1 .. 6), once or as a shared loop (0x481d00, the player's key) |
| 0x4763e0 | `setSiren` (case 82 via 0x40b740): "aps2.wav" at the object, or off |
| 0x458710 | a shot's sound at the gun: shared loop for family 5 (flame) and family 2 of index not 3 - 6, else 0x468580 |
| 0x430900 | a structure going up: its SDFC sound, or for "null" event 7 |
| 0x472890 | a hard ground hit: "vtcoll.wav" at the car |
| 0x44d660 | the options' defaults: 0x5e14de 3, 0x5e14df 5 (effects), 0x5e14e0 10 (the radio's category), 0x5e14e1 8 voices |
| 0x46e980 | the surfaces' tyre table (0x4dd2a0, 0xe4 bytes a surface: tskid1 - 4, tturn1 - 4, vcd* ... loaded by 0x47dfc0) - the tyre sounds; not read further |

## Vehicles

The vehicle record (0x50c bytes, entity +0x70) is allocated and defaulted at 0x429210 and finished at 0x471df0.
`src/dyn.h` names its fields with their offsets. Flags at +0x454: 1 engine on, 2 sliding, 4 airborne, 0x200 just
landed, 0x800 nitrous (power x 5), 0x1000 arcade sliding model (set on every vehicle at 0x471df0; `TOGGLE_ARCADE_MODE`
is a debug key), 0x2000 grip fading, 0x8020 dead / disabled, 0x10000 player assist.

| Address | What it does | In the port |
|---|---|---|
| 0x42e620 | is this the player's vehicle: entity flag 0x10 (the OBJ record's u16 at +96) | `game.c` |
| 0x4852a0 | VCFC: body (0x4855a0), paint (0x4855e0), three wheel sets (0x485df0), components (0x488110: engine, suspension, brakes), armour | `defs.c` |
| 0x4856b0 | VDFC: mass to +0xa4, drag coefficient to +0x120 | `defs.c` |
| 0x487e50 | COMPNENT.CDF records - values into the component objects, weight added to +0xa4 | `defs.c` |
| 0x4931e0 | WRLD's surface table to 0x5e3020: 8 x { friction, rolling resistance, roughness, ?, damage per second } | `msn.c` |
| 0x491f00, 0x491bf0, 0x48e380 | terrain height (bilinear), normal (per half cell), surface type (top 3 bits of the word) | `msn.c` |
| 0x477290 | ground under a point: drivable structure surfaces (list at 0x5773bc), else the terrain | `ground.c` (see "Drivable structure surfaces") |
| 0x429c70 | a vehicle's frame: steps of at most 0.05 s; controls (0x42b830) then dynamics (0x472360); a coarse step (0x473440) for cars far from the camera | `game.c` (no coarse step) |
| 0x481d00 | the player's keys: throttle up adds (1 - t/3) x 0.4 a frame, down takes (1 - t/3) x 0.5, steering is sqrt(t/3), t the seconds held (up to 3); gear selector, reverse, handbrake | `dyn_keys`, `game.c` |
| 0x472360 | one step (see `dyn.h`) | `dyn_step` |
| 0x46fe20 | settling test; a car at rest on its roof is destroyed, or righted for an assisted player | `settle` (no destruction) |
| 0x473600 | the core | `core` |
| 0x474400 | flight and landing: airborne when the ballistic step ends more than 0.5 above the ground | `flight` |
| 0x474bf0 | drive / brake acceleration. Drive: power / mass / speed, capped at friction x load x rear grip / 4 - past the cap the tyres spin and the car is "sliding". Brakes: strength x 8, capped by all four wheels | `drive` |
| 0x4759b0 | steering: yaw rate = steer x speed / (2 x wheelbase), limited to 7.84 x grip / speed (friction-based with assist); grip fades from the soft limit to twice it, then lets go | `steering` |
| 0x475100 | rolling resistance (surface x wheels x load / 4), drag (+0x120 x speed^2 x 0.1), gravity along the slope (0x451740), sliding friction | `forces` |
| 0x4754a0 | arcade sliding: friction against the sideways part of the motion | `forces` |
| 0x475570 | per-wheel sliding friction with yaw torque (when flag 0x1000 is off) | `forces` |
| 0x42f640, 0x42f4c0 | engine and gearbox: rpm = ratio x speed x 126.8 + 850 (ratios 1.67, 0.96, 0.67; idle 1050); power = peak - peak / 3500^2 x (rpm - 3500)^2; upshifts at 62 and 106 km/h, downshifts by throttle and speed | `engine`, `gearbox` |
| 0x42f330, 0x42f460, 0x42faf0, 0x4303b0, 0x430530, 0x4304f0 | component defaults: engine (300 kW until loaded), wheels (grip 1, rolling 1), brakes (strength = 2300 / mass outside multiplayer), suspension | `dyn_init` |
| 0x470030 | ride height and body attitude: lift along the normal by the deepest wheel, tip toward the plane of the wheel contacts at up to pi (pitch) and pi/2 (roll) rad/s about the wheel that stays down (pivot table at +0x488), snap when within reach; weight transfer 0x470ca0 (-0.008 x acceleration along and across the car), wheel travel 0x42ffb0 with a spring filter 0x453df0 / 0x453ea0 (0.7, 15) and an 8 x 8 bump table at 0x4a5ba8 scaled by the surface's roughness | `attitude`, `wheel_step` (no roof case, no bumps) |
| 0x472890 | collision response between vehicles and with structures ("vtcoll.wav") | no |
| 0x42a5d0 | damage from driving on a damaging surface above 7.65 m/s | no |

Things the code does that are worth knowing:

- **Terrain normals.** 0x491bf0 has two formulas, one per half of a cell split along its diagonal: the first gives
  (-dh/dx, 1, -dh/dz) normalised, the second gives the two horizontal terms with the opposite sign. Which one runs
  is decided by `x - cx < z - cz` with x and z the WORLD coordinates and cx, cz the cell indices (0x491c16 -
  0x491c3a) - not the position inside the cell. On the retail maps z (35,000 - 51,000) is always far larger than
  x (0 - 12,000), so the first, correct formula runs everywhere and the second is dead code in practice. (Up to
  0.5.0 the port chose by the position inside the cell and so used the negated formula in half of every cell.)
- **Coasting.** There is no engine braking: off the throttle, only rolling resistance and a very small drag slow a car.
- **Launches.** From rest the engine's push exceeds the rear tyres' grip, so every full-throttle start is wheelspin
  until about 35 mph in the V-10 Piranha.
- **Keyboard throttle** steps are per frame, not per second, so they depend on the frame rate.

## The computer's drivers (0x408000 - 0x41e000)

One entry point: **0x40cc10(car, target, behaviour)**. The script's driving actions end there (0x40d0d0: attack 0,
sit 31, goto 22, guard 32, follow 30, evade 24, hide 33, race 26), every frame, because scripts repeat their orders;
with no script (0x408e20) every car is sent at the player with behaviour 0. 0x409020 is the drivers' frame: it runs
the script (0x40ef00) and afterwards drops a route search nobody continued.

**Behaviour table, 0x4a9400**: 34 rows of 4,948 bytes, static data.

| Offset | |
|---|---|
| +0x00 | the row's own number |
| +0x04, +0x08 | run (every frame), enter |
| +0x0c | count, then up to 11 function pointers (not read: looks like the row's sensors) |
| +0x38 | count of pushes, then pairs (condition, row to push) |
| +0x8c | count of endings, then records of 472 bytes: condition, then its name as text |
| +0x1300 | leave |

Each car keeps a stack of 50 rows (+0xa874 of its driver record, depth at +0xa93c, target at +0xa944). A call:
restart if there is no stack, or the base row is not the one asked for (combat rows 0 - 15 except 7 count as one
kind), or the target changed; otherwise pop every row whose ending holds (the base row is re-entered instead);
run the top row; then push and run while a push condition holds.

| Row | Run | Enter | Pushes | Endings |
|---|---|---|---|---|
| 1 - 5, 8, 9 | combat (0x41c0a0 ...): nothing selects them (0x40cc00 returns 6) | | 28, 29, 20, 16, 17, 18 (+7) | clsnDmg, timeUp, termRW ... |
| **6** attack | 0x417c00 | 0x417b00 | 28, 29, 20, 16, 17, 18, 7 | clsnDmg, timeUp, termRW |
| **7** slide | 0x41a760 | 0x41a6f0 | | clsnTime |
| 10 - 15 | 0x41c6b0 ... | | | timeUp, termflee, termRock |
| **16** rolling backwards | 0x4184b0 | 0x418460 | | termRev |
| 17 | 0x419210 | 0x419070 | 18 | clsnTime |
| **18** no traction: back out | 0x418660 | 0x418500 | 19 | termBK, clsnTime (leave: 0x418ad0) |
| 19 | 0x418d70 | 0x418ce0 | | clsnTime |
| **20, 21** to a far target | 0x41d4a0, 0x41d650 | 0x4194f0 | 21; 16, 17, 18 / 29, 16, 17, 18 | termTF, termSrch / termTF, termFllw |
| **22** goto: search | 0x41d4a0 | 0x41d1c0 | 23 when found; 16, 17, 18 | termSrch |
| **23** goto: follow the route | 0x41d650 | 0x41d620 | 16, 17, 18 | termFllw, termSrch |
| **24, 25** evade | 0x41d4a0, 0x41d760 | 0x41d1c0, 0x41d730 | as 22, 23 | as 22, 23 |
| **26, 27** race | 0x41d4a0, 0x41d2e0 | 0x41d240, 0x41d620 | as 22, 23 | as 22, 23 |
| **28** wait your turn | 0x419730 | 0x4195f0 | 16, 17, 18 | termOndk (leave: 0x419910) |
| **29** lost to a jammer | 0x418220 | | 16, 17, 18 | termJam |
| **30** follow | 0x41a0a0 | 0x41a070 | 16, 17, 18 | |
| **31, 32** sit, guard | 0x40a580 | | | |
| **33** hide | 0x40a580 | 0x40a600 | | (leave: 0x40a620) |

Bold rows are rebuilt in `src/ai.c`.

**Controls.** 0x409cc0(car, speed): the acceleration that reaches the speed within the frame (x the throttle skill
when positive), less drag and rolling resistance, divided by what the engine (power x 1/mass x 1/speed) or the
brakes (strength x 8) can give; capped at 0.75 + skill/4 and at 0.9999 of the largest throttle that does not spin
the tyres (0x474eb0: six halvings against the drive force). 0x40a130(car, heading): the heading error x the
steering skill, divided by the yaw one unit of wheel gives in a frame (speed x dt x turn, or the tyres' limit),
capped by 0x474fb0. 0x40a500: brake as hard as the tyres hold. Skills (0x40b380): steering 1, .8, .6, .5, .4;
throttle the same; two more for shooting. A new driver has the worst (0x40fb20).

**Goto.** The driver record holds the path (+0x88, wanted +0x8c), the point being driven to (+0xa0), the script's
speed (+0x80, the game's speed unit), the search state (+0x84) and the route: up to 2,000 nodes of 20 bytes at
+0xb0 (x, z, on-road, link), index +0xa8, count +0xac. 0x412db0 searches a grid of 10 units from the car to the
path point: a step costs 0.5 on surfaces 2 - 4 (roads) and 6, 7, 15 elsewhere, 1,000,000 more on a blocked cell
(terrain bit 12, 0x48e280) when the driver avoids (+0x9d14), x 1.41421 diagonally; the estimate is the octile
distance in world units; 100 expansions a call, 1,000 nodes in all (0x58dcf0), one car at a time (0x409a30). The
result goes through 0x411850 (corner points), 0x412030 (straight legs off the road), 0x410e40 and 0x4116a0 (runs
along one road become that road's lane points: 0x411310, 0x410b20), 0x411a20 (links) and is stored by 0x411fb0.
0x40f4d0 walks the route (a node is passed once the car is level with it; a path point is reached within 40
units; the last one sets +0x9c, which isArrived reads and clears) and 0x40f6d0 gives the heading 11 units ahead.

**Follow** (0x41a0a0): the place is the target's position plus (x right, z ahead) in the target's frame
(+0xa980, +0xa984); within 2.5 of it sets +0xa988 (isAtFollow). Speed: the target's plus a share of the gap, the
cruising speed (+0xa994, 0x409be0) or 5 under the target's when turning hard, 1000 beyond 150 units.

**Roads** (0x492d20): each RSEG is cut into pieces of at most 25 cross-sections on one list (0x4eb6f8): +0 the
RSEG's number, +4 / +8 next / previous piece, +0xc set on an RSEG's last piece, +0x10 type, +0x14 count, +0x28
the points (left xyz, right xyz). 0x490f80 finds the nearest right-edge point.

## The drivers' combat (rebuilt in `src/ai_combat.c`)

**Dispatcher (0x40cc10), the parts the earlier reading left out.** Before anything it re-registers the target
handle at +0xa9b4 (0x41f6f0 / 0x41f440 / 0x41f890 on 0x4a8908; a target that no longer resolves brakes, 0x40a500),
asks 0x417a10 (returns 1) and refreshes the weapon list when +0xa714 is set (0x408c40). Restart rules: no stack;
0x409b80 (the player's own car while [0x505490] is 0); a combat behaviour (byte tables 0x40d030 / 0x40d04c /
0x40d068: 0 - 6 and 8 - 15) when the base row is not one, or a non-combat one when the base is combat or differs;
or a new target. The row for a combat behaviour - at a restart and when the base row's ending re-enters it - is
0x40cc00(car, target, behaviour, ending), which is `mov eax, 6`. Tail: unless the target is the car itself,
behaviour 30 fires at +0xa990 (the leader) when +0xa98c is set, anything else fires at a non-null target:
0x40f410(car, driver, target).

**Row 6** (attack): enter 0x417b00 - +0xa82c = now + 20 + rand() % 15 (the rand first), +0xa998 = the target,
handbrake (+0xf0) off, selector 3, direction 1, +0x80 = 35. Run 0x417c00 = 0x41e0d0(car, target, 1, 0). Pushes in
order: 0x4198c0 -> 28, 0x419930 -> 29, 0x419450 -> 20, 0x4183a0 -> 16, 0x418e70 -> 17, 0x4189c0 -> 18, 0x41a580 -> 7.
Endings: 0x417ad0 clsnDmg (+0xa6d8 == 0x505518), 0x418260 timeUp (now > +0xa82c), 0x41a7b0 termRW (a target that is
not a vehicle, within its +0x90 - or its first child's when +0x5c is 0 - plus 35, in x and z). The row's +0x0c list
(0x417a10, 0x417b90, 0x41a010) is read by nothing found.

| Function | What it does |
|---|---|
| 0x4198c0 | the target is the player (0x423fc0) and 0x4098f0 says no |
| 0x4098f0 (car, target) | 1 for a target that is not a vehicle; else counts the live cars (flag 0x20 clear), not the car and not the target, whose +0xa998 is the target, over the eight team lists (0x505460 counts, 0x4edc30 + 0x100 t); 0 once the count reaches the TARGET's +0xa948 |
| 0x40cbb0 (aggression, stack) | depth -1, and +0xa948 = 1 (stack +0x11c); called by setAgg and the car set-up 0x408510 - so every car allows one attacker. +0xa818 (aggression) is read only by 0x408510 and row 14's 0x418090, which nothing reaches |
| 0x419930 | while [0x505458] (0x421e30 of the player's car: its flag 0x40000) is 0: +0xa94c = now, 0. Else the car whose turn it is (0x4099e0: [0x505448] counts askers, [0x50544c] the turn, [0x50545c] taken; 0x409020 resets them) looks (0x413570) and sets +0xa94c when it sees; 1 when +0xa94c + 5 < now |
| 0x419450 | class 9: x-z distance > 720; target not a vehicle: > 200; else |dy| > 30, or 3D distance > 180 |
| 0x41a580 | not class 9, target a vehicle; rand() % (ftol((1 - +0xa820) x 40) + 8) == 0; speed +0xac >= 12; hold = the four wheels' +0xc x 7.84; yaw = steer / speed x hold if turn x speed^2 > hold, else turn x steer x speed; |yaw x speed| > 13 |
| 0x413570 (car, target) | the ground (0x45cfd0, unit steps) from 1.5 above the car to 1.5 above the target, then every object that is not a vehicle and not the target: sphere (0x46a1d0) then shape (0x476610, margin 3); 1 when nothing is in the way |

**0x41e0d0 (car, target, mode)**: my heading (0x422020), bearing to the target (0x423220); its eighth from my nose
(0x42e500: d = bearing - heading, + 2 pi if negative; d > 15 pi / 8 ? d - 15 pi / 8 : d + pi / 8; floor(d x 4 / pi)).
For a vehicle target its heading and its bearing to me give my eighth from its nose - 4 when it slides (+0x454 & 2)
or is not a vehicle. Distance band (x-z): < 9, < 24, < 60, < 200, beyond. The move is the signed byte at
0x4d2f20 + ((mode x 5 + band) x 8 + mine) x 8 + his; modes 0 - 4 are used (calls with 0, 1, 2, 3, 4). Moves: 0 / 2
cruise (0x409c90: 10 for class 9, else +0xa994) at heading -/+ pi/4; 1 / 3 the same at 1000; 4 0x41d900; 5 0x41ddf0;
6 0x41df40(heading, distance); 7 full speed at heading -/+ pi/4 by the sign of its nose's angle to me (the sense
flips with whether I point within pi/2 of it); 8 0x41d900 then brake within 24 and 0.19 rad; 10 / 11 full / cruise
straight on; 12, 13 nothing; 14 as 8 within 140 and 0.1; others print 0x4d36a0.

| Function | What it does |
|---|---|
| 0x41d900 pursue | lead: my velocity + my forward axis x the first forward weapon's projectile speed (+0xa6f8, +0xa738 record +0x14) when there is one; t = 0x4139f0 clamped 0.01 .. 5; aim at 0x413810(target, t); gap = |d| - 20 (>= 0). Speeds as follow (0x41a0a0) with 20 off the gap: standing target - stop under 4, else (gap - 1) x 0.3; moving - 1000 over 150, half its speed under 1, its speed + (gap - 2) x 0.7 over 50, + (gap - 1) x 0.4; turning hard (steer >= 0.4) - cruise from 100, 0.75 of its speed when it is ahead the same way and behind me, its speed - 5 when closing. Not a vehicle: straight at it, the target speed local never set |
| 0x41ddf0 charge | full speed at 0x413810(target, 0x4139f0 clamped 0.01 .. 5), no lead |
| 0x414db0 (out, car, target) | t = |d| / (speed + 25) clamped 0.4 .. 1.75; V = (0x413810(target, t) - me) / t; R = V (1 - 25 / |V|) over 25, V x 1000 near 0, else V x speed / |V| x 0.9; R if my velocity . R > 0, else V |
| 0x41df40 alongside | steer along 0x414db0 (heading kept when it is ~0); standing target: within 0.19 of it stop under 60, else (dist - 60) x 0.2, else cruise; moving: cruise while |throttle| > 0.4, else |V| |
| 0x413810 (ent, t, out) | a vehicle turning at yaw rate c = +0xcc (|c| >= 0.05): on its circle - A = direction x (c > 0 ? -1 : 1), r = speed / |c|, phi = ((t + 0.09) c - pi/2) A, the centre r A along its right axis, the point (r sin phi, 0, r cos phi) in its frame (0x452740); else straight on for t + 0.09; anything else stays |
| 0x4139f0 (p1, v1, p2, v2) | (v2 - v1).(p1 - p2) / |v2 - v1|^2, 1e7 under 0.01 |

**Rows 7, 20, 21, 28, 29.** 7: enter 0x41a6f0 - steer to -1 if negative else 1, handbrake on, +0x9d34 = now + 0.5,
+0xa97c = 1; run 0x41a760 - handbrake off after the first frame, 0x40a410 (throttle + (0x474eb0(1) - throttle) x
+0xa81c, at most 0.75 + skill / 4); ends clsnTime. 20: enter 0x4194f0 - handbrake off, the driver's own path record
(+0xc, point at +0x60) set to the target's position, +0x8c = it, +0x80 = 35, +0x84 = 2, 0x40f6a0 (+0xa0 = 0, +0x88
= the path, +0xa4 = its count, +0xa8 = 0; +0x9c is not cleared), direction 1, selector 3; run goto's search; push
21 when found; ends termTF (0x4195a0: 3D distance <= 180, 720 for class 9) and termSrch. 21: goto's route
following, no enter, pushes 29, 16, 17, 18, ends termTF, termFllw. 28: enter 0x4195f0 - forwards, +0xa998 = 0,
+0xa82c = now + 3 + rand % 5, +0xa9a0 = 0 within 30 else rand % 2 (0x409a90 returns 0); run 0x419730 - within 50
way 0, beyond 160 way 1 (+0xa82c = now + 4 + rand % 5 each frame), between them the way flips when +0xa82c passes;
way 0: 0x41c250 ? 0x41c6b0 : 0x41e0d0 mode 4; way 1: 0x41c250 ? 0x41c3a0 (-> 0x41ba90) : mode 2; leave 0x419910
(+0xa998 = target); ends termOndk (0x4198f0). 0x41c250: not class 9, the target a vehicle on surface 2 - 4
(0x419fd0), both nearest road pieces (0x490f80 into +0xa96c) of one RSEG. 29: run 0x418220 (speed 10, heading + 1),
ends termJam (0x4199a0: seen within 5 s, as 0x419930).

**Firing.** 0x40f410(car, driver, target): for each weapon k of the list (+0xa718 count, +0xa71c weapon ids,
+0xa738 records of 32): 0x458980 (the weapon is the car's), 0x4551d0 (the gun's world matrix, 16 dwords as an
entity's), and if 0x413b10(car, target, +0xa828, +0xa824, k, list, record, matrix) then 0x455350(weapon, 1). The
list: 0x454f80 (the car's weapon set at 0x566950, 0x2c8 each: one weapon per group, +0xa8 + 0x58 g), 0x455080 per
weapon (record +0 type +0x50 = GDFC index, +4 type +0x54 = family, +8 damage, +0xc life, +0x10 type +0x7c, +0x14
0x458f10(kind) = the projectile type's +0x34 = ORDF +4, +0x18 / +0x1c the hardpoint's +0x58 / +0x64 = its type);
0x4089d0 keeps in +0xa6f4 / +0xa6f8 the ones not of hardpoint type 3 whose forward axis is within 0.96 of the car's
(driver +0 points at the entity's matrix, 0x408510), and aims turrets (0x456810). 0x413b10 switches on the family:

| Family | Test |
|---|---|
| 1, 2, and 4 with index not 1 - 3 / 11 - 13 (0x41461d) | rand % 1000 three times summed must not exceed +0xa828 x 6000; shot velocity = gun axis x record +0x14 + my velocity; t = closest approach of the shot (from the gun) and the target (its velocity; 0 if not a vehicle) + (rand % 1000 - 500) x (1 - +0xa824) x 1.1 x 0.0005, >= 0, < 4; miss = |gun + shot v t - (target + its v t)| (0x414d50); within 3 (x-z distance under 12), 6 (under 25) or 10 of a vehicle (x 0.7 for family 4), 20 of anything else; 0x413570; then every vehicle of my team (+0x10 & 0x70000) within 100 in x-z, not me nor the target: where the shot passes it (closest approach, >= 0, < 4) within 8 refuses unless it is within 8 of me, and then within 2; no player car (0x423fc0) refuses |
| 3 (0x413b64) | mortars: index 3 by chance (rand sum vs +0xa828 x 3500) then a ballistic test; 0 - 2 with tables of 0.3 / 0.25 / 0.4, 80, 400 / 150 - not rebuilt |
| 4, index 1 - 3, 11 - 13 (0x413fd7) | guided rockets - not rebuilt |
| 5 (0x414288) | within 20 (3D), and the gun -> target direction (scaled by 1 / the car-target distance) . gun axis > 0.6 |
| 6 (0x4143f4) | droppers: target a vehicle, the car not class 8, direction >= 1, not a class-1 target in the air; the target not ahead along my velocity; t = x-z distance / its speed (9.9 when standing), at most 7; 0x413810(target, t) within 2.5 of me |

**nearestEnemy (0x409590)** (entity, variable): over the team lists, skipping team 0 unless 0x461900 or 0x407370 is
set (both 0 in a story mission) and the entity's own team (+0x10 >> 16 & 7), the live car (flag 0x20 clear) nearest
in x-z; the variable gets its index in the script's entity table (added there, 0x41f440, when missing); with none,
the table's next slot is cleared and the variable gets that index.

## Collisions

0x472890(car, dt) opens every vehicle step (0x472360 does not look at what it returns). The contact record is
at vehicle +0x38: +0 set, +4 the other object (0 for the ground), +8 the other's mass and (+0x20) velocity, +0x44
the time into the step, +0x48 the point of the body that touched, +0x54 minus that point's velocity, +0x60 the
surface normal. With no contact recorded it calls **0x47a8d0**, the body against the terrain: the four points at
vehicle +4 are moved along their own velocities (0x471bb0) in up to seven pieces of the step (speed x dt + 1), and
the first to go under the ground (0x491f00) is traced back to the surface by halving. Vehicle flag 0x10 marks
"touching": a contact found while it is already set waits a step before it is answered.

The answer for the ground: v' = (v - 2 (n.v) n) x k, with k = 1 - 0.75 ((n.v)/speed)^2 held to 0.25 .. 1; if
|v'|^2 <= 16 and the car is upright and on the ground, v' = 4n instead; over 16 it is a hit ("vtcoll.wav", damage
through 0x45d7c0); an upward v' over 1 is cut to a fifth. The turning rates get (n x r) x speed x 0.1 x the yaw
gain (+0xb4) - r's height left out - held to pi/2, pi and pi/4. Then the car is moved by v' x dt and turned.

The four points (0x471df0) come from the vehicle file's COLP chunk - twelve numbers: four lengths nose to tail,
four widths, four heights roof to floor - which 0x494720 stores turned round: the points are the corners of the
outer widths and lengths at the mean of the two inner heights, and vehicle +0x34 is the greatest height.

**Objects against objects.** 0x469db0, once a frame: for each moving object (list 0x57717c) its reach - the
bounding sphere (object record +4 centre, +0x10 radius) swept along its velocity, in x and z - then every pair of
moving objects and every moving object against every fixed one (list 0x577180) through 0x469f80: reaches overlap,
spheres come within touch during the frame (0x46a1d0), then by the second object's kind (+0x14): 1 box against
box (0x479be0), 3 the object's parts (0x479d10 -> 0x479db0). 0x46b480 gives the kinds by class: 1, 9 a box from
COLP (0x47a810: outer widths and lengths, second-lowest height to roof); 2, 7, 8, 10 parts as boxes (part flags
0x2000); 3, 11, 12 parts by 0x47aeb0 (0x3000); 4 parts by 0x47b270 (0x5000); anything else nothing.

Box against box (0x47a0f0): eight points round the first box's waist - corners and side middles at mid height -
each with its own velocity less the other's, taken into the other's frame and run against its box (0x476df0: slabs
in x, z, y; a point already inside does not count); the earliest wins. If none, the boxes swap roles. Each object
gets a contact record naming the other (0x425d20 -> the class's function; cars: 0x42a7a0 copies it to +0x38).
0x46b340 picks the sound.

0x472890 for another moving object: c = (m1 v + m2 u) / (m1 + m2); d = v - c; w = -(d.n) n + d/2, or 4n if
|w|^2 < 16; v' = c + w. The twist uses the relative velocity (+0x54) in place of the normal, over r.x^2 + r.z^2.
For a fixed object: as for the ground.

**Parts' kinds and shapes** (colfine). 0x494790 makes a part's entity from its 120-byte SDF record: +8 the
rows, +0x2c the position, +0x40 a centre (entity +0x84), +0x4c a radius (+0x90), +0x50 half extents (the box
+0x94 .. +0xa8 = centre -/+ half), +0x5c the class (+0x6c, through 0x425700), +0x60 the flags (+0x10). In every
retail SDF the box is the box round the model's vertices and the radius the farthest vertex from the origin (one
exception: AK1_FIR2 in akwreck2, 10 against 13.04). 0x46b480 picks a default kind by the object's class (table
0x46b508: 1, 9 -> 0x46b950; 2, 7, 8, 10 -> 0x2000; 3, 11, 12 -> 0x3000; 4 -> 0x5000; 5, 6 none) and 0x46b830
walks the parts with their matrices: a part's kind is its own flags' (& 0xf000) if not 0, else the default; 0x1000
(none) if it is 0x1000, its class is 55, its flag bit 0 is set, or it has no intact model (0x47dc70). For 0x3000
parts with more than two vertices 0x478e70 builds the face list at +0x80 (0x479020 frees an old one): u32 count,
the vertices taken into the world (0x452740 with the part's matrix times its parents'), then for each face of
three or more corners, put at the front of the list: corners, the normal turned into the world and negated (GEO
normals face inward; this one faces out), the offset first-corner . turned normal, the corner indices, next at
+0x18. The flag assignments 0x46b830 makes for a missing list are overwritten by its last step: the part stays
0x3000.

0x479db0, per part: its sphere is round the part's origin (the matrix's position) with radius +0x90, against the
moving object's (0x46a1d0, reach = the two radii); then 0x2000: 0x47a0f0 both ways with the part's box; 0x3000:
**0x47aeb0**; 0x4000 / 0x5000: **0x47b270** with 1.0 / 0.75; then the part's children; the first to touch ends
the walk. The moving object's record (0x479d10, built once per pair): +0 sphere centre, +0xc velocity, +0x18
radius, +0x1c entity, +0x20 box lo, +0x2c box hi (0x47a810), +0x38 its matrix.

0x47aeb0: the box's four corners (lo.x, mid.y, lo.z), (hi.x, mid, lo.z), (hi.x, mid, hi.z), (lo.x, mid, hi.z) are
taken into the world with their velocities (0x471bb0) and each is run through the face list (0x479070: the
smallest time from 0x479160, not negative); the earliest corner wins. The moving object's half: +4 the part, +0x44
the time, +0x48 the corner, +0x54 minus its velocity, +0x60 the face's normal; the part's half: the corner's
point of contact taken into the part's space (0x452910), its velocity, the normal negated. 0x479160: d = n . v must
be <= -0.0001 (moving into the face's front), a = n . p + offset must be > 0, t = -a / d no more than the frame's
dt, and p + v t inside the face (0x479290: dropping the axis the normal leans on most - y: 0x479340 (x, z), x:
0x4798c0 (y, z), else 0x479600 (x, y)). The inside test: the corners must lie on both sides of the point in both
directions (<= / >=), then each edge (last corner to first, then backwards) that crosses the line is put left or
right of the point - one on each side is inside, two on one side outside; on an edge, or a level edge through the
point, is inside.

0x47b270(moving, part, scale, part matrix, halves): the part's centre (+0x84) taken into the moving object's space
(the part's matrix times the inverse of the mover's), the mover's velocity (0x425be0) taken into its space and
negated, and the mover's box at +0x20 grown in place by +0x90 x scale on every side - the growth stays in 0x479d10's
record for the pair's later parts - then 0x476df0 (point against box, last argument 0). The mover's half: +0x48
the normal of the face entered in its own space (where the other tests put the touching point), +0x54 minus its
velocity, +0x60 that normal in the world, negated; the part's half: the normal negated, the velocity, the world
normal.

0x469f80 after a touch: if a half names a part of class 11 - 13 (0x477600) and its normal's y is over 0.3, the
pair only plays "vvbo1.wav" (0x4dc8c0) at whichever of the two is a vehicle - no sound from 0x46b340, no halves
handed out (0x425d20). 0x479b80 dispatches by the second's kind: 1 box (0x479be0), 2 always touching (no halves),
3 parts (0x479d10). A half handed to a structure (class 2 and 4 rows of 0x4d3c20, +0x24: 0x4306f0) goes to 0x45d7c0
(damage).

The frame (0x401290, game state 5): 0x469db0 at 0x401fef, then 0x480870 (keys: 0x481d00), ..., 0x425a20 (each
object's class +0xc function - vehicles 0x429c70 -> 0x472360 -> 0x472890), 0x425b00 (+0x10).

## Drivable structure surfaces (0x477290)

**The list** (0x5773bc, singly linked: +0 next, +8 the object's collision record). 0x469c10, at every object's
creation (after its collision kind, 0x46b480), calls 0x477200: if the object's class is 11 - 13 (0x477600) and
0x4774e0 leaves its record's face list (+0x18) non-empty, the record goes on the front of the list (0x450db0).
0x4774e0 runs 0x477510(entity, record, class == 12): through the entity tree from the object's entity (+0x64 first
child, recursively; +0x60 next sibling), every entity with a world face list (+0x80: built by 0x46b830 / 0x478e70
only for parts of collision kind 0x3000, i.e. 3, 11 and 12 objects by default, or a part's own flags) - and, for a
class 12 object, only entities of class 13 - gives its faces to 0x477570. 0x477570 takes each face of that list whose
plane's second number (face +8, the world normal's y, out of the model) is over 0.4 and puts a node in front of the
record's list: +0 the face, +4 the world vertex array (+0x80 +4), +8 next. Class 13 objects get no collision kind
(table 0x46b508 stops at 12), so they never have faces and never go on the list. 0x469cd0 (a record's removal; called
from 0x42b830, 0x4314a0, 0x431840) calls 0x477240, which takes the record off the list and frees its nodes (0x4775c0).

**The query** 0x477290(x, y, z, &height, normal or 0). Two candidates start at -1e30 (0xf149f2ca): "near" and
"below". For each listed record: its circle (0x424250: the record's centre +4 through the entity's matrix, x and z,
radius +0x10) must hold (x, z) (r^2 < dx^2 + dz^2 skips it); 0x477620(x, z, record, &h, &n) walks the record's
nodes and stops at the first whose face holds (x, z) seen from above (0x479340, the same test col.c rebuilds:
corners on both sides of the point in x and z, then one edge crossing on each side of the point is inside, two on
one side outside, on an edge inside), h = -(a x + c z + d) / b (0x479140, the face's plane at +4), n = (a, b, c).
Then: while "near" is unset, if y > h and below < h, below = h; and if h + 3 > y and h - 3 < y and near < h, near =
h. At the end near if set, else below if set, else the terrain (0x491f00 height, 0x491bf0 normal). The terrain is
never compared with the structures: a structure surface below the point wins over higher terrain.

**Who asks.** 0x472360 (the step's ground and normal), 0x42ffb0 (each wheel), 0x474400 (flight and landing),
0x471df0 / 0x42fe30 (set-up), 0x475b40, and 0x431de0, 0x459e40, 0x45bca0, 0x45d710, 0x45e720, 0x45f390 (not read).
**0x47a8d0**, the body points against the ground for 0x472890, asks 0x491f00 / 0x491bf0 only: on a bridge deck the
body never touches it - the wheels and the flight carry the car. The "vvbo1.wav" case of 0x469f80 (a half naming a
part of class 11 - 13 with its normal's y over 0.3: no contact handed out) is what lets a car's corner points, at
mid height of its box, pass a ramp's slope or a deck's face as the car rides onto it; col.c already rebuilds it
(the check on the part's class and the car's half's normal), and with the car carried on the surface its corners no
longer cross those faces at all in the port's runs (CHANGELOG, "ground").

| Address | What | Port |
|---|---|---|
| 0x477290 | the query | `ground_at` |
| 0x477620, 0x479340, 0x479140 | a record's surface at (x, z): first face holding the point, its height and normal | `structure_at`, `inside_xz` |
| 0x477200, 0x477600, 0x4774e0, 0x477510, 0x477570 | building the list | `ground_new`, `add_part` |
| 0x424250 | a record's circle in x and z | `ground_new` (the bounding sphere) |
| 0x477240, 0x4775c0 | taking a record off | not rebuilt (structures stay) |

## The sky

0x407b40 draws the sky texture (0x47dfc0 on WRLD's name) on one square: corners (-1000, 50, -1000) .. (2000, 50,
2000) from the table at 0x4a87f0, moved to the camera's x and z rounded to 1,000 and to its height + 50; texture
coordinates 0 .. 12 (0x4a8838); both coordinates drift 1/1024 a frame (0x4edc28 down, 0x4ed9d8 up). It draws with
kind 0x16 (0x448e00: texels as they are, repeating). While it runs, the camera is replaced by a copy made by 0x43c8a0
with a far distance of 600 (restored at the end).

**The band, 0x4080d0** (called with the sky height + 80, i.e. the eye + 130; + 30 when the sky option is off). The
screen rectangle is clipped (0x4078b0 keeps a x + b y + c > 0) by two lines, each the trace of a level plane at the
far distance D (camera +0x138 = min(far x zoom, 1500), 0x43cb40): first, with the main camera, the plane at the
lowest ground height drawn this frame (0x5e30f0 = 0.1 x the least raw height 0x492090 sees) - kept above; then, with
the sky camera (D = 600), the plane at the given height - kept below (the coefficients are negated). Each vertex's
shade is v / v(P), clamped to 0 .. 1, where v is the second line's value and P the vertex of the first clip's polygon
lowest along the lines' normal. 0x407b40 draws the result with kind 9 (0x43ecd0, shade per pixel) in palette index
0xef (its second argument, from 0x407550 / 0x471390).

**The sun or moon.** 0x43a0d0 (from WRLD +134, the hour) picks an entry of the table at 0x4d6858: 8 x { u32 day,
char *texture, float angle, float strength, float ambient }, index ((hour + 2) mod 24) x 8 / 24. It loads the
texture (0x5e0450; nk_1mon1 for entries 0, 1, nk_1sun1 for the rest), sets the haze constants 0x5e046c = 0.749583
and 0x5e0470 = 0.000417362, and the light 0x5e0460 = the second row of a rotation by the angle about z (0x451e40,
a quaternion through 0x451bb0): (sin a, cos a, 0). 0x43a0b0 / 0x43a0c0 return the entry's ambient / strength.
0x407a10 makes a matrix 0x4ed9e0 with the same rotation; each frame 0x407b40 puts the eye's position in it
(0x4eda08), multiplies by the camera, and draws the texture (descriptor 0x4edbf8 from 0x4391c0) as a screen-aligned
sprite 300 units along its second row, 40 units square (0x4a8820 / 0x4a882c), if it is in front of the near
plane, through 0x43df60 in mode 3 with 0xef + 0xc: texel 255 is skipped, any other becomes
LUM[((0xfb - the index already there) & 255) << 8 | texel].

The order in 0x407550: terrain 0x48e8d0, roads 0x491180, objects (0x46bdc0, 0x46d3d0, 0x424b90, 0x46ebb0,
0x46c9b0, shadows 0x42edc0, 0x46e360) go into depth buckets (0x48db50); then [0x58dc54], the sky 0x407b40 drawn at
once, and 0x48d820(1) paints the buckets far to near over it.

## Colours: palette, LUM, TBL (0x492fd0, 0x437b40, 0x43bcc0, 0x43c100)

WRLD's handler loads the palette and the LUM and calls the display driver's palette entry (the table at 0x4d6580
for the software driver, copied to 0x58dc40 by 0x438db0; [0x58dc5c] = 0x437b40): palette entry 0 is set black,
0x43bcc0 copies the LUM to 0x5c0450 and keeps the palette as floats at 0x5ae550. The TBL goes to 0x5b0150; 0x43b5a0
fills 0x5d0450 with rows of their own index and 0x43c100(.., 0xff) makes row 255 of both 0x5d0450 and the TBL the
identity: index 255 is the transparent colour. The span drawers (table 0x4d6c88 by polygon kind, clippers at
0x4d7488) read LUM[row << 8 | colour], row = ((int)((1 - shade) x 7936) & 0xff00) >> 8 (7936 = 31 x 256; the FPU
rounds up there, 0x43d730 sets the control word to 0xb00): flat kinds take vertex 0's shade, kinds with bit 0 step
it per pixel. In the retail LUMs row 8 is about the palette itself, row 0 the brightest, rows 31 .. 254 the darkest
and row 255 row 0 again. Kind bits as far as read: 0x04 textured, 0x01 shade per pixel, 0x02 the texture repeats
(0x441c90: u x w masked; without it 0x441480 scales by w - 1 and clamps), 0x40 texel 255 transparent (0x446700,
0x4449b0, 0x445930 compare; 0x447640 goes through 0x5d0450), 0x80 through the TBL.

## Terrain drawing (0x48e8d0)

0x494ce0 (TDEF's EXIT) calls 0x48e820(1, detail 0x5e14d7, 5.0): 0x48e300 sets 0x4eb0d0 = 6.4 / 16 / 40 by the
detail, 0x5e30c4 = 1/5. 0x48e8d0 sets 0x5e30c8 = |camera focal| / (half the picture width) x 0x4eb0d0 and the
camera in cells (0x5e30f4, 0x5e30fc); 0x48eaa0 finds a root square over the view frustum's ground footprint, lined
up on 32 cells less 32, of 2^n cells; 0x48f090 walks it: a tile (node +0x16 x, +0x18 z, +0x1a level, four corner
vertices from 0x491d90 / 0x491e90) is culled by 0x48f270 and split into four while 0x48f720 says so: always over 32
cells, else when (x + 2^L - camera x)^2 + (z + 2^L - camera z)^2 <= 0x5e30c8 x 4^L. 0x48f360 links neighbours and
gives a tile the middle vertex of a side whose neighbour is split (count +0x1c, last one +0x1e). 0x492090 moves the
vertices to the eye (cells x 5, height x 0.1) and finds the lowest height (0x5e30f0) and the depth range.

Then 0x48ffa0 (textured; 0x48f7b0, flat colour 180 / kind 0xe8, when option 0x5e14db is off): the light is put in
eye space, and each leaf is drawn: without middle points as two triangles (corners 0-1-2, 0-2-3 on the x, z ->
x + s, z + s diagonal), as one quad when their normals' dot product is over 0.995 and both face the eye, else each
that faces it; with middle points as a fan from point +0x1e round the ring (next-index table 0x4eb0d8). The shade
(0x48ff10) is max(0, -(n . light)) x clamp(0.749583 + 0.000417362 x z, 0.75, 1) + ambient, n the eye-space plane
normal of the first triangle (0x452480: visible faces have it pointing away from the eye), z the depth of the
polygon's first corner. Texture slots 0x5821c8 (104 bytes: 8 ring points x (u, v, ?), texture, kind), built by
0x48e550 when 0x5e14db is on: slot L has u, v = (i, j) x 2^L / 16 for the ring point at (i, j) half-steps, kind 0xf4
(0x441480) while 2^L / 8 <= 1.00001 else 0xf6 (0x441c90); slots 0, 1, 2 take the textures named at 0x58a4c8, 0x58a4d8,
0x58a4e8, the rest the third. A leaf adds (x & 7) / 8, (z & 7) / 8. 0x48e6a0 makes those names from WRLD's surface:
six names with the fifth character '1', '3', '5' and '2', '4', '6' (only the first three are loaded); if the name is
empty or shorter or its fifth character is not '1', the defaults terr512 / terr128 / terr32 (0x4eb108).

## Roads (0x4909e0, 0x491180)

RSEG (0x492d20): u32 type, u32 points, points x { left[3], right[3] }. The sections are split into runs: the count
n - 1 is halved (rounding up) until it is at most 24 (b); runs of b sections are cut while more than four would
remain after them, then the rest is one run if it has at least two sections (a one-section road is dropped). Each
run (+0x10 type, +0x14 points, +0x28 the points) is set on the ground by 0x4909e0 (0x491f00 for every edge point)
and gets a bounding sphere. 0x490de0 fills the 30 road texture names (0x58a528, 16 bytes each) from the table at
0x4eb3b8, then reads up to 30 whitespace-separated words (at most 15 characters) from "<mission>.rtm" over them;
0x4909e0 loads them (0x58a708) and stops with "Road texture not found" if one is missing.

0x491180 draws each run within reach: per section i (points 2i = left_i, 2i + 1 = right_i in the run) the middle of
right_i and left_i+1 must be at most 450 deep and inside the view (0x43d180, radius 10), and the section's plane
((left_i+1 - right_i) x (left_i - right_i)) must face the eye. The texture is 0x58a708[table 0x4eb430[type mod 3]
[(depth < 60 ? 0 : 10) + i mod 10]] (type 0: anr_1, ayr_1, anr_2, ... alternating; 1: dnr_1 .. 5; 2: wnr_1 .. 5),
the corners right_i, left_i, left_i+1, right_i+1 with u, v (0, 0), (1, 0), (1, 1), (0, 1) (0x4eb370), the kind 0xf4
when option 0x5e14d3 is on (else 0), the shade min(1, max(0, strength x light.y) x haze(depth of right_i) +
ambient). The polygon goes in its bucket by its least depth. 0x491650 then draws the world objects of the list at
0x5e3018 that are flat on the ground the same way (not rebuilt).

## Models' colours (0x47d2d0, 0x48cef0, 0x43aa90)

0x47d2d0 reads a GEO face: its RGB becomes a palette index with 0x43c050 (the nearest entry by squared distance of
r, g, b / 255 over the palette at 0x5ae550, the first of equals) at +8, the RGB at +9, the three flag bytes at
+0x1c, the texture name at +0x20 (".tmt", else ".map"). The face's kind is the dword at 0x4d6078 + 32 x flag0 +
4 x flag1 (rows 3 and 4: 4, 0x14, 6, 0x16, 0x44, 0x54, 0x46, 0x56; row 5 the same + 1; rows 1, 2: 0xe3), with
(kind & ~0x60) | 0xa0 if flag2 is set, masked by the object's +0x14; a face whose texture does not load loses 0x14.
Model vertex shades, 0x43aa90: the light in object space, s = -(the entry's strength); by day (the entry's first
word 1) max(0, (n . light) x s) x haze(vertex depth) + ambient, by night the same without the haze plus each point
light of 0x550f80; at most 1. The GEO's plane and vertex normals point into the model.

## The "backdrop" SDF (0x494a30)

WRLD +95 is loaded by 0x494a30 as a world object: a 120-byte record, all zero but half-extents 50 (+0x50..+0x58),
class 50 (+0x5c) and flags 5 (+0x60), so at the origin with the identity matrix (0x494790), added to the world list
0x5e3018 (0x48e120) and given the SDF (0x494480). The retail missions name ngscrng1.sdf, "scrounge", class 5: sixteen
0.6-unit quads (textures ng_1lt_1 .. 3) within 100 units of the origin, nowhere near the play areas; 0x491650
skips class 5. It is not a scenery ring, and the port does not draw it.

## Damage and weapons

**Damage.** 0x45d7c0(target, source, velocity, normal, point) is the one way in. The record (28 bytes): +0 the
attacking vehicle, +4 u16 types (bit k: amount k counts; 8 is a collision), +6 u16 (bit 0: kind-18 shot), +8 four
i32 amounts. A projectile source (class 0x33) gets its record from 0x45ced0 - the projectile's damage (+0x44) shared
equally over the bits of its type's damage-type word (0x5e1a40 + 0xc8 x type, +0x60 = ORDF +0xc); otherwise the
types are 8 and amount 3 is ftol(mass x (velocity . -normal)^2 x k): a vehicle source (0x42e640: classes 1, 7, 9)
gives its own mass (0x425c80 -> class slot +0x20 -> 0x42a780: the record's +0xa4) and k = 6.67304e-05 (0x4a62c0);
anything else the target's mass (0 for non-vehicles: 0x471680) and k = 1.00096e-04 (0x4a62c4). The player's car
over 20 gets a shake and force feedback (0x433240, 0x452cd0, 0x468a70). Then the target class's damage function
(0x425df0 -> slot +0x28) and, for a vehicle attacker, 0x40fc80 tells the target's driver: shot (+0xa6d4 frame,
+0xa6e8 who) or rammed (+0xa6d8, +0xa6e4), attacked (+0xa6dc, +0xa6ec, +0xa6f0 time), and +0xa6e0 = the player did
it if the target is now dead (isGroovesFault).

The class table 0x4d3c20 (0x34 bytes: class, 12 functions; slot 0 create, +0x20 physical record, +0x24 on-collide,
+0x28 damage) - in the image, not built at run time: class 2 4306a0 4306c0 . . . . . . 4306f0 430900 . 430e10; 4
4306a0 434930 ... 4306f0 434950; 1 429170 4294e0 429c70 429d70 . . 42a740 42a780 42a7a0 429eb0 429da0 429dc0; 9 431390
...; 8 4288c0 ...; 7 432ad0 ...; 10 4345f0 ...; 21 42f330 (engine) ...; 22 4303b0; 30 42faf0; 23 430530; 20 434510;
35, 36 426350 / 426380; 34 41ff50; 52 4547f0; 31 4342d0; 32, 33 4337f0; 53 45bc10; 50 (weapons) damage 456110; 51
(projectiles) physical record 459810; 5, 24, 41, 40.

| Address | What it does | In the port |
|---|---|---|
| 0x4306a0, 0x494790 -> 0x430e20 | a structure record (0x30 bytes): hit points +0 and +4 = the part record's +100 (classes 2, 3, 4, 11, 12); an object's own record reads the 4 bytes after its 100-byte OBJ payload | `combat.c` (parts only) |
| 0x493ed0 | an SDF's parts become entities of their own, group 0 only (later groups add models); class from +92, flags +96; "world" parent = the object | `combat.c` |
| 0x41f320 | a new entity goes first among its parent's children; +0x68 is the parent for a first child, else the previous sibling | - |
| 0x430900 | structure damage: class 12 drops type 2; each counted type in turn (a collision quartered first for class 2: `shr 2`); an amount above what is left destroys - flag 0x200, children (0x430e40), and 0x42e920: a part straight under the object flags the object (isDead = flag 0x200, 0x40af70); the object's explosion (.XDF at its 0x1000000 child, 0x4540d0) and sound (SDFC +0x39, or stock 7) | `combat.c` (no explosion) |
| 0x429eb0 | after the side (armour, 0x42bac0) the region: y > 0.8 top 6; else z.h > 0.707 front 0, < -0.707 back 5, z.h > 0: x.h > 0 3 else 1, else x.h > 0 4 else 2. The hand gun (D+6 bit 0) against health above 33: types 1, amount 5. 0x42bf90 again while it returns anything, health (0x40aae0) passed each time. Death (+0x454 & 0x20): the driver killed (0x4000): +0x450 = 10, flags 0x80008000, 0x46fdb0, 0x488950, 0x455370, 0x408bf0, sound 2, 0x476440, entity 0x200; else 0x42c580(ent, 1) | `combat.c` -> `wreck.c` |
| 0x42bac0 | the side's chassis (+0x148, gauge copy +0x18c) takes a collision, its armour (+0x138, copy +0x178) every counted amount when types & 3; what a value cannot hold stays in the record; top: the gauges only; multipliers from add-ons (classes 5, 6, 7) | `combat.c` (multipliers 1) |
| 0x42bf90 | add-ons of class 9 turn one blow in ten aside (0x42d920 / 0x42d940); the hand gun against health under 33 goes to the driver with amount 2 = (rand() & 0x32) + 0x4b; else rand() % count picks from the region's list until a filled slot other than 6, or -1 (missed: types cleared, 0). A component with hit points: its class's damage function (0x425df0), which returns 1 when it destroyed it (its damage texture, 0x42c4b0 / 0x47c200, for wheels); then the counted rest. One at 0: if allowed to kill, sum x (0.1 player in single player, 2.5 else) > (rand() % 100) x 0x42d0a0 (the share of all components' hit points) sets 0x20 (0x4020 for the driver); else it soaks its maximum >> 2 | `wreck.c` |
| 0x4852a0 | VCFC +0x5d armour[4] -> +0x138 and +0x158 (+0x178 with the top 100), +0x6d chassis[4] -> +0x148 and +0x168 (+0x18c) | `defs.c`, `combat.c` |
| 0x42a7a0, 0x4306f0 | on-collide: a car (not dead, not against a sign or tree) takes the two velocities' difference; a structure part takes the other's velocity | `col.c` -> `combat.c` |
| 0x472890 | a hard ground hit: 0x45d7c0(car, 0, contact +0x54, normal, point) | `combat.c` |
| 0x40aae0 | the components' shares (hp / max, 300 / 300 for a wheel with no record): fewer than 0.02 count as broken; least < 0.9999 or any broken: none 13x + 15, one 8x + 5, two 5x, more 0.1x | `wreck.c` |
| 0x40af00, 0x40aaa0, 0x40b0c0, 0x40b110, 0x40b2d0, 0x409770, 0x40af90, 0x40a770 / 0x40a870 / 0x40a670 | hpLesser, isShot, isAttacked, destroy (cars: 0x42b790), allBlgDead, allEnemyDead (teams 1 - 7 at 0x505464), isGroovesFault, whoShot / whoAttacked / whoRammed | `combat.c` |

**Weapons.** A VCF's WEPN (0x4863d0) loads the GDF through the table at 0x4e9f38 into a context: GDFC whole
(0x486ac0, which also makes the gun's entity, class 0x32), GPOF's record for the hardpoint type (0x486b30), ORDF
(0x486f80), OGEO (0x486fb0). The hardpoint is found by mount number (0x487020: the vehicle record's +0x378, 0xfc
each, filled from VDF HLOC by 0x486250 / 0x4862e0). The weapon-type table 0x56f730 (0x88 bytes, 0x454e20), the
weapon table 0x55f9c0 (0x50 bytes, 0x457160: +4 entity, +0xc, +0x10 group, +0x18 ammunition, +0x1c reload, +0x20
gap, +0x24 shots left, +0x28 type, +0x2c sound, +0x44 trigger, +0x48 firing) and the projectile-type table 0x5e1a40
(0xc8 bytes, 0x458c50). `defs.h` lists every GDFC field with where it goes.

| Address | What it does | In the port |
|---|---|---|
| 0x455350 | pull a weapon's trigger (W+0x44) - the drivers (0x40f410) and the player's groups (0x457df0 / 0x458030) | `combat.c` (player: one bit per weapon) |
| 0x455d90 | the weapons' frame: groups, turrets (0x455560), 0x458340 | 0x458340 only |
| 0x458340 | per weapon, within the frame's time: reload, gap, burst, trigger (no ammunition: let go); kinds 1 and 18 batch the frame's shots into one call | `combat.c` |
| 0x458710 | firing: sound, ammunition less n, target by kind, the shot request (kind, car, speed, car's velocity, damage, life, gun, n, target) | `combat.c` (no targets) |
| 0x458f40 | the projectile: pooled entity (class 0x33), record (+0 type, +4 / +8 life, +0xc shooter, +0x10 target, +0x14 velocity (0, 0, speed) in its frame, +0x3c shots, +0x44 damage); the rest of the frame at once | `combat.c` |
| 0x4597a0, 0x459d40 | every projectile: life less the frame's time, then its update (0x459b50) while life >= 0 | `combat.c` |
| 0x459b50 | the update by kind: 1, 6, 18 -> 0x4609d0; 2 0x45f8b0; 3 0x460480; 4, 7 0x460f40; 5 0x461340; 8 0x45fce0; 12 0x45f100; 14 - 16, 19 0x45e720; 17 0x45f260 | 0x4609d0 |
| 0x4609d0 | bullets and shells: velocity through the frame (0x471730), each of the record's shots against the objects (0x46a9b0; the shooter passed over for the first 70), then the ground (0x45cfd0) | `combat.c` (straight, no pull) |
| 0x46a9b0 | a step against the collision lists: reach (0x469f30), sphere (0x46a1d0), shape (0x476610: box 0x4766b0, parts 0x4768c0 - kind 0x1000 skipped, 0x3000 0x479070, the earliest part), then 0x45d7c0 with the point in the hit entity's frame | `combat.c` |
| 0x42f380, 0x434540, 0x4303f0, 0x430580, 0x42fca0 | the components' damage: each counted amount off the hit points, one larger than what is left destroys it, keeps the excess and stops. Engine: power x max(share, 0.4 player / 0.275); brakes: max(share x strength, 0.2 x strength); suspension: (stiffness - 0.5) x share + 0.5, +0xc = 5 - 4 x share; wheels: grip max(share x grip, 0.5), rolling (2 - r) x (1 - share) + r | `wreck.c` |
| 0x42c580 | the wreck: +0x450 = 10, flags 0x80008000 less 0x40, 0x46fdb0, 0x46e220, 0x42d660, the explosion (0x4540d0), rand() x 2 / 32767 + 2 and rand() / 32767 + 1 to 0x476170 (rand() % 4, a, b x 6) -> 0x476020: spin = 0x4a66b8[k] x a, up velocity + b x 6 (at most 20), speed, flag 4; damage skins on every side (0x42c4b0 level 4), wheels off (0x45b3f0) | flags, hop and spin |
| 0x42b790 | destroy: a car not yet 0x8020 gets 0x20 and 0x429eb0 with no damage | `wreck.c` |
| 0x472360 at 0x4725a6 | landing (airborne before, not after), not 0x8020, with +0x474 (the ground height while last on the ground, 0x4727d9) less the height above 35, entity not 0x20: 0x42b790; else sound 4 and a landing hit (0x45d7c0) | `dyn.c` -> `wreck.c` (no landing hit) |
| 0x472890 at 0x4733a7 | airborne and more than 35 under +0x474: 0x42b790 | `dyn.c` -> `wreck.c` |
| 0x472814, 0x48e360, 0x42a5d0 | forward above 7.65 m/s, entity not 0x20: the surface type's damage (0x5e3030 + 0x14 x type, MSN surface_row.damage) x dt into +0x458; its whole part as a collision (type 8, amount 3) on a random side by rand() % 6 (0x42a720: 0, 1, 1, 2, 2, 3) through 0x42bac0, then 0x42bf90 (region = that number, health 100, never killing) | `wreck.c` |
| 0x45f8b0 | kind 2: speed toward +0x38 by (max - v) x dt / 2 (frame time 0x450f30; at once when dt / 2 is outside 0 .. 0.95 or the gap is under 0.005), pull, the hits (shooter passed over to 70 flown; any of the shots), the ground, distance, turned to the step; on a hit stopped and 0x45c950 | `proj.c` |
| 0x460f40 | kinds 4, 7: the same with (max - v) x dt on the update's time | `proj.c` |
| 0x461340 | kind 5: as 0x460f40; on landing 0x45e4e0 | `proj.c` |
| 0x45e4e0, 0x45e620 | ftol(r x 4) + 8 bomblets at +-10 in x and z on the ground, each after r x 1.8 s (frame time) probed where it lies (0x46a9b0, no one passed over) and 0x45c950; the record (0x124 bytes, list 0x4dc470) freed when the count reaches 0 | `proj.c` |
| 0x460480 | kind 3: speed easing on the frame time, no pull (end = start + v dt), the last shot's test counts; flying on: aimed at the target while 0x46add0 holds (abs(fwd . target fwd) > 0.84), else a new one from 0x45d420 -> 0x46ae70 (nearest moving object within 650, ahead, cos^2 > 0.883022, the lock holding), else turned to the step; on a hit turned to its velocity | `proj.c` |
| 0x45fce0 | kind 8: a target that 0x421e30 / 0x42d340 refuse is dropped; toward it: if cos < 0.998, a turn of -0.75 sin(error) about fwd x u (world axis, applied in the missile's frame), at most 0.0523 / 0.2588 / 0.3420 below 15 / 15 - 150 / over 150 flown; easing on the update's time; pull; kept 0.5 over the ground (outside the map: gone) | `proj.c` (target set by the harness) |
| 0x45f100, 0x45f260 | kinds 12, 17: each shot probes from where it lies to 1 above (the point put back after; shooter passed over for 2 s); oil on a vehicle: 0x42d3e0 (+0x450 = 2, flags 0x80000400); never ends by a hit | `proj.c` |
| 0x42b830 (part) | while flag 0x80000000: +0x450 less the step's time; at 0: clear it, and unless (flags & 0x8c08) is 8 or 0x8000, flags &= 0xffff73f7 (0x400: 0x475d00 gives no grip over 0.2) | `proj.c` |
| 0x458340 (part) | kinds 12, 17: below a car speed of 20 the gap is 1 + (1 / rate - 1) x 0.05 x speed | `combat.c` -> `proj.c` |
| 0x45e720 | kinds 14 - 16, 19: under a speed of 1 it lies on the ground (0x477290, 0x491bf0); else 0x45f390 (ground contact and bounce) or free flight; the probe as the oil's; a hit ends it: 0x45c950, and a car (class 1) is thrown by 0x475db0 (kind 15: 1, 2, 0.75; 16: 0.5, 0.5, 0.5) | `proj.c` (no bounce) |
| 0x475db0 -> 0x476020 | the corner of the car the point is under (x > 0: z > 0 ? 1 : 3; else z > 0 ? 0 : 2) picks a spin from 0x4a66b8 (+-0.3927, 0, +-0.19635) x a = +0xc8; faster than 2: velocity x c; +4b up, at most 20; speed recomputed; flag 4 | `proj.c` |
| 0x45cfd0 | the ground along a step: points 1 apart from the start to ftol(length) + 1; the first under the terrain (0x491f00): the start itself, or nine halvings ending at a point less than 0.02 over (or under) the ground; outside the map (0x48e210): the start | `proj.c` |
| 0x45c950 | the hit's effect by class (bytes 0x45cb50 into the jumps 0x45cb30): -1 the ground (type +0x68), 1 / 4 / 8 / 9 +0x80, 2 / 12 +0x98, 3 / 11 +0xb0, 5 - 7 / 10 none (ORDF names 1, 3, 5, 7: ground, car, building, the rest), with its sound | `proj.c` (no picture, no sound) |
| 0x4540d0 | an effect from the table at 0x55f7f8 (hash of the 8-char name; 0x453f50 fills it from the .XDF: +0xc XDFC +0x18 time, +0x10 +0, +0x14 +0x1c damage, +0x18 +0x20 radius); with damage, 0x46a3e0 at once | `proj.c` |
| 0x46a3e0 | every object in the collision lists whose bounding circle (x, z) reaches the radius (0x46b190): 0x45d7c0 with the effect as source - type 2, the damage whole (0x4543a0), no falloff, no one passed over; normal = from the object to the blast, point = the sphere's edge toward the blast | `proj.c` (cars only) |
| 0x46ce90 | 16 flame records of 0x360 bytes in a ring (0x4dcdac); the slot tables next 0x5771f8 (i + 1, 19 -> 0) and previous 0x5771a8 (i - 1, 0 -> 19) | `proj.c` |
| 0x46d090, 0x46d160 | per flame shot (0x458f40: kinds 9 - 11, mode kind - 9, the request's damage and the type's +0x80 name): the gun's record, else the ring's next one taken whatever it held (+4 gun, +8 its car, +0x14 count 1, +0x18 head = +0x1c tail = 0, +0x24 mode, +0x40 damage, +0x38 name, +0x88 0; modes 3 and up: none); then while count < 19 and head != next(tail): tail = next(tail), count + 1; +0x10 firing = 1 | `proj.c` |
| 0x46d300 | (0x407550, the frame's drawing, first) every record with a gun not firing: tail = previous(tail), count - 1, twice while head != tail; head = tail frees it (0x46df40); then every firing flag cleared. The weapons fire before (0x455d90 in 0x401290's frame), so a gun not firing every frame loses 2 and gains 1: at 20 shots a second the stream keeps 1 - 3 points at 30 frames a second and reaches 19 only below 20 | `proj.c` |
| 0x46d3d0 | (after it) each record with a gun and head != tail: a gun or car being removed (+8 word) frees it; the gun's world matrix (0x42e6d0), P its position, F its forward axis, dt the frame time (0x450f30), n the count; for l = 1 .. n - 1: V = (F.x, F.y - 0.65 x 9.8 x t^2, F.z), t += dt / n; from l = 2: 0x46a6d0(P, 1, muzzle, 1, record {car, type 4, max(1, ftol(damage x dt)) in amount 2}); with a last frame (+0x88): nothing met yet: V += (tip - (P + V)) x (l / (n + 1))^2 x dt x 0.85, tip being last frame's last point (+0x48's position); met (or after): V = (F.x / 8, 0.01, F.z / 8) and the name's effect at P (0x4540d0; xflht1.xdf has no damage); P += V. Then +0x48 = the gun's matrix with the last P as position, +0x88 = 1. The rest (0x452740 of the segments' triangles 0x4dca38 / 0x4dca60 grown by 0.115 a point, 0x43d180, 0x48db50, 0x48e060) is the picture | `proj.c` (no picture) |
| 0x46a6d0 | (a, ra, b, rb, record, &hit): v = (a - b) x 1 / dt (0x450e60); every object of the lists (0x46b1e0 / 0x46b230) but the record's attacker whose bounding sphere (0x4240e0) is within its radius + ra of a, and whose shape 0x476610 meets the path a + v t: the point into the hit entity's frame, 0x45db40; 1 if any. Every object met is burnt, not only the first | `proj.c` (combat_sweep) |
| 0x45db40 | (option 0x4dc464 with entity flag 0x10: nothing) 0x425df0: the entity's class handler from 0x4d3c20 (0x34 a row; structure classes other than 4 take class 2's) with the record and the point; the driver told (0x40fc80, kind 0x10) only when the record's +0xc is not 0 - a flame's (type 4: amount at +0x10) never | `combat.c` combat_hurt |
| 0x455560 | (0x455d90, each frame) every weapon whose hardpoint is of type 3 (turrets) on a car with a radar target (0x421ba0): the shot's velocity taken as the gun's forward axis x GDF speed plus the car's velocity (0x4561a0 with the vehicle record's +0xbc), the time to meet the target from it (0x4139f0, kept within 0 .. 5 s), the target's place after that time (0x413810), and the turret turned toward it; without a target it is turned back to its rest. Weapons +0x3c / +0x40 flags. Not followed further | no |

## The dashboard, radar, notepad and map (`hud.c`)

**Two dashboards.** The in-car view draws a 3D dashboard: the player's VDF's part group 16 (`<xx>51DASH`, `51SYS3/6`,
`51CMP3/6`, `51GER6`, `51WEP3/6`, `51SPC3/6`, `51RADR`, `51SWHL`, `51RTC1/6` ...), textured with the same panels the
2D display uses (faces name `ZSY_`, `ZCM_`, `ZGEAR101`, `ZBK_`, `ZBKS_`, `ZRADF000`), and two needles: VLOC records
of type 0x23 / 0x24 (0x4857d0) place `needle.geo` at the vehicle's +0x3f8 (speed) / +0x3fc (rpm); 0x426eb0 / 0x426b60
turn them about their own y axis by mph x 1.85333 degrees (at most 150 mph) / rpm x 0.028125 (at most 8400), less 360
past 180. VLOC 0x28 (player only) is the driver's eye (+0x398, read by the cockpit cameras 0x404520 / 0x404c60);
0x26 the headlight mask (+0x440); 0x2a a point stored at +0x12c. Not rebuilt. The 2D display, 0x4279c0 (from the
frame 0x407550), copies nine bitmaps to the screen while 0x4d4b90 is clear (0x4825c0 clears it in camera mode 2):

| Piece | Bitmap | 640 x 480 place |
|---|---|---|
| radar | the radar entity's texture (vehicle +0x434, its record +0x80) | 0, 0 |
| weapons | 0x570a70 (zbk_.map) | 190, 0 |
| damage diagram | 0x550110 (zsy_.map) | 392, 0 |
| compass | 0x54f9d8 (zcm_.map) | 15, 433 |
| speedometer | 0x54f958 (this frame of zsped101.tmt) | 220, 373 |
| tachometer | 0x54f910 (zrpms101.tmt) | 350, 373 |
| gear selector | 0x5501d8 (zgear101.map) | 225, 452 |
| specials | 0x550968 (zbks_.map) | 458, 404 |
| rear-view mirror | 0x5e2a80 (0x471390 renders it) | 465, 125 |

The places: table 0x4d4b80, 24-byte rows { bitmap, scaled, x, y, w, h } at 0x4d4b80 + 24 x (mode + 8 x piece); the
screen mode 0x5e0780 comes from the width (0x438db0: 1024 -> 3, 800 -> 4, 640 -> 5, 320 -> 7, other -> 6, 480 x 360).
Scaled rows go through 0x43df60, the rest through 0x43d910 mode 5. Modes 6 and up use the 320 art (0x4d4b8c = 0:
`zsy_320.map`, `zsped301.tmt` ..., every element name with a leading "3").

**Blits.** 0x43d910(dst, src, x, y, mode): mode 1 and 5 through the table 0x5d0450 (a copy with row 255 left as the
destination's: 0x43b5a0, 0x43c100(0xff)), mode 5 reading the source's rows backwards; 2 through the TBL (0x5b0150);
3 plain; 4 through 0x5c0150; 0 (any other) plain. Bitmap descriptors are 48 bytes (0x4391c0: w, h, ..., pixels at
+0x10, clip rectangle +0x18 .. +0x24, valid +0x28). Pictures are stored bottom row first.

**ETBL** (VDF chunk, 0x487530 -> 0x481320): char map[13], u32 kind, u32 count, count x { char name[16], i32 x, y, w, h }.
Kind 0 lists pieces of art in a picture (list 0x4e922c), kind 1 places in a panel (0x4e9228, no sizes). A table is
not added twice. All 32 player VDFs carry the same 34 tables. 0x4815f0 finds a piece by name, 0x481570 a place.
0x481420(entity, panel, place, piece, out) copies a piece (source rows 0x4392f0(x, h - y, x + w - 1, h - y - h' + 1))
to a place with mode 1; 0x4819f0 / 0x481800(out, entity, panel, place, a, b, f) copy a window of a strip from piece a
toward piece b (column / row a + ftol((b - a) x f + 0.5), b itself when that is a) with mode 0, one texel wider and
one row taller than a; 0x4816e0 is 0x481420 with the destination bitmap given.

**Panels** (set up by 0x426410, painted every frame by 0x426b60):
- speedometer 0x426eb0: engine +0x24 (mph) at most 150, not negative; frame ftol(v x 0.193333), at most 29, of
  `zsped101.tmt` (ZSPED101 .. 130) through 0x47c200 / 0x47c320. Tachometer: engine +0x1c at most 8400, frame
  ftol(rpm x 0.003625), at most 29, of `zrpms101.tmt`.
- damage diagram 0x427090 / 0x4274d0: armour +0x138 .. +0x144 and chassis +0x148 .. +0x154 (front, left, right,
  back) times 100 / their starting values (+0x158 .., 0x425e50), + 0.5, ftol; the state rows at 0x4d4328 (name[16],
  lo, hi: `_off` 100, `_grn` 67 - 99, `_ylw` 34 - 66, `_red` 1 - 33, `_drk` 0) pick the piece (`farm_grn` ...) that
  0x481420 puts at the part's place (`farm`, `larm`, `rarm`, `barm`, `fchas` ..., names at 0x4d41a8) when the state
  differs from the last drawn (0x550180 .., -1 at the start). Components the same way: engine +0x3c4, suspension
  +0x3c8, brakes +0x3cc, tyres +0x3b8 / +0x3bc / +0x3a8 / +0x3ac to `engine`, `suspen`, `brakes`, `rrtire`, `rltire`,
  `frtire`, `fltire` (pieces `engine_*`, `tire_*`). Entering `_drk` plays a sound (0x4d5280).
- compass 0x426d49: the heading 0x42e440 -> 0x422200 (atan2 of the forward row's x and z), plus 2 pi if negative, in
  degrees; on a change 0x4819f0(`compass_window`, `left`, `right`, degrees / 360) from zcme.map's 303-wide strip.
- gear selector 0x426e05: on a change of vehicle +0x104, `prndback` at `prnd`, then `arrow` at the selector's name
  (0x4d42a8: park, reverse, neutral, drive, second, first).
- weapons 0x4561f0: per row (at most 5) a housing `housing<1 + ftol(rand() / 32767 x 5)>` at `bracket_<k>`; for a
  weapon its diode 0x456c10 (W+0xc / T+0x5c x 100 against the rows at 0x4db480: off, green, yellow, red, drk), its
  label 0x4569b0 (tables 0x4db498 off / 0x4db738 on, 0x4db9d8 .. turrets, by 7 x family + index: `50cal_mg_on` ...)
  at `dymo_<k>`, its rounds (W+0x18) as four wheels 0x456cf0: 0x481800(`num_ones_<k>` .., `top`, `bottom`, digit x
  0.1) from znbe.map; every frame (0x455d90) a wheel that differs from the count steps back one (9 after 0).
- specials 0x42dfc0: three rows, housing at `sp_bracket_<k>`, then diode / label / count for a special (vehicle
  +0x3ec ..).

**Radar.** The radar object's record (0x41ff50, 0xb0 bytes): +0 range index 1, +0xc flags (1 on; 2 jammed; 4 off; 0x10
radar camera), +0x54 target, +0x78 the car, +0x7c the entity, +0x80 its picture. Ranges 100 and 600 (0x4d3a48), lamps
`range_1` / `range_3` (0x4d3a50) at `range_pos`. Contacts (0x4202d0, per frame): every object of class 1, 8 or 9
(0x42e660, list 0x4d3a90) that is alive with its engine on (0x42d340) and within 600 on x / z; +0xc / +0x10 its
offset turned by the player's heading h: (cos h x dx - sin h x dz, sin h x dx + cos h x dz); +0x14 the distance (the
list is kept sorted by it); +0x1c the fade, 0x69 for a new contact, + 3 a second (+0x18 the next time) up to 0x69;
0xff for the target. The sweep (0x4208f0, record 0x41fff0: +4 = 29 steps to the turn, +0xc the frame): one frame of
`zradf000.tmt` (ZRADF000 .. 029; 030 when jammed) every 0.2 s of game time (next-frame table 0x50a5e0); a contact
whose bearing atan2(x, z) lies between the last frame's angle and this one's (frame x 2 pi / 29, past pi less 2 pi)
gets fade 0. Then `radled_1` (contacts listed) or `radled_2` at `led_pos`, and each contact inside the range's circle
as a 2 x 2 block at column 0x61 + ftol(x / range x 52), row 0x39 + ftol(z / range x 52) from the bottom, colour
0x50a4d8[fade]: 0x41fcf0's ramp, nearest(0.388 - i 0.00152249, 0.776 - i 0.0021684, 0.388 - i 0.00152249) for i <
255, [255] nearest yellow. nearest() is 0x43c050: least squared distance over the 256 entries, first wins.

**Notepad** (0x41e950, key `show_notepad`; the game's state 0x4db008 = 8 while it is up): `zhpd.map` made into the
screen's picture name (0x4928f0: zhpd6.vqm at 640, zhpd3.map at 320), a text bitmap 448 x 317 (228 x 199) written by
0x41ef60 through GDI - face "Lee" (table 0x4d36e8), SetTextColor PALETTERGB(16, 16, 16), transparent background: per
objective (0x5ad1e0 count, states 0x5ad240) not hidden, 0x453b90 word-wraps the text to the box (GetTextExtentExPoint,
back to a space), lines 16 apart (14 at 320), continuation lines 10 in, a succeeded one struck through at half the
text's height in nearest(0.2, 0.2, 0.2) (0x44b310); 16 (14) between objectives. The text goes on the picture at
(82, 102) ((40, 41)) with mode 1, the picture to the screen with mode 0 (as stored), stretched by 0x43df60 if the
sizes differ. `cnote.wav`.

**Map** (0x44f7f0, key `show_map`, state 4): the WRLD's overview name (WRLD +121, copied to 0x4db010) through
0x4928f0, loaded to 0x55f6f0 and shown by 0x41e8c0 like the notepad - nothing is drawn on it. `cmap2.wav`.

kinds (0x45e720 .. 0x461340), a car's internal components and death (0x42bf90), the 3D dashboard and the rear-view mirror (0x471390), sound (GPW /

## Wrecks (0x4294e0, 0x42bf90, 0x429eb0, 0x42c580, 0x47db20, 0x46b280, 0x434950)

**A car's insides.** The vehicle record's component slots +0x3a8 + 4 x slot: 0 - 5 wheels (class 30, 0x42faf0:
100 / 100; 0, 1 front right / left, 4, 5 rear, 2, 3 the middle pair), 6 the driver (class 20, 0x434510: 400), 7 the
engine (21, 0x42f330), 8 the suspension (23, 0x430530), 9 the brakes (22, 0x4303b0), 10 - 15 weapons, 17 - 19
add-ons. 0x487e50 gives engine, suspension and brakes the first word of their COMPNENT.CDF row as hit points (and the
suspension's SUSP percentage: a collision counts (100 - p) / 100). 0x4294e0, for the player's car in single player,
multiplies every component's hit points by 4 and armour and chassis by 2, then builds the seven regions' lists (+0x1a0
counts, +0x1bc 17 slots each; regions 0 front, 1 front left, 2 back left, 3 front right, 4 back right, 5 back, 6 top)
in this order: slot 0 mask 9, 1 3, 4 0x30, 5 0x24, then 2 0x10 and 3 4 only when slot 3 is filled, 6 0x40, 7 0xb, 8
0x3f, 9 0x3f; weapons (10 - 15) by 0x455140's copy of their hardpoint record (x of its position, +8 and +0xc: +0xc = 3 all seven
regions; +0xc = 1 0x67 for x < 0, 0x79 for x > 0, else 0x7f; otherwise by +8 (table 0x429c38): 1 3 / 9 / 1 (x < 0,
> 0, 0), 2 0x24 / 0x30 / 0x20 (0x20 whenever +0xc = 4), 3 0x10, 4 4, others none); add-ons 17, 18 one random region
(rand() % 7); then -1 in all seven and two more at the top.

| Address | What it does | In the port |
|---|---|---|

**Destroyed structures.** An SDF's six part groups are the model states: 0, 2, 4 whole at detail 0 - 2, and 1, 3,
5 destroyed (0x493ed0 -> 0x47d700; `bcfirew1`: cf1_bld1 -> cf1abld1, a flat "rubble" quad, its props "null").
0x47db20(part, level) moves the part's model-state record (hash 0x57f558) to that level (+0x38 list, +0x70 per level;
+0xc level, +0x10 detail slot, names 16 apart): the same name changes nothing; otherwise the model is loaded
(0x47d010) into the entity's +0x5c (0 for "null") and 0x47c1b0. 0x430900, after 0x430e40 (flag 0x200, the children
first, debris and explosion), calls 0x47db20(part, 1) and 0x46b280(part): the object's collision record (0x424060),
0x46b540, 0x4775c0, 0x46b5a0 (from the part: it, its children and its later siblings - flag bit 0 skipped - each
switched to slot 0 by 0x47dc70 and, with a model, given the box round its vertices (+0x94 / +0xa0), its middle (+0x84)
and the farthest vertex (+0x90)), 0x46b480 (collision kinds by class, 0x46b830 faces; a part without a model has
none), 0x4774e0, and the reach (0x42eb90, 0x42e9f0).

**Signs.** Class 4's damage function 0x434950 (through 0x425df0: classes 0x42e5e0 accepts become 2, except 4): on a
collision or a type-1 amount, the top object's record +0 = 0, a velocity (rand()/32767 - 0.5) x 10, rand()/32767 x 20,
(rand()/32767 - 0.5) x 10 and 0x45b760(object, v, 1, its collision record): a flying piece (class 53, 0x45bc10: 15 s,
0x4617e0 adds 10 x and spins 20 x entries of the table 0x461750 builds after srand(0)), then 0x423eb0 takes the object
out of the collision lists and the object table. 0x45bca0 flies it (gravity 9.8, 0x471d40's turn), bounces it on the
ground (velocity reflected and quartered, stopped under 0.1 up; gone if the averaged up velocity is positive) and
removes it off the map (0x48e210) or when its life ends.

**Ground pads.** A class-81 part whose parent is not found ("world") is made with no parent (not in the object's
tree, so not in its collision walk) and put in the ground list 0x5e3018 by 0x48e120 (0x493ed0 at 0x494004 / 0x49402a).

roads), drivable structure surfaces (0x477290), detail levels of model states (0x47dc70), the rest of 0x470030, the
drivers' combat behaviours and firing (0x40f410), the other projectile kinds (0x45e720 .. 0x461340), weapons and
add-ons as components (0x4294e0 with 0x455140), wreck effects (0x42c580's explosion, skins, wheels; 0x45b0a0), the HUD and notepad, sound (GPW /

## Projectiles (proj.c)

**Kinds and who carries them.** GDFC +0x5a is the kind; 0x459b50 picks the update. On the disc: 1 MGs (311 mounts),
6 cannons (176), 2 FireRite rockets (47), 3 Aim-Nein heat seekers (30), 8 DrRadar / Cherub radar missiles (25), 4 HE /
EZK mortars and the howitzer (5), 7 WP mortar (3), 5 cluster bomb (6), 9 / 10 / 11 flamethrower, gas launcher, napalm /
Pyro-Tomic (3 / 6 / 14), 12 oil slick (38), 15 landmines and Car-E-Racer (75), 16 blox (64), 17 fire dropper (21), 18
the hand gun. No GDF has kind 13, 14 or 19. T01 - T05: the player's Piranha (vppirna1) oil, gas launcher, 50cal,
25mm; enemies 30cal / 7.62 MGs, 20 / 30mm cannons, FireRite (t01fc01, t04fp01, turrets on t05al03 / t05cm03 /
t05fc01), Aim-Nein (t05fc01, t05fp01, t05fp03, t05go01), oil (t01al01, t03al03, t04fp01, t04va01, t05 x5), blox
(t03 x3, t04 x2, t05go01, t05va02), landmines (vsvan1, vxbus1), flamethrower / gas / Pyro-Tomic (t05cc03, t05cc02,
vsvan1).

**The shot.** 0x458710 builds a request: +0 kind, +4 car, +8 GDF speed, +0xc the car's speed and +0x2c its velocity
(0x425be0 -> class slot +0x1c, 0x42a740: record +0xac, +0xbc), +0x14 damage, +0x18 life, +0x1c the gun, +0x20 shots,
+0x24 target, +0x28 GDFC +0x62 (the spread). Targets: kinds 1, 2, 6 the radar's (0x421ba0, or 0x421d30 by weapon
group), 3 a search from the gun (0x45d420, unless the car has entity flag 0x20: the HUD's lock 0x421c30), 4, 5, 8 and
the rest 0x421ba0 (kind 8 also tells the target's driver, 0x4098e0). 0x458f40: kinds 9 - 11 go to the flame stream
(0x46d090 per shot, modes 0 / 1 / 2), 13 to nothing; the others take a pooled entity (past the type's +0x2c = 160 the
oldest of the kind is released), the record (+4 / +8 life, 0 -> 5; +0xc shooter; +0x10 target; +0x14 (0, 0, speed),
speed 5 for kinds 14 - 16, 19; +0x20 the target's aim point; +0x2c three random tumble rates; +0x38 ORDF +4; +0x3c
shots; +0x40 0; +0x44 damage), 0x459e40, then back by the car's velocity x the time left in the frame, and that time's
update at once. The car's velocity is not added to the projectile's.

**0x459e40, the muzzle.** a = r x 2s - s, b likewise, c = r x 0.6 (r = rand / 32767, s = the spread in degrees);
the gun's world matrix (0x42e6d0), then by kind: 1, 4 - 7, 14 - 16, 18, 19: only when a > 0 and b > 0, a turn about up
by a (0x451820) [and about right by b - s, never above 0, 0x451880], and c along the forward axis; 2, 8: 0x45acc0
(turn by a if > 0, by b - s if > 0), then r x 0.75 - 0.375 along; 3: c along, r x 0.2 - 0.1 along, aimed at the target
(0x45d350); 12, 17: speed x frame time x 0.2 along, a turn by a new a, r x (car speed x frame time + 1.5) along, on the
ground (0x477290 + 0.0001) and laid on its normal (0x452170). Rotations compose 0x4527c0(out, R, M): out row i =
sum R[i][j] M row j. 0x451e40 makes an axis-angle matrix through a quaternion (0x451bb0, the usual formula).

**The updates.** 0x45cb60 copies the record into a 0x7c-byte state (shooter, target, hit, kind, type, start and end
position, forward, the pull (0, ORDF +8 x -9.8, 0), +0x14 velocity, the target's motion, +0x38, shots, life, distance
to the target and its aim point). 0x471730 steps p += (v + a dt / 2) dt, v += a dt. The velocity is kept in the
projectile's frame: to the world through the old frame, stepped, back through the old frame, and the frame is then
turned to the step (0x4522e0: right = (fz, 0, -fx) normalised, (1, 0, 0) when fx^2 + fz^2 < 0.02; up = f x r).

| Address | What it does | In the port |
|---|---|---|

0x47db20, 0x46b280), the rest of 0x470030, the drivers' combat behaviours and firing (0x40f410), turrets (0x455560) and the radar's
target (0x421ba0's +0x434 chain) and the dropped objects' bounce (0x45f390), a car's internal components and death (0x42bf90), the HUD and notepad, sound (GPW /

## Frame timing (0x450fa0)

0x450fa0 runs once a drawn frame: GetTickCount (import 0x60854c), the milliseconds since the last frame x 0.001 into
0x4db138, kept within 0.001 .. 0.2, and 1 / that into 0x4db13c; 0x450e90 starts it at 0.06. There is no frame
limiter (the only Sleep, 200 ms at 0x468a34, is in the sound code), so the game's logic runs once per drawn frame
at whatever rate the machine draws. Much of it is per frame rather than per second, so a faster machine plays
differently, not just more smoothly: the flame stream adds points per frame; a mortar's pull compounds per step
(the port's harness: the HE mortar lands 52.7 / 38.9 / 28.9 away at 15 / 30 / 60 frames a second); the blox damage
goes as 1 / dt; the drivers' behaviour row 17 swaps every second frame; the traction ring is four frames long; 0x473590
predicts one dt step. Past 1000 frames a second the clamp at 0.001 makes game time run slower than real time.
The weapon data names no range or rate to tune against. The port (`tools/i76.c`) runs the game in fixed 1/30 s
ticks and draws as fast as the display goes; `i76sim` steps at its own fixed `-fps`.

## Still to read

The drivers' collision avoidance (rows 17 and 19: rebuilt, held back - see README), the renderer's remaining parts
(translucent faces through the TBL, night point lights, the depth-bucket ordering of roads), the 3D in-car dashboard
and its needles, explosions, damage skins and smoke (0x4540d0's effects, 0x42c4b0, 0x45b3f0, 0x42d230), turret
aiming (0x455560) and the aim tests for mortars and guided rockets, the rest of 0x470030, the tyre sounds (0x46e980's
table), horns and ignition samples, input maps and weapon groups (0x457df0, 0x458030), the shell DLL, and networking
(anetdll).

## Chunk handler tables

Every table the chunk walker is given, as found in the executable's data. A handler of "(skipped)" means the chunk
is accepted and ignored in that pass.

**Mission file, top level (0x484410 opens it)** - table at 0x4e9750

| chunk | handler | flags |
|---|---|---|
| BWD2 | 0x4843c0 | 0x44 |
| REV | 0x484680 | 0x2020 |
| WDEF | 0x4845c0 | 0x2006 |
| TDEF | 0x4845e0 | 0x2006 |
| RDEF | 0x484600 | 0x2006 |
| ODEF | 0x484620 | 0x2006 |
| LDEF | 0x484640 | 0x2006 |
| ADEF | 0x484660 | 0x2006 |
| EXIT | 0x484820 | 0x2000 |

**WDEF, as the mission loader walks it** - table at 0x4e99e0

| chunk | handler | flags |
|---|---|---|
| WREV | 0x484680 | 0x2004 |
| WRLD | 0x484a70 | 0x800 |
| EXIT | 0x4843d0 | 0x1000 |

**WDEF, world pass** - table at 0x4eb5e8

| chunk | handler | flags |
|---|---|---|
| WREV | 0x484680 | 0x2004 |
| WRLD | 0x492fd0 | 0x1 |
| EXIT | 0x4843d0 | 0x1000 |

**RDEF (roads)** - table at 0x4eb618

| chunk | handler | flags |
|---|---|---|
| RREV | 0x484680 | 0x2004 |
| RSEG | 0x492d20 | 0x400 |
| ISEG | 0x492f00 | 0x400 |
| TSEG | 0x492f10 | 0x400 |
| EXIT | 0x4843d0 | 0x1000 |

**ADEF (script)** - table at 0x4eb668

| chunk | handler | flags |
|---|---|---|
| AREV | 0x484680 | 0x2004 |
| FSM | 0x408400 | 0x1 |
| EXIT | 0x4843d0 | 0x1000 |

**ODEF (objects)** - table at 0x4eb768

| chunk | handler | flags |
|---|---|---|
| OREV | 0x484680 | 0x2004 |
| OBJ | 0x494170 | 0x400 |
| EXIT | 0x4843d0 | 0x1000 |

**TDEF (terrain)** - table at 0x4eb8e8

| chunk | handler | flags |
|---|---|---|
| TREV | 0x484680 | 0x2004 |
| ZMAP | 0x494c10 | 0x4 |
| ZONE | 0x494c80 | 0x1 |
| EXIT | 0x494ce0 | 0x1 |

**VDF, first pass** - table at 0x4e9ca8

| chunk | handler | flags |
|---|---|---|
| VDFC | 0x4856b0 | 0x800 |
| SOBJ | 0x4949a0 | 0x800 |
| VSHL | (skipped) | 0x1 |
| VLOC | 0x4857d0 | 0xc00 |
| VGEO | 0x485b80 | 0x800 |
| VCHK | 0x485be0 | 0xc00 |
| LOBJ | 0x4934c0 | 0xc00 |
| COLP | 0x485d40 | 0x800 |
| WLOC | 0x485d70 | 0x800 |
| HLOC | 0x486250 | 0xa00 |
| ETBL | 0x487530 | 0xc00 |
| SPCS | (skipped) | 0x1 |
| EXIT | 0x4843d0 | 0x1000 |

**VDF, second pass** - table at 0x4e9d78

| chunk | handler | flags |
|---|---|---|
| VDFC | 0x485740 | 0x800 |
| SOBJ | (skipped) | 0x800 |
| VSHL | 0x4857a0 | 0x800 |
| VLOC | (skipped) | 0xc00 |
| VGEO | (skipped) | 0x800 |
| VCHK | (skipped) | 0xc00 |
| LOBJ | (skipped) | 0xc00 |
| COLP | (skipped) | 0x800 |
| WLOC | 0x485db0 | 0x800 |
| HLOC | 0x4862e0 | 0xa00 |
| ETBL | (skipped) | 0xc00 |
| SPCS | 0x4863a0 | 0x800 |
| EXIT | 0x4843d0 | 0x1000 |

**VTF, two passes** - table at 0x4e9e98

| chunk | handler | flags |
|---|---|---|
| VTFC | 0x487060 | 0x800 |
| EXIT | 0x4843d0 | 0x1000 |
| VTFC | 0x487500 | 0x800 |
| EXIT | 0x4843d0 | 0x1000 |

**WDF, two passes** - table at 0x4e9ed8

| chunk | handler | flags |
|---|---|---|
| WDFC | 0x4860c0 | 0x800 |
| WGEO | 0x4861d0 | 0xc00 |
| EXIT | 0x4843d0 | 0x1000 |
| WDFC | 0x486170 | 0x800 |
| WGEO | (skipped) | 0xc00 |
| EXIT | 0x4843d0 | 0x1000 |

**GDF (weapons), two passes** - table at 0x4e9f38

| chunk | handler | flags |
|---|---|---|
| GDFC | 0x486ac0 | 0x800 |
| GPOF | 0x486b30 | 0x800 |
| GGEO | 0x486db0 | 0x800 |
| ORDF | 0x486f80 | 0x800 |
| OGEO | 0x486fb0 | 0x800 |
| EXIT | 0x4843d0 | 0x1000 |
| GDFC | 0x486b10 | 0x800 |
| GPOF | (skipped) | 0x800 |
| GGEO | (skipped) | 0x800 |
| ORDF | (skipped) | 0x800 |
| OGEO | (skipped) | 0x800 |
| EXIT | 0x4843d0 | 0x1000 |

**CDF (engines, brakes, suspensions)** - table at 0x4ea048

| chunk | handler | flags |
|---|---|---|
| ECNK | (skipped) | 0x800 |
| NTBL | (skipped) | 0x800 |
| ENGN | 0x487e50 | 0xc00 |
| EXIT | 0x4843d0 | 0x800 |
| BCNK | (skipped) | 0x800 |
| BTBL | (skipped) | 0x800 |
| BRAK | 0x487e50 | 0xc00 |
| EXIT | 0x4843d0 | 0x800 |
| SCNK | (skipped) | 0x800 |
| STBL | (skipped) | 0x800 |
| SUSP | 0x487e50 | 0xc00 |
| EXIT | 0x4843d0 | 0x800 |
| EXIT | 0x4843d0 | 0x800 |
| ECNK | (skipped) | 0x800 |
| NTBL | 0x488050 | 0x800 |
| ENGN | 0x487f90 | 0xc00 |

**SDF (structures)** - table at 0x4eb798

| chunk | handler | flags |
|---|---|---|
| SDFC | 0x4944e0 | 0x800 |
| SOBJ | 0x4949a0 | 0x800 |
| SGEO | 0x494560 | 0x800 |
| SCHK | 0x4945c0 | 0xc00 |
| LOBJ | 0x4934c0 | 0xc00 |
| EXIT | 0x4843d0 | 0x1000 |

**XDF (explosions / debris)** - table at 0x4eb698

| chunk | handler | flags |
|---|---|---|
| XDFC | 0x4933e0 | 0x800 |
| XGEO | 0x493400 | 0x800 |
| EXIT | 0x4843d0 | 0x1000 |


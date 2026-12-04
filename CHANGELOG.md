# Changelog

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

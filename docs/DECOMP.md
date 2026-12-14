# What has been read out of I76.EXE

The retail executable: `I76.EXE`, 1,019,392 bytes, PE timestamp 16 March 1997, image base 0x400000, built with Microsoft Visual C++,
software rendering through DirectDraw (imports DDRAW, DSOUND, WINMM, smackw32, anetdll). The menus live in
`I76SHELL.DLL` (exports `ShellMain`, `ShellWindowProc`): decompiled as a reading aid; its main menu and the way to a
mission are read (section "The shell"), the rest not yet.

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
| 0x4764b0 | the ignition samples by engine health (tables 0x4ddb40 / 0x4ddbd0 / 0x4ddc60, 20 bytes a row: es*1 above 0.66 health, es*2 above 0.33, es*3 below, and a float: how long the ignition takes, counted down at +0x450 by 0x42b830) - 0x476510 plays it for the player's car only; `vsnd.c` (see "Vehicle sounds and music") |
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
| 0x46e980 | (corrected by the audio work) not the tyre sounds: it loads the .MAP frames of the dust / smoke trails, 0x4dd2a0, 0xe4 bytes a set (xdu1_101 .. xdu1_401, xsh1_*, xsr1_* by 0x47dfc0; "Contrail start frame (%s) missing"). The tyre sounds are 0x475ee0's table 0x4a66e8 (see "Vehicle sounds and music") |

### Vehicle sounds and music (audio; `vsnd.c`, `music.c`)

| Address | What it does | In the port |
|---|---|---|
| 0x429c70 | the vehicle frame: after the steps (0x42b830 + 0x472360 each, or 0x473440 for far cars) 0x475ee0(ent, +0x454, +0x45c) | `vsnd_frame` from `sfx_frame` |
| 0x475ee0 | tyres, the player's car only (0x42e620: entity flag 0x10); airborne (4): nothing. Row = surface type x 12 + 0x4a66e8: {skid, turn, rolling} = 0 {tskid2, tturn2, vcddirt}, 1 {tskid3, tturn3, vcdsand}, 2 {tskid1, tturn1, -}, 3 and 4 as 0, 5 {tskid4, tturn4, vcdgrav}, 6 as 2, 7 as 0. Sliding (2): skid as a shared loop (0x4685d0). Speed +0xac > 7 (`cmp 0x40e00000; jle`): no skid - turn if 0x2000 and named, else rolling if named; any wheel (+0x3ac, +0x3a8, +0x3bc, +0x3b8 -> record +0x44, 0x4301e0) flat: "tflat.wav"; throttle +0xe4 < -0.5 and the brakes' (0x42d650: +0x3cc's record) +0xc x 0.5 > +0x10: "fdmg1.wav" | `vsnd.c` (no flats) |
| 0x4301a0 | a wheel blown (from 0x42c4b0 when its damage state passes 2): +0x44 = 1, grip (+0x1c) x 0.688, "tblow.wav" | not rebuilt |
| 0x476380 | horn sample: 0x4ddd6c[vehicle +0x47c] = NULL, vhorn1 .. vhorn6, vhorn6 (kinds 0 - 7; 8 / 9 read the string "aps2.wav" as pointers) | `vsnd_horn_name` |
| 0x4856b0 | VDFC: +24 -> vehicle +0x47c (the kind: 1 - 5 cars to trucks, 6 tank, 7 helicopters, 8 turrets / howitzer, 9 Armadillo), +48 mass, +52 -> +0x124, +56 drag | `defs.c` `vdf_def.kind` |
| 0x476310 | engine sample: kind 6 -> row 4 (eitank), 5 -> 5 (eimarx), 7 -> 6 (aheli), else the engine's row (+0x28) | `sfx.c` engine_start |
| 0x476440 / 0x476420 / 0x476480 | horn once or looped (type 1) through 0x467260 / as a shared loop (0x4685d0) / off (0x467770 + 0x467480). Callers: 0x418ee0 (drivers, 1 in 4), 0x429eb0 (driver killed, looped), 0x481d00 (key, shared), 0x462dd0 (network: the player's car, event 3) | `vsnd.c` |
| 0x481d00 | the player's keys per frame: +0xec = start_engine (0x4defe6), +0x100 = toggle_lights (0x4defe7), +0xf0 = e_brake (0x4defe9); honk_horn (0x4defee) -> 0x476420. The function table 0x4e6340 +4 points at each byte | `vsnd_keys` |
| 0x42b830 | per step: dead (0x20) - engine off (event 2), flags 1 and 8 cleared; else +0x100 lights (0x42d660), +0xec: running -> event 2, flag 1 off; neither 1 nor 8 -> +0x450 = 0x476510(), flags 0x80000008. Timer (0x80000000 in the flags at entry): +0x450 -= dt; at 0, flags & 0x8c08 = 8: events 15 (no case) and 1, flag 1, 0x476580; = 0x8000: (not the player's car) engine and horn off (0x4763b0, 0x476480) and the car taken away; then 8, 0x400, 0x800, 0x8000 cleared | starter in `vsnd.c`; the rest not rebuilt |
| 0x42d5a0 / 0x42d560 | start (as +0xec on a stopped engine) / stop (event 2) - the script's startCar (`game.c` -> `vsnd_start_car`), behaviour 33's leave / enter | startCar only |
| 0x476510 / 0x476580 | ignition sample on (player only; returns the row's time, 0 if 0x467260 failed) / off | `vsnd.c` |
| 0x429eb0 (tail) | driver killed (0x4000): event 2, 0x476440(ent, 1); else 0x42c580: events 2, 7 | `wreck.c` -> `vsnd_car_died` |
| 0x4683c0 | event 15 has no case (0x468515); 5 / 6 (vvcoll, vbcoll) have no caller in the EXE | - |
| 0x45c950 | the hit's effect: (effect, sound) pairs of the projectile type at +0x68 / +0x80 / +0x98 / +0xb0 (0x18 bytes: the effect's two words, then the sound's name at +8, copied by 0x458c50 from 0x4863d0's ORDF names 1 - 8); the sound by 0x468640 at the object 0x4540d0 returned, only when it returned one | `proj.c` -> `sfx_play_at` |
| 0x4782b0 .. 0x478a90 | MCI cdaudio: open (0x803, SYSINFO 0x810), time format TMSF (0x80d, 10), TOC (0x478900: tracks 1 .. NUMBER_OF_TRACKS capped 50, start positions, then "last + 1"), mode (0x478590: STOP 2, PLAY 3, PAUSE 4, OPEN 1, other 5), play (0x478470: 0x806 FROM / FROM-TO), stop 0x808, pause 0x809, resume 0x855, close 0x804, volume 0x478a90 (auxSetVolume level x 3276, level 1 = 0) on the aux device of technology 1 (0x478200) | `music.c` (a folder of rips: WAV, FLAC, MP3, Ogg Vorbis - the last three, and WAVs it does not read itself, decoded by miniaudio in `musicdec.c`; nothing of that is from the EXE) |
| 0x4787f0 | play track t: FROM t TO max(t + 1, 15) | `music_play` |
| 0x492fd0 -> 0x4686b0 | WRLD +0 is the mission's CD track (0x4dc7a0) | `music.c` reads `msn->wrld0` |
| 0x4686c0 | from 0x401290 after loading (and the options, 0x44b8f0 / 0x44b9c0): reopen; play the track if on the disc and level > 1 (or forced); not playing -> track -1. On: 0x4dc7a8 = 1, 0x4dc7ac = (state 0x4a80f4 == 6) | `music.c` mission_start |
| 0x468830 | from 0x466b70: on, timeGetTime past 0x4dc7b0 (+60 s, +5 s in state 6): mode 1 / 5 -> off; level > 1 and 0x478770 (the mode changed since last asked) and a track: state 6 -> the track, else track 2 | `music_frame` |
| 0x468800 | off: stop until stopped (0x4786e0); from the options when the level goes to 1 or below and at 0x402961 | not needed |

### The DirectSound set-up and what each sound hands it (audioqa)

| Address | What it does | In the port |
|---|---|---|
| 0x477c10 | the sound system: 0x477d70 (DirectSoundCreate through the import thunk 0x4a35a6, SetCooperativeLevel (+0x18) level 3 - exclusive), the primary buffer (DSBUFFERDESC size 0x14, flags 0x11 = DSBCAPS_PRIMARYBUFFER \| DSBCAPS_CTRL3D; CreateSoundBuffer +0xc), GetCaps (+0x10, DSCAPS size 0x60: dwFreeHwMemBytes to 0x5e2a70 - 500,000 when 0 - and dwMaxContigFreeHwMemBytes to 0x5e2a6c), 0x477ff0(11,025), then QueryInterface (0x4a7bb0) for the 3D listener at device +8 | `snd.h` (the mix is the port's: ASSUMPTIONS.md "snd.c mix rate") |
| 0x477ff0 | (system, rate): the primary buffer's format - WAVEFORMATEX PCM, 2 channels, rate, rate x 2 bytes a second, block 2, 8 bits - by SetFormat (+0x38); an error printed (0x4dddfc) and 0 returned on failure. Callers: 0x477c10 11,025; 0x44e6e0 (a cutscene starts) 22,050 (0x5622), and 11,025 (0x2b11) again on its failure paths, 0x44ed90 at its end, 0x44e400, 0x44f090, 0x44f170 | `tools/i76.c` plays cutscenes on a stream of their own |
| 0x466ea0 | (obj, commit): flag 0x20 - SetFrequency (+0x44) ftol(+0x18), whole hertz; 0x40 - SetVolume (+0x3c) ftol(0x5e2cc0[ftol(+0x1c x 0.1 x level)]), whole hundredths of a dB (0x496690 truncates); no object and flags not 0 and not fixed (0x10) - SetPan (+0x40) ftol(+0x20); an object and a listener - 0x466fa0, then flag 0x200: the object let go (0x41f6f0 for type 1), state 0x10; commit set - the listener's CommitDeferredSettings (+0x44); flags 0x1e0 cleared | `sfx.c` apply (the volume truncated since audioqa) |
| 0x466fa0 | the DS3DBUFFER at 0x5e2ef0 (size 0x40): position (the object's: 0x42e6d0's matrix row at +0x28 as doubles, or the listener's 0x5e2e84 for the player's car in a cockpit view - 0x42e620 and 0x4a847c), velocity (0x425be0), min distance 100 with flag 0x200 else 10, max 400, then SetAllParameters (+0x30, DS3D_DEFERRED) - only for a buffer with flag 0x100 and a 3D interface (+0x58) | `sfx.c` apply |
| 0x467f70 | the defaults: DS3DLISTENER 0x5e2e80 (size 0x40, distance and rolloff factors 1, Doppler 0.8) and DS3DBUFFER 0x5e2ef0 (cone angles 360 / 360, cone orientation (0, 0, 1), outside volume 0, min 25, max 400, mode 0 - DS3DMODE_NORMAL) | `sfx.c` |
| 0x467a60 | the listener (SetAllParameters +0x28, deferred): position 0x4a85e8 / f0 / f8 (doubles), velocity of the object 0x423fc0 returned (the player's car, kept at 0x4a8660), front = the third column of the camera matrix 0x4a84c8 (+8, +0x14, +0x20), top = the second (+4, +0x10, +0x1c) | `sfx.c` listener |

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
| 0x429c70 | a vehicle's frame: n = ftol(20 dt) + 1 equal steps of dt / n (0x451250, at most 20; routes3); controls (0x42b830) then dynamics (0x472360); a coarse step (0x473440) for cars far from the camera | `game.c` (no coarse step) |
| 0x481d00 | the player's keys: throttle up adds (1 - t/3) x 0.4 a frame, down takes (1 - t/3) x 0.5, steering is sqrt(t/3), t the seconds held (up to 3); with none of the four held (0x481d77) throttle and steer are the analog functions x 1/65536 (0x4defcc, 0x4defd4: a joystick's); both kept within +-0.9999; gear selector, reverse, handbrake | `dyn_keys`, `game.c` |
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
| **17** a collision coming | 0x419210 | 0x419070 | 18 (0x418a50) | clsnTime (leave: 0x419410) |
| **18** no traction: back out | 0x418660 | 0x418500 | 19 (0x418b60) | termBK, clsnTime (leave: 0x418ad0) |
| **19** backing out blocked too | 0x418d70 | 0x418ce0 | | clsnTime (leave: 0x418d80) |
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

Bold rows are rebuilt in `src/ai.c` and `src/ai_combat.c`. Which test pushes 17 (re/out/ptab.txt), always between
the 16 and 18 pushes: 0x418ee0 on 2, 3, 20 - 23, 25 - 27; 0x418e70 on 6, 8, 11, 13, 14, 24, 28; 0x418df0 on 1, 4, 5,
9, 10, 29, 30 (of these, the port has rows 6, 20 - 30). Rows 16 - 33 have no sensor list (+0x0c count 0).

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
| 3 (0x413b64) | mortars: see "The aim tests by family" below (`ai_aim.c`) |
| 4, index 1 - 3, 11 - 13 (0x413fd7) | guided rockets: see "The aim tests by family" below (`ai_aim.c`) |
| 5 (0x414288) | within 20 (3D), and the gun -> target direction (scaled by 1 / the car-target distance) . gun axis > 0.6 |
| 6 (0x4143f4) | droppers: target a vehicle, the car not class 8, direction >= 1, not a class-1 car that is itself in the air (the shooter's vehicle +0x454 & 4 - 0.13.0 tested the target's); the target not ahead along my velocity; t = x-z distance / its speed (9.9 when standing), at most 7; 0x413810(target, t) within 2.5 of me |

**nearestEnemy (0x409590)** (entity, variable): over the team lists, skipping team 0 unless 0x461900 or 0x407370 is
set (both 0 in a story mission) and the entity's own team (+0x10 >> 16 & 7), the live car (flag 0x20 clear) nearest
in x-z; the variable gets its index in the script's entity table (added there, 0x41f440, when missing); with none,
the table's next slot is cleared and the variable gets that index.

**Seeing a collision coming** (behaviour 17). The driver record's fields: +0x9d00 when the car was last hurt
(0x40fc80, called from the damage code 0x45d7c0 / 0x45db40; goto's search frame 0x41d4a0 sets -10), +0x9d14 avoid
(setAvoid; 0 for class 9), +0x9d18 skip-a-frame, +0x9d1c speed on entry, +0x9d24 time of entry, +0x9d28 time to the
hit, +0x9d2c what would be hit (0: the ground), +0x9d30 1.0 when a car or a building was seen, +0x9d34 the end time
shared by 16 - 19 ("clsnTime", 0x418290: now > +0x9d34), +0x9d40 / +0x9d4c the car's reach in x and z.

- 0x409020, before the script, for every car in the drivers' lists (0x408510 registers vehicles that are not class 8):
  reach = from the position to position + (n x (f x n)) x min(1/dt, 10000) x 50 x direction, n the ground normal
  (0x491bf0) and f the nose, widened by 3 in x and z (+0x9d40 lo, +0x9d4c hi; y not written).
- **0x416a80(car, steer, throttle, &hit, &kind, &dur, cars_only, wide, &ttc)**, the look ahead: the controls are put
  on the car, 0x473590 runs the dynamics core (0x473600; 0x474750 for a car far from the camera, 0x42b810) one frame
  into locals (speed, velocity, flags, acceleration, turn rates, matrix) and the controls are put back. Then unless
  cars_only: 0x415080 on that matrix and position (hit: *hit = 0, return 1); 0x415da0; unless cars_only: 0x4158c0
  from 0.3 below the predicted place along the predicted matrix's up row (0x416c25: local +0x6c, the second row of the
  matrix 0x473590 hands back at +0x60 - not the velocity, which is at +0x34; routes2) with the sweep (n x (f x n)) x min(1/dt, 10000) x 50 x direction, n under that
  point, f the predicted nose; then, when rand() % 1000 > 850 + 150 x (1 - steering skill), 0x4163d0 (projectiles:
  the weapon table 0x5e1a40, kinds 12, 14 - 17, 19, within 200 and 3 s); nothing: *kind = 0, *dur = 0.5, return 0.
- 0x415080(matrix, pos, vel, speed, &dur, direction, close, &ttc): with close 0, two points 2.5 either side (the
  matrix's first row) stepped 2.5 at a time along direction x nose (x, z) from 2.5 up to max(20, 1.5 x speed): the
  left point in a blocked cell (0x48e280) -> *ttc = distance / speed (FLT_MAX under 0.0001); a side's ground rising
  over 1.5 or falling over 1 in a step, or the two sides apart by over 1.5 -> *ttc and *dur = min(distance, 0.5).
  With close 1: one point at 2, 4.5, 7: a blocked cell (only when direction > 0) -> *ttc = 0; a step over 3.4 up or
  3 down -> *dur.
- 0x415da0(car, pos, vel, &hit, &kind, &dur, wide, &ttc, cars_only), over both object lists: class 1 (and 8 unless
  cars_only); reaches overlap (+0x9d40 boxes); xz distance under 100 (0x42e4c0 -> 0x4227b0, a per-pair cache);
  the other one frame on (its velocity from 0x425be0); unless wide, within 60 degrees of this car's velocity
  ((v.d)^2 >= |v|^2 |d|^2 / 4, v.d >= 0). t = closest approach, (dv . dp) / |dv|^2 or 1e7 (written to *ttc), clamped
  to 0 .. 3; ten points of the other at t (0x415b80: centre + nose x {5, 2.5, 0, -2.5, -5} + right x {1.3, -1.3})
  taken into this car's frame at t (its own rows, its y, its predicted x, z + v t: 0x452910, 0x452740): any with
  |z| < 2.5 and |x| < 1.3 -> *kind = 1, *dur = 0.3 if the other's speed >= 5 else min(t, 0.5), *hit = other.
- 0x4158c0(car, &kind, &dur, &hit, point+sweep, &ttc): objects that are not vehicles and not class 4, reach overlap
  (0x469f30 against the object's own reach), spheres within radius + 3 in one frame (0x471b30, 0x46a1d0), class 11
  only when its nose . the car's nose <= 0.8, class 12 only when |that| <= 0.9, then 0x476610 (by the object's kind:
  1 the COLP box, 0x4766b0 -> 0x476df0 with no padding; 2 always; 3 its parts, 0x476870 -> 0x4768c0). A hit: *kind =
  1, *ttc = the closest approach of the car as it is now, *dur = 1.25.
- 0x476610(point, velocity, record, &part, &time, &normal, grow, faces); 0x4158c0 passes grow 3, faces 0; 0x415690
  grow 0, faces 0. 0x4768c0(point, velocity, entity, parent matrix, &part, &time, &normal, grow, faces) walks the
  entity and its siblings (+0x60), each with its children (+0x64) by recursion, the matrix multiplied down (0x4527c0):
  kind = entity +0x10 & 0xf000 (0x46b830 stored it at load); 0x1000 -> straight to the children. The part's sphere:
  its SDF centre (+0x84) through the matrix, radius +0x90 (x 0.75 for 0x5000), against the point within radius +
  grow over the frame (0x46a1d0, with the part's own velocity, 0x471bb0). Missed -> the children. 0x4000 / 0x5000:
  that is a hit (found = 1; the earliest time kept). 0x3000 with faces (+0x80) and the faces argument set: 0x479070,
  else the children; otherwise (0x2000, and 0x3000 without the faces argument): the point into the part's space
  (0x452910, 0x452740), the velocity less the part's, against the box +0x94 padded by grow on every side - 0x476df0's
  last argument (lo - pad, hi + pad); 0x4766b0 passes 0 there.
- 0x476df0(point, velocity, box lo, hi, &time, &normal, pad): the slabs 0x4770f0 in the order x, z, y; dt from
  0x450e50; not when the point is already inside (entry time negative).
- Class 81 parts (ground pads, "lots") are not in an object's tree: 0x493ed0 loads a part whose parent is "world" /
  "null" (0x484880 finds no parent) without a parent when its SDF class is 81 (0x494004), flattens its matrix with
  the object's (0x494030 ..) and links it into the ground list 0x5e3018 (0x48e120), which reuses +0x60 as the list's
  next. Every class 81 part in the retail SDFs (44) has the parent "world". So neither 0x4768c0 nor 0x479db0 sees
  them.
- Push tests, all 0 unless +0x9d14: 0x418df0 (look ahead with steer, throttle, &+0x9d2c, &+0x9d30, &+0x9d34, 0, 1,
  &+0x9d28; and the hit is not the target), 0x418e70 (kind into a local; cars_only 0, wide 1), 0x418ee0 (cars_only, the
  look ahead's seventh argument, = 0 within a second of +0x9d00, else 1 on a link, on surfaces 2, 3, 4, 7, or on 6
  with the route's leg within 1 rad of the heading; wide, the eighth, always 0 - avoid4, see below; then, hitting a
  vehicle, one time in four the car's horn: 0x476440, "vhorn<n>.wav" by vehicle +0x47c).
- 0x419070 (enter): handbrake off, drive, direction 1, +0xa998 = 0. +0x9d28 < 1: the wheel to the other lock
  (0x40a390 / 0x40a3c0, 0.9999 of 0x474fb0); against a class 1 car at 10 or more: over 35 the cruising speed
  (0x409c90: +0xa994, 10 for class 9), else the cruising speed only when the car is in the octant ahead or either
  side (0x42e500 on 0x42e4a0's bearing), then 0x40a410 (throttle + (max - throttle) x skill, capped at 0.75 + skill
  / 4); under 10, 0x40a410 alone. +0x9d34 = now + 2 (1 - steering skill) + 0.5. Otherwise 0x416ef0 writes a
  duration to +0x9d34, then += now + 2 (1 - skill). +0x9d18 = 1, +0x9d1c = speed, +0x9d24 = now.
- 0x419210 (run): skips a frame after +0x9d18. Look ahead with the controls as they are (kind and duration into
  locals): clear -> wheel straight (0x40a3f0), the script's speed (+0x80); +0x9d28 < 1 -> as on entry, +0x9d18 = 1;
  else 0x416ef0, +0x9d34 = now + 2 (1 - skill) + duration, +0x9d18 = 0, the cruising speed.
- 0x416ef0(car, vehicle, driver, hit, &dur, cars_only, wide): side = (now < +0x9d34) ? steer > 0 : steer < 0. With
  the wheel at under 0.05 either way (local +0x40, the wheel on entry; +0x3c is the tyres' limit): a speed of 0.9
  speed + 0.1 cruise, then the wheel at +0.25, -0.25, +0.5, -0.5 .. up to the limit - the first clear try is taken,
  else the one with the lowest 100 - *dur (0x417060 / 0x4170d0: fsub local +0x20, the look ahead's sixth argument;
  lower or equal wins, so among equal durations the last try). Otherwise,
  against a vehicle moving over 2 that is not heading the same way (noses' dot > 0.7; for anything else "same" means
  the car is over 15): throttles 0, 0.2 .. up to 1 (side 1) or the tyres' limit (side 0), then -0.2, -0.4 .. down to
  the braking limit (when that is -0.2 or less) at the present wheel; else the speed 0.9 / 0.1 between present and
  cruising. Then the wheel from its present place in quarters up to the limit and down to minus it, side 1 up first,
  side 0 down first. The first try that hits nothing is taken (wheel, throttle; *dur = the best duration so far);
  none: full lock to side 1's + or side 0's -. "Best" is compared on the try's kind output (throttle tries: strictly
  lower; wheel tries: lower or equal, keeping only the duration).
- 0x419410 (leave, 0x419410 .. 0x419443 - the call graph's size of 4 is wrong): over 3 s since +0x9d24 -> +0x98 = 1
  (the route is done: goto searches again).
- 0x40fc80(attacker, kind, ?, target, source), from 0x45d7c0 when the damage types are non-zero: not a vehicle
  target, or 0x461900 -> nothing; kind & 6 (the ground, 4; a structure, 2) or no attacker -> +0x9d00 = now (0x40fd8d)
  and nothing else; an attacker that is not a vehicle -> nothing; else the shot / rammed / attacked records.
- 0x418a50 (17 -> 18): not class 9, and rolling backwards in a forward direction (v . nose + 0.05 < 0) or 0x415690:
  0x415080 close along direction x nose, else a point moving 7 units (nose x 7 x direction / dt over dt) against
  every other object: spheres within radius + 3, then 0x476610 with 0 growth.
- 0x418b60 (18 -> 19): 0x415080 close (velocity unused) hits, and the ground 5 units ahead of the nose is not 0.1
  higher than here. 0x418ce0 (enter 19): direction turned round with the selector, wheel straight, +0x9d34 = now +
  1.5; 0x418d70 (run): 0x40a4b0, full throttle; 0x418d80 (leave): direction turned round again.
- All of this is per frame in the original: 0x409020 is called once per pass of the main loop (0x401290, at
  0x402359), the frame counter 0x505518 goes up once in it (0x40fad0), and dt (0x4db12c, 0x450e50) is the measured
  frame time clamped to 0.001 .. 0.2 (0x450fa0). So the look ahead covers one frame, 17's swerve swaps lock every
  second frame and 18's traction ring is four frames, whatever the frame rate.
  Frame-rate dependent in the original itself (avoid3): the one-frame prediction (0x473590 takes 0x450e50 at
  0x473594, so the predicted place is speed x dt ahead); the reach 0x409020 (50 x min(1/dt, 10000) units along the
  nose, 0x450e60); 17's wait of one frame after each choice (+0x9d18, 0x41922f / 0x419372), which makes a hit under
  a second away swap the wheel from lock to lock every second frame; 18's four-frame traction ring. The ground test
  0x415080 (2.5-unit steps out to max(20, 1.5 x speed)), the building sweep of 0x4158c0 (50 units in one frame) and
  0x415690's 7-unit point are distances, not times.
- Which ground the drivers ask (avoid3, call graph): 0x415080 calls only 0x48e280 (blocked bit) and 0x491f00 (the
  terrain's height); 0x418b60 calls 0x491f00; 0x409020 and 0x416a80 call the terrain normal 0x491bf0. None of them
  calls the structure query 0x477290, so the look ahead sees the terrain under a bridge, not its deck, in the
  original too. Re-read whole for avoid3 and matching the port: 0x415080 (both modes: which point is tested for
  the blocked bit, the step limits -1 / +1.5 and +-1.5, -3 / +3.4, the tails' times and min(dist, 0.5)), 0x416ef0's
  side choice (0x416f91 .. 0x416fcc), its straight-wheel and throttle loops and both wheel loops' bounds and best-try
  tests, 0x419210 whole, 0x40a390 / 0x40a3c0 / 0x40a3f0, 0x473590, 0x48e280 (round to nearest) and 0x491f00
  (floor, bilinear, x 0.1).
- T01's bend before Seagraves (about 3374 .. 3460, 38220 .. 38310) as the terrain has it: the road (surface 3) turns
  from east to north-east while dropping from about 25 to 8; straight on to the east is a trench at 14 (blocked
  cells), with blocked cells on the road itself at (3392, 38225), (3415, 38255), (3430, 38278 .. 38292),
  (3438, 38308 .. 38315). A car taking the bend at the route's 50 - 56 mph looks 1.5 x 23 = 35 units straight ahead
  along its nose and finds the two sides more than 1.5 apart (the cross-fall of the road) or a blocked cell, 17 - 32
  units on. Of all T01's cells, 31 of 4817 surface-3 cells are blocked, several of them here.
- What the ground does to a car (checked for T01's bend): the blocked bit (bit 12 of the terrain word) is read only by
  0x48e280, whose callers are the route search (0x412030, 0x412db0) and the look ahead (0x415080); the height readers
  (0x491d40, 0x491e90, 0x491f00) mask it off (0xfff); nothing in the vehicle step, 0x477290 or 0x47a8d0 reads it. The
  surface table (0x5e3020, 20-byte rows) is read by 0x48e330 friction (0x475d00), 0x48e340 rolling (0x409cc0,
  0x475100), 0x48e350 roughness (0x42ffb0) and 0x48e360 damage (only 0x472360: above 7.65 m/s and without entity flag
  0x20, damage x dt goes to 0x42a5d0, which keeps the fraction at vehicle +0x458 and puts whole points on a random
  side, rand() % 6 with 4 and 5 none). T01's surface 1 is friction 1.5, rolling 0.1, damage 3 - not deadly. A car
  is destroyed (0x42b790) when it lands 35 below where it left the ground (+0x474: 0x472360 at 0x4725a6, 0x472890 at
  0x4733a7) or comes to rest on its roof (0x46fe20, below). The low ground beside T01's bend is about 10 below the road.
- 0x46fe20 at rest (turn rates about x and z under 0.628, |normal . up| over 0.8, flags without 0x24) on its roof
  (normal . up < 0): entity flag 0x20 -> it only stops turning; else with assist (vehicle flag 0x10000) and not
  0x461900 -> righted (up and right reversed, sound 0x4683c0(4)); else 0x42b790 (class 1, not 0x8020: flag 0x20,
  then 0x429eb0) and it stops turning.
- At the top of 0x40cc10, 0x408c40 / 0x4089d0 refresh the car's weapon list (+0xa714 dirty, +0xa718 count, +0xa71c
  handles) and list the weapons pointing within 0.96 of the target (+0xa6f4, +0xa6f8): firing, not driving.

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
0x46c9b0, 0x42edc0 - not shadows: "Ground scatter" below -, 0x46e360) go into depth buckets (0x48db50, "Depth buckets" below); then [0x58dc54], the
sky 0x407b40 drawn at once, and 0x48d820(1) paints the buckets far to near over it.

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

## Depth buckets (0x48e060, 0x48db50, 0x48d0c0, 0x48d2a0, 0x48d670, 0x48d820) - `bucket.c`

The original has no depth buffer. 0x48e060 hands out a record at the pool pointer 0x5f31b8: +0 corner count n (0:
the record is a sphere), +4 the picture or colour, +8 the polygon kind, +0xc the bucket type, +0x10 the key, +0x14
next, +0x18 previous, +0x1c the corners (24 bytes each: view-space x, y, z, u, v, shade - the smoke's x, y are the
picture's) or, for a sphere, +0x1c the entity, +0x20 .. +0x28 its middle in view space, +0x2c its radius, +0x30 the
detail level, +0x34 the clip flag 0x100. A sphere record's size after +0x1c comes from 0x4eb048 by type (0, 0, 0x58,
0x58, 0x28 ...).

**0x48db50(key)** files the record at 0x5f31b8: dropped when the base 0x5f31a4 is above the key, the index
round(key - base) is over 0x1000, n is over 16 or the type is 12. Type 1 (a road) leaves ranges (0x48d0c0): from its
bucket for round(far - key) buckets (far = its deepest corner), each gets a 16-byte entry { least x, greatest x, the
record's own bucket } in the range table 0x5f3180 (pool 0x5f31b0). Type 11 does the same as a sphere (0x48d2a0: x
-+ r, far = z + r). Every other type over 1 asks 0x48d670(bucket, least x, greatest x) - over a sphere's x -+ r -
for the least home bucket among the ranges of its bucket whose x range holds its least x (emax > xmin >= emin) or its
greatest (emin <= xmax < emax), and moves there when that is above 0: a record over a road is painted with the road's
nearest bucket, after it. Types 5 and 6 then look their entity up in 0x48d400's table 0x582124 (0x5821c0 entries,
made by 0x48d530 from the objects' collisions 0x469db0) and, when it has one, only update that record (+4, +8 from
+0x30 / +0x34). The bucket (0x5f31a8, 12 bytes: head, tail, count): an empty one takes it as head and tail; type 10
goes before the first record after the head whose type is over 3; any other before the first record, the head
included, of type 4 .. 9 with a smaller key; else at the tail.

**0x48d820(clear)** paints bucket round(0x5f319c) (at most 4096) down to bucket 0, each from its head; a record of
type 12 or more or of 16 corners or more ends its bucket. A polygon goes straight to 0x43d730 (which clips it with
0x4d7488[kind] and draws it); a sphere to the type's drawer 0x4eb010: 0 - 2, 4, 8, 9, 12 0x48ccc0 (nothing), 3 and
11 0x48cd60 (0x4a3c20, the shadows), 5 0x48cd20 and 6 0x48ccd0 (the models' tree drawers 0x434f10 / 0x4352e0 /
0x4356f0), 7 0x48cef0, 10 0x48cd80 (the headlight mask's faces). Type 6 first looks its entity up in 0x5f31ac's
table (0x90-byte records, from 0x48d450 for an effect on a holder) and may file itself again in a nearer bucket. Then
everything is cleared, 0x5f31a4 = 1e6, 0x5f319c = -1e6. The range: 0x492090 sets 0x5f31a4 = -300 and 0x5f319c = the
deepest terrain vertex + 300 (0x4a75c0); 0x48e8d0 -300 and 900 when there is no terrain; 0x471390 (the mirror) and
0x4210b0 (the radar) -10 and 500.

**Who files what** (0x407550's order: 0x48e8d0, 0x491180, 0x46bdc0, 0x46d3d0, 0x424b90, 0x46ebb0, 0x46c9b0, 0x42edc0,
0x46e360): type 0 the terrain (0x48ffa0 / 0x48f7b0: key the polygon's deepest corner before the clipper; then
clipped in place and dropped if nothing is left), 1 the roads (0x491180: key the section's nearest corner) and
0x491650's flat objects, 2 0x46bdc0, 4 0x42edc0, 8 0x46ebb0 / 0x46c9b0 / 0x46c5e0 / 0x46d3d0, 9 a smoke particle
(0x46e650: key its depth), 10 a headlight mask (0x4919e0), and 0x424b90's objects: for the world list 0x547e60
(0x78-byte entries: +0 entity, +4 middle, +0x10 radius) an entity with flag 0x100 puts each child in (type 7 with
flag 0x40, else 5; key z - r of the child's +0x84 / +0x90; class 0x34 with a holder goes through 0x48d450 instead);
any other but the cockpit's own car (0x4a8660) that 0x43d180 sees (radius x 1.1) goes in list A when 0x42e640 says
so (classes 1, 7, 9), else list B. Then: list B's shadows (type 11, option 0x5e14d6, z < 50), list A's (type 3), list
B as type 6 (key z - r), by night (0x43a090 0) the cockpit car's mask (0x4919e0 with key -5), list A as type 6, and
by night each of list A that 0x42e570 passes (classes 1, 8, 9) its mask +0x440 unless hidden. 0x4919e0(mask, camera,
key): nothing unless 0x43d180 sees it; a sphere record of type 10 whose key is the given one when the mask's middle is
deeper, else the mask's own z - r.

**The quadtree's neighbours (0x48f090, 0x48f360).** 0x48f090(x, z, level, corners) culls the node (0x48f270), makes
it (0x491d90) and, while 0x48f720 says so, builds its children (+0x10 (x + h, z + h), +0xc (x, z + h), +8 (x + h, z),
+4 (x, z)), then links them: 0x48f360(+4, +8, 0), (+8, +0x10, 4), (+0x10, +0xc, 8), (+0xc, +4, 0xc). 0x48f360(a, b,
side) by the split flags (+0x14) of the two: both split - the two pairs of children along the side, one by recursion
and one by the loop; one split - the other, a leaf, takes as the middle point of that side (+0x22 / +0x26 / +0x2a /
+0x2e, if still -1) the corner of the first of the split one's two children along it that exists, counts it (+0x1c)
and makes that side its fan's apex (+0x1e = 1, 3, 5, 7): the last side linked is the apex. 0x48f720 splits a tile over
32 cells, or one whose far corner (x + 2^L, z + 2^L) is within 0x5e30c8 x 4^L (squared cells) of the camera's x and z;
0x48e8d0's 0x5e30f8 (the camera's height x 0.625) is read by nothing.

**The options' defaults (0x44d660, 0x44e260, 0x44e1c0, 0x44e000).** 0x44d660 zeroes the player record 0x5e1490,
copies 0x44e260's preset over the options block 0x5e14d0 (14 bytes), sets 0x5e14de .. 0x5e14e3 = 3, 5, 10, 8, 1, 0,
then reads I76PLYR.DEF (0x58 bytes) over all of it if the file is there. 0x44e260 picks row 3 of 0x4daf38 when the
measured processor speed 0x55f634 is 166 (0xa6) or more, else row 1 or 2 (by the memory 0x55f638 under or over 30 MB)
from 133, else row 0. The rows: { 7,1,1,1,1,1,1,1,1,1,1,1,3,1 }, { 5,1,1,1,1,1,1,0,0,1,1,0,3,1 },
{ 5,1,1,1,1,1,1,1,0,1,1,1,3,1 }, { 5,1,1,1,1,1,2,2,1,1,1,1,3,1 } - byte 7 is the terrain detail 0x5e14d7 (0x48e300:
0 6.4, 1 16, 2 40), byte 6 0x5e14d6 the shadows, byte 0xb 0x5e14db the textured terrain. 0x44e1c0 (from 0x401290):
GlobalMemoryStatus (0x6084c8) for the memory, 0x44e000 for the speed: GetSystemInfo's processor type 386 / 486 / 586
(0x182, 0x1e6, 0x24a) times a loop on the PIT (ports 0x40 - 0x43) and returns MHz, snapped to 60, 75, 100, 120, 133, 150, 166, 180 or 200 when within a few of one; any
other type gives -1, which 0x44e1c0 takes as 200.

## Shadows (0x424b90, 0x4a3c20, 0x4a36f0, 0x4a3a80, 0x4a3870, 0x4a35c0, 0x452480, 0x451a30, 0x43b050, 0x43b690, 0x442a70) - `shadow.c`

**Who files them.** 0x424b90, after sorting the world list's entries into list A (0x42e640: classes 1, 7, 9) and B,
and only with option 0x5e14d6 on: for each entry of list B, then of list A, whose view-space middle is less than 50
deep (`cmp eax, 0x42480000; jge`: the float's bits, so any negative depth passes), a record (0x48e060) of type 11
(B) or 3 (A), +0x1c the entry (not the entity: +0 of the 0x78-byte entry is the entity, +4 its middle in the
entity's space, +0x10 its radius), +0x20 .. +0x28 the middle in view space, +0x2c the radius, +0x30 the detail level
(3 when the option is 1, else the entry's own as computed for its type-6 record), filed by z - r (0x48db50). Type 11
leaves ranges like a road (0x48d2a0); type 3 is moved by them like any type over 1. The records are filed before list
B's type-6 records, so within a bucket a shadow comes before its object (0x48db50 puts a type 6 of equal key after
it). 0x407550 clears the bitmap 0x58d890 (stride +0, bits at +0x10 = 0x58d8a0) with 0x439390(.., 0) every frame the
option is on.

**0x48cd60 -> 0x4a3c20(record + 0x1c, camera).** The light: 0x43b050(out, entry) (below) to 0x58c480. Then each
child of the entity (+0x64, then +0x60 siblings; 0x4a3da0 / 0x4a3e50 recurse into their children with the matrix
child x parent, 0x4527c0): one not hidden (flag bit 0) whose model at the record's detail (0x47dc70) has 3 vertices
or more (+0x5c, +4) gets 0x4a36f0(child, matrix) - 0x4a3a80 when the record's entity is of class 9 (the
helicopters). The entity's own model (+0x5c of the root) is not used.

**0x4a3870(out matrix, part, M).** P = M x the part's +0x84 (0x452740); Q = P - 128 x light (0x4a7bd4). 0x4a35c0(hit,
P, Q): none unless the ground (0x491f00) under P is below P.y and the ground under Q above Q.y; then up to ten
halvings: M = (P + Q) / 2 (stored as floats), h = ground(M) - M.y; |h| < 0.2 (double 0x4a7bc8) is the hit, h's bits
over 0x80000000 (M over the ground) make M the new P, else the new Q; ten without a hit: none. From the hit H, three
points on the ground: A (H.x, H.z - 2), C (H.x - 2, H.z + 2), B (H.x + 2, H.z + 2) (0x4a7bd8 = 2), each at
0x491f00's height; 0x452480(plane, A, C, B): n = (C - A) x (B - A) times 1 / |n| (0x4529a0), d = -(n . A).
0x451a30(out, plane, light): none when light . n < 0.1 (0x4a60b0); k = -1 / (light . n); the matrix with rows
I + k n_i light (each row light times k n_i, plus 1 on the diagonal) and position k d light: x' = x + k (n . x + d)
light, the point carried along the light onto the plane. Then out = M x that x the camera (+0x40) (0x4527c0 twice).

**0x4a36f0(part, M) / 0x4a3a80.** The light in the part's space: (M row 0 . l, row 1 . l, row 2 . l). The model's
vertices through 0x4a3870's matrix (0x452740 into 0x58dcb0); every face (+0x14, then +0x30) whose plane normal
(+0xc) . that light is not below 0 (`fcomp [0x4a7bd0]`, 0.0) becomes a polygon of its corners (+0x40, 16 bytes each,
the vertex index first) with shade 0 (+0x14 of each 24-byte corner), drawn at once by 0x43d730(camera, corners, n,
colour 0xfe, kind 0xc0). 0x4a3a80 does the same with kind 0 (0x43ea00: flat, through the LUM at shade 0) for a face
whose third flag byte (+0x1e) is 0 and 0xc0 for one where it is set. Kind 0xc0 is 0x442a70 (clipper 0x4409c0, the
same as kind 0's): per pixel, when its bit in 0x58d8a0's bitmap is clear, pixel = 0x5c0350[pixel] and the bit is set
- no pixel is darkened twice in a frame, whatever casts the shadow.

**0x43b050(out, entry): the shadows' light.** By day (the time-of-day entry's first word 1): 0x5e0460, the light the
models are lit by. By night: P = the entry's middle through the entity's matrix (0x452740); for each visible light
(0x550f94, count 0x550f78) not on the entity itself (+0): d = +0x60 - P (+0x60: 0x43a4d0's copy of the light's world
place, raised by 25 with +0x2c = -25 when it is less than 25 over the ground; the record is otherwise not cleared
there), v = 1 / (|d|^2 x +0xc + 1); a spot (+4 bit 0) multiplies it by w = ((1 + (+0x30 . d') / |d'|) / 2)^(+8 /
4), d' = d with y + (+0x2c), w 0 at or under 0.001 (fyl2x / f2xm1 / fscale) - a point light's w is 1. The light with
the greatest v (above 0, the first of equals) is used when 1.5 x the entry's strength (0x4d6864, 0x4a5ec8) is below
its v: out = (+0x60 - P - (0, 15 w, 0)) made unit length (0x4529a0); else 0x5e0460 (the moon).

**0x43b690(palette struct 0x58d860; from 0x401290 after the palette is loaded).** For each palette colour (RGB at
+0xe0, each byte x 0.00392157 as 0x43bcc0 keeps them at 0x5ae550): v = max, s = (max - min) / max (0 when |max| <=
0.0001), h = -1 when |s| < 0.0001, else 60 x ((g - b) / delta, (b - r) / delta + 2 or (r - g) / delta + 4 as r, g or b
is within 0.0001 of the max), + 360 if negative. A step = min(0.35, 0.95 - v) / 16 (floats 0x4a5f20, 0x4a5f24,
0x4a5f28); sixteen values v, v + step, ... go through 0x43baf0 (HSV to RGB: h >= 360 (bits 0x43b3fffd) is 0, i =
floor(h / 60), f, p = v(1 - s), q = v(1 - s f), t = v(1 - s(1 - f)), the usual six cases (jump table 0x43bca0);
with s under 0.0001 r = g = b = v when h is -1, else nothing is written) and the nearest palette entry (squared
distance over 0x5ae550, best starting at 1e6, the first of equals) into row k of 0x5af150 (sixteen rows before the
TBL); then the value after the sixteenth step (left on the FPU, extended) less 0.6 (0x4a5f30), not below 0, makes
0x5c0350[colour] the same way. Then 0x5af150's columns 0xe0 .. 0xef get, in every row, the entry nearest the colour itself. The nearest
entry's index ([esp+0x34]) is not reset between colours (it always finds one).

**Ground scatter (0x42edc0, bucket type 4; not shadows).** With option 0x5e14d2: the camera's place snapped to a
100-unit grid (0x4d5c68 / 0x4d5c70, moved when the camera leaves the cell); for each entity of the list 0x550998
(0x42ed80: a holder's children, given flag 0x40 and class 5) and each of nine offsets (0x4d5c78: -100 .. 100 in x and
z), the place = offset + the entity's position + the grid corner; the ground's surface type there (0x48e380) picks a
row of 0x4a5a90 (+0 on, +4 the detail for 0x47dc70); drawn only when that ground is not more than 5 over the
ground under the camera, the place is within 120 deep and 0x43d180 sees it (radius 2): the model through 0x58c4a0
(its position set to the place on the ground), lit (0x43aa90), each face its own type-4 polygon (kind 0x4d6078 &
entity +0x14, texture 0x47c320) by its deepest corner. Rebuilt by the "detail" work: `scatter.h` has the whole of it.

## The models' face tree (0x4356f0, 0x434f10, 0x4352e0, 0x434a40, 0x434e70, 0x4351f0, 0x435b90) - `facetree.c`

The bucket drawers 0x48ccd0 (type 6) and 0x48cd20 (type 5) pick 0x4352e0 or 0x4356f0 by the record's +0x38 / +0x3c
(0x424b90 leaves both 0 on a type 6: 0x4356f0), 0x434f10 for a type 5 whose entity has children. 0x4356f0(record +
0x1c, camera): the pool 0x5509e4 (0x58dcb4), the tree root 0x550a50 = 0; the lights for the entity (0x43a7c0); its
own model at the record's detail (0x47dc70) puts each of its faces into the tree as a node that is never drawn
(0x4351f0: +4 = 0, +0x24 the face's middle +0x34 through the model-to-eye matrix, +0x30 the face's plane +0xc through
it by 0x452890: n' = n.x row0 + n.y row1 + n.z row2, d' = d - n' . position); its children (and theirs, 0x434e70)
not hidden with a model go through 0x434a40; then the entities of the group +0x20 (the bucket links, below) the
same way. 0x434a40(entity, matrix, camera): the vertices to the eye (0x452740; entity flag 0x40: the camera's
rotation replaced, 0x58c4a0), their shades (0x43aa90); per face a node: +0x24 the middle, +0x30 the plane, both in
eye space; when the plane's d is above 0 as an integer (the eye on the inner side - the GEO's planes face into the
model) the node goes into the tree with +4 = 0 (not drawn); else +8 the entity, +0xc the texture name, +0x1c the
colour (+8), +0x20 the kind (0x4d6078[flag0 (0 -> 4)][flag1], | 0x80 for flag2, & entity +0x14, | 0x550a04), +4 the
corners and +0x48 .. 24 bytes each (eye x, y, z, u, v, the shade of the corner's normal). Into the tree: from the root,
plane . middle + d below 0 (fcomp 0.0) goes to +0x44, else +0x40, until a free branch. The face's middle +0x34 is
0x47d2d0's: the corners' vertices summed (floats) times 1 / n. The walk: down from the root pushing each node, to
+0x40 when its d's bits are over 0x80000000 (negative), else +0x44; pop a node, draw it if +4 (0x43d730, a textured
kind losing 0x14 when 0x47c320 finds no texture), then on down from +0x44 when d is negative, else +0x40.
No retail SDF has an SOBJ chunk (0x4949a0, the root's model), so a structure's root gives no nodes.

**The bucket links (0x48d530, 0x48d400, 0x48d450).** 0x469db0 (the broad phase) calls 0x48d530(static, mover) when a
mover's box overlaps a static one's: unless the mover is already linked, or either is the cockpit's car (0x42e620)
in a cockpit view (0x4a847c), the static entity gets a group (0x90 bytes from 0x5f31ac, pool end 0x5f3184: +0 the
entity, +4 the first argument, +8 1e6, +0xc the count, +0x10 sixteen bytes per member: entity, ?, +8 the record, ...
up to 8) or joins its own, and the mover goes into 0x582124's table (at most 20: { group, member }). 0x48d450(entity,
holder) does the same for an effect (class 0x34) on a holder, keyed by the holder's root. In 0x48db50 a type 5 or 6
record whose entity has a table entry with a group is not filed: 0x48d400 writes its bucket to the member, and the
member takes the record's detail and clip flag; the holder's own record, painted by 0x4356f0, puts the members'
faces into its own tree. Shadows (types 3, 11) are never linked. Rebuilt by the "fidrender" work (`bucket.c`;
section "The picture without a depth buffer"), but for 0x48d450.

## Models' colours (0x47d2d0, 0x48cef0, 0x43aa90)

0x47d2d0 reads a GEO face: its RGB becomes a palette index with 0x43c050 (the nearest entry by squared distance of
r, g, b / 255 over the palette at 0x5ae550, the first of equals) at +8, the RGB at +9, the three flag bytes at
+0x1c, the texture name at +0x20 (".tmt", else ".map"). The face's kind is the dword at 0x4d6078 + 32 x flag0 +
4 x flag1 (rows 3 and 4: 4, 0x14, 6, 0x16, 0x44, 0x54, 0x46, 0x56; row 5 the same + 1; rows 1, 2: 0xe3), with
(kind & ~0x60) | 0xa0 if flag2 is set (so 0x48cef0; the models' drawer 0x434a40 takes kind | 0x80, see
"Translucency and night lights"), masked by the object's +0x14; a face whose texture does not load loses 0x14.
Model vertex shades, 0x43aa90: the light in object space, s = -(the entry's strength); by day (the entry's first
word 1) max(0, (n . light) x s) x haze(vertex depth) + ambient, by night the same without the haze plus each point
light of 0x550f80; at most 1. The GEO's plane and vertex normals point into the model.

## Translucency and night lights (0x434a40, 0x443910, 0x42d660, 0x4857d0, 0x43a1f0 .. 0x43aa90)

**Translucency.** WRLD +56 names the TBL; 0x492fd0 copies it to 0x5b0150 (after 0x43b5a0 fills 0x5d0450 with
identity rows and 0x5c0250 with 0xff) and 0x43c100(.., 0xff) makes row 255 of both 0x5d0450 and the TBL the identity
(the retail TBLs' row 255 is a copy of row 0). A TBL row k is about palette colour k half-and-half with each colour.
The models' drawer 0x434a40 (from the bucket drawers 0x434f10 / 0x4352e0 / 0x4356f0 / 0x434e70 / 0x435be0, through
the class draw 0x48cd20) sets a face's kind to 0x4d6078[flag0][flag1], | 0x80 when flag2 is not 0, & the entity's
+0x14, | 0x550a04 (the item's clip flag 0x100); a flag0 of 0 becomes 4 first. Span drawers by kind (table 0x4d6c88)
for the bit-0x80 kinds: 0x84 / 0x85 / 0x8c / 0x8d / 0x9c / 0x9d -> 0x442d90 and 0x94 / 0x95 / 0xd4 / 0xd5 -> 0x443910:
out = TBL[texel << 8 | screen]; 0xa4 -> 0x443320 and 0xb4 -> 0x444150: out = TBL[screen << 8 | texel] (the
0xa0 kinds of 0x48cef0 / 0x48e280 / 0x491d40); 0xc4 -> 0x4424e0: 0x5af150[texel << 8 | screen] (sixteen rows before
the TBL, built by 0x43b690); 0xc0 -> 0x442a70: 0x5c0350[screen], each pixel once a frame (a bit per pixel); the other
odd kinds (0xa5 .. 0xb7 ...) go to the flat drawer 0x43ea00. None of these apply the LUM. 0x43b690 (from 0x401290,
with the palette) builds 0x5c0350 (each colour's HSV value less 0.6, the nearest palette entry) and 0x5af150 (sixteen
brightening steps of value + 0.35 ... for each colour, entries 0xe0 .. 0xef their own colour), through 0x43baf0.
Faces with flag2 in the retail GEOs (159): flag0 / flag1 4 / 5 and 5 / 5 (kinds 0xd4, 0xd5) - `hdlt_msk`, `hdlv_msk`
(`headlt.map`, texels 0 .. 11: palette entries 1 .. 11 are pale yellows and whites, 0 black), the `az`, `cg`, `cm`,
`dl`, `fr`, `sv` cars' `xxNNhlgt` glass (`hl1`, `hl3`), the helicopters' `ucNNprob/prof`, `ugNNprob/prof` (`blade101`,
`blade201`), `ak1_brn2` / `ak1abrn2` (`blast`); and 4 / 4 untextured (0xc0) in `hj1_lgt1`, which no definition names.

**Car lights.** 0x485ac0 keeps a vehicle's parts by class: 38 -> +0x440 (the mask), 65 .. 70 -> +0x408 .. +0x41c,
71 -> +0x3a0 (headlights: `xx11hlgt`, with `xx11tlgt`, the tail lights, under it), 72 -> +0x3a4 (`xx11blgt`, brake
lights). 0x429210 starts +0x454 with 0x40 (lights on) when the time of day is a night one (0x43a090 != 1). 0x42d660(car,
toggle) - from the car's frame 0x42b830 (class 1's 0x429c70) every frame unless dead (+0x454 & 0x20), with the
switch request +0x100; from 0x42ac90 and the script's 0x40b7c0 - flips 0x40 on a toggle, then: lights = bit 0x40,
off if min(+0x178 / +0x158, +0x18c / +0x168) (the front's armour and chassis gauge copies over their starting values;
x 0.01 when a start is 0) is under 0.5; 0x43a470 sets the car's light record on or off; the mask's flag bit 0 = not
lights; 0x42e320 / 0x42e2d0 clear / set flag bit 0 on +0x3a0 and everything under it as the lights are on / off.
Then s = bit 0x40, 2 when +0xe4 (throttle) < -0.2, 0 when the back's (+0x184 / +0x164, +0x198 / +0x174) is under 0.5;
+0x3a4 gets flag bit 0 = (s != 2). Entities with flag bit 0 are not drawn (0x434f10, 0x434e70, 0x4352e0 test it on
each child). 0x42c580 (the wreck) clears 0x40, runs 0x42d660, takes the light away (0x43a400) and hides +0x3a4.
VLOC (VDF; 52-byte records: u32 type, float right[3], up[3], fwd[3], pos[3]; 0x4857d0): 0x23 / 0x24 the needles,
0x26 the mask - by day +0x440 = 0; by night 0x493c90 makes an entity named `hdlt_msk` (0x41f440 "hlight") at the
record's place, a child of the car, put in the world list (0x48e120), with `hdlv_msk.geo` as detail model 4
(0x47d700); 0x28 the driver's eye (+0x398), 0x2a a point (+0x12c).

**Night lights.** 0x43a0d0 clears 0x550f70 .. (0xd884 bytes) and picks the time-of-day entry ((hour + 2) mod 24 x 8 /
24): hour 0 (T06, T12, M04, M12) gives entry 0, the moon - the only night missions; 21 gives entry 7, a day one.
0x43a1f0(entity, kind, range, angle, dir, offset) (nothing by day, nor past 0x200 records, nor a second light on one
entity): record (0x6c bytes at 0x550ff4) +0 entity, +4 kind (0 point, 1 spot) | 8 (on), +8 floor(-0.69315 / ln((cos
a + 1) / 2)) with a kept within 0.1745 .. 1.5708 (0x4968d0 is floor: control word 0x173f), +0xc 1 / r^2, +0x10 r (at
least 20), +0x14 -dir for a spot (NULL: -the entity's forward row), else 0, +0x20 the offset; the entity gets flag
0x800. Callers: 0x4540d0 (effects: point, 20), 0x454940 (25), 0x458f40 (projectiles whose type's +0x40 is set -
0x458c50 sets it for kinds 2, 3, 4, 5, 7, 8, 17: point, 25), 0x46d090 / 0x46d160 / 0x46d300 (flame streams: count + 1),
0x4934c0 (LOBJ chunks of SDF / VDF: +0 kind, +0x1c dir, +0x28 offset, +0x3c angle, +0x40 range; no retail file has
one). 0x43a400 removes an entity's (last moved into its place). 0x43a4d0 (each frame from 0x424b90): each record on, in
order, its world place (0x4525c0) +0x54 and eye place +0x48, eye direction +0x3c, world direction +0x30; skipped when
0x43d180 says its sphere of 3 x range is wholly outside the view; at most 24 into 0x550f94 (count 0x550f78); one less
than 25 over the ground (0x491f00) gets +0x64 += 25, +0x2c = -25 (read by 0x43b050, the shadows' light). 0x43a7c0
(entity) (0x434f10, ...): v = 1 / (1 + d^2 / r^2) at the entity's place, x ((1 - dn . +0x30) / 2)^+8 for a spot (0 at
or under 0.001; dn = d / (|d| + 0.5)); kept in a list of min(visible, 4) + 1 slots: insert while not full or when v
beats slot 0, swap the least into slot 0, drop the last slot when full; 0x550f7c the count, 0x550f80 the lights.
0x43aa90(out, eye positions, normals, object matrix, eye-to-object matrix, n) night half: per vertex the moon
max(0, (n . L) x -strength), plus per picked light, att = 1 / (1 + d^2 / r^2) (d from the light's eye place): a point
light max(0, (n . d / (|d| + 0.5)) x att x 0.75); a spot, if -(n . +0x30) > 0, that x att x falloff x 1.25; then +
ambient, at most 1 (no haze by night).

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
| 0x455350 | pull a weapon's trigger (W+0x44) - the drivers (0x40f410); the player's are set by 0x4577c0 (see "Weapon groups") | `combat.c`, `wgroup.c` |
| 0x455d90 | the weapons' frame: groups, turrets (0x455560), 0x458340 | 0x458340 only |
| 0x458340 | per weapon, within the frame's time: reload, gap, burst, trigger (no ammunition: let go); kinds 1 and 18 batch the frame's shots into one call | `combat.c` |
| 0x458710 | firing: sound, ammunition less n, target by kind, the shot request (kind, car, speed, car's velocity, damage, life, gun, n, target) | `combat.c` (no targets) |
| 0x458f40 | the projectile: pooled entity (class 0x33), record (+0 type, +4 / +8 life, +0xc shooter, +0x10 target, +0x14 velocity (0, 0, speed) in its frame, +0x3c shots, +0x44 damage); the rest of the frame at once | `combat.c` |
| 0x4597a0, 0x459d40 | every projectile: life less the frame's time, then its update (0x459b50) while life >= 0 | `combat.c` |
| 0x459b50 | the update by kind: 1, 6, 18 -> 0x4609d0; 2 0x45f8b0; 3 0x460480; 4, 7 0x460f40; 5 0x461340; 8 0x45fce0; 12 0x45f100; 14 - 16, 19 0x45e720; 17 0x45f260 | 0x4609d0 |
| 0x4609d0 | bullets and shells: velocity through the frame (0x471730), each of the record's shots against the objects (0x46a9b0; the shooter passed over for the first 70), then the ground (0x45cfd0) | `combat.c` (straight, no pull) |
| 0x46a9b0 | a step against the collision lists: reach (0x469f30), sphere (0x46a1d0), shape (0x476610: box 0x4766b0, parts 0x4768c0 - kind 0x1000 skipped, 0x3000 0x479070, the earliest part), then 0x45d7c0 with the point in the hit entity's frame | `combat.c` |
| 0x42f380, 0x434540, 0x4303f0, 0x430580, 0x42fca0 | the components' damage: each counted amount off the hit points, one larger than what is left destroys it, keeps the excess and stops. Engine: power x max(share, 0.4 player / 0.275); brakes: max(share x strength, 0.2 x strength); suspension: (stiffness - 0.5) x share + 0.5, +0xc = 5 - 4 x share; wheels: grip max(share x grip, 0.5), rolling (2 - r) x (1 - share) + r | `wreck.c` |
| 0x42c580 | the wreck: +0x450 = 10, flags 0x80008000 less 0x40, 0x46fdb0, 0x46e220, 0x42d660, the explosion (0x4540d0), rand() x 2 / 32767 + 2 and rand() / 32767 + 1 to 0x476170 (rand() % 4, a, b x 6) -> 0x476020: spin = 0x4a66b8[k] x a, up velocity + b x 6 (at most 20), speed, flag 4; damage skins on every side (0x42c4b0 level 4), wheels off (0x45b3f0) | flags, hop and spin; skins and the tail `debris.c` |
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
| 0x45c950 | the hit's effect by class (bytes 0x45cb50 into the jumps 0x45cb30): -1 the ground (type +0x68), 1 / 4 / 8 / 9 +0x80, 2 / 12 +0x98, 3 / 11 +0xb0, 5 - 7 / 10 none (ORDF names 1, 3, 5, 7: ground, car, building, the rest), with its sound | `proj.c` (picture through `fx.c`; no sound) |
| 0x4540d0 | an effect from the table at 0x55f7f8 (hash of the 8-char name; 0x453f50 fills it from the .XDF: +0xc XDFC +0x18 time, +0x10 +0, +0x14 +0x1c damage, +0x18 +0x20 radius); with damage, 0x46a3e0 at once ("Effects") | `proj.c` (damage), `fx.c` (picture) |
| 0x46a3e0 | every object in the collision lists whose bounding circle (x, z) reaches the radius (0x46b190): 0x45d7c0 with the effect as source - type 2, the damage whole (0x4543a0), no falloff, no one passed over; normal = from the object to the blast, point = the sphere's edge toward the blast | `proj.c` (cars only) |
| 0x46ce90 | 16 flame records of 0x360 bytes in a ring (0x4dcdac); the slot tables next 0x5771f8 (i + 1, 19 -> 0) and previous 0x5771a8 (i - 1, 0 -> 19) | `proj.c` |
| 0x46d090, 0x46d160 | per flame shot (0x458f40: kinds 9 - 11, mode kind - 9, the request's damage and the type's +0x80 name): the gun's record, else the ring's next one taken whatever it held (+4 gun, +8 its car, +0x14 count 1, +0x18 head = +0x1c tail = 0, +0x24 mode, +0x40 damage, +0x38 name, +0x88 0; modes 3 and up: none); then while count < 19 and head != next(tail): tail = next(tail), count + 1; +0x10 firing = 1 | `proj.c` |
| 0x46d300 | (0x407550, the frame's drawing, first) every record with a gun not firing: tail = previous(tail), count - 1, twice while head != tail; head = tail frees it (0x46df40); then every firing flag cleared. The weapons fire before (0x455d90 in 0x401290's frame), so a gun not firing every frame loses 2 and gains 1: at 20 shots a second the stream keeps 1 - 3 points at 30 frames a second and reaches 19 only below 20 | `proj.c` |
| 0x46d3d0 | (after it) each record with a gun and head != tail: a gun or car being removed (+8 word) frees it; the gun's world matrix (0x42e6d0), P its position, F its forward axis, dt the frame time (0x450f30), n the count; for l = 1 .. n - 1: V = (F.x, F.y - 0.65 x 9.8 x t^2, F.z), t += dt / n; from l = 2: 0x46a6d0(P, 1, muzzle, 1, record {car, type 4, max(1, ftol(damage x dt)) in amount 2}); with a last frame (+0x88): nothing met yet: V += (tip - (P + V)) x (l / (n + 1))^2 x dt x 0.85, tip being last frame's last point (+0x48's position); met (or after): V = (F.x / 8, 0.01, F.z / 8) and the name's effect at P (0x4540d0; xflht1.xdf has no damage); P += V. Then +0x48 = the gun's matrix with the last P as position, +0x88 = 1. The rest (0x452740 of the segments' triangles 0x4dca38 / 0x4dca60 grown by 0.115 a point, 0x43d180, 0x48db50, 0x48e060) is the picture | `proj.c` (no picture) |
| 0x46a6d0 | (a, ra, b, rb, record, &hit): v = (a - b) x 1 / dt (0x450e60); every object of the lists (0x46b1e0 / 0x46b230) but the record's attacker whose bounding sphere (0x4240e0) is within its radius + ra of a, and whose shape 0x476610 meets the path a + v t: the point into the hit entity's frame, 0x45db40; 1 if any. Every object met is burnt, not only the first | `proj.c` (combat_sweep) |
| 0x45db40 | (option 0x4dc464 with entity flag 0x10: nothing) 0x425df0: the entity's class handler from 0x4d3c20 (0x34 a row; structure classes other than 4 take class 2's) with the record and the point; the driver told (0x40fc80, kind 0x10) only when the record's +0xc is not 0 - a flame's (type 4: amount at +0x10) never | `combat.c` combat_hurt |
| 0x455560 | (0x455d90, each frame) every weapon whose hardpoint is of type 3 (turrets) on a car with a radar target (0x421ba0): the shot's velocity taken as the gun's forward axis x GDF speed plus the car's velocity (0x4561a0 with the vehicle record's +0xbc), the time to meet the target from it (0x4139f0, kept within 0 .. 5 s), the target's place after that time (0x413810), and the turret turned toward it; without a target it is turned back to its rest. Weapons +0x3c / +0x40 flags. See "Turrets" | `turret.c` |

## Turrets (0x455560; rebuilt in `src/turret.c`)

**Which weapons.** A GDFC index of 10 and up makes 0x4863d0 (and the GPOF / GGEO handlers 0x486b30, 0x486db0) take
the hardpoint as type 3 whatever its HLOC says, and store index - 10 as the type's +0x50. On the disc: `tmlight`,
`tmmedium`, `tmheavy` (MGs), `tclight`, `tcmedium`, `tcheavy`, `tchades` (cannons), `gtktank`, `gtptank` (tank
cannons), `tdumb` (FireRite), `tsheat` (Aim-Nein), `tsradar`, `tscherub` (radar missiles), `tflight`, `tfmedium`,
`tfheavy`, `tfpyro` (flame), `tthowitz` (family 3 index 13: the only one that does not pitch). Cars carrying one
(VCF WEPN): T05 `t05al03`, `t05cm03`, `t05fc01`, `t05ug01`; T06 `vcpolic1`; T07 `t07uc01`, `vcpolic3`; T08 `t08cm01`,
`t08fy01`, `vfratlr2`; T09 `t09dl01`; T10 `t10cp01` - `03`, `vstank2`; T11 the stationary `c2turr`, `c4turr`,
`flm1turr` - `flm4turr`, `mg1turr` - `mg3turr`, `sp1turr`, `sp3turr` and `t11ug01` - `04`; T12 `c3turr`, `flm4turr`,
`sp1turr`, `vfcoupe3`, `vuchuey1`, `vxmilk1`; T13 `vfratlr1`; T14 `t14cp01`, `03` - `08`, `t14cv01`; T15 `t15as01` -
`04`, `vxturr1`; T16 `t16st01`; T17 `t17cm01`, `t17mx01`, `vfratlr2`, `vfratlr3`; S01 - S07 (`s01cg01`, `s01vcc01`,
...). No story mission gives the player's car (`vppirna1`) one.

**The parts.** 0x486ac0 (GDFC) makes the weapon's root entity (context +0x11c, later W+8; 0x484850 under the car's
root, class 0x32); 0x4863d0 multiplies its matrix by the HLOC frame (0x4527c0). 0x486db0 (GGEO: u32 parts, 12 groups
of 100-byte records; 0x493c10 takes 12 group pointers, three detail levels for each hardpoint type 1, 2, 3, 5 through
the jump table 0x486f68 - type 4 builds nothing) builds the type's three groups under W+8 (0x493c90), then makes
W+4 (0x484850, class 0x29) under the deepest first child, with the matrix GPOF (0x486b30: record 0 .. 3 for types 1,
2, 3, 5 through 0x486d98; type 4 the identity 0x4db298) times the inverse of that part's frame relative to W+8
(0x42e6d0 with a stop entity, 0x452910). 0x457160 (W+8 = context +0xa0, W+4 = +0x9c), for a type-3 row: the set's
+0x2c0 |= 4, W+0x4c = 4; down W+8's first children to the second of class 63 (the gun), and a new entity
(0x41f320(0, "wpns")) between it and its parent (the base): the base's class and flags (the base gets 0x200000, the
new one also 1), identity rotation, the gun's x and z (+0x40, +0x50 doubles; y stays in the gun, x and z cleared),
unlinked and relinked with 0x41fad0 / 0x41fa20. Every turret GGEO has two class-63 parts in group 6: `..T11TU` under
WORLD and `..T11GN` under it. Entity +0x68 is the previous link (the parent for a first child, else the previous
sibling): 0x42e6d0 composes a matrix with +0x68's only where +0x68's +0x64 is the entity itself.

**0x455560** (from 0x455d90 first thing each frame), for every weapon (table 0x55f9c0, 0x50 each; W+0x10 the car's
weapon set at 0x566950, W+0x14 its row): a row of hardpoint type other than 3 gets W+0x3c = W+0x40 = 1 (and for
families 1, 2 or 4 index 0, 0x4333f0 with 0x421d30's target - not followed). A type-3 row with the set's +4 (the
selected row; -1 from 0x454c20) >= 0: target = 0x421ba0(car) (vehicle +0x434 -> the radar's record +0x54 -> its
entity, unless that entity's word +8 is not 0); W+0x3c = W+0x40 = 0; ratio = W+0xc / T+0x5c as 64-bit integers (1
when 0x461900, multiplayer); pitch allowed unless T+0x54 == 3 and T+0x50 == 3; speed = T+0x6c. Down W+8's first
children to the third class-63 entity (the gun; its +0x68 the yaw entity); fewer than three: nothing. Aim v, in the
gun's frame: with a target, M = 0x42e6d0(gun), shot velocity = M fwd (0x423b50) x speed + the car's vehicle record
+0xbc (0x4561a0); t = 0x4139f0(target position (0x432a70 of its +0x18), its velocity (0x425be0), M position, shot
velocity), under 0 -> 0, over 5 -> 5; T = the target's matrix with 0x413810(target, t) as position; v = 0x424060's
record +4 (or T's position when there is none) through T x M^-1 (0x452910, 0x4527c0), normalised (0x416a60,
0x4529a0). Without a target, v = (-yaw.fwd.x, -gun.fwd.y, yaw.fwd.z) of the local matrices. rate = 0x450f30 x ratio x
6 (car class 9) or x 1.5. Yaw: h = x^2 + z^2; a = fpatan(x, z) if h > 0.001 else h; step = rate x sign(a), and a if
(a - step) a < 0; the yaw entity's matrix = [[c, 0, -s], [0, 1, 0], [s, 0, c]] x it (0x4527c0); n = 1 / sqrt(r.x^2 +
r.z^2) (0x4529a0), over 1.001 (0x4a61c8): r.x, r.z, f.x, f.z x n. Pitch, if allowed and |a| < 1.570796298
(0x4a61d0): p = asin(y) (0x497032, `_CIasin`), the same step; m = [[1, 0, 0], [0, c, -s], [0, s, c]] x the gun's
matrix; kept only if |m up.z| < 0.95 (0x4a61d8), with u.y, u.z, f.y, f.z x 1 / sqrt(f.y^2 + f.z^2) when over 1.001.
On target: |p| and |a| under 0.0349065844 (0x4a61e0) - or |a| alone when pitch was not tried; then W+0x3c =
W+0x40 = 1, which 0x4551d0 passes on as +0x48 when W+0x1c (reload) is 0 - nothing traced reads it (0x413b10 and
0x40f410 do not). Then 0x421df0(car, world matrix of the gun - or of the yaw entity when pitch was not tried):
the radar record's +0x10 matrix and +0x50 = 1 (its display).

**Who sets what.** The set's +4: 0x454c20 (-1), the player's weapon groups (0x458030 at 0x458288), and 0x456810(car,
weapon, k) = [W+0x10] +4 = k, called by 0x4089d0 (for each type-3 weapon of a driver's list, unless the car is the
player's - 0x408ac0 runs it from the frame for the drivers, 0x408c40 from 0x40cc10) and by 0x428db0 / 0x428e80 (0)
for the class-8 objects listed at 0x550640 (0x428cc0). The radar's +0x54 is written by 0x4218a0 (callers
0x481d00 - the player's keys -, 0x42ac90 and 0x466980 - network), 0x421760 / 0x421540 / 0x421640 (0x481d00),
0x421840 and 0x4214c0 (clear; 0x40b670) - and, every frame, by 0x420170 for every car but the player's (aimtests:
see "The aim tests by family"), which 0.13.0 had missed: so in a single-player game a driver's turret turns toward
its order target and a class-8 object's toward the player's car. The port runs it since aiclear2 (`ai_aim.c`;
i76sim -noradars leaves it out: then a driver's or a class-8 object's turret is turned back to rest every frame and
its aim test - 0x413b10 with the muzzle's matrix from 0x4551d0 - sees it pointing along its hardpoint). 0x428e80 is the class-8 objects' own firing (0x413b10 against the player, with 1.0 / 1.0 as
the skills, every frame for mode 1 or one frame in rand() % (2 x mode - 2) otherwise) - not rebuilt.

## The aim tests by family (aimtests; rebuilt in `src/ai_aim.c`)

0x413b10's arguments: (shooter, target, skill +0xa828, skill +0xa824, slot, the driver's list +0xa718, the slot's
record {+0 GDFC index, +4 family, +0x14 speed}, the gun's world matrix from 0x4551d0 {forward +0x18, position
doubles +0x28}). The family picks a case of the jump table 0x414d0c (0: "Weapon with no type" 0x4a9394; 1, 2:
0x41461d; 3: 0x413b64; 4: 0x413fbc; 5: 0x414288; 6: 0x4143f4; over 6: "Unknown weapon type" 0x4a936c). 0x413fbc takes
index - 1 into the byte table 0x414d34 (0 0 0 2 2 2 2 2 2 2 1 1 1; over 12: 0x41461d) and the jump table 0x414d28
(0x413fd7, 0x413fd7, 0x41461d): indices 1 - 3 and 11 - 13 are guided, 0 and 4 - 10 aim as guns. 0x4223e0(out, entity)
is a per-frame cache (hash (e x 1741 + 2731) % 113 into 0x50e680 / 0x50cd80, 32-byte rows) of the entity's heading,
its velocity's heading and 0x424130's point - the bounding-sphere centre - which the gun, guided and flame tests use
as the target's place. The GDFs: mortars he mortar 0, wp mortar 1, cluster-bomb 2, ezk mortar 3, howitzer 13; guided
aim-nein msl 1 (kind 3, heat), drradar msl 2 / cherub msl 3 (kind 8, radar), the turrets' 11 / 12 / 13.

| Address | What it does | In the port |
|---|---|---|
| 0x413b64 | index 3: r = rand % 1000 + rand % 1000; skill +0xa828 x 3500 (0x4a53ec) < r: no. d = the car's forward row (+0x30), negated unless the gun's forward axis . it > 0; shot velocity v = d x 500 (0x4a53f0); t = (car - target) . (tv - v) / \|tv - v\|^2 (1e7 when \|tv - v\|^2 < 0.01, 0x4a53e4), tv = 0x425be0(target); t negative (bits above 0x80000000) or over 0.2: no; p = 0x413810(target, t); yes when (p - (car + v t)) in x and z squared is under 400 (0x4a53f8). Indices 0 / 1 / 2: k = 0.3 / 0.25 / 0.4, reach 80, limit 400 / 400 / 150; p = 0x413810(target, k); yes when (p - (car + 80 x gun forward + 0x425be0(car) x k)) in x and z squared is under the limit. Any other index: 0x402c80("Unknown mortar type", 0x4a9380) and on with k, reach and limit never set | `aia_mortar` (other indices: no) |
| 0x413fd7 | r = rand % 5000 (0x1388); skill +0xa828 squared x 1000 (0x4a5410) < r: no. d = 0x4223e0(target) - gun position; l2 = \|d\|^2 over 62500 (0x4a5414): no; -0.0001 < l2 < 0.0001: no; c = d / sqrt(l2) (0x4529a0) . gun forward. l2 >= 625 (an integer compare of the bits): c >= 0.85 (0x3f59999a) else no; then index 1 or 11: \|target forward row . gun forward\| > 0.75 (0x4a5438, a double) else no; then 0x413570(car, target). l2 < 625: the same with 0.95 (0x3f733333) and 0.7 (0x4a5428) | `aia_guided` |
| 0x414288 | l2 = \|car - target\|^2 (the entities' doubles) over 400: no; d = 0x4223e0(target) - gun position; -0.0001 < l2 < 0.0001: yes; yes when d / sqrt(l2) (the car-target distance, not \|d\|) . gun forward > 0.6 (0x4a5440) | `aia_flame` |
| 0x41461d | (as in "The drivers' combat": the target's place is 0x4223e0's, the sphere centre - 0.13.0 used the origin) | `ai_combat.c` `aim_gun` |
| 0x4143f4 | (as in "The drivers' combat"; the "in the air" test is on the shooter: ebx = arg 0 at 0x41444b) | `ai_combat.c` `aim_dropper` |
| 0x420170 (car, radar record) | from 0x4202d0 - the class-34 entity's (the radar's) slot +0x10 in 0x4d3c20 (row 15: 0x22, 0x41ff50, 0x41fff0, 0, 0x4202d0, ...), which 0x425b00 (from 0x401290) calls each frame for every entity 0x425700 put on the list 0x54f884 (every entity given a class the table has) - when not multiplayer (0x461900), there is a player's car (0x423fc0) and the radar's car (+0x78) is not it. No player: nothing. j = 0x421e30(the player's car) (its jammer). Class 8: not destroyed (entity flag 0x200) and not j: +4 = +0x54 = 0x5ad1a0 (whose +0 the class-8 set-up 0x428910 made the player's car), flag 0x10; else +4 = +0x54 = 0x5ad170 (zeroed), flag 0x10 off. Any other class: j: the zeroed record, flag 0x10 off; else the driver's +0xa9b4 refreshed (0x41f890, "ai") and +4 = +0x54 = its address, flag 0x10 on. +0x5c - +0x74 get the same | `aia_radar_tick` (every frame since aiclear2) |
| 0x40cc10 | +0xa9b4 = the order's target, on every order (0x41f6f0 / 0x41f440 / 0x41f890 keep the reference) | (`ai_car.target`) |
| 0x421ba0 | car +0x70 -> +0x434 (the radar entity, set by 0x41fff0) -> +0x70 -> +0x54 -> [+0], the object unless its word +8 is not 0 | `proj_radar_target` |

Every car's .VDF but the Armadillo's (varmdilo) and the two trailers' has a class-34 part (277 of the 278 .VCFs on the
disc), so every computer car on the disc but vdillo1 has a radar (aiclear2: how it is decided, below - "Which cars
have a radar"). With 0x420170 in (since aiclear2) the drivers' turrets track their targets
(turret.c turns a turret toward its car's radar target), radar missiles of computer cars home, and the class-8 turrets
track the player. With it, of the scripts' runs (before T03 / T05 / T14 / T17 / S01 were re-tuned for the aim tests),
T07, T08, T10, T11, T14 - T17, S01, S02 and S07 lost too - the player's car or the van shot up by turrets that now
follow it - which is why it was held back until aiclear2, which lands it (the runs not re-tuned). Seen in the port: a computer car's rear-mounted HE mortar (t08fy01) points
backwards and 0.27 down, so its shells land 4 - 6 units behind it; the ezk mortar (t13cc03, level) lands about 13
ahead - both within their own blast (25), so each shot hurts the car that fired it.

## The dashboard, radar, notepad and map (`hud.c`)

**Two dashboards.** The in-car view draws a 3D dashboard: the player's VDF's part group 16 (`<xx>51DASH`, `51SYS3/6`,
`51CMP3/6`, `51GER6`, `51WEP3/6`, `51SPC3/6`, `51RADR`, `51SWHL`, `51RTC1/6` ...), textured with the same panels the
2D display uses (faces name `ZSY_`, `ZCM_`, `ZGEAR101`, `ZBK_`, `ZBKS_`, `ZRADF000`), and two needles: VLOC records
of type 0x23 / 0x24 (0x4857d0) place `needle.geo` at the vehicle's +0x3f8 (speed) / +0x3fc (rpm); 0x426eb0 / 0x426b60
turn them about their own y axis by mph x 1.85333 degrees (at most 150 mph) / rpm x 0.028125 (at most 8400), less 360
past 180. VLOC 0x28 (player only) is the driver's eye (+0x398, read by the cockpit cameras 0x404520 / 0x404c60);
0x26 the headlight mask (+0x440); 0x2a a point stored at +0x12c. Rebuilt in `dash.c` (below). The 2D display, 0x4279c0 (from the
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

**Radar.** The radar object's record (0x41ff50, 0xb0 bytes): +0 range index 1, +0xc flags (1 on; 2 the radar camera;
4 off; 8 jammed or off this frame; 0x10 a target held - read again by radar: see "The radar's target"), +0x54 target, +0x78 the car, +0x7c the entity, +0x80 its picture. Ranges 100 and 600 (0x4d3a48), lamps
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

## The radar's target (`radar.c`) and the weapons panel's rows (`hud.c`)

Read by radar (the record is the one above: 0x41ff50; a contact is 0x24 bytes { +0 object, +0xc / +0x10 across /
ahead, +0x14 x-z distance (0x42e4c0), +0x18 next fade time, +0x1c fade row, +0x20 next }).

| Address | What it does | In the port |
|---|---|---|
| 0x4202d0 | (the radar entity's class function; for a car other than the player's in single player 0x420170 instead) flags &= ~8; 0x45d4d0(car); 0x421e30(car) (a jammer); off (flag 1 clear, 4 set) or jammed: every contact freed, the target cleared, flag 8. Else the list is rebuilt from the objects of 0x4d3a90 but the car: an object with a contact gets its place (0x42e400 / 0x42e440 / 0x452a70: turned by the car's heading) and distance and fades (+3 rows a second up to 0x69); kept while its handle resolves (0x41f890), 0x42d340 and x-z distance^2 <= 600^2 (0x4d3a4c) - moved into the new list after every contact as near or nearer; the target's row 0xff. Not kept: if it was the target (the car alive), cleared; the record freed. A new object passing the same tests: 0x4212a0, row 0x69, inserted the same way. A vehicle of the list for which 0x421e30 holds jams the radar (all freed, cleared, flag 8). After the pass a target not seen is cleared | `radar_tick` (the jammer and the car-dead paths, +0x10 & 0x20, not rebuilt) |
| clearing (inlined in 0x4202d0, 0x421540, 0x421640, 0x421760, 0x4218a0; 0x421840 is it alone) | the target's row 0x69; flags &= ~0x10, ~2; +0x54 = 0; +0x10 = the identity (0x4db298); +0x50 = 0 | `clear` |
| 0x42d340 | 1 for a vehicle (0x42e570: class 1, 8, 9) whose +0x10 & 0x200 is clear and, for class 1, vehicle +0x454 bit 0 (the engine running) | `alive` |
| 0x45d4d0 | +0x68 = 0x46b050(position, car, forward row); +0x6c = 0x46b050 backwards when the car's weapon set +0x2c0 & 2 (a rear gun), else 0; +0x70 / +0x74 the hand guns' along the car's right row and its negation (fixes: "The fixes work") - all through 0x421ca0(car, object, 1 / 2 / 8 / 0x10) | `radar_tick` (+0x68, +0x70, +0x74; not +0x6c) |
| 0x46b050 (x, y, z, car, dx, dy, dz) | over the moving objects 0x57717c of class 1, not the car: d = 0x4240e0's centre - p; d . dir >= 0, |d|^2 x 0.9330127 (double 0x4a6508) < (d . dir)^2, |d|^2 < the best (from 422500 = 650^2): the nearest | `frontal` |
| 0x481d00 | (single player) 0x482e50; ...; then radar_range_toggle 0x4213d0, radar_range_reset 0x421400, radar_camera_toggle 0x421430, target_nearest_enemy 0x4218a0(car, 0x409420(car)), next_target (0x482e80 -> 0x421840) 0x421540 0x482e40, prev_target the same with 0x421640, frontal_target 0x421760(car, 1), reset_target 0x421840 - the bytes 0x4deff1 .. 0x4deff8 of INPUT.MAP's table | `radar_keys`; `tools/i76.c`, `i76sim -keys` |
| 0x482e50 / 0x482e80 / 0x482e40 | 0x4e9358 (initially 5.0) -= 0x450f30, to 0 at or below it / 1 when it is +-0 / = 5 | `radar_keys` |
| 0x4213d0 / 0x421400 / 0x421430 | flag 1: +0 = (+0 < 1) / +0 = 1 / a target held: flag 2 flipped | `radar_keys` |
| 0x409420 (car) | 0x42e570; a = 0x409590(car) through its handle table (0x4a88e4); not the player's car: a. Else b = 0x4290c0(car); a none: b; b none: a; the nearer in 3D | `nearest_enemy` |
| 0x409590 | teams t = 0 .. 7 (0x505460 counts, 0x4edc30 + 0x100 t): t = 0 skipped unless 0x461900 or 0x407370, the car's own team skipped; each car not flagged vehicle +0x454 & 0x20: least x-z distance^2 (strictly) | `nearest_enemy` |
| 0x4290c0 | the class-8 list 0x550640 (count 0x550960; 0x428cc0 / 0x428d00 add and remove at object creation / deletion): least 3D distance^2 (from FLT_MAX) | `nearest_enemy` |
| 0x4218a0 (car, object) | car +0x10 & 0x20 (dead): the list freed, a contact made for the object alone (row 0x69), the target. Else: the object's contact - if any, cleared then +0x54 = it, flag 0x10, 1; none: cleared, 0 | `set_target` (the dead path not rebuilt) |
| 0x421540 | flag 1, not 4; empty list: cleared. From the target's next (wrapping to the head), or from the head with no target (the start then the head), a do-while round: the first contact whose object passes 0x42d340 and whose team (+0x10 bits 16 - 18) is not 0 and not the car's: the start's row 0x69, its row 0, the target, flag 0x10. Back at the start: unchanged | `next_target` |
| 0x421640 | the same round, remembering the last qualifying contact; then, if one was found and it is not the start: the start's row 0x69, and the row, +0x54 and flag 0x10 set from edi - the walk's pointer, which is back at the start (0x42173f). So with a target nothing changes; without one the head (nearest) becomes the target whenever another contact qualifies | `prev_target` (as read) |
| 0x421760 (car, k) | flag 1, not 4; the object of +0x68 / +0x6c / +0x70 / +0x74 by k = 1 / 2 / 8 / 0x10; its contact: the old target's row 0x69, +0x54 = it, row 0, flag 0x10; none: cleared | `frontal_target` (k = 1, the only caller's) |
| 0x421ba0 (car) | +0x434 -> +0x70 -> +0x54 -> its object, 0 when that object's word +8 is not 0 | `radar_target`; proj.c's target |
| 0x421df0 (car, matrix) | +0x10 = the matrix, +0x50 = 1 (from 0x455560 for every turret every frame) | `radar_gun` (from turret.c) |
| 0x421e30 (object) | a vehicle with vehicle +0x454 & 0x40000 (a jammer running: 0x42d460(+0x70, 1) finds the add-on; its record +0x10, +8 >= 1 and its start +0x14 + 8 > now, else the bit is cleared and 0x42d980) - in multiplayer any car but the player's | `special.c` special_jammed (the player's add-ons) |
| 0x4208f0 | (the player's radar picture; nothing unless the view's kind 0x4a8480 is 0) flag 1 and not 4. A target held (0x10): with flag 2, 0x4d3aa4 and +0x50: 0x4210b0 (the radar camera) only. Else the frame = ftol(atan2(x, z) (0 .. 2 pi) x 4.77465), kept in 0 .. 29, every frame. No target: when the game time reaches +0 (the sweep record 0x41fff0), +8 = the frame, then steps of 0.2 s along 0x50a5e0; frame 30 with flag 2. Both: `range_<1 / 3>` at `range_pos` (0x4d3a50 by +0), the blips (vehicles only, and the target), each lit (row 0, CRADAR.WAV at the radar entity) when its bearing lies between +8's and the frame's angle (frame x 2 pi / +4) unless it is the target; `radled_1` at `led_pos` when one was listed (CGROWL.WAV once, latch 0x4d3aa0), else `radled_2` | `hud.c` (frame 30 not rebuilt; the sounds: the "cockpit" section), the camera `radarcam.c` |
| 0x4561f0 (redo) | the dashboard entity found (zbk_ by 0x4dc2b4: 1 when the screen mode 0x5e0780 < 6), car +0x430 = it; first time (0x4dc2b8) or redo: for each of the set's +0x50 groups lit = 0, the first with a weapon selected (+4) and lit. Then for each of the +0x50 rows: `housing<1 + ftol(rand() x 3.05185e-05 x 5)>` at `bracket_<k+1>`; a group with a weapon: +0x24 = k + 1 if W+0x4c is 4 or 1; diode 0x456c10; lit[k] = W+0x14 among +4 .. +0x14; the label 0x4569b0(T+0x54, T+0x50, W+0x4c == 4, lit) at `dymo_<k+1>`; the four counter wheels from W+0x18. +0x24 = rows - 1 when still -1 | `hud.c` build |
| 0x4569b0 (family, index, turret, on) | family 2 .. 6, index <= 7: the 16-byte name at 0x4db498 (off) / 0x4db738 (on) / 0x4db9d8 (turret off) / 0x4dbc78 (turret on) + (7 family + index) x 16 + 0x4dc2b4 (skipping the leading "3" at hi-res), if its first letter is alphanumeric (0x496df0 / the ctype table, 0x107) | `dymo_base` |
| 0x457a30 / 0x457df0 / 0x458030 (labels) | for the player's set only: each dropped group's row gets its "_off" label, each added group's row its "_on" one (lit set there for the new group only when it has a label) | `hud_tick` (the label follows the selection) |
| 0x4821e0 (vehicle) | special1 - 3 (0x4defe3 .. 0x4defe5) against vehicle +0x3ec .. +0x3f4: by the add-on's class (0x42d920) 1 -> 0x421f30(player, add-on), 2 -> 0x475d50, 4 -> vehicle +0xf4 = 1 | `special.c` special_keys |

## Camera views and the 3D dashboard (`dash.c`)

**The camera.** One camera record (0x4a8488, 0x1d8 bytes, built by 0x43c8a0: field of view pi / 2 clamped to
pi / 4 .. 3 pi / 4, zoom 0x43ca60 within 0.5 .. 8) is moved each frame by the function at 0x4a8478 (called from
0x401290). 0x4a8480 is the view's kind, 0x4a847c "a cockpit view" (0x407550 renders the mirror 0x471390 and the
dashboard 0x4279c0 only then; 0x424550 leaves the followed object 0x4a8660 out of the draw list), 0x4a86e0 / 0x58c4e0
a stack of saved cameras (0x403290 / 0x4032d0, used by pushCam / popCam 0x452d00 / 0x452d60, which set kind 5 and
clear 0x4a847c).

**Choosing a view.** 0x407010(entity, code): nothing in kind 5; else the setup paired with the code in the table at
0x4a86e8, then (kind not 2) the reticle reset 0x428890 and zoom 1. The table: 0x0c 0x4049e0 (binoculars, update
0x404c60), 0x0d 0x404380 (cockpit), 0x0e 0x4059a0 (update 0x403be0, kind 7), 0x0f 0x405450 (0x4055e0), 0x10 0x405000
(0x405190), 0x11 0x406d40 (0x406e80, kind 8), 0x12 0x405b10 and 0x13 0x405d80 (0x405c70), 0x14 0x405ee0 and 0x15
0x406070 (0x4055e0), 0x16 0x406200 (0x406340, kind 3), 0x17 0x406450 (0x406560) and 0x18 0x406950 (0x406a60, kind 4),
0x19 0x404890 (cockpit), 0xfefe 0x406bb0 (0x403540, kind 6; the multiplayer death and end paths of 0x401290 and the
car deaths 0x429eb0 / 0x42ac90 / 0x42c580). 0x403360(1), at a mission's start, resets the followers (pitch 0x4a8670
and 0x4a8680 = 0.523599, distance 0x4a867c / 0x4a868c = 5.5, the look angles 0) and runs 0x19. The codes are
GAMEKEY.MAP's names (table 0x4e6da0, { name, code }): COCKPIT_VIEW 1, FREEEYE_VIEW 2, CHASE_VIEW 3, OVER_VIEW 4,
TRACK_VIEW 5 (debug keys: 0x4809b0 has no case for them), PRESET_VIEW_1 .. 12 = 0x0d .. 0x18, TOGGLE_REARVIEW 0x0b
(0x4712e0). 0x4809b0 (a key's code): 0x0d sets 0x581ebc, 0x0e .. 0x18 store the code at 0x581ec0 and clear it;
INPUT.MAP's toggle_cmbt_view (byte 0x4deffa, read in 0x481d00) calls 0x480940: 0x0d when 0x581ebc is clear, else the
code at 0x581ec0; toggle_binoculars (0x4deff0) calls 0x407010 with 0x0c. INPUT.MAP's axes (table 0x4e6340, 32-byte
rows { name, address, kind, ... }): pilot_yaw_delta 0x4def70, pilot_pitch 0x4def78, pilot_roll 0x4def80, track_distance
0x4def8c, track_pitch_delta 0x4def94, track_yaw_delta 0x4def9c, zoom_factor 0x4defa4; 0x480290 fills them each frame.

**The cockpit.** 0x404380 (and 0x404890 without its first step): when the kind is already 0, 0x5e14d8 ^= 1 (2D
gauges / 3D dashboard: 0x4279c0 draws the nine bitmaps when it is 0, else calls 0x435be0; 0x426eb0 / 0x426b60 skip
the 2D speedometer and tachometer frames when it is set). 0x5e14d8 is byte 8 of the options block 0x5e14d0, from
I76PLYR.DEF (0x44d660) or the speed preset rows at 0x4daf38 (14 bytes each; byte 8: 1, 0, 0, 1). The update 0x404520:
the look targets are the axes x 0.0174533 (0x4a86bc pitch, 0x4a86c4 yaw, 0x4a86cc roll), followed at 4 x dt
(0x450f30; snapped within 0.005 or when 4 dt is outside 0 .. 0.95; the yaw the short way round with no 0.95 test);
the matrix is 0x4518e0(roll -> pitch -> yaw: R_z, R_x, R_y; R_y has right (c, 0, -s), forward (s, 0, c)) x 0x470d40
x 0x42e6d0(the eye entity, vehicle +0x398) - the eye is the VDF's VLOC record of type 0x28 under the car. 0x42e6d0
composes an entity's matrix up its links (+0x68 is the parent for a first child, else the previous sibling).
0x470d40 (the sway): a = -0.008 x (acceleration +0xd4 along the forward row) . forward, b = -0.008 x (the rest) .
right (0x470ca0); followers at 2 x dt: 0x4dd918 -> a - b, 0x4dd91c -> a + b, 0x4dd920 -> -16 a (snapped within
0.005 or when 2 dt is outside 0 .. 0.95); the up row is the normal of the points (2 track, 0x4dd91c, 2 wheelbase),
(0, 0x4dd920, -2 wheelbase), (-2 track, 0x4dd918, 2 wheelbase) (0x452640: (B - A) x (C - A), normalised), right =
up x (0, 0, 1) normalised, forward = right x up (0x452170).

**PRESET_VIEW_2** (0x4059a0, kind 7): the heading quaternion 0x403ae0 (a matrix from the forward row's x and z,
normalised; the right row's when they are under 0.001) to both 0x4a869c and 0x4a86ac. 0x403be0 each frame: pitch +=
track_pitch_delta degrees within 1 degree .. pi / 2; yaw += track_yaw_delta degrees (past 6283.19 in size, the
follower's remainder by 2 pi goes to the target); distance = track_distance within 1 .. 10; their followers at
2 x dt; the new heading quaternion, negated if its dot with the last target is negative, becomes the target and
0x4a86ac = 0x451eb0(0x4a86ac, target, 2 dt) (slerp; linear within 0.0001 of 1, a quarter turn for opposites,
renormalised to 0.9999 when off by 0.0001). The camera: (0, 0, -min(radius x distance, 150)) x R_x(pitch) x
R_y'(yaw) (right (c, 0, s), forward (-s, 0, c)) x (0x451bb0 of 0x4a86ac placed at the object's middle: slot +4
through the entity matrix, 0x452740), raised to the terrain (0x491f00) + 0.5. The slot's +4 / +0x10 are the middle
and radius of 0x423d30 (0x42eb90, 0x42e9f0).

**The 3D dashboard.** 0x435be0(&{ player entity, ..., 4, 0 }, camera): every child of the car (not the car itself)
whose 0x47dc70(child, 4) gives a model - the detail level 4 names, the VDF's VGEO group 16 (`<xx>51DASH`, `51SYS3/6`,
`51CMP3/6`, `51GER6`, `51WEP3/6`, `51SPC3/6`, `51RADR`, `51SWHL`, `51RTC1/6`, `51RTCB`, `51MIRI`, `51GUNL/R`, the hood
`51BDYF` ...) - and not hidden (entity flag 1), faces into a sort tree (0x434a40, lit by 0x43aa90), painted back to
front by 0x43d730 after the world. The entities are group 0's tree: all 753 group-16 parts of the 34 VDFs lie where
group 0's records put them. Hidden: 0x426410 (from 0x4294e0 and the video-mode key) finds parts by texture
(0x42e370: the first child whose level-4 model uses it) and hides the other resolution's (`zsy_320` / `zsy_`,
`zcm_320` / `zcm_` by 0x4d4b8c), 0x4561f0 and 0x42dc00 the same for `zbk_` and `zbks_`, 0x4286e0 / 0x428890 hide
`zretc_6` (the zoomed reticle; 0x428810 swaps them in state 1). The parts' textures are the bitmaps the gauges paint:
0x426410 keeps the parts at vehicle +0x420 / +0x424 (zsy), +0x428 (zcm), +0x438 (zgear101), and 0x4819f0 / 0x481420
paint into those parts' textures; the radar entity (class 0x22) is the `51RADR` part. Class records seen in group 0:
27 / 28 outside mirrors, 29 the inside mirror, 31 (0x1f) the steering wheel (0x4342f0: a record { 36, frame 9,
target 9 }; 0x434430 follows the target at 2 x dt and shows that entry of zswls101.tmt), 32 / 33 (0x20 / 0x21) the
hands (0x433810), 34 (0x22) the radar, 43 / 44 the hand guns. VLOC (0x4857d0: u32 type, right, up, forward,
position): 0x23 / 0x24 make a `needle` entity under the car (levels 1 .. 4 named needle.geo) whose class records
(0x426350 / 0x426380, 0x50 bytes) keep its matrix (0x4263b0) and are registered at vehicle +0x3f8 / +0x3fc; 0x426eb0
sets the speed needle to R_y(mph x 1.85333 degrees) x that matrix (mph = engine +0x24 within 0 .. 150, less 360 past
180), 0x426b60 the rpm needle the same with rpm (engine +0x1c, at most 8400) x 0.028125; 0x28 the eye (player only);
0x26 the headlight mask `hdlv_msk.geo` when 0x43a090 is not 1; 0x2a a point stored at +0x12c.

## The other camera views, the glances, the mirror and the steering wheel (`dash.c`, cams)

**The stack.** 0x4a86e0 starts at 8 (data). A push (0x406450, 0x406950, 0x406d40; only with the top at 1 or more)
takes the top down and copies 0x9a dwords from 0x4a8478 there; a pop copies them back from the top and moves it up
(only below 8), then sets the look targets 0x4a86bc / c4 / cc from pilot_pitch / yaw / roll x 0.0174533. Every setup
but the three pushing ones pops first when the kind is 4 (0x404380, 0x404890, 0x4049e0, 0x405000, 0x405450, 0x4059a0,
0x405b10, 0x405d80, 0x405ee0, 0x406070, 0x406200, 0x406bb0). Leaving kind 8 by another key does not pop. The setups
rebuild the camera record keeping its place (0x452910 of 0x4a84c8, then 0x43cf00), its far distance and its zoom
(0x43c8a0 is passed 0x4a84c0, 0x4a84b8, 0x4a8498, 0x4a84bc); 0x407010 then sets zoom 1 unless the kind is 2.

**The fixed orbits** 0x405450 (PRESET_VIEW_3), 0x405ee0 (8), 0x406070 (9): kind 1, not a cockpit, 0x451ce0 of the
car's matrix to both quaternions, followers 0x4a8680 = 0.261799 (0x3e860a92) and 0x4a8684 = 3.14159 / 2.61799 /
0.523599; update 0x4055e0: 0x4a867c = track_distance within 1 .. 10, 0x4a868c follows at 2 x dt (snapped within 0.005
or when 2 dt is outside 0 .. 0.95); the pitch and yaw followers are not moved; the camera is 0x403be0's
(0, 0, -min(radius x 0x4a868c, 150)) x R_x(0x4a8680) x R_y'(0x4a8684) x (the heading quaternion, 0x403ae0 / 0x451eb0
as 0x403be0) placed at the middle (0x452740 of slot +4) raised by 2 (0x4a5044), kept 0.5 above the ground.

**The hood** 0x405000 (PRESET_VIEW_4): kind 1, field of view 0x40060a92 (2.0944), followers 0x4a8680 / 84 = 0, the
quaternions from the matrix; update 0x405190: the look targets from the pilot axes every frame, followed at 4 x dt as
0x404520 (the yaw the short way round), the camera 0x4518e0(pitch, yaw, roll, 0, 0.7, 3.5) x the car's matrix
(+0x18), zoom 1 (0x4defa4 = 0x10000).

**Beside the car** 0x405b10 / 0x405d80 (PRESET_VIEW_6 / 7): kind 1, 0x4a8680 = 0, 0x4a8684 = 0 / 3.14159, 0x4a8678 =
0, 0x4a8690 = -1.5, 0x4a8694 = 0, 0x4a8698 = 0.2 / -0.25; update 0x405c70: 0x4518e0(0x4a8680, 0x4a8684, 0x4a8688,
0x4a8690, 0x4a8694, 0x4a8698) with the slot's middle (+4) added to its place, x the car's matrix, kept 0.5 above the
ground. 0x4a8688 is never written (0).

**Overhead** 0x406200 (PRESET_VIEW_10): kind 3, 0x4a866c = 100; update 0x406340: 0x4a866c x= 1 + 0.01 x
overview_zoom_delta (0x4defbc), then at most 0.85 x camera +0x10 (the far distance), at least 4 x the slot's radius
(+0x10); the camera right (1, 0, 0), up (0, 0, 1), forward (0, -1, 0) at the object's x and z (+0x40, +0x50) and the
ground's height + 0x4a866c.

**The target views** 0x406450 / 0x406950 (PRESET_VIEW_11 / 12): refused without the radar target 0x421ba0(the
entity), or (from another kind) when the push fails; kind 4, field of view pi / 2. Updates 0x406560 / 0x406a60: the
followed object's place to 0x4ed8a0; with a radar target the timer 0x4ed89c = 3 and its place to 0x4ed8b8, else the
timer counts down by dt and, once at or under 0, the camera is popped (below 8) and its update called. Both call
0x4066b0(a, b) - 0x406560 with (target, car), 0x406a60 with (car, target): u = b - (a - (0, 2, 0)) normalised, the
camera 0x4522e0(a + (0, 3, 0) - 7.5 u, u) (forward u; right (fz, 0, -fx) normalised, (1, 0, 0) when fx^2 + fz^2 <
0.02; up forward x right); when u.y > 0.03 (an integer compare against 0x3cf5c28f) its place becomes -7.5 u and it is
multiplied by 0x451bb0 of 0x451e40(-min((u.y - 0.03) x 7.5, 0.523599), u.z h, 0, -u.x h) (h = 1 / |(u.x, u.z)|;
0x451e40(angle, x, y, z) = (sin(a/2) x, sin(a/2) y, sin(a/2) z, cos(a/2))) placed at a + (0, 3, 0); kept 0.5 above
the ground.

**The shot camera** 0x406d40 (PRESET_VIEW_5): 0x45c910 = 0x573484, which 0x458f40 sets (0x45c8e0) for kinds 2 - 5, 7,
8 when the shooter (request +4) has entity flag 0x10 (0x42e620), and 0x45c8f0 clears when that projectile ends
(0x459b50, 0x459d40, 0x458f40). Refused with none, in kind 5 or 8, when 0x42e620(0x45ceb0(shot)) - the shooter's flag
0x10 - is clear, or when the push fails; kind 8, zoom 1, field of view pi / 2. Update 0x406e80: while the followed
one is still 0x45c910's, its matrix to 0x4ed8e0, 0x4ed89c = 1, the camera R_x(0.349066) placed at (0, 5 sin, -5 cos)
x the shot's matrix, zoom 1; otherwise the timer counts down and, once at or under 0, the camera is popped and its
update called (while the timer runs, 0x406ec5 reads the followed entity's own matrix again).

**The death camera** 0x406bb0 (0xfefe): kind 6, the heading quaternion (0x403ae0) to both; update 0x403540 is
0x403be0 with one more test (nothing when the slot's object is null). Every caller (0x401290's three multiplayer
paths, 0x429eb0, 0x42ac90, 0x42c580, 0x4314a0, 0x431840 for the player's car) first calls 0x480680 (0x4df024 = 0: only
the menu functions from then on), then 0x407010(player, 0xfefe), 0x428890, and stores 8 in track_yaw_delta
(0x4def9c), which 0x480290 no longer overwrites: the camera turns 8 degrees a frame.

**The binoculars** 0x4049e0 (toggle_binoculars, 0x0c): nothing outside kinds 0 and 2. 0x428810 (only in game state
0x4db008 = 1): 0x550638 = !0x550638, showing zretc_6 (0x4d52d0) and hiding zretc_1 (0x4d52d4) when it becomes 1, the
reverse when 0 (0x42e2d0 / 0x42e320 with 1; the names at 0x4d52d8 / 0x4d52e5 are `zretc_1.map`, `zretc_6.map`);
0x428890 sets it 0 the same way. Result 1: zoom 1, field of view pi / 2, cockpit 1, kind 2, update 0x404c60. Else:
kind 0 flips 0x5e14d8, the kind 4 pop, the cockpit as 0x404380 (zoom 1, 0x4defa4 = 0x10000, the quaternions from
the matrix, cockpit 1, kind 0, update 0x404520). 0x404c60: the eye's matrix composed up to the car (0x42e6d0's walk),
then x (0x470d40 x the car's matrix): eye x sway x car (0x404520 has sway x eye-in-the-world); the look followed at
2 x dt (yaw the short way round); 0x4518e0(pitch, yaw, roll, 0, 0, 0) x that; zoom = zoom_factor (16.16) x
1.52588e-05 (0x43ca60 keeps it within 0.5 .. 8).

**The glances** (0x481c10 from 0x480870, each frame after 0x480290 and before the camera's update 0x4a8478): kinds
other than 0 call 0x4339d0(player, 1 / 2) (hands); in kind 0, entering (0x4e9240 != 0) calls 0x482310 (0x482c10's
angles as the axes, and as targets and followers at once), then 0x4825c0; in kind 2, entering calls 0x4822d0 (the
axes, 0x4e9238, the targets and followers 0), then 0x482380; 0x4e9240 = the kind. 0x4825c0: the held functions
pilot_glance_left / right / up / down (0x4def87 .. 8a) as 0x1000 / 0x100 / 0x10 / 1; with none the next state is
row[state] +8 of the table at 0x4e9258 (8 rows of 8 ints), else by jump table 0x482b48 (states 6 and 7: always 6)
the column for 0x1000 (+0), 0x1001 (+4), 1 (+0xc), 0x100 (+0x10), 0x101 (+0x14), 0x10 (+0x18), any other
combination keeps the state. Rows: {0,1,2,3,2,3,2}, {0,1,2,3,2,3,2}, {0,1,2,3,4,5,4}, {0,1,2,3,4,5,4},
{2,3,2,3,4,5,6}, {2,3,2,3,4,5,6}, {4,5,4,5,4,5,6}, {4,5,4,5,4,5,6}; the state starts at 2 (data). With
pilot_glance_target (0x4def8b) and a radar target: 0x4824a0(player, target), the state unchanged; else the state is
stored and 0x482b70 writes its angles (yaw, pitch, roll): 0 (-88, -3, -2), 1 (-45, 0, -2), 2 (0, -13, 0), 3 (0, 6,
0), 4 (93, -3, 2), 5 (45, 0, 2), 6 (160, -2, 2), 7 (160, 0, 2). Then 0x4defa4 = 0x10000; 0x4d4b90 = 0 (0x4279b0)
in state 2 without the target glance, else 1 (0x4279a0) - 0x4279c0 draws the 2D gauges only when it is 0 and the
kind is not 2; the hands (0x433cb0 / 0x433a80 / 0x433af0 with 1 in state 4 when 0x4034f0(1.0123) is 1, with 2 in state
0 when 0x4034f0(-0.9250) is -1); the four flags cleared. Positive pitch looks down (R_x), so the resting cockpit
looks 13 degrees up from the eye's VLOC and pilot_glance_down (GreyUpArrow in the retail INPUT.MAP) 6 degrees down.
0x482380 (binoculars): the target glance as above; else left without down: 0x4e9238 -= 29 while above -88; left with
down: -45; right without down: += 31 while under 93; right with down: 45; neither: 0; pilot_yaw = 0x4e9238.
0x4824a0(car, target): a = the car's forward row, d = 0x424130(target) (its slot's middle through its matrix) - the
car's place; yaw = -(atan2(a.x, a.z) - atan2(d.x, d.z)) wrapped to -pi .. pi (0x482cd0), written (x 57.2958, ftol)
when within -2.26893 .. 2.79253; pitch = atan2(|a|, a.y) - atan2(|d|, d.y) wrapped (0x482d70), written when within
+-0.279253 - so a target higher than the car's origin turns the look down (positive pitch), the yaw the right way.
pilot_yaw_delta, pilot_pitch and pilot_roll have analog records only when INPUT.MAP binds them (the
retail one does not); their output shift is 0, so a bound one gives 16.16 values.

**The steering wheel** (class 0x1f; row at 0x4d3fb4: 0x4342d0, init 0x4342f0, frame 0x4343c0, free 0x434390): the
record { +0 36, +4 frame 9, +8 target 9, +0xc 9 }; 0x4342f0 registers 0x434430 as the texture's animation for the
player's wheel (0x47e8b0 on 0x482ea0's name). 0x4343c0: s = vehicle +0xe0 (the steering); target = ftol(-s x 9) + 9
when s is not negative, ftol(-s x 27) + 9 when it is. 0x434430: for another car frame = target; for the player's, the
frame follows the target at 2 x dt (0x4a5e14; snapped within 0.005 or when 2 dt is outside 0 .. 0.95) and is kept
as ftol (truncation, control word | 0xc00), then 0x47c200(entity, name, 0, frame, 1) shows that entry of the TMT
(zswls101.tmt has 36 names; 0x47c200 does not bound the index).

**The rear-view mirror.** 0x471060 (from 0x4294e0 / 0x4313f0, the player's car): 0x4dd928 = 1; the car's child of
class 0x1d (0x424000) kept at vehicle +0x42c and shown; its level-4 model's first material with a name (+0x20,
walking +0x30) - zmiri101 - loaded (0x47dfc0); a surface of that size (0x4391c0) gets a copy of it (0x43d910 mode 0,
0x5e2ab0); 0x47c650 makes the view 0x5e2a80 for the part and the name; the camera 0x5e2ae0 = 0x43c8a0(0x5e2a80,
0.523599, 1.0, 100, zoom 1) with +0x08 and +0x0c negated (both of 0x43ca60's screen scales: the picture mirrored and
upside down); 0x4dd928 = (option byte 0x5e14dd != 0), the part hidden when 0. 0x4712e0 (TOGGLE_REARVIEW) flips
0x4dd928 and hides / shows the part. 0x471390 (0x407550, only in a cockpit view): with the option, the surface and
0x4dd928, the camera from 0x4715d0 (the eye 0x42e6d0 of vehicle +0x398 with its right and forward rows negated);
mode 1 draws objects only, mode 2 also terrain, roads and the sky (0x407b40 with 0xef); then 0x43c0c0(1, 0xff) sets
row 1 of 0x5d0450 to 255, 0x43d910(surface, 0x5e2ab0, 0, 0, 1) blits the texture through 0x5d0450 (out =
table[texel << 8 | under]: rows of their own index, row 255 the identity) - the texture's 255s (the glass) keep the
view, its 1s become 255 (see-through) - and 0x43c0c0(1, 1) puts row 1 back. 0x5e044f is set to 0x58dcb8 (0x43c050's
palette index nearest grey c for c = 0, 1/64 ... until it is not 255) around the blit, but 0x43d910 does not read it.
0x471040 gives 0x4279c0 the view for the 2D dashboard while 0x4dd928 is set.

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

## Controls (`input.c`)

**Start** (0x480250, from the frame 0x401290): 0x47fc40 reads `input.map`, then for every device opened while reading
it `<device name less its trailing digits>.std` (`keyboard.std`, `joystick.std` ...; the retail game ships none -
the Mercenaries demo on the CD has `JOYSTICK.STD` / `MOUSE.STD`); 0x47fe20 reads `gamekey.map`; the keyboard becomes
the focus device (0x4df028). 0x480520 clears everything first and sets 0x4df024 = 1 (the game's controls on; 0 leaves
only the `menu_` ones). Every error message goes to 0x407470, which in the retail build is a bare `ret`.

**The functions** (0x4e6340, 0x20 bytes each, 84 of them): name, value pointer (0x4def70 .. 0x4df00f), type (0 analog,
1 held, 2 pressed: set only on the chord's rising edge), rest value, min, max, ramp shift, output shift. Analog ones:
throttle and steer (-1 .. 1, output 16.16), menu_item / menu_value, pilot_yaw_delta (-90 .. 170), pilot_pitch
(-10 .. 0), pilot_roll (-30 .. 30), track_distance (1 .. 10, rest 4), track_pitch_delta / track_yaw_delta
(-10 .. 10), zoom_factor (8 .. 10, rest 8), overview_z / x / zoom_delta (-32 .. 32). The table is `input.c`'s
`fn_table`, in order.

**Devices** (0x47eee0 / 0x47ed20; at most 5; table 0x4e6268 names, 0x4e6250 connected): three drivers at 0x4e6330 -
keyboard 0x4e91f8, mouse 0x4de060, joystick 0x4e94c0 - each a vtable (count, describe, open, close, re-centre, poll,
key code, init). A descriptor (0x581ad0, 0xb4 bytes): +0 name, +0xc long name, +0x58 / +0x5c analog / discrete
counts, +0x60 / +0x64 analog long / short names, +0x68 / +0x6c discrete long / short names. State: 16 analog dwords
then 128 discrete bits per device (0x581d18 + 0x50 d). A name no driver has is added as missing with "The input
device "%s" does not exist" (0x4806b0) and every binding to it fails.

| Device | Channels |
|---|---|
| keyboard (0x480dc0, 0x480e50) | 121 discrete, names 0x4e8ac0: the Windows scan code less one ("One" .. "Zero", "Q" ..., "Space", "F1" ...); extended keys through 0x4e9090 to 84 KeypadEnter, 88 GreySlash, 93 - 102 GreyHome GreyUpArrow GreyPageUp GreyLeftArrow GreyRightArrow GreyEnd GreyDownArrow GreyPageDown GreyInsert GreyDelete, 111 RightCtrl, 112 right Alt - so "UpArrow", "Home" ... are the KEYPAD's keys and the arrow block is "Grey"; 118 "Shift", 119 "Control", 120 (Alt, no name) set by either key of the pair (0x481178's table). No analog channels |
| keyboard latch (0x4810e0) | WM_KEYDOWN sets the key's bit in 0x5e2fb0 and clears it from the released set 0x5e2fc0; WM_KEYUP adds it to the released set; the poll (0x480e50) reports 0x5e2fb0 and then takes the released keys out - a tap between two frames shows for one frame, a key let go shows one frame more. While Alt is down nothing new is reported (an Alt pressed and let go between polls is dropped) |
| mouse (0x47b670, 0x47b7d0) | analog 0 "Down/Up", 1 "Left/Right" = (2 x cursor - size) << 16 / size over the window's client area; bits 0 "LeftBtn", 1 "MiddleBtn", 2 "RightBtn" (GetAsyncKeyState) |
| joystick<n> (0x4831a0, 0x4834a0, 0x483880) | n = the joystick's number + 1. Analog "Down/Up" (Y), "Left/Right" (X), then as JOYCAPS has them "Throttle" (Z; "HeadRoll" on a device named "tracker"), "Rudder" (R), "5thAxis" (U), "6thAxis" (V); discrete "Button1" .. "Button<n>" (JOYINFOEX buttons), then "HatUp" "HatRight" "HatDown" "HatLeft" (POV 0 / 9000 / 18000 / 27000). An axis (0x483bb0): centre = min + ftol(range / 2), d = raw - centre, ftol((d x 2 / range)^2 x 65536) with d's sign, within +-65536 - a square law; the dead zone 0x4834a0 works out (range / 16, Z range / 8) is never read |

**The map file** (0x47f880; lines from 0x47f160: fgets of 255, cut at the newline or '#', all-white lines skipped,
the line count 0x4df030): a header `name {` (sscanf "%s {", the name looked up without case: 0x47f120), then

- an analog function: one line `+|- device channel` (sscanf " %1[+-] %s %s"; '-' inverts) with the channel looked up
  among the analog names (0x47ef40; a leading digit: atoi); an unknown channel skips to the line starting with '}';
  else a sink (0x47f550) and its chord lines (0x47f6c0) up to the '}';
- a discrete function: chord lines up to the '}' (0x47f6c0, at most 8: `+` must be held, `-` must not; each a word
  pointer, mask and flag of 12 bytes). The control (0x4e3688, 0x70 bytes: function, edge flag = type 2, last result,
  count, menu flag, chord) is kept unless the LAST line's channel was unknown. A type-1 name with `_plus` or
  `_minus` (strstr, `_plus` first) also makes a keys-only sink for `<base>`, or `<base>_delta` (0x47f550(f, 0, 0)).

A read error, an unknown function name, an unexpected end, a chord over 8 or over 100 controls stops the file
(what was read stays). **Analog records** (0x47f1f0, 0x4e2238, 0x34 bytes, at most 100): +0 the function, +4 a
pointer to +0x1c for names with `_delta` else to +0x18, +8 max - min, +0xc min << 16, +0x10 the rest value =
((rest - min) << 16) x 2 / (max - min) - 0x10000, +0x14 output shift, +0x15 done-this-frame, +0x18 ramp speed, +0x1c
the value in -65536 .. 65536, +0x20 ramp shift, +0x24 .. +0x30 the `_plus`, `_minus`, `_reset`, `_set` functions.
**Sinks** (0x4df038, 0x80 bytes, at most 100): device, channel, the device's analog value, last value, sign, record,
chord, menu flag; a keys-only sink takes the first device line written for its function.

**The frame** (0x480290, from 0x401290 each drawn frame):
1. each sink's record: a `_reset` still set from last frame: value = rest, speed = 0 (re-centring a device: driver
   slot +0x10); else a `_set`: the value from the output (((out << shift) - min << 16) x 2 / range - 65536); the
   done flag cleared;
2. every discrete function's byte cleared;
3. (unless 0x4df014: 0x4812b0 instead) every connected device polled (the focus device not while 0x450ab0()); each
   control whose chord holds (0x47f830) ORs 1 into its function - type 2 only when it did not hold last frame;
4. each sink (game controls on, or a menu one): 0x4800a0 - `_reset`: speed 0, value rest; `_set` as above; then
   once per record a frame: step = ftol(dt x 182.0f) x 3 << ramp shift; `_plus`: a negative speed becomes 0, speed +
   step up to 0x5555, value + speed up to 0x10000; `_minus` the same downwards; neither: speed 0. A `_plus` /
   `_minus` / `_reset` byte is cleared when used (so those functions read 0 afterwards). For a `_delta` record the
   speed IS the value (the sum doubles each frame). If the keys did nothing and the sink has a device whose chord
   holds: v = sign x the device's value, taken when it differs from the sink's last (always for `_delta`); then the
   output = (min << 16 + range x (value + 0x10000) / 2) >> output shift;
5. one key code from the keyboard's queue (0x480ec0) to 0x4defc8 for the game keys.

**Game keys** (0x47fe20, `gamekey.map`): first Esc = MAIN_MENU, Space = RAISE_DEAD, Backspace = CHAT_SENDTOALL and
Ctrl + c / q / n / s / t / x / y = CHAT_TOGGLE, EXIT_SIM_FAIL, INVITE_DECLINE, SCORE_TOGGLE, TOGGLE_ALL_NAMES,
INVITE_SKIP, INVITE_ACCEPT; then per line "%s %s", the second split at '+' (strtok), each part a key name from
0x4e7fe8 (80: Esc 0x1b, F1 - F12 0xb1 - 0xbc, Home 0xc2 ..., Control 0x100, Shift 0x200, Alt 0x400, CAPSLock 0x800,
Pause 0x1ff ...) or one character (tolower), summed; the name from 0x4e6da0 (73 names, ids 1 - 0x56); a code already
bound to another id is "multiple defines". Key codes come from 0x481030: 0x4e8e90 by virtual key (the arrow block and
the keypad without NumLock give the same codes), else MapVirtualKey(vk, 2) in lower case, plus 0x100 / 0x400 / 0x200
for Control / Alt / Shift held - nothing ever adds 0x800, so the CAPSLock debug keys cannot be typed (GAMEKEY.MAP:
"Don't function in release build"). `GAMEKEY.DEF`'s TOGGLE_WIREFRAME is not one of the 73 names. INPUT.DEF and
GAMEKEY.DEF are the shell's (I76SHELL.DLL names input.def), not the game's.

What the port checks (`build/inputtest`): every shipped file parses (INPUT.MAP 53 controls / 7 sinks, KEYBOARD.MAP
49 / 5, JOYSTICK.MAP 51 / 7, INPUT.DEF 7 / 3, GAMEKEY.MAP 59 key codes, GAMEKEY.DEF 61 and its one unknown name, the
demo's .STD files), and `-check` runs key presses, the latch, the edge type, the chords' `-` lines, the zoom ramp
(3 frames of GreyPageDown: 8 << 16 + 6912), the `_delta` doubling (track_pitch_delta 6 after 9 frames), the joystick
curve and the analog sinks against the numbers above.

## Weapon groups (`wgroup.c`)

**The set** (0x454c20; 0x566950, 0x2c8 bytes, at most 50, 0x570aa0 the count): +0 the car, +4 seven selection
entries (+4 the selected group), +0x24, +0x28 seven "lit" flags (the dashboard's on labels), +0x50 the number of
groups, +0x58 seven groups of 0x58 bytes: +0 the mount (HLOC +0x10, what a WEPN names), +4, +8 a = HLOC +0x14, +0xc
b = HLOC +0x18 (3 when the GDFC index is 10 or more: a turret gun, 0x4863d0), +0x10 the hardpoint's matrix, +0x50 the
weapon. The hand guns (0x433e40, classes 32 / 33) take groups 5 and 6 by their mounts (5 left, 6 right) without
counting; other weapons add a group at the count and the groups are sorted (qsort 0x497960, compare 0x457020): by a
table on its stack at 5 b + a - (1, 2) 1, (1, 5) 1, (1, 1) 2, (1, 3) 2, (2, 2) 3, (2, 5) 3, (2, 4) 4, anything else
9 - then by mount. The weapons already in groups get their index again (W+0x14). 0x457160 puts the weapon in the first
group with its mount (W+0x14), sets W+0x4c (4 b = 3, 8 / 0x10 b = 6, else 1 when the gun's world forward axis dotted
with the car's is >= 0, 2 when below) and clears the selection; 0x454e20 stores it in the group (+0x50). 0x4561f0
(the dashboard's weapon panel, once: 0x4dc2b8) selects the first group with a weapon and lights it. The Piranha (T01)
comes out as 50cal MG (mount 2), 25mm cannon (3), gas launcher (1), oil slick (0) - hardpoint1_fire .. 4.

**Each frame** (0x455d90, for the player's set):

| Address | What it does |
|---|---|
| 0x4577c0 | unless 0x409b70: with both hand guns idle (0x433c50(car, 1) and (car, 2)) - for groups 0 - 4 with a weapon: weapon_fire held and the weapon's group (W+0x14) among the selection's first five entries, or hardpoint<g+1>_fire held (the pointers 0x570a50, set by 0x454b50): the trigger (W+0x44) = 1 if the weapon has hit points (W+0xc / type +0x5c > 0), else 0 and WMISS.WAV; otherwise the trigger 0. With a hand gun out (0x433cb0: its animation at 5 / 5) and not 0x433c10: group 5 / 6's trigger = weapon_fire while it has ammunition |
| 0x4579b0 | 1 when none of groups 0 - 4 has a weapon with hit points: the rest is skipped |
| (0x455e37) | the selected group's weapon with no hit points: weapon_cycle = 1 |
| 0x457a30 | weapon_cycle: from the selected group on, the next of 0 - 4 (round) that is not in the selection and has a weapon with hit points; back at the selected one nothing changes (so while every other group is linked in, cycling does nothing); else the whole selection is emptied (each entry's "lit" flag by slot), the new group selected and lit, CAMMO.WAV, and 0x421480 (the car's +0x434 object reset) |
| (0x455e8b) | weapon_link: 0x4db478 = !0x4db478 |
| 0x458030 | linked and only one group selected: every other group 0 - 5 (round from the selected one) whose weapon has the same weapon-type family (+0x54, GDFC +0x10) and the same W+0x4c, with hit points, joins the selection, lit, CAMMO.WAV each |
| 0x457df0 | not linked: every selection entry after the first emptied, CAMMO.WAV each |

Then the turrets (0x455560), the weapons' frame (0x458340) and the dashboard's diodes and counters. The labels are
0x481420 with names from 0x4569b0 (`<family>_on` / `_off`). The specials (special1 - 3, 0x4821e0 from 0x481d00) act on
the car's add-ons at +0x3ec by their class (0x42d920) - `special.c` ("The hand guns, the specials and the radar camera").

## Effects: .XDF explosions, hits, fire (0x4540d0) and the cars' smoke (0x42d230, 0x46e360) - `fx.c`

**Loading.** 0x493210(file, out name, parent) parses an .XDF (table 0x4eb698): XDFC (0x4933e0) copies its ten words
to the work record +0x14, XGEO (0x493400) builds the parts (100-byte records, count x 3 detail levels through
0x493c10 / 0x493c90; every retail effect has one part - xmuzz1 two - identity matrix, class 0x34) and writes the
first part's name to *out ("null" if none). With a parent the parts go under it and 0x454860 keeps a hidden effect
(the muzzle flash: 0x454940 from 0x458710, `debris.c`). Without one 0x453f50 puts { name[8], +8 the model tree,
+0xc XDFC +0x18 (a time), +0x10 XDFC +0 (the frame count), +0x14 XDFC +0x1c (damage), +0x18 XDFC +0x20 (radius),
+0x1c free list } in the 113-slot hash table 0x55f7f8 keyed by that name (upper-cased; 0x453f50 returns 0 and the new
record is dropped when the key is there already - xoilw1.xdf and xgasx1.xdf both bring X1_GASX1). 0x453ed0 loads
xcarx1, xbldx1, xcars1 at the start; ORDF (0x4863d0: the type's +0x80 .. names), SDFC (0x4944e0: the structure
record's +0x10) and the GDFs keep the returned key, not the file name. XDFC words 1 - 5 and 9 are not read by this
code.

**Starting one.** 0x4540d0(key lo, key hi, source, x, y, z, holder): the key not in the table -> 0. An entity from
the record's free list (+0x1c) or a new one (0x41f320, flags 0x40, class 0x34 through 0x425700 - its class record
4547f0 is 0x18 bytes; +0/+4 the key, +8 = now (0x450f40, the frame clock 0x4db140) + the record's +0xc, +0xc source,
+0x10 holder; nothing reading +8 was found), the model (0x47d850 from the record's +8), matrix the identity
(0x4db298), position (x, y, z); under the effects list 0x4db3e8 (an entity with flags 0x100 made on first use);
0x43a1f0(ent, 0, 20, 0, 0, 0): by night (the time of day's first word not 1) a point light of radius 20 (+0x551000 =
1 / r^2), at most 0x200; for detail slots 0 and 1 the face texture 0x482ea0 finds - the model's first face whose
texture is not a ".map" (0x47d2d0 gives a face "<name>.tmt" when the TMT exists, else ".map") - is registered
(0x47bb20 -> 0x47c970 / 0x47ca60: a TMT's header +0x14 dimensions, +0x18 .. sizes, +0x28 rate, +0x2c flags, names
from +0x40 with ".map" added) and animated by 0x47eb50(ent, name, 0.1, 0, the record's +0x10, 0x454510). With
damage (+0x14 not 0) 0x46a3e0(...) at once (proj.c). The result is the entity (0x45c950 plays the hit's sound on
it, 0x468640).

**Frames.** 0x47eb50 makes { +0 next = now + interval, +4 interval, +8 count, +0xc frame 0, +0x10 the second index,
+0x14 mode 2, +0x18 callback } (0x47e8b0 replaces a record for the same entity and name) and shows frame 0
(0x47c200: the texture swap record's name = names[frame + second index x the first dimension's size]). 0x47e9a0, once
a frame after the projectiles and weapons (0x4597a0, 0x455d90; before the drawing 0x407550), calls each record's
0x47ec60: while now > next: next += interval; mode 2: past count - 1 the callback (0x454510: the light off
0x43a400, out of the world 0x41fad0, back on the record's free list) and the record goes (0x47e9f0); else frame + 1
(mode 1 counts down and wraps, mode 0 wraps); then the swap. So frame k shows from 0.1 k s and the effect goes 0.1 x
count after it started (xbldx1 / xbldx2 3.2 s, xcarx1 2.4 s, xbulc1 0.5 s); every retail XDF's count is its TMT's
size.

**Drawn.** Entity flag 0x40 in 0x434a40: the node's rotation is replaced by 0x58c4a0, which 0x407550 builds each
frame from the camera's world-to-view matrix (camera +0x40): a = -m[0][2], b = -m[2][2] (the eye's forward x and z,
negated), normalised (0x4529a0), (0, -1) when a^2 + b^2 < 1e-5 (0x4a50f4); rows (b, 0, -a), (0, 1, 0), (a, 0, b) -
the model turned about the vertical so its +z faces the eye. The rest is the ordinary model path (vertex shades
0x43aa90, the faces' flag kinds: explosions are one quad with flags 4 or 5, 5, 0 - texel 255 transparent).

**Who starts them.** 0x45c950 (projectile hits, all kinds; for 0x4609d0's bullets two units back along the step
from where it hit), 0x46d3d0 (the flame stream), 0x42c580 (a car's wreck: "x1_carx1", source and holder the car, at
the car's position - before the hop's rand() calls; earlier 0x46e220 stops its smoke), 0x430900 / 0x430e40 (a
structure: when a part straight under the object goes (0x42e920), the object a structure class (0x42e5a0: 2, 3, 4,
11, 12) with a part flagged 0x1000000 (0x42e9b0, depth first): not class 3, the object record's +0x10 key or
"x1_bldx1" (0x4d539c) when that is "null", at that part's world position (0x42e780); then for the destroyed part
itself, a structure class with a model, not class 3: flags 0x400000 "x1_bldx1", else 0x800000 "x1_cars1"
(0x4d57d4), at the middle of the bottom face of its box +0x94 .. +0xa8 in the world (0x42e6d0, 0x452740 of the four
corners x 0.25); children (0x430e40) before the object, the object before the part's own), 0x4289f0, 0x4314a0,
0x431840, 0x431c60, 0x432ed0, 0x4346b0 (not read).

**Smoke.** 0x46dfb0 (start) loads 36 pictures (names at 0x4dd088: xwp1_101 .. 104, 201 .., 301 .. - white -, xsg1 -
grey -, xbp1 - black; "Smoke animation not found" and no smoke if one is missing), 256 particles (0x48 bytes, free
list 0x5772f0) and 128 emitters (0x24). 0x451510 fills 0x5e0f90 with 256 floats: midpoint displacement over 0 .. 256
from one value a = rand() x 6.1037e-05 - 1 at both ends (0x451620: m = (l + r) / 2 + (rand() x 6.1037e-05 - 1) x
(hi - lo) x 0.0195312, clamped to -1 .. 1; index 0 is never written), then each made its difference from the one
before (the first from the last). 0x42d230(vehicle, h), called by 0x429eb0 and 0x42a5d0 after damage with h =
0x40aae0 x 0.01 when that is under 1 (0x42ac90: a network byte / 255): h >= 0.75 stops the car's emitter (0x46e220,
flag 0x100 of +0x454 off); else level 0 above 0.6, 1 above 0.4, else 2; a car without one (flag 0x100) gets one
(0x46e170(ent, &vehicle +0xa4, (0, 0, [vehicle +0x410] +0x9c), intensity 0 / 0.5 / 1): +4 = 2 puffs, +8 the car, +0xc
its dynamics record, +0x10 the offset; +0x410 is the car's VGEO part of class 67 (0x485ac0), +0x9c its box's least z)
and the level is set (0x46e2b0). 0x46e360 runs inside the drawing (0x407550) with the frame time (0x450f30): each
emitter (newest first; a car that is gone loses it) puts out its puffs at (off.x + r - 0.5, off.y + 1 + r x 0.5,
off.z - 1 + r - 0.5) in the car (r = rand() / 32767, in the order x, z, y) through 0x46e830: a free particle or else
the oldest (0x46e910), +0 level, +4 age 0, the car's speed > 0.1: +0x1c = velocity / speed, +8 = speed, +0xc = speed
x 0.75 (else all 0), +0x10 velocity = the car's + (0, 1.2, 0), +0x28 the point, at the head of 0x5772f8. Then each
particle from the head: age >= 20 frees it (0x46e5f0); else 0x46e650 draws it, position += velocity x dt, s = +8
moves toward +0xc by (+0xc - s) x dt x 2 (at once when dt x 2 > 0.95 or the gap is under 0.005), j =
0x5e0f90[++0x4db280 & 255], velocity += +0x1c x (the change in s) + j on every axis, age + 1 (frames). 0x46e650: the
point in view space; nothing beyond 60 or not past the near plane (camera +0x108 = 0.1); a screen square of half
size 0.4 x the projection's scale / depth (camera +8, +0xc - the second negative) round the projected point, corners
(-,-) (+,-) (+,+) (-,+) with (u, v) from 0x4eb370 = (0, 0), (1, 0), (1, 1), (0, 1), the picture 0x577258[0x4dd118[level
x 20 + age % 20]] (frames 0 - 3, 4 - 7 three times, 8 - 11 of the level's twelve), polygon kind 0x8c into the depth
buckets (0x48db50). Kind 0x8c is 0x442d90 (clipper 0x43fbf0): an affine textured span, each pixel TBL[texel << 8 |
the pixel there] - the TBL's row 255 is made the identity at load (0x43c100) so texel 255 leaves the pixel. (The
polygon record: +0 corners, +4 the picture or colour, +8 the kind 0x43d730 dispatches on, & 0x1ff, through 0x4d7488 /
0x4d6c88 of 512 entries, +0xc a bucket type.)

| Address | What it does | In the port |
|---|---|---|
| 0x453ed0, 0x493210, 0x4933e0, 0x493400, 0x453f50 | the effects table and loading | `fx.c` (no parent) |
| 0x4540d0, 0x47eb50, 0x47ec60, 0x47e9a0, 0x454510, 0x482ea0 | an effect's start, frames and end | `fx.c` |
| 0x407550 (0x58c4a0), 0x434a40 (flag 0x40) | facing the eye | `fx.c` -> `scene_draw_effect` |
| 0x43a1f0, 0x43a400 | a point light by night | no (no point lights) |
| 0x454860, 0x454940 | attached effects (muzzle flashes) | `debris.c` |
| 0x42c580, 0x430900, 0x430e40 (their 0x4540d0 calls) | wreck and structure explosions | `fx.c` hooks |
| 0x4609d0 -> 0x45c950 | a bullet's hit effect | `combat.c` -> `proj.c` |
| 0x42d230, 0x46e170, 0x46e220, 0x46e270, 0x46e2b0 | a car's smoke by its health | `fx.c` |
| 0x46dfb0, 0x451510, 0x451620, 0x46e360, 0x46e830, 0x46e910, 0x46e5f0, 0x46e650 | the smoke particles | `fx.c` |
| 0x442d90 (kind 0x8c) | TBL span | `swr_sprite_tbl` |

## Damage skins, debris and muzzle flashes (0x42c4b0, 0x42c580's tail, 0x45b3f0, 0x45b0a0, 0x454860) - `debris.c`

**Skins.** 0x429eb0, after the components (0x42bf90 loop), unless the car was dead before the blow and for sides
0 - 4 (0 front, 1 left, 2 right, 3 back, 4 top): h = 0x42d010(vehicle, side) = the lesser of armour +0x178 / +0x158
and chassis +0x18c / +0x168 (the gauges' copies over the starting values; side 4 or a start of 0: x 0.01); level 0 when
h > 0.75, 1 when > 0.5, 2 when > 0.25, else 3; 0x42c4b0(vehicle, side, level). Then for sides < 5 the side's part
[vehicle + 0x408 + 4 x 0x4d5428[side]] and the frame from the jump table 0x42a5b8 (levels 0 .. 4 -> 0, 1, 1, 2, 3):
0x47c200(part, 0x4d5470[side x 10 + i], 0, frame, 1) for i < 0x4d5458[side] (6, 1, 1, 5, 1): "V1 FT FT.MAP", "V1 FT
LF", "V1 FT RT", "V1 FT TP", "V1 FT UN", "V5 FT TP"; "V1 MD LF"; "V1 MD RT"; "V1 BK BK", "V1 BK LF", "V1 BK RT",
"V1 BK TP", "V1 BK UN"; "V1 TP TP". 0x4d5428 = { 0, 1, 1, 2, 3 } for sides 0 - 4, then { 0 .. 5 } for 5 - 10 (the
wheels); 0x485ac0 keeps VGEO parts by class: 65 +0x408, 66 +0x40c, 67 +0x410, 68 +0x414, 69 +0x418, 70 +0x41c (the
bumpers), 71 +0x3a0, 72 +0x3a4, 38 +0x440. 0x42c4b0(vehicle, side, level): sides < 5 take that part, others the wheel
component's (+0x3a8 + 4 x slot) first child; the state: sides < 5 by the jump table 0x42c564 (levels 0, 1 -> 0, 2 -> 1,
3 -> 2, 4 -> 3), wheels 1 above level 2 (and 0x4301a0: once, +0x1c x 0.688 and tblow.wav) else 0; 0x482f20(entity,
state): 0x47db20 on it and recursively on its children, 0x4286c0 on the car when anything changed. VGEO's groups are
(7, 4) (0x485b80): group = detail x 4 + state - piranha: state 1 changes the lights' models (PP12BLGT), 2 the front
and back (PP13BDYF), 3 is the hulk (PP14BDYM, every other part "null"). The paint: 0x487060 registers, on +0x408 the
"V1 / V3 / V5 FT <ft bk rt lf tp un>.MAP" slots, +0x40c MD, +0x410 BK, +0x414 TP (0x4873a0 -> 0x47bb20, "null"
skipped), +0x418 / +0x41c the bumpers (0x487360), and through the whole tree "V1 BO DY.map" -> the VTF's 13th .MAP
(0x487490); a swap record is keyed by (entity, name). 0x47c200(entity, name, d, v, apply): the record's index d = v x
(d ? the stride : 1) - 0x47ca60 keeps the dimensions reversed and cumulative, so index 0 runs over the file's last
dimension; apply: the shown name = names[sum of the indices]. Car slot tables (e.g. 1pp1ftft.tmt, dimensions (2, 4))
list four frames per row: pp11ftf1, pp12ftf1, pp13ftf1, pp11bdy1. 0x47bb20 starts an animation only when the table's
flags (+0x2c) have bit 0 (car tables: 0). 0x42bf90, after a wheel (class 30) took damage: 0x42fd90's hit points over
its maximum (0 without one), level 0 above 0.75, 1 above 0.5, 2 above 0.25, else 3, 0x42c4b0(vehicle, slot + 5,
level).

**The wreck.** 0x42c580(ent, 1), after the explosion and the hop (wreck.c, fx.c): 0x42c4b0(vehicle, s, 4) for s = 0 ..
10, with the frame 3 (0x42cf94) on sides 0 .. 4; 0x42e2d0(ent, 0x200); sounds 2 and 7; ...; single player: each
component slot 0 .. 19 takes damage type 2 of ((|rand()| & 0x7f) + 0x81) x its maximum >> 8 (0x425df0) - not
rebuilt. 0x42b830 (every control step of every car): flags 0x8000 without 0x4000 -> 0x42c580(ent, 0), which goes
straight to the tail; with 0x80000000 +0x450 -= the step; at 0 or less, with (flags & 0x8c08) == 0x8000, 0x8000 goes
(and 0x4763b0, 0x476480, then 0x42e2d0(ent, 1), 0x469cd0, 0x47de00, 0x42d800 on the children; with 0x407370 the
entity is removed instead). The tail, rand() & 15 (jump table 0x42cfe8):
- 0: slot rand() % 5, the next (mod 5) until a wheel component without flag bit 0 (none: nothing); its first child
  (the wheel), v = its place in the car (0x42e850) with y = 0, made 8 long, y = 2, turned by the car's rotation
  (0x452740 of a copy without position); 0x45b760(wheel, v, 0, 0); the component's flag bit 0 set.
- 1: weapon slot 10 + rand() % 6 likewise (cycling mod 6), v = its place normalised x 15 and turned; a new entity
  "v-chnk" at the weapon's world matrix takes its class-0x3f children; 0x45b760(it, v, 0, 0); flag bit 0 set.
- 2, 3: for each child of the car entity, rand() & 1 -> 0x45b3f0(child).
- 4, 5: 0x45c780(rand() & 1 ? "CHUNK1" : "CHUNK2", the car's position, (0, 15, 0), 15).
- 6, 7: x1_cars1 (0x4d57d4) by 0x4540d0 at the car's position plus ((rand() - 0x7fff) >> 1) x the collision record's
  (0x424060) +0x10 x 6.10389e-05 in x and z, x 1.52593e-05 in y (each a draw, x, y, z in order: only below / behind).
- 8 - 15: nothing.

**Flying pieces.** Class 53, 0x96 records (0x45ada0; list 0x4dc428, free list 0x570c6c; 0x45bc10 with none free takes
0x4dc42c's away). 0x45b760(entity, v, mode, record): mode 0 copies the entity's tree into a new "chnkmgr" entity at
its world matrix (the entity reset to identity under it); the centre +0x84 = the middle of the tree's reach box
(0x42eb90), +0x90 = 0x42e9f0's radius; under 0.0001 nothing; class 53, 0x4617e0(piece, v). 0x4617e0: velocity +0x18
= v + 10 x three table entries, +0x8 its length, spin +0x24 = 20 x the next three (0x461750's table, index 0x573488
mod 251). 0x45bca0 (class 53's frame): past +0x3c (now + 15 from 0x45bc10, or 0x45ba80's own life) it goes; the
centre moves under gravity -9.8 (0x4719a0), off the map (0x48e210) it goes, the turn 0x471d40, the ground 0x477290: at
or under it the vertical velocity is the mean of before and after; up -> gone; else reflected on the normal (k = -2
v.n), quartered, and under 0.1 up everything stops. 0x45c780(name, x, y, z, v, life): an entity at (x, y, z) with the
model of that name from the 13-slot table 0x573450 (0x45c190 loads CHUNK1 - CHUNK4), 0x45ba80(it, v, life). 0x429eb0
calls it for every blow with a point: "CHUNK4" at the point in the world, (0, 5, 0), 2.5.

**Debris pieces.** VCHK (VDF, 0x485be0) and SCHK (SDF, 0x4945c0): char part[8], u32 count, then records of 100 / 120
bytes: name[8], the frame (12 floats at +8), +0x4c a radius, +0x50 half extents; 0x45ae40(the part's entity, name,
frame, (0, 0, 0, radius), (-h, h)) adds each to a 113-slot table 0x570aa8 keyed by the entity (at most 10; the part
gets flag 0x100000). 0x45afa0 (from 0x487490, 0x487060) gives a car part's record the VTF's 13 .MAP names. 0x45b3f0(
part): one record picked by rand() % count: an entity of that model (0x484850, 0x47d700 with ".geo") at the part's
world matrix x the record's frame (0x4527c0), +0x84 / +0x94 from the record, class 53; with the names: the model's
first material (+0x14, then +0x30) named "VC C%c TP" (index in "1234567890AB") or "V1 BO DY" (12) gets 0x47bb20(piece,
name, names[index]); 0x4617e0(piece, (0, 10, 0)); the record taken out (the rest moved down), the table entry freed
at 0. 0x45b0a0(part) throws every record at once the same way (no names) and frees the entry; 0x430900 / 0x430e40
call it for each destroyed part right after its explosion.

**Muzzle flashes.** 0x493300(file, parent) with a parent: the XDF's parts go under it and 0x454860(.., parent, ..,
XDFC +0) keeps { +8 the muzzle, +0x10 state, +0x18 count, +0x1c the first child's .TMT texture (0x482ea0) } on the
list 0x55f9bc, hides the children (0x42e250) and registers the texture (0x47bb20). 0x454940(muzzle), at the start of
every 0x458710: shows them (0x42e290), restarts the frames (0x47e9f0, 0x47eb50(child, tex, 0.1, 0, count, 0x454a60)),
by night a light of 25 the first time (0x43a1f0); 0x454a60 at the end: light off, hidden, state 0. xmuzz1.xdf: count
3, parts X1_MUZF1 and X1_MUZS1 (identity, class 52; X2_ the second detail), xmf1_101 / xms1_101 .TMTs of 3 frames.

**The flame stream's picture** (rebuilt in `flame.c`). 0x46ce90(16) at the start (0x401290): three records of 0xe4
bytes at 0x4dcb00, one per stream mode (record +0x24 = GDF kind - 9): 13 names of 13 bytes in four runs - +0 the far
end xf?1_101 .. 104, +0x44 the middle 201 .. 204, +0x88 the start 301 .. 304, +0xcc the cap 401 (xfl1 flamethrower,
xfm1 gas launcher, xfh1 napalm) - each loaded by 0x47dfc0 into +0x34, +0x78, +0xbc, +0xdc ("Flamer ... frame (%s)
missing" 0x4dce14 .. 0x4dcdb0 for one that fails), then +0xe0 = 0x54 when all loaded, else 0xe3; then n records of
0x360 bytes (0x44e380) in a ring at 0x4dcdac and the slot ring 0x5771f8 (next) / 0x5771a8 (previous) over 20.
0x46d160 zeroes the frame counters +0x28 .. +0x34. 0x46d3d0, per record, interleaved with the laying (proj.c): s =
1 (esp+0x10), g = 0.05 x n x 2.3 / n (esp+0x28, from fild +0x14), the meeting slot -1 (esp+0x14), the triangle
0x4dca38 (9 floats); per point, at the loop's top 0x452740 of the triangle by the gun's matrix with the point as
its position into +0x8c + 36 x slot; the triangle again from 0x4dca60 (met: (0, -0.01, 0), (0.1299, 0, 0),
(-0.1299, 0, 0)) or 0x4dca38 ((0.15, 0, 0), (-0.075, +-0.1299, 0)), x s; s += g; then (from the second point, with
+0x88) at a meeting: the meeting slot kept, g = (1 - (n - slot) / (n - first)) x 1.5 x g (0 at the first). After
the loop: +0x48 the matrix, +0x88 = 1, all 3n points through the view's matrix (0x452740 into 0x58dcb0), the
counters +0x28, +0x2c, +0x30 += 1 mod 4 and +0x34 mod 1 (the old values used). Segments slot -> next from the head
(+0x18) to the tail (+0x1c): the frame pointer +0x34 [+0x28] when tail - slot = 1, +0xbc [+0x30] at the head, else
+0x78 [+0x2c]; 0x43d180(view, middle of (next's corner 2, this one's corner 0), 10) > 0 skips the segment (a
sphere against the near / far and four side planes, the side test with 1.1 r); else per index pair of 0x4dca88
((0, 1), (1, 2), (2, 0)) a bucket polygon (0x48e060: +0 4 corners, +4 the picture, +8 the kind, +0xc 8, +0x10 the
least view depth) with corners (this a, uvw 0x4dcab8 (1, 1, 1)), (next a, 0x4dcac4 (0, 1, 1)), (next b, 0x4dcaa0
(0, 0, 1)), (this b, 0x4dcaac (1, 0, 1)), into 0x48db50; then a triangle over the next section's corners 0, 1, 2
(uvw 0x4dcaa0, 0x4dcaac, 0x4dcab8) with the cap +0xdc [+0x34]. The head is always 0 (0x46d160), so a stream's slots
are 0 .. n - 1 and the divisor above is never 0.

**Car paint, "V1 BO DY" (0x487060 -> 0x487490, 0x487360; `defs.c`).** After the side slots 0x487060 copies the
VTF's 13 .MAP names (data + 0x413) and calls 0x487490(the car entity's first child, names, the 13th (data + 0x4af)):
for each entity of the tree (siblings +0x60, children +0x64; with flag 0x100000 first 0x45afa0, the debris pieces'
names) 0x487360(entity, "V1 BO DY.map" 0x4eaa8c, name): strncmp(name, "null", 4) = 0 -> nothing (1), else 0x47bb20
(the swap record keyed by entity and material name, case-insensitive); a 0 from it stops the walk. Every "V1 BO DY"
face is a .map material (0x47d2d0 adds ".tmt" only when that file exists, else ".map"; no "V1 BO DY.tmt" exists);
1,221 faces in 96 PAK models, no other "V<n> BO DY". 0x47dfc0 (the texture loader 0x47bb20 reaches through
0x47c320): the name's extension replaced by ".vqm" (0x4de200); with 0x5e2ff0 = 0 (0x452a26 stores only 0) that file
if it exists (0x492600), else the name itself (0x492660) - the VTFs' "xx11bdy1.map" names are PAK .VQMs.

| Address | What it does | In the port |
|---|---|---|
| 0x42d010, 0x42c4b0, 0x482f20, 0x47c200 (the callers' loops in 0x429eb0, 0x42c580) | side skins | `debris.c` (`combat.c`, `wreck.c` hooks) |
| 0x42bf90 -> 0x42c4b0(slot + 5), 0x4301a0 | wheel states, tblow.wav | `debris.c` (not +0x1c) |
| 0x42b830 (0x8000, +0x450), 0x42c580's tail | the wreck's 10 s | `debris.c` (case 1 only draws) |
| 0x45b760, 0x4617e0, 0x45bc10, 0x45bca0, 0x45c780, 0x45ba80 | flying pieces | `debris.c` |
| 0x485be0, 0x4945c0, 0x45ae40, 0x45afa0, 0x45b3f0, 0x45b0a0, 0x45c030 | car and structure debris | `debris.c` |
| 0x454860, 0x454940, 0x454a60 | muzzle flashes | `debris.c` (no light) |
| 0x46ce90, 0x46d3d0 (picture) | the flame stream | `flame.c` (z-buffered, no 0x43d180) |
| 0x487060 -> 0x487490, 0x487360, 0x47dfc0 | "V1 BO DY" paint, .map -> .vqm | `defs.c` `vtf_resolve`, `tex.c` |

## The driver's arms (0x433810, 0x433d10, 0x433a80, 0x433af0, 0x433cb0, 0x4339d0; `hands.c`)

0x433810 (the class function of the class 0x20 / 0x21 parts): the class record +8 = the entity, +4 = 1 when the car
is the camera's (0x423fc0), class 0x20 -> vehicle +0x400 and +0xc 1, 0x21 -> +0x404 and 2 (each also 0x433e40(1 / 2,
part, car): the hand gun, `handgun.c`). For the camera's car a 0x1c record: +0 .. +0x10 = 0, +0x14 = game time
(0x450f40), the first non-.map texture (0x482ea0(part, 0): the model of the first detail level that has one, its
material list) registered with 0x47e8b0(part, tex, 0x433d10, record), shown at (row 0, frame 0) by 0x47c200(.., 1, 0,
0) and (.., 0, 0, 1). The models (`<xx>51GUNR` / `GUNL`, VGEO group 16) are one quad each with zhr45101 / zhl45101,
a .TMT of dimensions (2, 6): ZH?45101 .. 106, then ZS?45101 .. 103 and ZH?45106 three times. 0x433d10(part, tex,
record), only with +4: if now > +0x14: ecx = +4; while +0x14 <= now: +0x14 += 0.1, +4 -= 1 when +8 < ecx and +4 > 0,
+4 += 1 when +8 > ecx and +4 < 6; then row 0 (+0xc) and +4 > 5: +4 = 5; row 1 and +8 <= ecx: +0x10 = +0xc = 0, +4 =
+8 = 5, +0 = 0, shown (row 0, frame 5); else shown (row +0xc, frame +4). 0x433a80(car, k) / 0x433af0(car, k) (k 1:
+0x400, else +0x404 / 2): with +4 and state 0: +8 = 5 / 0, +0xc = +0x10 = 0, the row set (not shown). 0x433cb0:
+4 set, state not 1, row 0, +4 = +8 = 5. 0x433c50 (put away): no +4 -> 1; state 1 -> 0; row 0 with +4 = +8 = 0.
0x4825c0, after the glance state and 0x4279a0 / 0x4279b0: state 4 and 0x4034f0(1.01229) = 1 (the yaw follower
0x4a86c8 over it): 0x433a80(1) unless 0x433cb0(1); otherwise 0x433af0(1) if 0x433cb0(1); state 0 and
0x4034f0(-0.925025) = -1: the same for hand 2. 0x481c10 with the view's kind (0x4a8480) not 0: 0x4339d0(car, 1),
(car, 2): +0 .. +0x10 cleared (the frame shown again only when +8, +4, +0xc and +0x10 were all non-zero), +0x14
kept.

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

**The look ahead's arguments from the route rows (avoid4).** 0x416a80's arguments are (car, steer, throttle, &hit,
&kind, &dur, cars_only, wide, &ttc): cars_only is read at 0x416b30 / 0x416c16 ([esp+0xd4], the seventh) and skips the
ground 0x415080 and the structures 0x4158c0 (and makes 0x415da0 take class 1 only: its ninth argument, 0x415e01);
wide is read only to be passed on to 0x415da0 ([esp+0xd8] -> its seventh, 0x415f15: non-zero skips the 60-degree
cone). Who passes what:
- 0x418df0 (rows 1, 4, 5, 29, 30 ...): `push 1; push 0` at 0x418e32 / 0x418e34 - cars_only 0, wide 1.
- 0x418e70 (rows 6, 8, 11, 13, 14, 24, 28): `push 1; push 0` at 0x418eb6 / 0x418ebe - cars_only 0, wide 1.
- 0x418ee0 (rows 2, 3, 20 - 23, 25 - 27): `push 0` (wide, 0x418fec) then `push ecx` (cars_only, 0x418ff4), ecx the flag
  worked out at 0x418f13 .. 0x418fd6: 0 when hurt within the last second (now < +0x9d00 + 1), else 1 when the
  route's present node has a link (+0xa8 x 20 + 0xbc), when vehicle +0x45c - 2 picks 0x418f6e in the jump table
  0x419050 (surfaces 2, 3, 4, 7), or on surface 6 when |0x4137c0(heading 0x42e3f0 - atan2 of the leg)| < 1; else 0.
- 0x419210 (17's run): `push 1; push 0` at 0x419260 / 0x419262 - cars_only 0, wide 1; 0x416ef0 is called from 0x419070
  and 0x419210 with (.., 0, 1) and passes its own sixth and seventh arguments on unchanged (0x41702f / 0x417033:
  ebx = cars_only, ebp = wide, pushed in that order).
avoid2 and avoid3 had 0x418ee0's two arguments the other way round (the flag as wide, cars_only 0). So a car on a
route on a road looked at the terrain ahead - which the original never does there - and only that: the cars ahead of
it were looked at all round. That was the bend before Seagraves: Taurus (rows 22 / 23) on the road saw the cross-fall
of the road and the blocked cells beside it (below) and swerved. In the original a car driving a route on a road, on
a link, or along its leg on surface 6 looks only at the cars within 60 degrees ahead of it; the terrain and the
buildings are looked at only off the road, or for a second after a hurt.
- Re-read for avoid4 and matching the port value for value (`terrain_ahead` = 0x415080, `msn_height` = 0x491f00,
  `msn_blocked` = 0x48e280): 0x415080's far test (close 0) takes its two points from the predicted matrix's first row
  (+0, +8: x and z), 2.5 either side of the predicted position (floats), steps both by 2.5 x direction (vehicle +0xe8)
  x the nose's x and z (not normalised), and starts comparing from the heights at the car's own two side points
  (0x415308, 0x415329); per step: the LEFT point alone is tested for the blocked bit (0x4153e1; the right never is),
  then each side's height against its previous step (fall more than 1, rise more than 1.5: 0x415415 / 0x41542e and
  0x415464 / 0x41547d), then left - right outside +-1.5 (0x415495 / 0x4154aa); the distance goes up by 2.5 and the
  loop runs while it is <= max(20, 1.5 x |predicted velocity|) (0x415332 .. 0x415353, 0x4154f4). The speed argument is
  the length of the predicted velocity (0x416b47 .. 0x416b82). 0x491f00: x and z x 0.2 (0x5e30c4), floored (the
  control word's rounding set to down, 0x491f20), + 0xc00 cells, 128-cell zones through the table 0x5e3178, bilinear
  h00 + (h10 - h00) fx, h01 + (h11 - h01) fx, then along z, x 0.1. 0x48e280: the same zones, rounded to the nearest
  corner (the 6.755e15 magic add), bit 12. Both match the port's functions (`msn.c`): no road exemption anywhere in
  0x415080 - the exemption is 0x418ee0's cars_only. At T01's bend a follow driver (418df0, which does look at the
  ground) at about 23 m/s finds the two sides 1.55 apart 35 units on (16.23 left, 17.78 right at (3418, 38262) /
  (3421, 38258)) and enters 17 once - as the original's follow rows do.

## The in-game menu and Control Configuration (the igmenu work)

`igmenu.c` (the menu), `ttf.c` (its fonts), `ctlcfg.c` + `shell.c` (Control Configuration), `tools/i76.c` /
`tools/i76sim.c` (the hooks).

**Opening and closing (I76.EXE).** GAMEKEY.MAP's MAIN_MENU (0x20) -> 0x4809b0 case 0x480a14: with 0x4db008 & 0x10
0x44b9c0, else 0x44b8f0. 0x44b8f0: 0x4d8544 = 0x4d8540 = 0x5e14d0 (the pending / kept screen mode), the main page's
items 0x4d9548 x 5, the abort page's 0x4d9848 x 5 (with Reconfigure) when 0x4a80e0 (network) is 0, 0x5e14e4 & 2 (no
salvage management) is clear and 0x58dc88 is 0 (0x401a26: the mission file is not t01 / t13 / t17), else 0x4d9978 x 4;
0x44bc40(0x4d9678, 0x44b9c0); on success 0x5e1490 -> 0x5e14f0 (0x58 bytes: the kept copy events 8 / 9 use),
0x4686c0(-1, 1), 0x4679a0 (sounds paused), state 0x10 (0x44f7d0 toggles: the same state again gives 1). While 0x10:
0x450fa0 gives dt 0 (state & 0x3e), the main loop still draws the world (0x4023a6) and then 0x44ce70 instead of the
flip (0x40240b); WM_LBUTTONDOWN / UP go to 0x44d7f0 (0x402fe3 / 0x40303c), keys to 0x480f60 as always. 0x44b9c0:
0x44bb10 (all freed), the mode set again if 0x4d8544 differs (0x58dc68 with 640 x 480, the panels redrawn), 0x5e14d0 =
0x4d8544, I76PLYR.DEF written ("wb", 0x58 bytes of 0x5e1490), flags & 0x1c -> 0x4e8a78 = 1, music level <= 1 ->
0x468800, voice <= 1 -> 0x46fd20(0), 0x467100(channels), 0x4671d0(-1, -1, -1), 0x4d8544 = 0x4d8540 = 0; outcome
still 5 -> 0x467a20 and 0x4686c0(-1, 0); state 1.

**0x44bc40 (a menu's start).** The layout tables 0x4d8748 (modes below 6) and 0x4d8d88 (6 and up) - 100 {x, y, w, h}
made {x0, y0, x0 + w, y0 + h} once (0x4d873c); per item row r the label's rectangle is entry 2r, the value's 2r + 1.
When the mission number 0x606e20 differs from 0x4d8740: code = rand() % 0x3e0 + 200 x (5 x number + 0x1194), given
to the pages' +0x24 in the order 0x4d9678, 0x4d97b0, 0x4d9a68, 0x4d9ce0, 0x4da148, 0x4da348, 0x4da4d0 (+1 each). A DC
(CreateCompatibleDC), seven fonts 0x439ad0 (CreateFontIndirectA: height the record's +4, weight 100, OUT_TT_PRECIS,
PROOF_QUALITY, face the record's or the descriptor's; descriptor [mode] picks the record): for modes 1 - 5 Lee 36,
Arial Bold 14, Lee 18, Lee 18, Arial Bold 14, Lee 18, Arial Bold 16 (0x5e13bc, c4, c8, cc, d0, d4, c0); the check
mark "x1.map" (0x492940 -> 0x4929c0 puts "6" - "3" for modes 6 and up, 0x4eb557 - in front: 6x1.vqm); 0x5e1548 = the
layout; 0x44bf30(page). 0x484410 sets 0x606e24 = 1 / 2 / 3 for a 3-letter mission file m.. / t.. / s.. and 0x606e20
its number (0x27 otherwise).

**0x44bf30 (a page).** NULL -> the close function (0x5e147c = 0x44b9c0). Else the background "<6|3><+8 name>" made a
bitmap (0x4391c0), the text picture 0x439b80 (a top-down 8-bit DIB, width rounded up to 4, the palette 0x4d6900),
the page at ((0x58d860 - w) / 2, (0x58d864 - h) / 2), every item's handler with 6, 0x44ce70, 0x5e1480 = 0. Page
header: +0 the page Cancel / Done / No go to, +8 the map name, +0x18 / +0x1c items, +0x20 the selected item (static:
kept between openings), +0x24 the code.

| Page | Map | Items (flags, label, handler, row, values) |
|---|---|---|
| 0x4d9678 main | mainmn1 | 0x200 Abort Mission 0x44c1a0 r1 ("$6.78"), Play Options 0x44c210 r3 ("$5.34"), Graphic Detail 0x44c230 r4 ("$8.98"), Audio Control 0x44c250 r5 ("$9.01"); 2 Exit 0x44df20 r16 |
| 0x4d9a68 abort | abrtms1 | 0x200 Replay 0x44c270, Reconfigure 0x44c300, Abort Mission 0x44c360, Exit Game 0x44c330 (rows 1 3 5 7; without Reconfigure 1 3 5), 2 Cancel 0x44df20 r16 |
| 0x4da4d0 exit | extgme1 | 0x200 Yes r26 (handler 0x44cdf0 from Exit Game, 0x44ce20 from Abort Mission), 0x10 "Are you gonna leave me, Sweetheart?" r2, 0x10 (none) r27, 0x200 No 0x44ce50 r28; parent 0 |
| 0x4d9ce0 play | plyopt1 | 0x40 Arcade Phys. 0x44c390 r18, No Salv. Manag. 0x44c410 r19, Unlim. Ammo 0x44c4b0 r20, Unlim. Armor 0x44c520 r21, Unlim. Chas. Rein. 0x44c590 r22, Unlim. Wiper Fluid 0x44c600 r23 (2 values); 2 Done 0x44de80 r15, Cancel r16 |
| 0x4da628 cheater | plyopt1 | 0x10 "You have chosen an option that would make you a cheater. Cheaters aren't allowed to advance." r46, 0x200 I'm a cheater 0x44db80 r11, I'm a swinger 0x44dbb0 r13; parent 0 |
| 0x4da148 graphic | grxdet1 | 0x1808 Screen Resolution 0x44c670 r1 (8, 0x4d9d78), 0x7100 Monitor Brightness 0x44c7a0 r2 (11), 8 Visibility Range 0x44c830 r4 (Near Med. Far), Clouds 0x44c930 r5, Terrain Textures 0x44ca30 r7, Terrain Resolution 0x44caa0 r8 (Low Med. High), Terrain Detail 0x44cb20 r10, Object Detail 0x44c9c0 r11, Shadow Detail 0x44cb70 r12, Rear Mirror 0x44c8b0 r14 (Off Low High); 4 Reset 0x44df90 r17, 2 Done r15, Cancel r16, an empty 14th |
| 0x4da348 audio | audcon1 | 0x1080 Music Level 0x44cbe0 r2, SFX Level 0x44cc70 r5, Voice Level 0x44cd00 r8 (11), Number Of Channels 0x44cd90 r11 (9); Done r15, Cancel r16 |

Flags: & 0x3ff picks the font (1 F0; 2, 4 F1; 8, 0x10, 0x40, 0x200 F3 with 0x400 else F2; 0x20 F4; 0x80, 0x100 F5;
else none selected); 0x40 a check box, 0x80 a row of marks, 0x100 a number, 0x800 the screen mode (event 2), 0x1000
values from 1, 0x2000 the last wraps, 0x4000 "1.00" rather than "Off".

**0x44ce70 / 0x44d090 (drawing).** The text picture filled with 255; GRAY_BRUSH selected, the bitmap; RealizePalette,
SetTextColor(0x02101010), SetBkColor(0x02f0f0f0), SetBkMode(TRANSPARENT); with 0x606e24 the code "%05d-%03d" (code /
1000, % 1000) at (0xe2, 0x3c) in F6 (modes below 6). Each item: its two rectangles from the layout; its font; the
label rectangle, x0 + the check mark's width + 2 for 0x40; Rectangle when selected (+0x20 == index); the label by
0x453b90 at x0 + 3, y0 + 3, lines 0x18 apart (modes 6 and up: + 1, 0xb) - TextOutA, a line that does not fit (the
rectangle's width against GetTextExtentExPointA) broken at the last space before what fits. Values at the value
rectangle: 0x60 with a value - the check mark (0x43d910 mode 1) at x0 + width + 5, y0 + 3 (0x40) or at x0, y0; 0x180 -
"%d.00", or "Off" for 0 and (0x1000, value 1, no 0x4000), and without 0x100 `value` marks at the label's x0 + 5 +
0x11 k, y0 + 0x1c; else the names table [value]. The text is TextOutA at (x0, y0), moved left to end at x1 when wider.
Then 0x43d910(screen, background, x, y, 0) and (screen, text picture, x, y, 1).

**0x44d7f0 (the mouse).** In the page's place (inclusive); for each item with a handler: inside the label or value
rectangle (inclusive), or for 0x80 the boxes k < count - 1 at the label's x0 + 5 + 0x11 k .. + 0x11, y0 + 0x1c .. +
0x11. Nothing: 0x5e1480 = 0. Down: +0x20 = the item, a box sets value = k + 1, redraw, 0x5e1480 = 1. Up with
0x5e1480 and the same item: a box whose value - k is not 1 does nothing; flags & 0x206 -> event 4; 0x800 -> event 2
then 7; a box -> 7; else the value steps (count 1: 0; past the end: back one for 0x180 without 0x2000, else 0 or 1 by
0x1000) and 7; a handler answering non-zero redraws.

**Handlers.** 4 pressed, 6 value = option, 7 option = value, 8 kept (Done: 0x44de80 runs it on every item but buttons,
0x5e1484 = 1, then the parent - or 0x4da628 from Play Options with flags & 0x1c), 9 put back (Cancel / Exit: 0x44df20
on 4, 5 or 9, 0x5e1484 = 0). The flags (0x44c390 ..): 6 bit -> value, 8 value -> bit (bit 1 also 0x475c70(on): the
player's car's 0x10000; bit 2 the abort page's items again), 9 the flags from 0x5e1544. Detail byte n: 6 / 7 / 8 (kept
0x5e1530 + n) / 9; 7 also applies Brightness (0x43c2d0); 8 applies Visibility (0x403360(0)), Rear Mirror (0x403360,
0x471330), Clouds (0x407a10 on / 0x407b10 off when it differs from the kept byte), Terrain Textures (0x48e690),
Terrain Resolution (0x48e300(byte)); Terrain Detail has no 8; Object Detail's 8 keeps byte +5 into kept +9 and calls
0x424320, its 9 puts kept +5 into +9. Screen Resolution (0x44c670): 2 / 3 step up / down again while 0x4d65c8 + 28 x
mode is 0; 6 from 0x4d8544, 8 into 0x4d8544 and the kept byte, 9 back. Sound byte n: 7 applies (0x4688f0 music;
0x468910 effects with cammo.wav; 0x468970 voice with croger.wav), 8 kept, 9 back and 0x4671d0(-1, -1, -1); channels:
8 writes byte and kept, no 7. Reset 0x44df90: the preset 0x44e260 over the 14 bytes, 0x4d8544 = the new +0, +0 =
0x4d8540, the page again. Replay 0x44c270 (no network game): outcome 7 and close; Reconfigure 0x44c300: 8; Yes
0x44cdf0: 10, 0x44ce20: 2; No 0x44ce50: the page's parent (none: the menu closes); I'm a cheater 0x44db80: 0x5e1544 =
the flags, the main page; I'm a swinger 0x44dbb0: Play Options (its 6 selects item 2). After the mission (0x401290):
7 replays without the shell (0x402ab0: 8 for t17; 0x402b80 the block's car), 10 quits (0xff), the rest call
ShellMain (mode 2: 2 -> main menu, 8 -> 0xc01e).

**Control Configuration (I76SHELL.DLL, OPTIONS state 7).**

| Address | What it does | In the port |
|---|---|---|
| 0x100093a0 | open: the screen kept, DATABASE 16, the button list 0x1005e650 (CANCEL 0 490..630, CALIBRATE 1 9..147, RESTORE 2 168..308, DONE 3 330..470, y 450..469), the 40 lines (0x58 bytes from 0x1005d3e0: +0 kind, +8 name, +0x28 text, +0x48 x0 x1 y0 y1) reset to "-----", 0x10009cb0("input.map"), lines 1, 2, 4 .. 20 at x 0xbe (rect 0xb1 .. 0x138), 21 .. 39 at x 0x1e6 (0x1db .. 0x264), y from 0x2f by font 68's height + 5 (0x1006b434), text 0x1003e200 in font 68; the OEM keys of the table 0x1005e1a0 set (; , . / ` [ \ ] ') | `ctlcfg_reset`, `cc_open`, `ctlcfg_layout` |
| 0x10009630 | its frame: left press - a button (x0 < x < x1, 0x10034c60): CANCEL closes, CALIBRATE runs "control.exe joy.cpl", RESTORE 0x1000a510, DONE 0x1000a6c0 and closes; else a line (x0 < x < x1, y0 < y < y1) -> 0x1005e6a0 and 0x1000c020(x, y); Esc (0x10038640 == 3) closes; right press on a line -> 0x1000b180 | `cc_frame` (CALIBRATE and 0x1000c020 not rebuilt) |
| 0x10009cb0 | read: 0x1000acc0, fopen "r" (missing: CopyFileA(keyboard.map / joystick.map with 0x4000, file, TRUE)); lines cut at '#' / '\n', blank ones skipped; "%s {" -> the line by _stricmp of its name (none: skip to '}'); the next line " %1[+-] %s %s"; kind m 3 / j 2 / else 1; a device not flagged -> "The device you chosen is not configured properly..."; throttle / steer: text = channel, and for kind 2 (or the chosen line's kind 3) the pair's kinds 0 and texts "<device> " + Up / Down (down..), Left / Right (left..), Throttle (thro..), Rudder (rudd..); else text = channel; then to the line starting '}'. Errors: "read error", "unexpected EOF", 'read error - "%s".' | `ctlcfg_read`, `cc_load` |
| 0x1000acc0 | the game's devices (0x10022790 / 0x10022900): k -> 0x8000 and its name into 0x1005e5e4, j 0x4000 / e8, m 0x2000 / ec | `ctlcfg_reset` (the port's devices) |
| 0x1000b180 | 0x1000c160; a name starting '*' does nothing more; else the first line with that text (_stricmp) becomes "-----", kind 0; a throttle_* / steer_* line: the analog line's kind 0 and the pair's other half "-----" unless its kind is 1; the text set; DATABASE 16 and the texts again | `ctlcfg_bind`, `cc_draw` |
| 0x1000c160 | "Press any key or button..." (0x1000f860: DATABASE 36 frame 0x11 at (0xb3, 0xc2), font 69 at (0xc7, 0xe6), shadows), then until something: a queued virtual key -> 0x1005e1a0 -> scan -> 0x10061c14 name, "Grey%s" / "*Grey%s" by 0x1006b45c - 0x55 (the extended scan 0x100621e8 of the key message), kind 1 (0 < scan < 0x100, else 0 returned); mouse (0x2000) left / right / middle just pressed -> LeftBtn / RightBtn / MiddleBtn, kind 3; joystick (0x4000) joyGetPosEx: POV 0 / 9000 / 18000 / 27000 -> HatUp / Right / Down / Left, buttons -> "Button%d" of the lowest, kind 2 (joyGetPos for fewer than 4 axes / buttons: Button1 - 4) | `ctlcfg_press_name`, `cc_frame` |
| 0x1000a6c0 | write: fopen("input.map", "w"), "# Interstate '76 Input mapping file\n"; each of the 40 lines with +4 == 0 and a kind: the four glances also as track_yaw_minus / overview_x_minus, track_yaw_plus / overview_x_plus, track_pitch_minus / overview_z_minus, track_pitch_plus / overview_z_plus ("%s {\n", "   + %-10s %s\n" with the device's name, "}\n"); kind 2 / 3: th.. -> "throttle {", st.. -> "steer {" with "   - %-10s Down/Up" (text up.. / down..), "Left/Right" (left.. / righ..) or "\t- %-10s %s", and the next line passed over; other joystick / mouse lines as plain blocks; kind 1 adds "\t- Keyboard\tShift" and "\t- Keyboard\tControl" unless the key is Control or Shift; then input.def line by line | `ctlcfg_write` |
| 0x1000a510 | RESTORE: 0x1000acc0, the texts and kinds reset, keyboard.map (joystick.map with 0x4000) read, drawn | `cc_frame` |
| 0x1000c020, 0x1000af20, 0x1000f5e0, 0x1000b4d0, 0x1000bf70 | the left click's list: the devices' headings ("-- keyboard --" ...) and channel names (analog ones too when x < 0x136 and y < 0x87) in a list dialog at the screen's middle; the choice sets the line (the analog pairs as the read does) - more in "The fixes work" | read, not rebuilt |

## The fixes work (isKeypress, T12's engine, the hand guns' picks, pads, the menu's sounds and end page)

**isKeypress (0x480720) and the key frame.** 0x480720 sets 0x4df014 (asked); in a menu state (0x4db008 & 0x3e) it
clears 0x4df010 and answers 0. Else the frame's key (0x4defc8, a word 0x480290 took from the device at its end) is
translated by 0x4806a0 (the byte table 0x4e6fe8, filled by 0x47fe20 from GAMEKEY.MAP: names at 0x4e6da0, 8-byte rows
name / code; defaults 0x1b -> 0x20 ...): code 0x20 (MAIN_MENU, Esc in GAMEKEY.DEF) sets 0x4df010, 0x2c (PAUSE_GAME)
calls 0x44fc00; then 0x4812b0 and the key is taken (0x4defc8 = 0). It answers 0x4df010. Other writers: 0x480250 (the
controls loaded, both 0), 0x402c90 at 0x403029 - WM_LBUTTONDOWN in any state but 0x20 / 0x10 sets 0x4df010 = 1 (a left
click counts) - and 0x480870, the key handler (0x401290 at 0x401ff4: after 0x480290 and the messages, before the
game's frame): with 0x4df014 set it only clears 0x4df014 (the key stays for the script, the answer stays set); also
with 0x409b70 (0x505494, a driveControl) it does the same; else the key goes to 0x450720 (network chat) or 0x4809b0
(the GAMEKEY dispatch: MAIN_MENU opens the menu), 0x481c10 / 0x481d00 run (the player's keys) and 0x4df010 = 0
(0x480906). 0x480290 itself reads no control (0x4812b0 instead, 0x480371) while 0x4df014 is set. So the answer stays
set while a script keeps asking every frame, a key with another code never sets it, Esc while a script asks goes to
it instead of opening the menu, and the player's keys are dead the frame after any poll.
Port: game.c (key_polled / key_waiting / key_pressed, the tick's start as 0x480870), tools/i76.c (Esc to the script
when g->key_polled, the left click), i76sim -anykey (now the Esc key). The keys' freeze is rebuilt but held back
(game_poll_freeze, i76sim -keyfreeze; ASSUMPTIONS.md).

**T12's hide(user)** (behaviour 33: enter 0x40a600 = 0x42d560 engine off + 0x42d500(car, 0); leave 0x40a620 =
0x42d5a0 + selector 3). Leave runs only when 0x40cc10 changes the car's base behaviour; 0x40cc10's callers are the
script's actions (0x40d0d0) and the melee frame 0x408e20 (every car but the player's). The player's frame 0x481d00
writes the selector only for reverse_direction (0x42d500(car, 1 when +0xe8 is -1, else 3)); 0x42b830 starts the engine
only on +0xec (the start_engine key) - 0x476510 has no other caller but 0x42d5a0. So after T12's intro the engine is
off and the selector 0 until the player's keys change them, as the port has it: nothing to fix.

**The hand guns' picks.** 0x45d4d0 (from the radar's class function 0x4202d0, before its on / jammed test): with the
car's weapon set (0x455030: set +0x2c0, the group bits W+0x4c) & 8: if 0x433c50(car, 1) is 0 (hand 1 not put away) or
the car is dead (entity +0x10 & 0x20), +0x70 = 0x46b050(car position, car, the car's right row +0x18), else 0; & 0x10:
the same for hand 2 along the negated right row -> +0x74 (0x421ca0(car, pick, 8 / 0x10)). Read by 0x421d30(car, 8 /
0x10) (handle-checked, 0x41f890), which 0x455560 calls for every weapon row whose hardpoint is not of type 3 and of
family 1 or 2 (or family 4 index 0), with its group bit W+0x4c - 1 front, 2 rear, 8 / 0x10 the hands - and hands the
object to 0x4333f0(W+4, the muzzle entity, from the type's +0x9c in 0x457160). 0x458710's targets use 0x421d30 only for
kinds 1, 2 and 6 (the hand guns are kind 18: 0x421ba0, the radar's target).
0x4333f0(ent, target): ent+0x18 = its record's +0 .. +0x3f (the rest matrix). With a target: M = 0x42e6d0(ent); the
target's point 0x45d710 (0x424130's; a structure's at the ground + 0.6); d = point - M position; target elevation
asin(d.y / |d|), gun elevation asin(fwd.y / |fwd|) (0x497032 each), w = the first less the second, held to
+-0.174533 (0x4a5db4), record +0x40 = -w. Without one +0x40 = 0. rate = 0x450f30() x 4 (0x4a5dbc): rate < 0 or over 0.95
(0x3f733333) or |+0x40 - +0x44| < 0.005 (0x4a5dc8): +0x44 = +0x40, else +0x44 += dt x 4 x the difference. Then
ent+0x18 = 0x4527c0(0x451880(+0x44) (R_x), ent+0x18). The shot (0x458710 request +0x1c = W+4, 0x459e40 its world matrix)
leaves along it. Port: radar.c (hand[]), handgun.c handgun_aim from combat.c's turret loop (the hand guns only; the
front / rear guns' pitch, families 2 / 4, is the same function and is not rebuilt).

**Pads at start-up.** SDL reports the devices present when the game starts as added events; tools/i76.c's
shell_loop drops every event it does not use, so a pad connected before the start was never opened (and gamepad
buttons reach the shell only from an opened pad). The port's own: `sticks_scan` opens what is connected before each
shell visit and each mission.

**The menu's sounds (0x4679a0 / 0x467a20).** 0x4679a0 (from 0x44b8f0, 0x44dc80, 0x41e950, 0x44f7f0 and 0x4688d0):
unless multiplayer, every sound of the device's active list (+0x1c): descriptor flag 8 (the engines, flags 9: 0x476240)
is left alone unless the state is 0x20 (a movie); the others are stopped (0x4676d0: DirectSound Stop, +0x60 less one,
+0x78 &= ~4); flag 1 (the radio's clips, 0x46fc00's descriptor flags 5) -> +0x78 |= 8; else type not 1 with +0x64 ->
0x477f90 (stopped and freed) or 0x467c10(s, 0) (to the parked list; for anything but type 1 without its object) -
0x468010 retries only parked sounds with a reason bit (0x20 / 0x40 / 0x80 / 0x100), so these stay silent. 0x467a20
(0x44b9c0 with the mission going on, 0x41e950, 0x44f7f0, 0x4688d0 / 0x4688e0): every active sound with +0x78 & 4 clear
is played again (0x467610(s, 1)), bit 8 cleared. 0x4686c0(-1, 1 / 0) around the menu only restarts the CD track when
it is not on. Port: sfx.c sfx_menu, snd.c snd_hold, tools/i76.c.

**The save-point page (0x4d97b0) and 0x44dc80.** 0x4d97b0 ("savpnt1.map", parent the main page, items at 0x5e1550 in
the uninitialised data) is referred to only by 0x44bc40's code assignment (0x44bcf1 writes its +0x24): no handler or
table opens it, and 0x5e1550 is never written - the retail EXE never shows it. 0x44dc80 is not that page but the
end page: 0x401290 (0x402785) calls it after the mission when the outcome 0x4a80f4 is 0 (lost) or 0xb (won with a
cheat option, 0x4025a6 from 0x4e8a78). The page 0x4da958 ("extgme1.map", +0 parent 0, +4 1) gets the items 0x4da6c0 (6:
a text 0x10 row 46, an empty row 7, Replay 0x44c270 r8, Reconfigure 0x44c300 r9, Abort Mission 0x44c360 r10, Exit Game
0x44c330 r11) - or 0x4da828 (5: text r46, empty r8, Replay r9, Abort r10, Exit r11) in a network game, with no
salvage management (flags & 2) or in t01 / t13 / t17 (0x58dc88); the exit question's page 0x4da4d0 gets the end page
as its parent. Outcome 0xb: the outcome 0 (0x401280), the text "Congratulations! You won! Not too bad for a cheater.
Sorry, but you can't advance." (0x4daec0), the second item "Turn off Cheater Options" (0x4daea4, 0x200, 0x44dbe0),
item 1 selected. Else: the text 0x41f290() (the failure line 0x5ad258 that failAllObj chose, 0x41f280, from the
notepad file's lines 0x5ad200 / count 0x5ad1e4 - 0 for none), no second item, item 2 selected. 0x44bc40(page, close
0x44dd80); opened: 0x4679a0, state 0x10, 1 - else 0 and the outcome 2. 0x44dbe0 (event 4): flags 0x5e14e4 &= ~0x1c,
"I76PLYR.DEF" written ("wb", 0x58 bytes), 0x4e8a78 = 0, the text "Yeah! Now you're respectable. What next?" (0x4dae78),
the second item emptied, item 2 selected, the page again. 0x44dd80: 0x44bb10, outcome 0 -> 2, state 1. 0x402841 loops
while the outcome is 0: 0x480290, then (window active) 0x44fab0 and 0x44ed90 (state 0x20) or 0x466b70(1), and the
messages. Port: igmenu.c (P_END, igmenu_open_end), tools/i76.c after the mission.

**Control Configuration's channel list (I76SHELL.DLL; read, not rebuilt).** 0x10009630's left press on a line calls
0x1000c020(x, y): 0x1000af20(analog = x < 0x136 && y < 0x87) fills the string list 0x1005e6ac (+4 count, +8 the
strings): for each of the game's devices (0x10022790(1) the count, 0x10022900(k) the record, from the last), by the
device's kind letter at +4 (_strnicmp 1: "k", "j", "m") a heading "-- keyboard --" / "-- Joystick --" / "-- Mouse --"
(0x1005e6f0 / 700 / 710) whose index is kept (0x1006b454 / 0x1006b43c / 0x1006b444; 0x1000bff0 tells a heading by
them), then the device's digital names (+0x70, +0x60 count; those starting '*' or empty left out) and, when analog,
its analog names (+0x68, +0x5c count). Then four empty-ish entries ("", "\x01" .. "\x03"), the list's record
0x1005e5a8: x = 0x140 - 172 / 2, y = 0xf0 - 235 / 2 (+8 / +0xc 172 x 235), +0x10 22, +0x14 48, +0x20 the count,
+0x24 the chosen callback 0x1000b4d0, +0x28 the row drawer 0x1000bf70 (rows from the first shown, 0x1006b438 apart, in
font 0x10068c10 +0x408, a '*' name without its star), +0x2c the strings, +0x30 -1; 0x1000d2f0(0x1000bff0) (the
not-selectable test) and 0x1000f5e0(list, 16, first) - a generic popup list that keeps the screen under it
(0x1003d7c0 twice, shadow strips of 6), clips to 0x27f x 0x1df and is run by the shell's frame. 0x1000b4d0 (2719
bytes) puts the chosen name on the line: the same "throttle" / "steer" pair rules as the reader 0x10009cb0 ("%s " +
Left / Right / Left/Right, Up / Down / Down/Up, Throttle, Rudder), "-----" on the line that had it, the texts redrawn.

## Still to read

Control Configuration's list widget (0x1000f5e0 and
the frame that runs it; 0x1000c020's list read - "The fixes work"), the coarse step for
far cars (0x473440 / 0x474750), the projectile watch (0x4163d0), the rest of 0x470030, and networking (anetdll).
For the picture (fidrender): 0x48d450 (an effect on a holder) and the bucket drawers of types 2 and 8 (0x46bdc0,
0x46ebb0, 0x46c9b0, 0x46c5e0), the span drawer of kind 0x80 (a mask without the roads option), where 0x46d090's
light entity stands, and when in the frame the radar camera (0x4208f0 -> 0x4210b0) is drawn.

## The picture without a depth buffer (the "fidrender" work) - `swr.c`, `bucket.c`, `scene.c`, `dash.c`, `fx.c`, `debris.c`

**No depth test.** With the buckets painting (swr_painter) nothing is depth tested any more: every record is painted
over what is there, far to near, as 0x48d820 does; a world object's faces in its face tree (0x4356f0), the 3D
dashboard's in one tree of its own (0x435be0: 0x550a50 cleared once, the car's children walked with 0x434a40 /
0x434e70, the tree painted by 0x43d730 after the world's buckets).

**The links (0x469db0 -> 0x48d530, 0x48d400, 0x48d820).** 0x469db0 calls 0x469f80(mover, fixed) for every fixed
object (list 0x577180) of every mover (0x57717c) with 0x577170 = 0 and 0x577184 = 1, and 0x48d530(fixed, mover) when
0x577170 is then set and 0x577184 still is: 0x469f80 sets 0x577170 as soon as the two reaches (x and z, +0x50 ..
+0x64) overlap, before the spheres' test; 0x469cd0 (taking an object out of the lists) clears 0x577184. 0x469c10 puts
an object in a list only when 0x46b480 gives it a collision kind (+0x14): the movers by 0x42e640, the rest fixed.
0x48d530(a, b): its entities are a's and b's +0; 0x48d400(b's entity, 0) - linked already: that member's +0xc = 0,
done; either the followed object (0x42e620) in a cockpit view (0x4a847c): done; the pool full (0x5f3198 at 0x5f3184 -
0xb40 bytes from 0x48d710, twenty groups of 0x90): done; the group of a's entity (+0 compared), full at 8 members:
done; else a new group (+0 the entity, +4 a, +8 = 1000000 as an integer, +0xc 1); the member +0x10 + 16 k = b's
entity, +0x18 = 0 (its +0xc is not written: the pool's zero, 0x48d820 clears 0x2d0 dwords); a table entry (0x582120 +
8 n: group, member) while 0x5821c0 is under 20; 0x41f440(b's entity, "merge") counts references down its tree.
0x48d400(entity, v): the first entry whose member's +0 is the entity gets +0xc = v and is returned. 0x48db50, for a
type 5 or 6 after the ranges' move: 0x48d400(+0x1c, the bucket); an entry whose group's +0 is not 0 takes the
record's +0x30 / +0x34 into the member's +4 / +8 and the record is not filed. 0x424b90 (0x424fd7): an entry 0x43d180
does not see clears its group's +0 and +8. 0x48d820 (type 6, the record's +0x3c 0): the group whose +0 is the
record's entity takes +8 = this bucket's index and the record +0x3c = the group; the least of +8 and the members'
+0xc, when it is not +8, plus round(0x5f31a4) (a key), made the bucket index less 1 when above it (an index compared
with a key) and not under 0x5f31a4, files the record again (0x48db50) and becomes +8; a record whose +0x3c is set is
painted at once. 0x48d820(.., 1) at its end: 0x41f890 / 0x41f6f0 on each table entry's member ("merge"), the table and
the pool cleared. Callers: 0x407550 (1), 0x471390 option 1 (0) and option 2 (1, before 0x407550's own), 0x4210b0 (0).

**0x4356f0 with a group.** After the record's own entity: for each member not of class 0x34 its lights (0x43a7c0),
its model at the record's level (0x550a08) as nodes never drawn (0x4351f0), its children not hidden with a model at
that level through 0x434a40 / 0x434e70 with the clip flag 0x550a04 = 0; after the tree is painted, each member of
class 0x34 through 0x48cef0(its class record's +0x14, camera); the record's +0x20 (the group) is cleared.

**0x48cef0 (type 7, the effects).** 0x47dc70(entity, 0) must give 1 and a model of 3 vertices or more; the model
through 0x58c4a0 (0x407480's camera-facing rows) with the entity's position (0x4527c0 with camera +0x40); each face
in order (+0x14, +0x30): corners with shade 0.9 (0x3f666666), kind 0x4d6078[flag0 x 8 + flag1] (no 0 -> 4), flag2:
(kind & ~0x60) | 0xa0, & the entity's +0x14 low byte, a textured kind losing 0x14 when 0x47c320 finds no texture;
0x43d730 at once. The retail effect models are flags 4/5 (kind 0x54) or 5/5 (0x55), no flag2.

**0x48cd80 (type 10, a headlight mask).** The model's vertices through the record's matrix; each face in order: its
plane through 0x452890 and skipped when x is above 0 (turned away); kind 0x80 with the face's colour, or - with
option 0x5e14d3 on, a texture name and 0x47c320 finding it - kind 0xc4 with the texture; every corner's shade 0.85
(0x3f59999a). Kind 0xc4 is 0x4424e0: out = 0x5af150[texel << 8 | the pixel] - 0x43b690's sixteen brightening rows,
and past them the TBL at 0x5b0150 (`shadow_bright`).

**0x43b690's rows (0x43b84f .. 0x43b937).** step = min(0.35, 0.95 - v) / 16 (the float at esp+0x38); v_0 = the
colour's value; for k = 0 .. 15: 0x43baf0(h, s, v_k) into the colour's own r, g, b; the nearest entry (squared
distance over 0x5ae550, best from 1e6, index in ebx) into 0x5af150 + 256 k + colour; v_k+1 = step + v_k stored as a
float. Then 0x43ba09 .. 0x43bad7: for colours 0xe0 .. 0xef, the entry nearest the colour itself into all sixteen rows.

**Junction plates (0x494170, 0x494316).** An OBJ of class 0x50, 0x52 or 0x53 is not put in the world list
(0x423d30): its first child (+0x64) takes the matrix child x object (0x4527c0), goes on the ground list (0x48e120: for
a class other than 0x51 and 5, +0x84 = the middle of 0x42eb90's box, +0x90 = 0x42e9f0) without a parent (+0x68 = 0),
the object's +0x64 is cleared and the object freed (0x41f4b0). 0x491650 draws it as road polygons. The 30 retail SDFs
of those classes (ija2371, ixa23_1, ita23_1, iyisect4 ... - the junctions) have one part each, under "world". The port
drew them as world objects (type 6, key z - r with r about 11 - 17), painted after a car standing on them.

**The other views.** 0x471390 (the mirror) and 0x4210b0 (the radar camera) file the objects through 0x424550: no
shadows (types 3, 11), no headlight masks (0x4919e0), no 0x48d450; neither calls 0x42edc0 (the ground scatter).
0x4210b0: 0x4392f0 / 0x439420 fill the picture (the greys) first, then 0x424550, 0x46c5e0, 0x46e950 and
0x48d820(.., 0) ranged -10 .. 500 - no terrain, roads or sky. 0x407480 (option 2 only): the camera-facing rows
0x58c4a0 from the camera's forward (x, z negated, made unit length; (0, -1) under 1e-5).

**The radar's frame 30 (0x4208f0).** 0x42092d: flag 1 clear or flag 4 set - 0x47c200(.., 0, 30, 1) and nothing else
(0x42108a). 0x420d69, the free-running path: flag 2 set - frame 30 (0x420d7a) in place of the sweep's +0xc, which
steps all the same. 0x4214c0 (from 0x40b670, the drivers' code) toggles flag 4 and, turning it on, clears 1, 2 and
0x10 and the target; 0x421480 clears 2.

**A gun off a wreck (0x42c580 case 1, 0x42cb87).** s = rand() % 6; from slot 10 + s on (mod 6) the first component
(vehicle +0x3a8 + 4 slot) that is there and not hidden (flag bit 0), else nothing; 0x42e850 its place in the car,
made unit length (0x4529a0) x 15 (0x4a5a44), turned into the world by the car's matrix (0x452740, mode 1); a "v-chnk"
entity (0x41f320, 0x4d57cc) with the component's world matrix (0x42e6d0), flags 0, no model; the component's
children of class 0x3f (the GGEO parts) moved under it (0x41fad0, 0x41fa20); 0x45b760(it, &velocity, 0, 0); the
component's flag bit 0 set.

**Night lights.** 0x4540d0 gives each effect it makes a point light of 20 (0x4542c1), 0x454940 a muzzle flash one of
25 the first time its record runs (0x454a25; 0x454a60 takes it away), 0x46d090 a flame stream one of its point count
(+0x14, under 19) + 1 at an entity of its own (0x41f320).

**The fixed guns' levels (0x493c90).** Entities are made from the first group only (level 0, state 0); group L names
level L (0x47d700(entity, name, state, L)); at level 2, a parent of class 0x32 (W+8, 0x486ac0) gives level 3 the
same name (0x493e2b).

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

## Missions pass (the "missions" work)

| Address | What it does | In the port |
|---|---|---|
| 0x40d0d0 case 44 (0x40db83) | `isWithinEnemy` (entity, distance): result = 0x409810(entity, &distance) | `missions.c` |
| 0x409810 | team = entity +0x10 bits 16 - 18; r^2 = distance x distance (an integer product, then a float); for teams 1 .. 7 except its own (0x505464 + 4 per team: counts; 0x4edd30 + 0x100 per team: lists, each entry pointing at a record whose first word is the entity), every member whose entity flag 0x200 is clear: (dx^2 + dz^2 of the doubles at +0x40 / +0x50) < r^2 -> 1 at once; else 0. Team 0 is never looked at | `missions.c` |
| 0x409770 | `allEnemyDead`: the same lists, vehicle flag 0x20 (0x42d5e0 -> +0x454) | `combat.c` (as before) |
| 0x42a7a0 | a car's on-collide (car, other, half): nothing when the car's entity flag 0x20 is set or the other's class (+0x6c) is 4; the half (0x1b words) copied to vehicle +0x38 - the contact 0x472890 answers - unless the other is of class 3 with entity flag 0x200; then for anything but class 3 the damage from the two velocities' difference | `col.c` (the contact), `combat.c` (the damage) |
| 0x412030 | the straight legs over open ground: from point i, runs while point[node].flag is 0, node + 1 < n and the direction from it to the next is allowed (0x410a00) - so the run can end on a road or link point; a leg whose end is a road (1.0) or link (2.0) point, or the next point, is taken without the blocked test; others are sampled every 5 units (0x48e280) and shortened by one point while blocked | `ai.c` already did this (read again: it is the original's) |
| 0x411310 | the lane points along one road between two cross-sections; first 0x41ba40 / 0x4111a0 / 0x4110f0 / 0x411220 decide whether the road closes on itself and which way round is shorter (below, "Roads and links for the route search") | `route.c` |
| 0x40d0d0 case 4 (0x40d20d) | `goto`: the path into driver +0x8c, the speed `fild` into +0x80 as it is (units a second), then 0x40cc10(car, 0, 22) | `game.c` (as before) |

Script reading for T02 - T05 (from the FSM code, `i76tool fsm`): T02's objective 2 is revealed when the player is
within a 25-unit square of the path `wtrtank` and won when it is within a 50-unit square of `endrace` once it has been within a 100-unit square of `1stplace`;
objective 3 counts the gang's deaths (variable 60, three) and fails if the school, Taurus or the player dies. T03
wins when the Bar-D is dead and `allEnemyDead(taurus)`; Taurus attacks only what `isWithinEnemy(taurus, 300)` finds.
T04 counts the player's laps through `nav1` .. `nav8` within 25 (four), fails when Patriot finishes first, and
counts three deaths after it. T05: enemy10 and enemy11 dead (variable 66 = 2) wake ENEMY1, whose death lets the
player reach Taurus; objectives 3 and 4 need the player within 50 of `fisher` with no enemy within 300
(`isWithinEnemy`).

## Missions pass 2 (the "missions2" work): what was re-read

Read to find out why the T02 - T05 runs stopped winning; nothing new was rebuilt from them (the port already had
each as read).

| Address | What it does | In the port |
|---|---|---|
| 0x4540d0 (0x454300 - 0x454339) | an effect with damage (table record +0x14 nonzero): 0x46a3e0(x, z, radius = record +0x18, ftol(record +0x14), the new effect entity, 0) | `proj.c` `explode` |
| 0x46a3e0 | for every object of the lists 0x46b1e0 / 0x46b230 walk, except the one whose entity is the sixth argument (0: none): its bounding sphere (0x4240e0) against the circle (0x46b190: (sx - x)^2 + (sz - z)^2 <= (sr + r)^2), the direction from the blast to the centre (1e-8 guard: (0, 0, 1)), and 0x45d7c0(object, effect entity, ...) with the whole damage - no falloff | `proj.c` (cars only) |
| 0x45d7c0 (start) | the source's class 0x33 (projectile: 0x45ced0, the hand gun's kind 18 sets bit 0 of +6) or 0x34 (effect: 0x4543a0) gives the damage record; otherwise types 8. Types 8: the amount from the velocity along the normal, x the source's mass x 6.67304e-05 when 0x42e640 calls the source a vehicle, else the target's x 1.00096e-04 | `combat.c` `deliver` |
| 0x42bac0 | a side's armour and chassis: chassis first for types 8, then a loop over the four amounts that tests the record's types & 3 (not bit k) for each - a type-8-only record never touches the armour, one with type 1 or 2 runs all four amounts, the collision's too, against the armour | `combat.c` `vehicle_armour` (as read) |
| 0x46fe20 | at rest (pitch and roll rates under 0.628319, \|n . up\| over 0.8) upside down and not flagged 0x24: with the assist (vehicle +0x454 bit 0x10000) and 0x461900 (not read) returning 0 the car is turned back over; otherwise 0x42b790 destroys it | `dyn.c` `settle` (as read) |
| 0x473600 (0x47415b - 0x474260) | the step's velocity put in the ground's plane, (n x v) x n with the normal at vehicle +0x460, and its length the new speed | `dyn.c` `core` (as read) |


## Missions pass 3 (the "missions3" work): the remaining script actions (`sact.c`)

Every action name the t / s / a / m missions use now has a case in the port. Case numbers are the action switch's
(0x40d0d0, jump table 0x40ea2c); the arguments are references to variables, entity / path / sound arguments index
the script's tables.

| Address | What it does | In the port |
|---|---|---|
| 0x40ddd0 (case 50) -> 0x40b110 | destroy: a vehicle (0x42e570: classes 1, 8, 9) - already flag 0x20: the message 0x4a8b88; else 0x42b790 and throttle (+0xe4) -1. A structure (0x42e5a0: 2, 3, 4, 11, 12) - already 0x200: the message 0x4a8b5c; else 0x430750. Anything else: nothing | cars `combat.c` (as before), structures `sact.c` |
| 0x430750 | a damage record of type 8 (word +4 = 8) whose amount[3] is the object record's +0 (hit points) + 1, through 0x425df0 (the class table 0x4d3c20's slot +0x28; for every 0x42e5e0 class but 4 the table's class-2 row: 0x430900); then for a structure: record +0x28 = 1, the child flagged 0x1000000 (0x42e9b0), and unless class 3 the explosion at it (0x4540d0 with the record's +0x10 name, "x1_bldx1" (0x4d539c) for "null") and the sound (record +0x18 by 0x468580, "null": 0x4683c0 event 7); +0x28 = 2; flag 0x800: 0x43a400 (out of the lights' list); 0x461900: the network | `destroy_structure` (the light list and network not) |
| 0x4306a0 | the structure classes' record (0x30 bytes): +0 = +4 = 400. An object's root entity (0x493560 -> 0x494790 with its fourth argument 1) never gets 0x430e20's part hit points, so 400 is its own | `sact.c` `obj_hp` |
| 0x430900 (on the root) | the amount over the hit points destroys (0x42e2d0 0x200, 0x430e40 on every child); a collision (types & 8) is quartered first for class 2 (0x430973 `shr [edx+0x14], 2`), so 401 >> 2 = 100 comes off a building and it stands; 0x42e920 is false for the root (no parent), so no explosion from here | `combat_object_destroyed` |
| 0x40e158 (case 63) -> 0x40b600 | triggerGate: 0x42e970(entity, 7) - the entity itself if class 7, else depth first through its children - and 0x433130: record +0x90 = 0 | `sact_action` |
| 0x432ad0 / 0x432b90 / 0x432c70 | class 7 (gates): record 0xa0 bytes (+0x6c the start, +0x78 the far end, +0x84 the place, +0x90 at rest (1), +0x94 1.0, +0x98 / +0x9c 400); 0x494790 -> 0x4330e0 copies the SDF record's +104 offset, +116 time, +100 hit points; the set-up: a class-7 root takes its class-7 child's record (0x28 dwords) and 0x4257c0's the child out, a child under a class-7 root does nothing; else +0x84 = +0x6c = the entity's place, +0x78 = 0x452740(the offset, the entity's matrix), +0x94 = 1 / time. Per frame (+0x90 = 0): f = 0x450f30 (the frame time 0x4db138) x +0x94; each axis to the end when f < 0 (x: `fcom [0x4a5d68]`), f > 0.95, or within 0.005 (0x4a5d78), else cur + f x (end - cur); all three within 0.2 of the end (integer compares against 0xbe4ccccd / 0x3e4ccccd): at the end, +0x6c and +0x78 swap, +0x90 = 1; +0x40 .. +0x50 = the place | `gates_setup`, `sact_tick` |
| 0x40e2c8 (case 68) -> 0x40b340 -> 0x4328f0 | setHeliHeight: class 9 only (else 0x4a8bdc); vehicle +0x508 record +0x14 = (float) height; positive: vehicle flag 0x80 off. Class 9's record (0x431390: 0x18 bytes, +0 = +4 = 600, +8 = 1 / 600) and flags 0x81 | `heli.c` (section "Helicopters") |
| 0x40e97b / 0x40e9bd (cases 93 / 94) -> 0x429080 / 0x4290a0 | setArtillery / setArtilleryRate: vehicle +0x508 record +0x4c / +0x50 (class 8's record, 0x4288c0: 0x54 bytes, +0 = +4 = 600, +8 = 1 / 600, +0x4c = 1, +0x50 = 5) | `sact.c` `veh` |
| 0x428e80 | from 0x401290 every frame (not multiplayer, with a player's car): once, each class-8 object's weapon set (0x454f80 into +0xc - its first weapon at +0x10), the weapon's type (0x455080 into +0x2c), 0x456810 (the set's row 0), 0x458980 (the weapon is the object's); then each object of the list 0x550640 not flagged 0x200 with +0x4c on: 0x4551d0 (the gun's matrix), and at rate (+0x50) 1 every frame, else when rand() % (2 x rate - 2) is 0, 0x413b10(object, the player's car, 1.0, 1.0, 0, +0xc, +0x2c, matrix) - on a yes 0x455350(weapon, 1) | `artillery_frame` (first weapon via `combat_guns`, aim test `aic_aim_skilled`) |
| 0x40dfcb / 0x40e0e6 (cases 57 / 60) -> 0x453440 | camPosDir / camTransDir (path, height, [speed,] three angles): a new path or another camera function (0x4db350 != 0x453440) restarts the curve (0x4533b0(0, 0, path): segment 0 at t 0, straight from point to point - 0x4db388 / 0x4db390 the segment's x and z, 0x4db360 1 / its length) and puts the camera there; t past 1: the next segment, or with no segment left camIsArrived's flag 0x4db348 = 1, the function forgotten and no camera this frame; the camera x and z go 0.3 of the way to the curve a frame (0x4a6148; to it within 0.005), y = max(ground + height, ground + 0.5); t += frame time x speed / length; the view from 0x4518e0(angle 1, angle 3, angle 2, x, y, z) | `cam_path` (the angles read as camObjDir's: ASSUMPTIONS.md) |
| 0x40e070 (case 59) -> 0x4537a0 | camF12 (from, at, distance, height in hundredths): d = the unit vector from the first object's place 2 below to the second's; the camera at the first + (0, height, 0) - distance x d, looking along d (0x4522e0); d.y over 0.03: tilted by min((d.y - 0.03) x 5, 0.5236) about the first object (0x451e40, 0x4527c0); kept 0.5 above the ground | `sact_camera` (not the tilt) |
| 0x40e39b, 0x40e3e7, 0x40e44f, 0x40e48b (cases 71 - 74) | control (0x41aaa0), controlAll (0x41a900), driveControl (0x41ab50), controlDone (0x41abf0): a ring of 100 entries of 24 bytes at driver +0x9d68 (read index +0xa6c8, write +0xa6cc, "all taken" +0xa6d0): throttle / 100 and steer / 100 (-100 .. 100, else 0 and the messages 0x4d25a4 / 0x4d2580), handbrake 0 / 1 (else 0), direction -1 / 1 (else 1), two values 0 .. 10 (else left); control takes handbrake and direction from the last entry (or the car) and 0 for the other two; queuing clears +0xa6d0. driveControl on a car not flagged 0x20: 0x41a820 pops into +0xe4, +0xe0, +0xf0, +0xe8 (+0xa6d0 = 1 when that empties the ring) and 0x409bc0 marks the player's car driven (0x505494, read by 0x480870 / 0x455d90 ...); nothing left: those 0, direction 1, mode (+0x104) 3 | `sact.c`, `sact_driven` (keys and the computer cars' steps in `game.c`) |
| 0x40d62d (case 24) -> 0x40b190 | nearestBlg (entity, variable): the structures (0x42e5a0) of the lists 0x46b1e0 / 0x46b230 - nearest live one in x and z, else the last flagged 0x200 one (none: 0x4a8bac); its index in the script's entity table, or a new entry named by 0x4a898c and the count | `sact.c`, `stab.c` |
| 0x40de0c (case 51) -> 0x44e6e0 | playMovie: the sound table's entry, when set, to 0x44e6e0(game + 0xb4, name) | the name kept (`sact_movie`); played by `tools/i76.c` ("window": the game waits) |

## Missions pass 4 (the "missions4" work): T09 - T13

Read to find what stops T09 - T13; nothing in the game was changed from it.

| Address | What it does | In the port |
|---|---|---|
| 0x4189c0 | behaviour 18's push test: 0x474eb0(car, 1.0) into driver +0x9d58 + 4 x (0x40fae0's frame & 3); true when all four readings (integer compares of the float bits) are below 0.1 | `ai.c` `no_traction` (matches) |
| 0x474eb0 | the largest throttle (dir) without wheelspin: 0x42b810 true or class 9 - dir itself; else six halvings from dir / 2, 0x474bf0(car, t, 0, the entity's +0x30 row, vehicle +0x454, &out, &spin) | `dyn_max_throttle` (the 0x42b810 skip not rebuilt: ASSUMPTIONS.md) |
| 0x474bf0 | the drive force: throttle - (power 0x42fad0 = engine +0x10) x 1 / mass (+0xa8) x +0x128, x 5 with nitro (+0x455 bit 8), / speed (+0xb0) above 1; spin when over (rear grips) x friction (0x475d00) x load / 4 | `drive` (matches) |
| 0x42b810 / 0x4042c0 | 0x4042c0(entity, r): squared distance from the camera's position (doubles at 0x4a85e8) against (r + 0x4a84a0)^2 - beyond: 2; else against (r + 0x4a849c)^2 - beyond: 1; else 0. 0x42b810 = (0x4042c0(entity, 25.0) == 2) | not rebuilt |
| 0x43ca60 | the camera record (0x4a8488): zoom clamped 0.5 .. 8 into +0x34; +0x14 = far (+0x10) x zoom x sqrt(1 + c^2), +0x18 = 600 x zoom x sqrt(1 + c^2), c = +0x2c (not traced); +0x08 / +0x0c the screen scales | the "far" radii not rebuilt |
| 0x487e50 | COMPNENT.CDF's BRAK / ENGN / SUSP records: each adds its weight to the vehicle's mass (+0xa4); nothing else adds to it (writers of +0xa4: 0x4856b0 the VDF's mass, 0x487e50) | `game.c` `car_setup` (matches: vfcoupe3 727 kg) |

What the scripts want (`i76tool <dir> fsm <m>`; names from the mission's tables):

- **T09**: machine 2 (Calisto) teleports to "fleepath", setSkill 1 2, setAgg 3, setAvoid 0, then goto / evade along
  it at 32 - 37 (by distance to the player: 320, 200, 100); hpLesser(Calisto, 32) starts a timer and after 2 s
  success(1) unless he is dead. Machine 4: player dead - failure 1, Calisto dead - failure 3, not within 450 of the
  player - teleport to "away" and failure 4.
- **T10**: objective 1 when within 50 of an enemy (isWithinEnemy); v14 = 1 (objective 2 after 10 s, the fence
  triggerGate) when within 90 of "road"; Taurus then goes "tatum" (18 / 19); cops 1 - 5 guard within 600 and attack
  after v14 (or go "cross" once the player is within 56 of "jump"), cop6 / cop7 attack Taurus once he passes within
  200 of the billboard (2855, 47745) or attack the player for 15 s when attacked; objective 3 when Taurus has arrived
  and neither he nor the player has an enemy within 1000.
- **T11**: success(1) within 30 of "westbank" (4690, 47120); within 46 of "crash" on the island, both bridges are
  destroyed; the 20 guns get setArtillery within 300; the hidden cars attack within 450; helicopters 3 / 4 attack
  within 400 until the player is within 400 of Taurus, then fly to "toshore"; success(2) within 200 of Taurus with
  no enemy within 500.
- **T12**: success(1) within 50 of "pneumati"; the helicopter's death sets v43 (success 2, Disco attacks); Disco's
  death sets v53 (success 3); airborne within 15 of "gotair" with v53: success(4) (without: failure). "speedy" must
  be tailed without coming within 50 or attacking it (v48: failure "I guess I wasn't subtle"); at "nostro" the
  player must stay over 300 away for the gate to open (v46), then come within 30 (v50). The tanker leaves on the
  control queue (cases 71 - 74) once v43 is set.
- **T13**: v37 counts the deaths of ENEMY1 - 6 and ENEMY10 (success 1 and fail 2 at seven, enemy8 / enemy9 start for
  the truck stop), v38 all ten (success 3 at ten); enemy8 / enemy9 within 20 of "nukeme": destroy themselves and the
  truck stop (a structure: 100 off, it stands); ENEMY7 starts at v38 = 9 and attacks the truck stop under 50
  health, else the player.

## The shell (I76SHELL.DLL; the "shell" work)

`I76SHELL.DLL`: 471,552 bytes, image base 0x10000000, a debug build (MSVC CRT asserts); exports `ShellMain`
(0x100264c0) and `ShellWindowProc` (0x10025bf0); no resources - its art is `DATABASE.MW2`. Read with `re/sdis.py`
(capstone, the DLL's imports and strings named) and `re/shcg.py` (call graph, `re/out/shellcg.json`); the whole
disassembly is `re/asm/shell.txt`. Addresses 0x1xxxxxxx are the DLL's, 0x4xxxxx the EXE's.

| Address | What it does | In the port |
|---|---|---|
| 0x401000 | the EXE's shell call: LoadLibrary'd `I76SHELL.DLL` (0x401397), GetProcAddress ShellMain / ShellWindowProc; a table of 20 EXE functions (+0x14 copies a car file, +0x28 a poll, +0x44 a check, ...); ShellMain(module, 0, hwnd?, 1, hwnd, 0x5e0a10 or 0, &0x4a80dc, 0x58d844, the table, the hand-off block, the last outcome 0x4a80f4, 0x58d820, 0x4d65c8); 0x4a80f4 = 6 while it runs; returns ShellMain's byte (0xff: quit) | `tools/i76.c` (the loop) |
| 0x4017af, 0x402b54 | 0x401290 calls the shell before the first mission (0x4a80f4 = 5) and after each one; the block's +0x5d (the mission file) is copied to 0x4ed830 and opened (0x484410), +0x0e / +0x2e to 0x4ed870 / 0x4ed810. After a mission: outcome 7 replays it without the shell, 10 quits, the rest call the shell | `tools/i76.c` |
| 0x5054b4 -> 0x40ef00 -> 0x401280 | the outcome 0x4a80f4: `successAll` 1, `failAll` / `failAllObj` 0 (0x40d47c / 0x40d4c8); 2, 7, 8, 9, 10 from 0x44c170 .. 0x44ce20 and 0x4809b0 (the in-game menu: "The in-game menu and Control Configuration") | `shell_mission_ended` gets 1 / 0, 2 / 8 from the menu (igmenu.h); 7 and 10 are tools/i76.c's |
| 0x100264c0 | ShellMain: keeps its arguments (0x1008ea00 = &T.R.I.P. mission number, 0x1009bf58 the EXE table, 0x1008e9f0 the block, 0x1008e9e4 = &outcome, 0x10109898 = 0x58d820: +0x18 mission number, +0x20 mode, +0x29 the car file); opens DATABASE.MW2; screen 640 x 480; cursors pencil.cur / nopencil.cur; fonts = DATABASE 68, 66, 69, 70, 71 (0x1003c040); the first screen: outcome 5 or mission "a01.msn" -> 0xc00e (main menu); mode 2: outcome 2 -> 0xc00e, 1 -> 0xc01e (0xc008 after mission 17; mission 4 checks "trip4.spc"), 8 -> 0xc01e, others none; modes 3 / 4 / 5 -> 0xc025 / 0xc024 / 0xc025. Loop: the EXE's poll, messages, 0x1001f380 (mouse), the screen's handler with 0xc004. WM_QUIT 0xc001: in mode 2 (or 0x1008e9f4) the mission number + 1 if the outcome was 1, the file = "t%2.2d.msn" of it (0x10026d0c); a mode 0 / 1 becomes 2; returns 3; any other WM_QUIT returns 0xff | `shell.c` launch, `shell_mission_ended` |
| 0x10025bf0 | ShellWindowProc: keys 0x100 - 0x108 to a queue (0x10021fd0); states 0 - 11 (0x10026420) for screen changes; messages 0xc008 - 0xc026 (0x10026498 / 0x10026450) start screens: 0xc00e 0x100236d0 main menu, 0xc010 the launch (posts WM_QUIT 0xc001 when 0x1008e9fc > 1, else the EXE's check +0x44 first), 0xc01c -> 0xc010, 0xc01e 0x10020d30 (between T.R.I.P. missions), 0xc017 0x10034eb0, 0xc015 0x10033c60 (salvage), 0xc020 0x10040ed0 (mission list), 0xc021 / 0xc024 / 0xc026 0x10013040 (melee set-ups), 0xc022 0x100017b0 (NEW TRIP); 0xc002 -> 0x1002a6d0, quit | `shell.c` (the screens it has) |
| 0x1001a510, 0x1001a7d0 | DATABASE.MW2: u32 count, count u32 offsets; entry n (from 1) runs to the next offset (the last to the end of the file); 0x1001a7d0 reads it as stored | `shell_db_entry` |
| 0x1001a8b0 | an entry unpacked: u32 size, LZSS - flag byte LSB first, 1 literal, 0 match lo, hi: offset & 0xfff, length (hi >> 4) + 3; 4096-byte window zeroed (0x1008a530), written from 0; runs while the bytes owed are above 0 | `lzss` |
| 0x1003d3b0 | a picture entry as the screen: unpacked, decoded (0x10031b44), palette = the entry's last 0x300 bytes (when 0x10110e98 is set; else 0x10031bc6), kept as the background (+0x44) | `load_picture` |
| 0x10031b44, 0x100317ce | PCX: rows 0 .. ymax - ymin, bytes per line at +0x42, (c & 0xc0) == 0xc0 a run of c & 0x3f, a row ends when its bytes are there; copied in at x 0, clipped | `shell_pcx` |
| 0x1002df28, 0x1002dab4 | "1.10" shapes: u32 count at +4, {offset, ?} per frame from +8; frame: +8 left, +0xc top, +0x10 right, +0x14 bottom, rows from +0x18 (0 end of row, 1 skip n, even run, odd literal) | `shp_draw` |
| 0x1003b8f0 | a button: +0 id, +4 x, +8 x + w - 1, +0xc y, +0x10 y + h - 1, +0x14 w, +0x18 h, +0x1c frame shown, +0x20 frame - 1 (highlighted), +0x24 frame, +0x28 pinned, +0x2c shapes, +0x30 caption button | `widget` |
| 0x1003b950, 0x1003b9c0, 0x1003ba20 | draw (its frame; its caption's frame if +0x1c == +0x20, else the caption's place from the background, 0x1003dc50); hide (unpinned, base frame, its place and its caption's from the background); hit (x0 < x < x1, y0 < y < y1) | `wdraw`, `whide`, `whit` |
| 0x10034a30, 0x10034b70, 0x10034c20 | the answering-buttons list (16 slots, 0x100348a0): add at the end, remove keeping the order, empty | `list_add`, `list_del` |
| 0x1001f380, 0x1001f2a0 | the mouse each frame: GetCursorPos in the client area; +0x34 / +0x38 / +0x3c buttons; +0x10 = 1 left button just down, 2 held, 0 up; made with 0 (0x1001f1c0) | `shell_frame` |
| 0x100236d0 | main menu (0xc00e): 0x1008e904 = 0; shapes = DATABASE 62 (0x10010fb0); click sound DATABASE 81 (0x10033680); picture DATABASE 26 (the logo); 0x10024c20; handler 0x100237b0 (0x10026ef0); arrow cursor | `main_menu` |
| 0x10024c20 | its buttons: captions (id -1) 400 x 21 at (130, 460), frames 34 - 44; TRIP 13 (167, 286) 100 x 50 frame 25; MELEE 2 (387, 286) 120 x 50 frame 5; OPTIONS 0 (1, 17) 140 x 45 frame 1; EXIT 17 (566, 17) 54 x 45 frame 31; NEW TRIP 11, TRAINING 12, LOAD BOOKMARK 10, MULTI MELEE 15, AUTO MELEE 1 at y 340; HOST 3, JOIN 5, SCENARIO 9, INSTANT MELEE 4 at y 368; MODEM 6, IPX 7, INTERNET 14, OTHER 16, NULLMODEM 8 at y 395 (all in `menu_def`); the list starts with TRIP, MELEE, OPTIONS, EXIT | `menu_def` |
| 0x100237b0 | the main menu's frame: the first listed button under the pointer is highlighted (frame - 1) unless pinned, the last one put back; on a press (state 1) the click sound and: 13 TRIP / 2 MELEE / 1 AUTO MELEE / 15 MULTI MELEE / 3 HOST / 5 JOIN (0x10024b20) open their sub-menus (0x1008e904 bits 0x10000000 / 0x20000000 / 0x80000000 / 0x40000000 / 0x01000000, the button pinned, its row out of the list, the new row in and drawn); 11 NEW TRIP -> 0xc022; 12 TRAINING 0x10001680 -> 0xc010; 17 EXIT -> state 8 -> quit; 0 OPTIONS state 0; 10 LOAD BOOKMARK state 11; 4 INSTANT MELEE 0xc021; 9 SCENARIO 0xc024; 6, 7, 8, 14 (network) 0xc026; 16 OTHER 0x1000fb10. A press on no button closes every open sub-menu (HOST and JOIN get MULTI MELEE's frame 0x1d when closed, and JOIN's closing clears HOST's bit - as the code has it); closing TRIP or MELEE ends with 0x10024790 (the four top buttons back, nothing pinned) | `main_menu_frame`, `close_menus` |
| 0x100017b0 | NEW TRIP: the record 0x101098a0 (64 bytes) reset, mission 1, mode 2 (+0x20), car vppt01.vcf (EXE table +0x14), vehscn.vcf / vehscn.vsf written, copied to 0x58d820, 0x4a80dc = 1, outcome = 5; -> 0xc010, or 0xc020 when 0x100637a0 is set (it never is in the retail DLL: no writer) | `new_trip` |
| 0x10001680 | TRAINING: the same with mode 0, car vppa01.vcf and the block's mission "a01.msn" | `new_trip` |
| 0x10040ed0, 0x10040f90 | the developers' mission list: DATABASE 14; 34 areas at 0x10068738 (7 ints, labels empty); hit x0 <= x <= x1 (0x10003b00); a press over an area arms it (0x1009bf50), the release over one picks it: mission number = area + 1 (0x58d838, 0x4a80dc), car "vppt%2.2d.vcf"; -> 0xc01c; leaving an area disarms | `mission_list_frame` |

## Single-player melee (the "melee" work) - `melee.c`, `shell.c`

The shell side (I76SHELL.DLL):

| Address | What it does | In the port |
|---|---|---|
| 0x10013040 | the melee set-up screens: INSTANT MELEE (0xc021 -> state 0x1008e9fc = 0) sets block +0x20 = 3, SCENARIO (0xc024, state 1) 4, the network ones (states 2 - 9) 5 later; picture DATABASE 0x18 / 0x19 / 0x13 / 0x14 / 0x16; the map names 0x100605e8 (45 bytes each, 15 maps: "The Crater" .. "A Lot of Asphalt", the files "m01.msn" .. "m15.msn" at +0x20) or the scenario names 0x100608b8 (7: "Oil Well Well" s03, "Mondo Burger" s02, "Seminole" s04, "Pretty Bus" s05, "Race No Shoot" s06, "Trailer Pk. Madness" s01, "Milk Toast" s07), entry 0x1006cbe4; the slot count 0x1008a524 drawn less one ("%2.2d", the opponents) | not rebuilt (`instant_melee` starts with its first values) |
| 0x10012d90 | the set-up's start: 0x1002c470 reads `user.mel` (80 bytes; none: player "Unnamed", map 0, variant 1); the player's car index 0x1008a4cc = block +0x38; 0x1006c79c the variant; `addon\*.lvl` add maps | first values only |
| 0x10015520 | the cars: I76CAR.DEF through 0x100256b0 (u32 count, 28-byte records; the name at +0xc, +4 variants, +8 the highest found in `addon\`), each "%s1.vcf" loaded into slot 0x1009bf60 + i x 0x8ec by the EXE table's +0x14; the player's own "%s%d.vcf" | `melee.c` `default_opponent` reads the names |
| 0x100160f0 | the first slots: 0x1008a524 = 2 - slot 0 the player (a copy of 0x1009bf60), slot 1 an opponent: a driver's name rand() % 52 of the 53 at 0x10060510 (taken out of the list), the car rand() % the car count, variant 1, its record copied from 0x1009bf60 + car x 0x8ec | `default_opponent` |
| 0x1001453b / 0x100142ef | the + / - buttons: up to 8 slots (another random opponent likewise) / down to 1 | not rebuilt (`i76sim -melee` sets the cars) |
| 0x10041500 / 0x100414e0 | the DLL's own rand() (Microsoft's LCG) and srand, seeded by ShellMain with time() (0x1002657d) | `shell_rand` |
| 0x100136c7 (0x10013ce0) | START in an instant melee: 0x10025b30 writes `multicar.def` (u32 the opponents, then a 235-byte record per slot 1 .. n-1 from 0x10025820: the car's names, components, armour, chassis, weapons - what the EXE's 0x487d60 writes back as a .VCF); block +0x38 = the car index; the player's car written as `vehscn.vcf` (0x1001d6a0); block +0x20 = 3, +0x29 = "vehscn.vcf", +0x5d = the map's .msn (maps past 14: the `addon` level list), +0xe the player's name, +0x2e the car slot's name; -> 0xc010 (the launch) | `instant_melee` |
| 0x100136c7 (0x10013f0b) | START in a scenario: the same car hand-over, block +0x20 = 4, +0x5d = the scenario's .msn | `instant_melee(s, 1)` |

The EXE side (I76.EXE):

| Address | What it does | In the port |
|---|---|---|
| 0x401000 | after ShellMain: mode 5 (network) -> 0x461910 / 0x461990; modes 2, 3, 4: block +0x29 (the car file) to 0x58dcd0; mode 3 also 0x4072d0(1) - the melee flag 0x4a8760 (0x407370 reads it; 0x407380 is "melee or network") | `melee_new` runs for every "m" mission |
| 0x4626a0 | before loading (melee): spawn and regen counts 0x4dc52c / 0x4dc530 = 0, the car list 0x5748b0 (50) cleared, 0x4631f0 / 0x463260 hooked on object creation / removal (0x423cf0 / 0x423d10) | `melee_new` |
| 0x4626f0 | from 0x494170 for the OBJ records named "spawn" (0) and "regen" (1): at most 64 each, a 64-byte record - the object's 9 matrix floats (+0x08 .. +0x28 of the OBJ record) and its position as doubles at +0x28 - in 0x574988 / 0x5738b0. They are not entities | `melee_new` (the tables) |
| 0x4631f0 / 0x463260 | every class-1 object slot (0x423d30's 120-byte record: +0 the entity, +0x10 the radius 0x42e9f0 of its 0x42eb90 box's middle) in / out of the list 0x5748b0 (count 0x574978) | `pick_spawn` walks the entities |
| 0x462820 | a spawn point: "SpawnLoc_GetLocation - no spawn points" if none; k = rand() % count; for at most count tries: taken when any listed car's position (entity +0x40, 3D) is closer than its radius + 20 (0x4a63e0); taken -> k + 1 (wrapping); returns the first free one, or k after a full round | `pick_spawn` |
| 0x462b90 (spawn, kind, name, player) | a car at spawn record `spawn` of table `kind` (0 spawn, 1 regen): for the player, the old player entity first goes (0x42b7d0); object "netwrk" (0x41f320); the record's matrix and position copied to entity +0x18 .. +0x58; flags 0x10 and team 1 (bits 16 - 18) for the player, 0 and team 2 for the others; the .VCF (0x492c50, 0x485030; "Interstate '76 cannot load vehicle %s"), the object slot (0x423d30); 0x425920; the player's: 0x480690, the regen time 0x574984 = now, 0x575994 = 0, 0x475b40 (put on the ground) | `add_car`, `remake` |
| 0x401290 (0x401bec ..) | in a melee after loading: 0x495fe0 splits 0x58dcd0 to the 8-character name, 0x462b90(0x462820(), 0, name, 1) - the player's car - then 0x407070 | `melee_new` |
| 0x407070 | 0x4632c0; score word 0x4ed940 = 0, 0x4ed93c = 0; 0x4ed938 = 1, 0x4a8760 = 1; 0x4ed9c8 = 3, 0x4ed9cc = 8; 0x4073a0 hooked on object removal; `NVCL\` made (or emptied of *.vcf); `multicar.def` ("rb"; none: "Opponent vehicle file not found. This is going to be a boring game!"): u32 n (0x4ed934 = 0x4ed930), then n 235-byte records each written as `NVCL\nvcl%1x.vcf` (0x487d60) and loaded (0x492880), their names kept at 0x4ed948 (8 bytes each); each made by 0x462b90(0x462820(), 0, name, 0); then 0x40b780(player, &0x4ed9cc) and 0x408f70(0x4ed9c8) | `melee_new`, `melee_frame`'s first frame (the opponents are the cars' own .VCF files, not NVCL copies) |
| 0x408f70 (level) | 1 .. 5 (else "...%d" error): every car in the eight team lists (0x505460 counts, 0x4edc30 + 0x100 t) but the player's: 0x40b480(car, level, level) (setSkill) and driver +0xa818 = level - 1 | `set_skill` |
| 0x40b780 (car, &n) | driver +0xa948 = n (setMaxAttackers' function) | `set_attackers` |
| 0x409020 (0x4092ef) | melee (0x407370) or 0x505450 set: 0x408e20 instead of the script (0x40ef00) | `melee_frame` from `game_tick` |
| 0x408e20 | once game time > 0x4ef438 (0x7f7fffff from 0x4088a0): 0x401280(0x50548c) - the outcome; no player entity: every live car 0x40a500 (brakes to a stop); else: 0x50548c == -1 and the player's entity flag 0x200 (dead) -> 0x4ef438 = now + 5 (0x4a5174), 0x50548c = 1; every car in the team lists not the player and not dead (0x40af70): 0x40cc10(car, player, 0, 0) - attack | `melee_frame` |
| 0x42b830 (with 0x407370) | a dead car's +0x450 (10 s from 0x42c580) spent: the entity is removed (0x423eb0) instead of left as a wreck | `take_away` (the port counts 10 s from the death) |
| 0x423eb0 / 0x423c30 | an object slot freed: the removal hooks 0x54f6d8 (count 0x4d3b58) called with it | `take_away` |
| 0x4073a0 (slot) | removal hook: with 0x4ed938, a vehicle (0x42e570: class 1, 8, 9) without flag 0x10: 0x4ed930 - 1; at 0 the 0x4ed934 cars of 0x4ed948 made again (0x462820, 0x462b90), 0x4ed930 = 0x4ed934, 0x4ed9c8 - 1 (at least 1) -> 0x408f70, 0x4ed9cc + 1 -> 0x40b780(player) | `take_away` (the next wave) |
| 0x462dd0 | (melee or network, each frame) no player entity: 0. The player within 10 (3D, d^2 - 100 < 0 against 0x4a63f0) of a regen point: none -> 0x575994 = 1; one: now - 0x574984 < 30 (0x4a63f8): 0x574984 = now unless 0x575994; else 0x574984 = now, 0x575994 = 0, the score 0x4ed93c + 400 (0x407340 / 0x407320; network: 0x464ca0 / 0x464bd0), sound 3 (0x4683c0), and (single player) 0x462b90(the spawn point as 0x462820 picks it, 0, 0x4030b0() - 0x58dcd0's name, 1): the player's car made again | `regen` |
| 0x4072e0 (dead car) | from 0x429eb0 when the killer is the player (0x42e620) in a melee: kills 0x4ed940 + 1, score 0x4ed93c + ftol(player vehicle +0xa8 x victim vehicle +0xa4 (mass) x 1000), then 0x463350 (the score text) | not rebuilt (no score shown) |

## The shell between T.R.I.P. missions (I76SHELL.DLL; the "shell2" work)

The message table of ShellWindowProc (0x10026498 bytes -> 0x10026450 handlers), as read: 0xc008 the ending (state 9),
0xc00d 0x100337c0 (DATABASE 27 "CHOOSE YOUR VEHICLE", shapes 64: before mission 17), 0xc00e main menu, 0xc00f
0x10003fe0 (the build and repair form, DATABASE 1; 2 is the melee's chassis form), 0xc010 the launch, 0xc015
0x10033c60 (the notice), 0xc017 0x10034eb0 (field salvage), 0xc01c -> 0xc010, 0xc01d 0x10002d80 (a bookmark loaded),
0xc01e 0x10020d30, 0xc01f 0x10041170 (the parts catalogue, DATABASE 4), 0xc020 the mission list, 0xc021 / 0xc024 /
0xc026 0x10013040, 0xc022 NEW TRIP, 0xc025 0x1003bb50. States (0x10026420): 0 options 0x1000cc40, 1 save bookmark
0x1001ad30, 11 load bookmark 0x100029c0. (The row above that has "0xc015 0x10033c60 (salvage)" has the two the
wrong way round: 0xc017 is the salvage screen.) A screen's handler posts the next message with its own as wParam and
gives up the frame (0x10026f00).

| Address | What it does | In the port (`shell.c`) |
|---|---|---|
| 0x10026780 .. 0x10026927 | ShellMain after a mission in mode 2: outcome 2 -> record mission - 1, I76PLYR.DEF, main menu; 8 -> 0xc01e; 1 -> mission 17: 0xc008; mission 4 with salvage on (0x10068fe0 & 2 clear): "trip4.spc" through 0x1002bf00 -> 0xc017, or MessageBox "You must play trip 3 before trip 4" and PostQuitMessage(0); else record mode 1, mission, I76PLYR.DEF (0x10039f30) -> 0xc01e. Modes 4 / 3 / 5 -> 0xc024 / 0xc025 / 0xc025 | `shell_mission_ended` |
| 0x10020d30 | 0xc01e: outcome 8 (not mission 17): "reconfig.spc" -> 0xc017 else main menu. Next = mission + 1 if won; the EXE table's +0 (0x4892e0) fills the catalogue 0x1010a048 (0x54-byte records, count 0x10068bd8); the 200 car records' +0x38 cleared; next 17: the table's +0x14 reloads vehscn.vcf, 0x100206a0, -> 0xc00d; salvage off: the same -> 0xc015 with each node's condition = full; next 13: -> 0xc015; else +0x14, +0x18 (vehscn.vsf into 0x101098e0 by callback 0x1001fdf0), 0x100206a0, 0x10020fb0 -> 0xc017 | `between_missions` |
| 0x100206a0 | the part list 0x10068be4 (circular, 32-byte nodes: +0 catalogue record, +4 / +8 links, +0xc condition, +0x10 where - 1 car, 2 van, 3 repair, 4 field salvage, +0x14 the record's type) from the car record (0x1009bf60 + 2244 x index): count +0x3c, 32-byte part records from +0x40 copied to 0x1008bbb0, names at +0x400 (30 bytes each) matched to the catalogue by 15 characters (0x10041200) | `car_parts` |
| 0x10020fb0 | the conditions from vehscn.vsf's values: type 2 <- 0x101098e0, 4 <- e4, 3 <- e8, the wheels (5) <- ec .. 0x10109900 in order, weapons by their mount (0x10109904) <- 0x1010997c | not rebuilt (no vsf) |
| I76.EXE 0x401000 | the EXE table handed to ShellMain: +0 0x4892e0 (catalogue), +4 0x489250, +8 0x48c290, +0xc 0x48aa60, +0x10 0x48b620, +0x14 0x489cf0 (a .VCF into a car record), +0x18 0x48b420 (a .VSF), +0x1c 0x48b540, +0x20 0x487d60 (writes a .VCF), +0x24 0x487c90, +0x28 0x466b70, +0x2c 0x467390, +0x30 0x4674a0, +0x34 0x4674f0, +0x38 0x4688f0, +0x3c 0x468910, +0x40 0x468970, +0x44 0x484d10, +0x48 0x44e260, +0x4c 0x44de10, +0x50 0x4686c0, +0x54 0x468800, +0x58 0x484af0. After ShellMain returns: mode 2 or 4 (3 after 0x4072d0(1)) copies the block's +0x29 (0x58d849) to 0x58dcd0 | - |
| I76.EXE 0x485030 | OBJ classes 1, 8, 9: an object with entity flag 0x10 (0x42e620) and 0x4e9c20 clear (never written: 0) is loaded from 0x58dcd0's file name (0x495fe0) + ".vcf"; 0x58dcd0 starts as "vppirna1" (0x4a8448) | `game_new_car` |
| I76.EXE 0x4025ba .. 0x402644 | after a won mission ("t04" excepted): 0x58dc84 = (mission is "t12"), 0x488e60, 0x4878b0("addon", "vehscn.vsf"): the player's car's state as TSCV (76 bytes), TSLW (24), TSPW (12 each) | not rebuilt |
| I76.EXE 0x489cf0 | a .VCF (0x485210) into the car record: +0 / +0x14 the names, +0x820 / +0x82d vdf / vtf, +0x28 "doarmel", +0x38 = 1; part records from +0x40: 2 ENGINE, 3 SUSP, 4 BRAKE, 5 "WHL FR" / FL / MR / ML / BR / BL (wdf names at +0x83a / +0x847 / +0x854; a "null" set left out), weapons 7, or 8 (class 4), 10 / 9 (class 6, left / right; "ERROR weapon has handgun class ..."), 11 (class 3), specials 12 (names 0x4eac44: Radar Jammer, NitrousOxide, Blower, X-Aust Brake, Structo Bmpr, Curb Feelers, Mud Flaps, Heated Seats, Cup Holders); count at +0x3c; armour and chassis +0x7fc .. +0x81c; "Error loading shell vehicle %s" | `car_parts`, `special_name` |
| I76.EXE 0x4892e0 | the catalogue: 0x48a5a0 (empty records of types 2 - 5, 7 - 11, 13), every .WDF (0x489810: type 5, WDFC's name at +0, the file at +0x3b), .GDF (0x489930: 7, 8, 9 by class), .VTF (0x489b60: 14), COMPNENT.CDF's engines (0x489400: 2), brakes (0x489560: 4), suspensions (0x4896b0: 3), specials (0x489c40: 13); record: +0 name, +0x1e type, +0x2e / +0x3b codes, +0x48 row, +0x4c full condition, +0x50 | the types (`box_of`) |
| 0x10034eb0 | 0xc017: block +0x20 = 2; sounds 0x52, 0x4d (and after mission 1 0x49 spoken, 0x4a, 0x4b, 0x4c); three rand() % 5 (0x10092a40 / 3c / 44: the bars' frames); bars DATABASE 33 / 34 / 35; picture 30 when the mission to come is 5, else 3; 0x10036100 (the lists, once: 0x10066d5c); redraw 0x10036950; the 12 lists drawn | `salvage_screen` |
| 0x10066e98 | the lists {id, lines, x0, x1, y0, y1, scroll record, list}: ENGINES 3 (25..172, 34..85), SPECIALS 9 (25..172, 103..255), WEAPONS 11 (173..318, 51..238), WHEELS 11 (320..465, 50..238), BRAKES 5 (464..613, 34..118), SUSPENSIONS 4 (469..613, 136..203); field salvage with scroll records 0x10066d78 ...: engines 2 (10..154, 275..338), weapons 9 (167..312, 275..463), specials 5 (10..154, 344..457), wheels 8 (325..470, 275..446), brakes 4 (484..629, 275..377), suspensions 2 (484..629, 378..443); then ACCEPT SALVAGE 12 (331..471, 452..467), SAVE BOOKMARK 13 (490..631, 450..469) | `salv` |
| 0x10035d70 | the nodes into the lists by catalogue type: 1 / 4 brakes, 2 engines, 3 suspensions, 5 wheels (the record's wheel name kept), 6 - 11 weapons (an eleventh to field salvage), 12 / 13 specials; where 4 -> the field list; "EMPTY" left out; order 0x100360a0 (the car's first) / 0x100360b0 / 0x1001bb40 (field) | `make_lists`, `box_add` |
| 0x100366d0 | a list drawn: its place from the background; per line a bar when condition != full (below full / 3 DATABASE 33, below 2 full / 3 34, else 35; 0x8c x 0xe) and the name at (x0 + 2, y0 + 1 + line x 0x1006b0f0) - "{ %s" / "| %s" / "} %s" for where 1 / 2 / 3; a scrolled list starts a line lower and shows `lines` from its scroll place. 0x1006b0f0 = the font's height + 2 | `draw_box` |
| 0x1003e200, 0x10031797, 0x1003160c | text: font "1." (u32 count +4, height +8, glyph offsets from +0x10; glyph u32 width + rows), through the table 0x1009b0a8 ([0] 0xff, [i] i; 0xff skipped); fonts 0x10068c08 = DATABASE 68, c0c 66, c10 69 (lists, dialogs), c14 70, c00 / c04 / c18 / c1c 71 (the form's labels); 69's '{' '|' '}' are (C) (V) (R) | `text`, `text_in` |
| 0x100352c0 | 0xc017's frame: the pointer's list (0x10034cc0: x0 < x < x1, y0 < y < y1); on a press: list i -> 0x10036a60(pair, i) with pairs 0-6, 1-8, 2-7, 3-9, 4-10, 5-11 (both redrawn); 12 ACCEPT SALVAGE: after mission 1 (and not from a bookmark, 0x1008e9f4) with nothing moved (0x10092a38) 0x1000fe00 "Leave without taking salvage?" (0x10035830, at (x + 0x6d, y + 0x24)) - no: stay; then after mission 2 won the first time (0x10092a48) 0x1000fb10(32, 0x77, 0x3d, 0x2a, 0x10) ("REMEMBER, USE THE SAVE BOOKMARK BUTTON ..."); the form's callbacks; -> 0xc00f. 13: state 1 | `salvage_frame`, `salvage_accept` |
| 0x10036980, 0x10036a60 | the line under the pointer ((y - y0) / line; a scrolled list: its arrows scroll (-3 / -2), lines between them from the scroll place - 1); the node moves: where 4 -> 2 (appended), else -> 4 (ordered 0x100360b0); refused into a full list without scroll; 0x10092a38 = 1 | `box_line`, `box_move` |
| 0x1000fe00, 0x1000fb10 | dialogs on DATABASE 36: yes / no frame 11 at (0x73, 0x82), shadows (colour 15 via 0x1003d7c0) (0x79, 0x15e, 0x19a, 6) and (0x20d, 0x88, 6, 0xdc), the caller's text; a press in 0x1005f8e0 {254..303, 115..142} -> 1, 0x1005f8f4 {313..357} -> 0 (from the frame's corner); restore (0x73, 0x82, 0x1ac, 0xee), the redraw 0x10063790. A note: frame f at (0xb3, 0xc2), shadows (0xb9, 0x11e, 0x11a, 6), (0x1cd, 0xc8, 6, 0x5c), a press inside (bx, by, bw, bh) from (0xb3, 0xc2); restore (0xb3, 0xc2, 0x122, 0x6e) | `yesno`, `modal_frame` |
| 0x10033c60, 0x10034460 | 0xc015: DATABASE 29 with salvage off, else 31 ("YOU ARE UNCONCIOUS"); buttons 0x10066bf0 NEXT MISSION (182..296, 273..291), 0x10066c04 SAVE BOOKMARK (308..447). NEXT MISSION: salvage off, or after any mission but 12: I76PLYR.DEF, "vppt%2.2d.vcf" of the mission to come into the car record, the catalogue, addon\vehscn.vcf / .vsf, the block's car -> 0xc010; after 12: vehscn written from the record, user.rpr written from the lists -> 0xc010. BOOKMARK: state 1 | `notice_screen`, `notice_frame` |
| 0x10003fe0, 0x100043d0 | 0xc00f: the hot list 0x1005c9c0 from 0x1005ca40 (0 - 5 the boxes, 6 (9..148, 451..468), 7 FIELD SALVAGE (170..309), 8 the vehicle's name (309..359, 20..32), 9 DONE (330..469, 451..468), 10 the melee's (251..266, 330..348), 11 SAVE BOOKMARK (490..631, 450..469)); 7: 0x10018840 -> 0xc017; 8: the name edited at (0x52, 0x11) (0x10038d60); 9: 0x10007d70 (the form's PARTS list: no engine -> note frame 21 "CAN'T GET VERY FAR WITHOUT AN ENGINE", suspension 22, brakes 23, a front or back wheel missing 24 "LESS THAN FOUR WHEELS IS BAD", a pair's .WDFs different 27 "GOTTA HAVE THE SAME SIZE WHEEL ON AN AXLE"; turrets (catalogue +0x22 = 11): more than one 26 "VEHICLES SUPPORT ONE TURRET ONLY", not on a top hardpoint 28; frame 25 is "MAYBE IN THE NEXT VERSION"), after mission 1 (not from a bookmark) 0x1000fe00 with 0x10005b10's three lines ("Groove, anything still in 'Field" / "Salvage' gotta be left behind. You" / "okay with that?") - no: 0xc017; then 0x10019510, 0x10018840, "reconfig.spc" (0x1002bc70), after mission 3 "trip4.spc", the record's +0x8bc, addon\vehscn.vcf / .vsf, the block's car, 0x1001c7a0 -> 0xc010; 11: state 1 | `repair_form`, `repair_frame`, `trip_launch` |
| 0x10006780 | the form's drawing: PARTS labels 0x1005c9c8 (Engine, Suspension, Brakes, Tire FR, Tire FL, Tire RR, Tire RL) at (x0 - 0x4b, y0 + 4 + line) in font 71, the arrow 0x10010f10 (DATABASE 36 frame 14 at (0xfe, y)); the weapons' labels from the hardpoints (0x10006110 with tables 0x1006b208 / 0x1006b100 / 0x1006af40 / 0x1006b0b0, "Hand"); SPCL. labels 0x1005ca00; 0x10006320 the lists' names at (x0 + 1, y0 + 2 + line) with 0x10036600's bars; 0x100063e0, 0x100064a0, 0x1001eec0 the rest | the PARTS and SPCL. boxes (`repair_draw`) |
| 0x1002bc70, 0x1002bf00 | a bookmark (.cmp, also "reconfig.spc", "trip4.spc"): the 2,244-byte car record, u32 count, count x (32-byte node + 84-byte catalogue record) of the part list (not "EMPTY") and the van, u32 count and the repair list's; read back with the pointers relinked ("trip4.spc": field-salvage nodes dropped, repairs back to the van) | not rebuilt |
| 0x1002c220, 0x1002c2c0, 0x10002d80 | savegame.dir: u32 count, 60-byte entries (+0x28 the file name "save%3.3d", +4 mission, +0x38 outcome, +0x3c flags); loading one: the .cmp, the mission and outcome, mode 2, 0x1008e9f4 = 1 (no first-mission dialogs) -> 0xc00d (16 won), 0xc015 (salvage off - vppt of the mission - or mission 12), else 0xc017 | not rebuilt |
| 0x1001cc10 | user.rpr (the van): u32 count, u32 count in repair, nodes + catalogue records, then six lists' counts and records | not rebuilt |
| 0x10039e20, 0x10039f30 | I76PLYR.DEF: 0x58 bytes - the T.R.I.P. record (64), 14 option bytes (0x10068fc8, defaults from the EXE table's +0x48), 6 (0x10068fd8), u32 flags (0x10068fe0: bit 1 salvage management off) | not rebuilt (flags 0) |

## Missions pass 5 (the "missions5" work): shots against structures, rebuilt ramps

- **0x46a9b0** (a shot's path this frame): walks the collision lists 0x57717c / 0x577180 (0x46b1e0 / 0x46b230), skips
  the shooter, 0x469f30 (reach), 0x471b30 + 0x46a1d0 (bounding spheres), then **0x476610** by the record's kind
  (+0x14): 1 the car's box (0x4766b0), 2 always a hit, 3 the parts (0x476870 -> 0x4768c0). The arguments after the
  path, record and outputs are 0 and 1 (pushed at 0x46ab8d / 0x46ab8f) and reach 0x4768c0 as its last two: no extra
  radius, faces on. A class-8 object hit is handed back as the target (0x46acaa).
- **0x4768c0** (one object's parts against a moving point): for each part not of kind 0x1000, its world matrix
  (0x4527c0), its record centre (+0x84) turned into the world (0x452740 / 0x471bb0) and radius +0x90 (x 0.75 for kind
  0x5000) + the extra radius, then 0x46a1d0 against the point over the frame; within it: kinds 0x4000 / 0x5000 are a
  hit at 0x46a1d0's time; kind 0x3000 with a world mesh (+0x80) and faces on goes to 0x479070 (the first face the
  point goes in through - col.c's `through_mesh`); everything else (0x2000, or no mesh) the part's box in its own
  frame (0x452910 / 0x452740, then the box test). The earliest hit wins. Which objects take part is 0x46b480's
  doing (classes 2, 7, 10 boxes; 3, 11, 12 faces; 4 poles), so the shots meet ramps, bridges, water towers, trees and
  signs - the port tried classes 2, 7, 10 only. Rebuilt as `col_shot_part` (col.c), used by combat.c's
  `projectile_hits` and `combat_sweep`.
- **0x46a1d0** writes, besides its answer, the time of the nearest approach (clipped to 0 .. the frame) to its
  seventh argument and the offset there to its eighth (0x46a31b - 0x46a3cb).
- **0x46b280** (callers 0x4289f0, 0x430900, 0x432ed0, 0x4346b0: after a part's state changed): 0x424060 (the
  object's collision record), 0x46b540, **0x4775c0** (frees the record's surface list at +0x18), 0x46b5a0 (boxes),
  0x46b480 (kinds and world meshes: 0x46b830 -> 0x478e70), **0x4774e0** (the surface list again from the new meshes),
  0x42eb90 / 0x42e9f0 (the record's centre +4 and radius +0x10). The object stays on the ground list 0x5773bc (only
  0x477200 at creation and 0x477240 at removal touch that list). Rebuilt as `ground_rebuild` (ground.c), called at
  the end of `wreck_part_rebuild`. T16: the water tower awatert1 (class 11; aw1_bas1 class 11 / aw1_tnk1, 50 hit
  points each) destroyed becomes aw1abas1 / aw1atnk1, a pile about 4 wide and 1.5 above the ground in front of the
  fort's south wall (wall part hf1_wal1: a box over the whole fort, top at 13.4); the script's success (machine 0:
  isWithinSqNav(jump1, user, 20) and isAirborne) needs the car in the air over the wall.

## The script's entity table; the scenarios (the "scen" work) - `stab.c`

- **The add path** of 0x40b190 (nearestBlg), 0x409590 (nearestEnemy) and 0x40a770 / 0x40a870 / 0x40a670 (whoShot /
  whoAttacked / whoRammed): the table (0x60-byte rows, the entity at +0x58) is searched from row 0 for the entity;
  found, the variable gets the row. Not found: sprintf(row name, "%d" (0x4a898c), count), the entity into the row's
  +0x58, 0x41f440(entity, 0x4a8908) (counts the entity's +0xc up and goes on through +0x64 with the static flag 0x4d3a40
  set - not followed further), the variable = count, count + 1. In 0x40b190 the store at 0x40b2a5 reads
  `[esp + 0x54]` before `add esp, 8`, so it is the variable's argument (+0x4c on entry), not the count's - the
  variable is written on both paths; 0x409590 (0x40974b) and 0x40a770 (0x40a840) do the same. 0x40d0d0's case 24
  passes (entity refreshed by 0x41f890, variable, table, &count). 0x409590 with no enemy: row count's entity = 0 and the
  variable = count, the count unchanged. 0x40a770 with +0xa6e8 = 0: the error print 0x4a8a64, then the same search
  and add (a row for no entity).
- **isKeypress (0x480720):** sets 0x4df014; with 0x4db008 & 0x3e it clears 0x4df010 and answers 0; else a key waiting
  in 0x4defc8 is translated by 0x4806a0 (the byte table 0x4e6fe8) - 0x20 sets 0x4df010, 0x2c calls 0x44fc00 - then
  0x4812b0 and the key is taken; the answer is 0x4df010, which stays set (0x480250, 0x480870 and 0x402c90 also write
  it). Rebuilt (fixes): see "The fixes work".
- **Gun height against the car boxes:** 0x4766b0 (a shot against a car) is 0x476df0 with 0x47a810's box and no
  padding; 0x47a810 takes, from 0x494720's record of COLP (4 x 4 x 4, each group reversed), lo = (x[0], y[1], z[0]),
  hi = (x[3], y[3], z[3]) - dyn.c's box. 0x459e40's spread pitches only when b - spread > 0, which never happens (b is
  drawn in -spread .. spread), so a gun shoots along its mount: the roof hardpoints (HLOC type 1 at y 1.32 - 1.45, +
  GPOF) are above most cars' box tops (1.30 - 1.48).
- **Shots and the structure classes:** 0x46a9b0 walks the collision lists (0x46b1e0 / 0x46b230) with no class test;
  0x46b480 gives a collision kind to the vehicles and to structures of classes 2, 3, 4, 7, 8, 10, 11 and 12 (as col.c
  reads it); 0x476610 then tests a structure's parts
  by kind (0x4768c0: 0x1000 passed over, 0x2000 the box, 0x3000 the faces 0x479070, 0x4000 / 0x5000 the sphere). The
  port's `projectile_hits`, `combat_sweep` and `combat_blocked` stop at classes 2, 7 and 10 (not changed).
- **What the scenarios' scripts ask** (read with `i76tool <dir> fsm s0n`): S01 objective 1 = all ten trailers dead,
  objective 2 = five of enemy1 - 4, enemy6 and the runner; the runner (path `flee` at 60) fails the mission if the
  player is not within 400 when he arrives. S02: first within 42 of `finishline` wins the race; then six kills with
  Taurus and the MondoBurger alive (Taurus is teleported to `tauryport` when not within 100). S03: within 400 of
  `middle` (objective 1); five kills (enemy1 - 5) before 18 of the 20 oil wells fall. S04: five of the rammer,
  enemy1 - 4 and enemy7 dead before the post office falls (killing the normals only brings radio warnings). S05:
  the bus at the end of `school3` with the player within 40 and five kills (enemy3 - 6, Plato); the bridge blows when
  the player or the bus comes within 60 of it while enemy3 guards it, unless the player has been within 40 of
  `nobridge` (the jump at 3080 -> 3205, 49920). S06: within 100 of `finishline` alive. S07: the munitions truck dead
  before it reaches `stayon`'s end, and the five escorts.


## The hand guns, the specials and the radar camera (the "handgun" work) - `handgun.c`, `special.c`, `radarcam.c`

**The hand guns** (`handgun.h` has the whole reading).

| Address | What it does | In the port |
|---|---|---|
| 0x433810 | the class function of the class 0x20 / 0x21 parts (every car whose VDF has them: all 31 player VDFs): +0x400 / +0x404, then 0x433e40(1 / 2, part, car) for each - before the camera-car test that makes the arm's texture record | `combat.c` vehicle_setup -> `handgun_make` (the player's car only) |
| 0x433e40 (k, part, car) | k 1: mount 6, a 3, R_y(1.53589), (0.41, 1.14, 0.05), place class 0x2b; k 2: mount 5, a 4, R_y(-1.93732), (-0.81, 1.16, -0.12), class 0x2c. 0x42e970(car, class) finds the place part (group 0's `null` records of class 0x2b / 0x2c: Piranha (0.517, 1.263, -0.014) facing +x, (-0.851, 1.284, 0.048) facing -x), 0x42e2d0(part, 1) hides it; none: a "handgn" entity (0x41f320) under the car with R_y then R_x(0.0872665) (0x451820 / 0x451880 / 0x4527c0). Its stack record: +0 car, +8 the part's matrix (or 0x4db298), +0x48 a, +0x4c 6, +0x50 mount -> 0x454c20. Class 0x32 on the root, a class-0x29 child (the muzzle, the identity, 0x425700). The type record (0x454e20, offsets -> T): name ".45 Handgun", +0x50 family 1 (T+0x54), +0x54 k (T+0x50), +0x58 damage 1, +0x5c 45, +0x60 life 2.5, +0x64 reload 0, +0x68 rate 3, +0x6c 0xfffffff (T+0x74), +0x70 burst 1, +0x74 speed 120 (T+0x6c), +0x78 kind 18, +0x7c 0.2 (T+0x7c), +0x80 0, +0x88 "h45ch.wav" (W+0x2c), +0x98 mount, +0x9c muzzle, +0xa0 root, +0xa4 car, +0xa8 0xfffffff (W+0x18 = the lesser of +0x6c and +0xa8, 0x457160). The projectile record at +0xb0 (0x458c50): kind 0x12, a class-0x33 "handgn" entity, speed 120, 0, types 4; 0x493210(xbulg1.xdf) -> +0x20 with "wmgr2.wav" +0x28 (the ground), xbulc1.xdf -> +0x38, "wmgr1.wav" +0x40 (a car), xbulb1.xdf -> +0x50, "hssr1.wav" +0x58 (a building), xbulb1.xdf -> +0x50 again (the rest's +0x68 never written), "hssr2.wav" +0x70 | `handgun_make` |
| 0x433c50, 0x433cb0, 0x433c10 | put away (no record: 1; state 1: 0; row 0 frame 0 target 0: 1), held out (state not 1, row 0, frame and target 5), the record's state (no record or no +4: 0) | `hands.c` hands_away / hands_out / hands_state |
| 0x4577c0 (0x4578e9 ..) | unless both hands are put away: hand 2 (group 5's weapon, set +0x260) then hand 1 (group 6, +0x2b8): held out and state 0 -> trigger (W+0x44) = weapon_fire (0x4defdb) while W+0x18 > 0, else 0; groups 0 - 4 untouched | `wgroup.c` (hand_path), `handgun_triggers` |
| 0x458710 | family 1 (T+0x54): 0x433b70(W+0x10's car, T+0x50), then the sound (0x468580 at W+4) | `combat.c` fire -> `handgun_shot` |
| 0x433b70 (car, k) | the record in state 0 only: state 1, +0x10 1, row 1, frame -1, target 2, step time = 0x450f40() - 0.1; shown row 1 frame 0 (0x47c200(.., 1, 1, 0), (.., 0, 0, 1)). 0x433d10 then plays row 1 frames 1, 2 and goes back to row 0 frame 5, state 0 | `hands.c` hands_shot |

No muzzle-flash .XDF is made for the hand guns (the arm's row 1 is the flash), and `mmflash.geo` is not on the disc
nor named in I76.EXE.

**The specials** (`special.h` has the whole reading): 0x485670 / 0x485620 (VCF SPEC, three slots, 0xa70 table),
0x42d410 (the "addon" entity, class 0x18), 0x42d850 (record: 0, 0, 10, 10, 0), 0x42d8f0 (class; uses 3 / 5 / 1),
0x42d920 (class), 0x42d940 (uses > 0 or running), 0x42d970 (uses - 1), 0x42d980 (running flipped while uses > 0,
the time kept; else off), 0x42d460 (the first of a class that 0x42d940 allows), 0x42d8a0 (damage: counted amounts off
+8; past it everything 0, returns 1), 0x4821e0 (the keys, jump table 0x4822a8: 1 0x482269, 2 0x482280, 4 0x482287,
others 0x482291), 0x421f30 (jammer: uses and hit points >= 1, 0x467770("clockon.wav", 0) -> 0x467480, "cjamm.wav",
started, uses - 1, vehicle +0x454 |= 0x40000), 0x475d50 (nitro: 0x42d3b0(vehicle, 0x800, 15.0), "bnitro.wav",
uses - 1), 0x42d3b0 (+0x450 = t, +0x454 |= flags | 0x80000000), +0xf4 (read by 0x473600 at 0x4737cf and 0x474750 at
0x474792: a negative throttle doubled), +0x454 & 0x800 (read by 0x474bf0 at 0x474e24: the drive force x 5), 0x421e30
(the jammer's test: running, entity not 0x200, hit points >= 1, now <= start + 8 (fcompp); else bit 0x40000 cleared
and 0x42d980; no add-on: 0x461900's answer). The cars that carry specials (SPEC): the shell's T.R.I.P. cars
vppt01 - 17 (Structo Bmpr from 01, NitrousOxide from 05, X-Aust Brake 10 - 12, Mud Flaps 13, Radar Jammer 14, Blower
15 - 17), vppa01, and many computer cars (t01fc01 ... t17mx01, vhelif three jammers) - which never press them.

**The radar camera** (`radarcam.h` has the whole reading): 0x4210b0 (the picture), 0x41fbc0 (zradmask.map into
0x50a4a8, 0x4d3aa4; "Radar Mask not found, Radar Camara will be disabled"), 0x41fcf0 (the ramp 0x50a4d8, the greys
0x50a658 / 0x50a5d8, the luminance map 0x50a3a0), 0x43c8a0 (view: field of view clamped 0.785398 .. 2.35619, far
100 .. 1000, then 0x43ca60), 0x43ca60 (zoom clamped 0.5 .. 8).

## Bookmarks, OPTIONS, I76PLYR.DEF, the melee set-up and score (I76SHELL.DLL / I76.EXE; the "shell3" work)

`shell.c` (the screens), `bookmark.c` (the files), `melee.c` (the score). Corrections to the rows above: a
savegame.dir entry's file name is at +0x24 ("save%3.3d"; +0x28 is where its digits start, which 0x1001b05e reads with
"%d"), not +0x28; 0xc025 (0x1003bb50) is the melee's STANDINGS, not a set-up; 0x4072e0 is now rebuilt.

| Address | What it does | In the port |
|---|---|---|
| 0x10039e20 / 0x10039f30 | I76PLYR.DEF, 0x58 bytes "rb" / "wb" in the working folder: +0 the 64-byte record (0x101098a0; read into the caller's buffer when one is given), +0x40 14 bytes to 0x10068fc8 (first set from the EXE table's +0x48 = 0x44e260), +0x4e 6 bytes to 0x10068fd8, +0x54 u32 to 0x10068fe0. Written by NEW TRIP / TRAINING, the mission list, after a won mission (mode 1), NEXT MISSION, a loaded bookmark, Play Options' Done | `bm_plyr_read` / `bm_plyr_write`, `plyr_write` |
| I76.EXE 0x44d660 / 0x44d7b0 | the EXE's side of the same file (0x5e1490: the block 0x58d820 as the record, 0x5e14d0 the detail bytes, 0x5e14de - e3 the sound bytes, 0x5e14e4 the flags; read before each shell call, written after a mission 0x402562). Detail byte meanings from the in-game options table 0x4d9e44 ..: +0 screen resolution (0x10067aa8: 1600x1200 .. 320x200, 5 = 640x480), +1 clouds, +2 terrain detail, +6 shadow detail, +7 terrain resolution, +8 the 3D dashboard (0x5e14d8, flipped by 0x404380), +9 object detail, +0xa visibility range, +0xb terrain textures, +0xc monitor brightness, +0xd rear mirror; sound: music, effects, voice levels, channels. Flags (0x10061910's boxes, 0x4d9b08 ..): 1 arcade physics (0x472293: the player's car's 0x10000), 2 no salvage management, 4 unlimited ammo, 8 armour, 0x10 chassis reinforcement, 0x20 wiper fluid; any of 0x1c set: 0x4e8a78 = 1 | `bookmark.h`; dashboard and arcade physics applied by the tools |
| 0x1002c2c0 / 0x1002c220 | savegame.dir: u32 count, 60-byte entries (+0 mission, +4 name[32], +0x24 "save%3.3d", +0x34 outcome, +0x38 flags & 2); reading keeps an entry only when "%s.cmp" of +0x24 opens; writing writes the list and then "save%3.3d.cmp" of the number given (0x1002bc70) | `bm_dir_read` / `bm_dir_write` |
| 0x1001ad30 (state 1) | SAVE BOOKMARK: the screen kept (0x1003d0e0), DATABASE 11, the hot list 0x100613c0 {id, x0, x1, y0, y1}: 0 the name (183..454, 127..150), 1 / 2 the arrows (201..221, 158..176 / 413..430), 3 the list (185..452, 179..408), 4 "Save" / 5 "Cancel" at (0x148, 0x1a4) and 0x19 past "Save"'s end (y 417..434); 10 lines (0x1008b578) from y 0xb8, 0x1008b530 = font 69's height + 8 apart; then 0x1001aea0 | `save_bm_open` |
| 0x1001aea0 | the name typed: the place (0xb9, 0x80, 0x104, 0x14) cleared, "Scene %d. " (mission + 1 if the outcome was 1) at (0xba, 0x84) in font 70; the new entry 0x1008b580 (+0 = the mission, name empty); 0x10038d60 at (0x113, 0x84) (at most 0x20 characters, narrower than 0xbe) until it answers: -1 a press - 1 / 2 scroll, 3 a listed bookmark picked (0x1008b5bc = 1, its mission = this one, its number kept), else the typing ends; then the entry's +0x34 / +0x38, a new one numbered past the highest and listed; on 1 (Enter): picked, or a listed entry with the same mission and name -> the new entry out of the list and "Overwrite an existing bookmark?" (0x1000fe00 / 0x1001b360 at (x + 0x6e, y + 0x32)) - yes: written with that number, no: the screen anew and typing again; else written (0x10007d40, 0x1002c220) and 0x1008b5c0 = 1 | `bm_edit_start`, `bm_edit_end`, `bm_save`, `bm_overwrite`, `shell_char` |
| 0x10038d60 | the text field: 0x20 - 0x7f but '~' with a glyph (0x1003c0e0), '_' as the cursor; Backspace; Enter -> 1, Esc -> 0, a press -> -1 (its point kept in 0x10092b10 / 14) | `shell_char`, SHELL_KEY_BACK |
| 0x1001b390 | SAVE BOOKMARK's frame: 0 types again, 1 / 2 scroll (0x1001b770 draws the lines: (0xb8, y, 0x10c, line - 8) cleared, "Scene %d. " at 0xba, the name at 0x113), 3 nothing, 4 Save as above, 5 Cancel; Esc (0x10038640 == 3) -> state 0; leaving: with 0x1005c7b8 the screen back and redrawn (0x10063790), else Cancel -> state 0 (OPTIONS) | `save_bm_frame`, `bm_close` |
| 0x100029c0 / 0x100031c0 / 0x10003070 (state 11) | LOAD BOOKMARK: DATABASE 12, the hot list 0x1005c7d0 (0 / 1 the arrows, 2 the list, 3 "Load", 4 "Cancel"), savegame.dir; "(No Games available)" at (0xe4, 0xfc) | `load_bm_open`, `bm_list_draw` |
| 0x10002a40 | its frame: the arrows (held, 100 ms a line), a line picked (0x1005c7bc) and shown at (0xba / 0x113, 0x84), Load -> the entry to 0x1006aea8, 0xc01d; Cancel / Esc as SAVE BOOKMARK's | `load_bm_frame` |
| 0x10002d80 (0xc01d) | a bookmark loaded: 0x1008e9fc = -1, block +0x38 = 0, "%s.cmp" (0x1002bf00), the record's mission and 0x4a80dc = +0, the outcome = +0x34, mode 2, 0x1008e9f4 = 1, I76PLYR.DEF; mission 16 won -> 0xc00d; +0x38 & 2 -> the catalogue, vehscn.vcf / .vsf, flags | 2, I76PLYR.DEF, 0xc015; mission 12 -> flags & ~2, 0xc015; else flags & ~2, 0xc017 | `bm_load` |
| 0x1000cc40 (state 0) | OPTIONS: DATABASE 6; the item table by where it opens (0x1008e9e8 0xc00e: 0x1005f1a0; mode 2: 0x1005ef90 with Save Bookmark and "Exit\tTrip"; else 0x1005f358). Items (0x10008430: 0x2c-byte records {x, y, w, h, ?, colour map, ?, make, action, label, id}, w / h -1 = the text's own; 0x10008730 labels in font 70, 0x100086a0 buttons in font 71, the colour map 0x1006c1c8 [i] = i, [1] = 0xc8; 0x100085d0 hits x <= px < x + w) at x 202: Play Options 1 (y 119), Graphic Detail 2 (142), Audio Control 3 (165), Control Configuration 4 (211), Modem Setup 11 (234), Load Bookmark 5 (280), Save Bookmark 6 (303), Credits 10 (349), Exit Interstate '76 7 (395), Exit Trip 9 (418), Done 8 (402, 438) | `options_open`, `dlg_*` |
| 0x1000cde0 | its frame: 0x1000cb30 keeps the id; 1 -> state 4, 2 -> 5 (0x1003e7c0), 3 -> 6 (0x10039a90), 4 -> 7 (0x100093a0), 5 -> 11, 6 -> 1, 7 -> 2, 8 Done, 9 Exit Trip (0x10005f30, 0x1001d210, 0x10034df0, 0x10012d90, state 10 -> 0xc00e), 10 -> 9 (0x10032790), 11 -> 3 (0x100379a0); Esc as Done | `options_frame` (2 - 4, 10, 11 print a line) |
| 0x10021860 / 0x10021900 (state 4) | Play Options: DATABASE 10, 0x1008e280 = the flags; 0x10061910: labels at (222, y) and boxes (205, y + 1, 200 x 12; "x" / "" in font 71 by the bit, 0x100217d0; 0x10021850 flips it) for 1, 2, 4, 8, 0x10, 0x20 at y 139 .. 369; Done (350, 438): any of 0x1c -> "You have chosen an option / which will not allow you / to advance in the trip. / Do you wish to continue?" (0x10021a80) - no: state 4 again; I76PLYR.DEF; Cancel (402, 438): the flags back; both -> state 0 | `play_options_open`, `play_options_frame` |
| 0x100334b0 / 0x10033550 (state 2) | "Are you gonna / leave me, Sweetheart ?" on DATABASE 8 (0x10066a80); Yes -> state 8 (quit), No / Esc -> state 0 | `exit_ask_open`, `exit_ask_frame` |
| 0x10013040 (0xc021 / 0xc024) | the melee set-up: 0x10015520 (the cars), 0x10063790 = 0x100167c0; 0x1006b0f0 = font 69's height + 2. State 0: DATABASE 0x18, map index reset past 0x100603c4 (15 + addon levels), 0x100160f0 (once: the 53 names 0x10060510, slot 0 the player, slot 1 a name rand() % (left - 1) and a car rand() % cars, variant 1), the left column cleared (0xb, 0x27, 0xce, 0x1a4), "%2.2d" of slots - 1 at (0xad, 0x120), the driver 0x1008a500 at (0xc, 0x2d), the chosen slot's name at (0x120, 0x3a), slots 1 .. at (0x14, 0x152 + line), 0x10016550(0): (0xb, 0x5c, 0xce, 0xb6) cleared, the map at (0x22, 0x6d), 6 names from the scroll place at (0x22, 0x95 + line). State 1: block +0x20 = 4, DATABASE 0x19, the 7 scenarios 0x100608b8 at (0x28, 0x95 + line), the chosen at (0x28, 0x6d) | `melee_setup`, `ms_*` |
| 0x10012d90 | the set-up's start (from the main menu and CANCEL): user.mel (0x1002c470, 80 bytes) else "Unnamed", map 0, variant 1, block +0x38 = 0; the hot list 0x100603ac = 0x10060a18 .. 0x10060b44 ({id, x0, x1, y0, y1}: 0 the scenario list (31..216, 150..270), 1 / 2 its arrows (9..27, 128..144 / 250..268), 3 the car arrow (610..621, 400..415), 4 the variant arrow (437..449, 419..434), 5 CONFIGURE CHASSIS (456..616, 422..435), 6 ENTER AREA (229..369, 453..471), 7 the driver (12..165, 44..58), 8 - (150..166, 288..303), 9 + (198..213), 10 the A.I. cars (9..215, 335..454), 11 - 13 the map list and arrows (as 0 - 2), 14 RENAME (173..213, 46..57), 15 CANCEL (489..630, 453..471)); state 1 drops 8 - 11, state 0 drops 0 - 2; addon\*.lvl adds maps | ids used: `melee_setup_frame` |
| 0x100136c7 (frame) | 0 / 11: (y - 0x97) / line + scroll, another one within 6 lines and the count -> chosen, its box (0x13, 0x6a, 0xc2 / 0xbe, 0x16 / 0x14) redrawn; 1 / 12 scroll up (not below 0); 2 / 13 down (back when past the count or fewer than 6); 8: slots > 1 -> the last one's name back to the list, the chosen slot moved down if it was that one (0x100167c0); 9: slots < 8 -> a new slot as 0x100160f0's; 6 ENTER AREA (0x10013ce0 / 0x10013f0b); 15 CANCEL: 0x10015a90, 0x10034df0, 0x10012d90, 0xc00e | as read; 3 - 5, 7, 10, 14 print a line |
| 0x100167c0 | the set-up redrawn: (0x1c7, 0x37, 0xa6, 0x6c), (0xe6, 0xa9, 0x18c, 0x10e), (0xb, 0x2c, 0xa0, 0xe) cleared; the driver at (0xc, 0x2d); MAKE / MODEL (the car record's +0) at (0x14a, 0x18f), VARIANT (+0x14) at (0x124, 0x1a5); the weapons (not "null") at (0x1d6, 0x3a + line); three part lists (0x1006c7b4, bc, b8) from (0x1d6, 0xb1) and up to 4 specials | `ms_car_panel` (the port's names: VDFC, VCFC, GDFC, COMPNENT.CDF) |
| 0x1003bb50 / 0x1003be80 / 0x1003bcb0 (0xc025) | STANDINGS: DATABASE 0x1c; NSCR.DAT (u32 count, u32 teams; teams 0: count 0x54-byte records as they are, else team sums - not read further); per row the name at (0x20, y), +0x20 at (0xbf, y), +0x48 / +0x4c / +0x50 (itoa 0x10046a90) at 0x1b4 / 0x1f4 / 0x229, y = 0x46 + 0x18 row; DONE {249..389, 455..472} posts 0xc026 (wParam 0xc025) -> 0x10013040 | `standings_open`, `standings_frame`, `bm_nscr_read` |
| I76.EXE 0x463670 | after a melee (0x401290 at 0x402589 with 0x407370): NSCR.DAT removed and written - single player: count 1, teams 0, one record: +0 the driver (0x403130 = 0x4ed870, block +0xe), +0x20 the model (0x403160 = 0x4ed810, block +0x2e: the car record's +0 name), +0x44 0, +0x48 (player vehicle +0x454 & 0x8020) != 0, +0x4c the kills word, +0x50 the score (0x407340); network: every player's | `shell_melee_result`, `bm_nscr_write` |
| I76.EXE 0x4072e0 | kills 0x4ed940 + 1; with a player entity score 0x4ed93c + ftol(player vehicle +0xa8 (1 / mass, 0x4716f0) x victim +0xa4 (mass) x 1000); then 0x463350 | `melee_kill` (hooked in wreck.c after car_died) |
| I76.EXE 0x463350, 0x4632c0, 0x4635d0 | the score window 0x5e29e8 (0x44fd00: at (50, 150), 540 x 180, tab stops 250 / 330 / 410 (0x4dc618), "courier"); single player: one row (0x5759a0: the name, score, kills, 0) sorted (0x497960, 0x463ba0), "%s:\t%d\t%d\t%d" (0x4dc62c) added with 0x44ff70; shown / hidden by SCORE_TOGGLE (0x27, 0x4809b0 -> 0x4635d0) in a melee or network game | `melee_score_text` (the line); the window is not drawn: `i76` prints the line |

## t0913: hpLesser's argument, the flame stream per frame, the drivers' clear line

- **0x40af00 (hpLesser)** is reached from 0x40d0d0 at 0x40d812 .. 0x40d859: the entity refreshed through 0x41f890
  from the first argument slot (+0x1000), then `push [esi + 0x1008]; push [esi + 0x1004]; push entity`. 0x40af00
  takes the health (0x40aae0 of its first argument) and `fild dword [eax]` of its *third* (`[esp + 0x14]` after its
  own `sub esp, 4` and `push`: `[esp + 0xc]` on entry); `fcompp` / `test ah, 0x41` / `sete`: 1 when value > health.
  Every retail call is hpLesser(entity, 0 or 1, value) - the second slot is not read. Rebuilt in `combat.c`.
- **0x42bf90** read again (DECOMP "Wrecks" has it): args (record, region, D, may_kill, health); the class-9 add-on
  check; the hand gun under 33 to slot 6; the region's random slot; a component with hit points -> 0x425df0 (wheels:
  0x42fd90's share -> 0x42c4b0 level, 0x47c200 skins); one at 0 and may_kill: sum of the counted amounts x (0.1 when
  0x461900 is 0 and the record is 0x423fc0's, else 2.5) > (rand() % 100) x 0x42d0a0 sets 0x20 (0x4020 for slot 6);
  else the component soaks its maximum >> 2 (the class's field through the table at 0x42c454). As `wreck.c` has it.
- **The flame stream per frame.** 0x401290's loop: 0x450fa0 (the frame time) ... 0x4597a0, 0x455d90 (0x40236b, the
  weapons: 0x458340 -> 0x458710 -> 0x458f40 -> 0x46d090 a point per shot, kinds 9 - 11 one call per shot), then
  0x407550 at 0x4023c6 unless [0x4db008] & 0xc, whose first call is 0x46d300 (0x40757c) and which calls 0x46d3d0
  later (0x40767c). One logic step, one 0x46d300, one 0x46d3d0 a drawn frame: the stream's length is per frame, as
  `proj.c` has it. 0x46d3d0's segment is the gun's forward axis (the matrix's third row, +0x18 of 0x42e6d0's copy at
  +0x160 .. +0x168) with the fall term: a point a unit, so 19 points at most reach about 19 units.
- **0x458710's ammunition** (0x4587e2 .. 0x458812): `[W + 0x18] -= n`, kept at 0 or more, unless [0x4db474] == 1 and
  the weapon's car is 0x423fc0's in single player (an unlimited-ammunition option, not rebuilt).
- **0x413570 (the drivers' clear line)**: after the ground (0x45cfd0), the collision lists 0x46b1e0 / 0x46b230 - the
  shots' lists - skipping 0x42e570's classes (1, 8, 9) and the target: the object's sphere (0x471b30, radius + 3 at
  0x41370a) against the segment (0x46a1d0), then 0x476610 with growth 3.0 (`push 0x40400000`, 0x413768) and faces 0
  (0x413762); any hit refuses. Rebuilt in aiclear2 (`ai_combat.c` `line_clear`, below).

## The car's equipment: passive specials, add-on and weapon damage (the "specials2" work) - `special.c`, `wreck.c`, `combat.c`, `hud.c`

Every car keeps its add-ons now (`special.c`, one set per entity). The component slots of the vehicle record
(+0x3a8 + 4 x slot) hold, besides wheels / driver / engine / suspension / brakes (0 - 9), the .VCF's weapons (10 - 16)
and the add-ons (17 - 19). A slot's hit points and maximum come from its class (tables 0x42c434 / 0x42c474 in
0x42bf90 and 0x42d1c4 / 0x42d204 in 0x42d0a0, by class - 20): 20, 21, 23 record +0 / +4; 22, 30 +4 / +8; 24 (add-on)
+8 / +0xc; 50 (weapon) 0x456890 / 0x4568d0 (the weapon table's W+0xc and the type's T+0x5c, found by W+8 = the slot's
entity). Damage functions (class table 0x4d3c20, +0x28): 24 -> 0x42d8a0, 50 -> 0x456110 (class 50 has no record
of its own: +4 / +8 empty).

| Address | What it does | In the port |
|---|---|---|
| 0x4863d0 (at 0x486915 .. 0x48696e) | after a WEPN weapon is made: its root entity (context +0xa0 = W+8) into the first empty slot 10 .. 16 | `combat_weapon_comp` (weapon j = slot 10 + j: the .VCF's weapons in order; hand guns are never slots) |
| 0x4863d0 (0x4864ba .. 0x48657d) -> 0x454c20 | the group record from the hardpoint (0x487020's 0xfc record): +0 mount (+0xb0), +8 a (+0xb4), +0xc b (+0xb8, or 3 when GDFC +0x14 >= 10), +0x10 a matrix of the rows +0xbc .. +0xdc and the position +0xe0 .. +0xe8 as doubles | `combat_weapon_comp`'s a, b, x |
| 0x455140 (weapon entity, out) | the weapon's group (W+0x10 set, W+0x14 index): out +0 mount (group +0), +4 group +4, +8 .. +0x47 the matrix, +0x48 a, +0x4c b, +0x50 group +0; 3 when the entity is not a weapon, else 1 | used by `wreck.c` car_setup |
| 0x4294e0 (0x429770 .. 0x4298a6) | slots 10 - 15 (not 16): a weapon goes into the regions of a mask - b 3: 0x7f; b 1: 0x67 if x < 0, 0x79 if x > 0, else 0x7f; otherwise by a (table 0x429c38): 1 -> 3 / 9 / 1, 2 -> 0x20 when b is 4, else 0x24 / 0x30 / 0x20, 3 -> 0x10, 4 -> 4, else none (x < 0 / x > 0 / 0) | `wreck.c` car_setup |
| 0x4294e0 (0x4298ac .. 0x429907) | slots 17 and 18 (not 19): a filled one into the one region rand() % 7 | `wreck.c` car_setup (wreck.c's rand stream) |
| 0x4294e0 (0x429a83 .. 0x429bf1) | the player's car (0x42e620, single player): for slots 0 - 0x17, classes 20 - 30 (table 0x429c64): both hit point words x 4.0, ftol - an add-on's +8 / +0xc too; weapons (class 50) are left alone | `special_car_made` (add-ons), `wreck.c` (its own) |
| 0x42bf90 (start) | the first of +0x3ec, +0x3f0, +0x3f4 of class 9 (0x42d920) that 0x42d940 allows: rand() % 100 < 10 clears the blow's types (word +4) and returns 0 | `comp_hit`, `special_cup_holders` |
| 0x42bf90 (0x42c052 .. 0x42c107, 0x42c1cc .. 0x42c22e) | a slot's hit points / maximum by class as above (0x456890 / 0x4568d0 for weapons); the pick redrawn while the slot is empty or 6 | `slot_get` |
| 0x42d0a0 (vehicle) | the share: the sum of hit points over the sum of maxima, slots 0 - 0x13 (fild / fild / fdivp) | `comp_share` |
| 0x42d8a0 (add-on, blow) | for each counted amount: amount > +8 (signed): +8, +4 (uses), +0x10 (running) = 0 and return 1; else +8 -= amount. The blow's amounts are never changed | `special_damage` |
| 0x456110 (weapon entity, blow) | the weapon (W+8 = it); for each counted amount: amount > W+0xc (unsigned): amount -= W+0xc, W+0xc = 0, result 1 (the loop goes on); else W+0xc -= amount, amount = 0 | `combat_weapon_damage` |
| 0x456830 (weapon index) | (float) W+0xc / T+0x5c (u64 fild each); 0 for no weapon | `weapon_share`, `wgroup.c` usable |
| 0x455560 | single player: the turret's step factor W+0xc / T+0x5c (fild, fild, fdivp, fstp float); multiplayer 1 | `turret_wear` |
| 0x42bac0 (vehicle, side, blow, ...) | the chassis multiplier: sides 0 and 3, 2.0 (0x4a59ac) with a usable class 5 (Structo Bmpr) else 1.0; any side + 0.1 (0x4a59cc) with a usable class 7 (Mud Flaps); the armour multiplier 1.1 (0x3f8ccccd) with a usable class 6 (Curb Feelers). A value holds ftol(value x m); a blow it can hold takes ftol(amount / m) off it | `special_armour`, `combat.c` vehicle_armour |
| 0x471df0 (at 0x472242) | for each of the three add-on slots: class 3 (Blower) -> vehicle +0x128 = 1.25 (the engine's force factor: 0x474bf0 at 0x474e16, the drivers' 0x409cc0); class 8 (Heated Seats) -> 0x456640(car) | `special_car_made` (dyn.c power_scale) |
| 0x456640 (car) | for groups 0 .. set +0x50 - 1 with a weapon: 0x4551d0's +0x44 (W+0x18) x 1.1 (0x4a61f8), ftol, written back with the hit points (+0x40 = W+0xc) as 0x4552a0 does (W+0x18 only if not -1) | `combat_more_ammo` |
| 0x4551d0 (weapon index, out) | out: the gun's world matrix (0x42e6d0 of W+4), +0x40 W+0xc, +0x44 W+0x18, +0x48 on target (W+0x1c = 0, W+0x3c = W+0x40 = 1), +0x4c W+0x44, +0x50 the group's mount | (read for 0x456640) |
| 0x40f410, 0x413b10, 0x458340 | the computer drivers' trigger and the weapons' frame: no test of W+0xc - a broken weapon of a computer car still fires | (`combat.c`, as before) |
| 0x455d90 (0x455ebe .. 0x455fd9) | multiplayer only (0x461900): a damaged weapon jams - p = 1 - share - 0.3 (at most 0.5); when p > 0 and p x 32767 > rand(), the trigger (W+0x44) is cleared and ftol(dt x T+0x68) rounds go | not rebuilt (single player) |
| 0x42dc00 -> 0x42dfc0 (car) | (from 0x4294e0, 0x4313f0, 0x44b9c0, 0x4809b0) zbks_.map (mode >= 6; else zbks_320.map and the names without "3"): for rows 0 - 2 (slots 17 - 19): housing (rand() / 32767 x 5, 0x4d5a68) at sp_bracket_<k>; with an add-on (class != 0): 0x4d5c18[k] = -1, the diode (ftol(+8 / +0xc x 100) against 0x4d5978: off 100, green 67 - 99, yellow 34 - 66, red 1 - 33, drk 0) at sp_diode_<k>; 0x4d5c08[k] = -1; the label (class 0 - 9: 0x4d58d8 "_on" names while uses > 0 and running, else 0x4d5838 "_off": sp_empty, radar, nitrous, blower, xaust, structo, curb, mud, heated, cuphldr) at sp_dymo_<k>; the uses' four digits into 0x4d5c28 / 38 / 48 / 58 and 0x42dcd0(record, k, 1) | `hud.c` build -> `special_row` |
| 0x42d9d0 (car) | each frame (0x426b60): the labels again when 0x4d5c08[k] differs (always: it stays -1), the diodes when their row differs from 0x4d5c18[k], 0x42dcd0(record, k, 0) | `hud_tick` -> `special_row` |
| 0x42dcd0 (record, k, draw) | the four counter wheels of +4 (ones, tens, hundreds, thousands): draw - as they are; else a wheel that differs from its digit steps back one (9 after 0) and is drawn: 0x481800(sp_num_<..>_<k>, 3top, 3bottom, digit x 0.1) | `special_wheels` |
| 0x456c10 (set, group, weapon, draw) | the weapon's diode: ftol(W+0xc / T+0x5c x 100) against 0x4db480's rows; drawn at diode_<g> when the row differs from set +0x3c[g], or always with draw | `weapon_diode` (each frame from `hud_tick`, as 0x455d90's loop at 0x456046) |


## Speed (the "perf" work)

Nothing new was read from I76.EXE: the work makes the port's own drawing faster without changing a pixel (CHANGELOG,
"perf"). What it relies on, for those who change the rasteriser or scene.c next: a world object's record is filed
(key, bucket, face-tree tag) even when it is wholly off the picture, only its faces are not worked out
(scene.c object_outside); swr.c's batch replays the drawing calls in order per block of rows, so anything that writes
the picture during scene_draw must go through swr.c (swr_band, swr_clear_layer are there for that), not straight
into swr_target.

## The robustness pass (the "sweep" work)

No new function was rebuilt. Read to decide what the port does with a car that cannot be made:

| Address | What it does | Port |
|---|---|---|
| 0x462b90 | the melee's car maker: 0x41f320 makes the entity (none: returns 0 - "cannot create entity - The world is full!", 0x4dc55c, at 0x462cd2 after 0x423d30 fails); the definition from 0x5738b0 / 0x574988 + 64 x index by its kind argument; 0x485030 loads the car (0 -> "Interstate '76 cannot load vehicle %s" (0x4dc598) through 0x402c80 at 0x462c82 and returns 0) | melee.c `add_car` logs the line; game.c refuses the mission when it is the player's car (the port's own, ASSUMPTIONS.md) |
| 0x402c80 | a bare `ret` in the retail build (the debug print, 1 byte) - so neither line above is shown, and 0x401290 goes on after 0x462b90 for the player's melee car (0x401c42 -> 0x401c4a, its result not tested) | melee.c's comment said "fatal there": corrected |

## Roads and links for the route search (the "routes" work; rebuilt in `src/route.c`)

**Road pieces (0x492d20, at RSEG load).** An RSEG of N cross-sections has N - 1 steps; s = N - 1 is halved, rounded
up (`s = (s >> 1) + (s & 1)`), until it is at most 24. While more than 4 steps are left after the next piece, a piece
of s + 1 cross-sections is made (pieces share their end cross-sections); then one piece for the rest if the rest is
more than one step. An RSEG of 2 cross-sections gets no piece at all. The piece (0x2c bytes + the cross-sections):
+0 the RSEG's number (0x4eb6fc, counted per RSEG), +4 / +8 next / previous on the one list of all pieces
(0x4eb6f8, appended in RSEG order), +0xc set on the RSEG's last piece, +0x10 the first word of the record 0x492d20
is handed, +0x14 the count,
+0x18 / +0x1c / +0x20 the centre, +0x24 the radius, +0x28 the cross-sections (left xyz, right xyz). 0x4909e0 sets each
cross-section's y from the terrain (0x491f00) and the centre to the middle of the box round all left and right
points (+0x24: the farthest right or left point from it).

**0x490f80(x, y, z, &piece, &index)**, the nearest road point: pieces in list order whose centre is no farther (in x
and z, squared) than the current threshold go on a list of at most eight (when full, over its first entry), which is
sorted farthest first, and the threshold becomes the first entry's distance - so only pieces no farther than the
first one kept are looked at. Then every cross-section of each listed piece, farthest piece first, by its right-edge
point, `<=` keeping the later. No pieces: piece 0. **0x41ae90**: two pieces (both non-null) of the same RSEG (+0).

**0x412a00(cell x, cell z, goal x, goal z, driver)**, from 0x412db0 before its first node (the car's position
rounded to the 10-unit grid as 0x412e04 does): both ends must be within 111 (squared) of the nearest cross-section's
right or left point, on the same RSEG; then the two points, flagged road (1.0), go through 0x4116a0 and 0x411fb0
stores the result: the search is never started (0x412db0 returns 0, found).

**0x411310(pa, ia, pb, ib, out, &n)**, the lane points from one cross-section to another of the same RSEG:
- 0x41ba40 the way: same piece, up if ib > ia (else down); otherwise up if pb is pa or follows it before the
  RSEG's last piece.
- 0x4111a0 how far that way, in cross-sections: same piece |ib - ia|; up: (pa's count - ia) + the counts of the
  pieces between + ib; down: ia + the counts between + (pb's count - ib); a piece with no previous one: ia.
- 0x4110f0 the RSEG's first and last pieces (back along +8 until the previous one is another RSEG's last; on along +4
  to the +0xc one - "road loop off the end of the road" if there is none); returns 1 when the first right-edge point
  and the last one are within 9 units (81 squared, x and z): the road closes on itself.
- 0x411220(-way, dist, pa, ia, last, first, pb, ib) the other way through the seam: 0 for the same piece; counts
  on from pa to the RSEG's end, then from its other end to pb, giving up (0) as soon as the count passes dist; 1
  when the total stays under dist. Then 411310 goes that way.
- The walk: 0x410b20 for the cross-section (lane 2.45 in from the right edge going up the piece, from the left going
  down; the direction from the piece's next point, or at its end the previous one reversed), flag 1.0; stop when
  0x41ada0 says this is b (same piece and index, or same RSEG and right points within 0.001 squared, 3D); else
  0x41ac40 steps (across pieces; over cross-sections at the same place as the one it left - the shared ones - up to
  10 times, "get_next_index in infinite loop" past that; 0 at the RSEG's end). Round the seam: down to the RSEG's
  first cross-section, then from its last (less one when it is at the same place as the first); up to the last,
  then from the first (the second when the first is at the same place as the last).

**Links (0x4109b0, from 0x408cf0 at the mission's start).** The table 0x505570 (500 records of 40 bytes: +0 the key
x * 100000 + z as a double, +8 / +0xc the point, +0x10 / +0x14 the other end, +0x18 the object entity, +0x1c / +0x20
a binary tree from 0x50552c: greater keys to +0x1c) is cleared, then 0x4100a0 runs for every entity of class 12:
- the deck: depth first from the object's entity (+0x64 children, +0x60 siblings, matrices multiplied down from the
  identity at 0x4db298 by 0x4527c0; 0x40ffe0 for the children) to the first entity of class 13; its box +0x94 / +0xa0
  with 5 taken off the low z and added to the high z, both corners into the world (0x452740): A and B.
- by the deck's forward row: +z (> 0.9) - B.z up to the next multiple of 10 (`t + 10 - t % 10`, t the truncated
  value: always up), A.z down (`t - t % 10`); -z (< -0.9) the other way round; +x / -x the same on x; otherwise
  "bridge not orthoginal" (0x407470, a bare `ret`) and nothing.
- across the deck from A to B in steps of 5 (sign from B > A; the first step only when |step + B - A| > 2.5, then
  while |step + B - c| > 2.5): two records per step (0x40fe70: each coordinate floor(v + 0.5)): (c, A) -> (c, B)
  and (c, B) -> (c, A). Only steps that land within half a unit of a multiple of 10 can ever match a search cell.

**0x4126b0**, expanding a search node: the eight cells around it, then the record whose key is within 1 of
round(x) * 100000 + round(z) (the tree: the first one inserted with that key) unless its object has flag 0x200: a
ninth child at its other end (same g as the others; the step costs what the other end's surface costs, not
diagonal), node +0x14 = 1, +8 = 9; else +0x14 = 0, +8 = 8. "Astar ran out of memory - path to long" (0x4a9338) is
0x411a20's and 0x4116a0's 2,000-point report.

**0x412420** runs 0x411850, 0x412030, 0x410e40, 0x4116a0 and **0x411a20** on every chain of three nodes or more (one
node: that node; two: the two, as they are). 0x411a20(in, out, &n): for i up to n - 2, a point flagged 2.0 (a link)
is looked up as above (no check for a missing record: `[eax + 0x18]` with eax 0 would fault); the deck found again
as in 0x4100a0; with cf = 0x40f2d0(deck position, position + forward, point) and cr the same with the right row:
cf < 0: shift by right x 7.55 if cr < -0.01, x -2.45 if cr > 0.01, else x 1.55; cf >= 0: x -7.55 if cr > 0.01,
x 2.45 if cr < -0.01, else x -1.55 - both that point and the next. Out go the point, then points 5 apart towards the
next (each flagged 2.0) while more than 5 from it, then the next point; i moves on by two. The last input point is
always added at the end (twice when the last pair was a link). 0x411fb0 turns flag 1.0 into node +8 = 1 and 2.0 into
node +0xc = 1 (the route's link flag, which 0x418ee0 reads).

Strings: 0x4a92dc "bridge not orthoginal", 0x4a9314 "road loop off the end of the road", 0x4a9338 "Astar ran out of
memory - path to long", 0x4d2ed0 "roadwar - get_next_index in infinite loop".

## Rows 16 - 19 and the look ahead, re-read (the "routes2" work)

Re-read whole against `src/ai.c` for the stuck / rolling cars: 0x4183a0 / 0x418400 / 0x418460 / 0x4184b0 (row 16),
0x418a50 with 0x415690 and 0x415080 (17 -> 18), 0x4189c0 with 0x474eb0 / 0x474bf0 (the traction ring), 0x418500 with
0x417910, 0x418660, 0x418850, 0x418ad0 (row 18), 0x418b60 (18 -> 19), 0x418ce0 / 0x418d70 / 0x418d80 (row 19),
0x418290 (clsnTime), 0x418df0 / 0x418e70 / 0x418ee0 (the 17 pushes; 0x418ee0's surface table 0x419050: surfaces 2, 3,
4, 7 -> cars only, 5 -> not, 6 -> the leg's heading within 1 rad), 0x419210 and 0x40a390 / 0x40a3c0 (row 17's run),
0x41a070 / 0x41a0a0 with 0x4139f0 (row 30), 0x40cc10 (the dispatcher), 0x409020 (the reach), 0x40fc80 (the hurt time)
and 0x46fe20 (the roof). All as the port has them but for:
- 0x416a80 (the look ahead) starts the building sweep (0x4158c0) 0.3 below the predicted place along the predicted
  matrix's up row (local +0x6c of the matrix 0x473590 hands back at +0x60), not 0.3 s back along the velocity (which
  0x473590 hands back at local +0x34). `predict` now does so.
- 0x417910 (row 18's entry, at 0x417987), 0x418660 (at 0x418830) and 0x41a0a0 (at 0x41a298, 0x41a540, 0x41a55a) take
  the cruising speed through 0x409c90 (10 for class 9), as `cruise_of` does; the port used the record's value.
- 0x417910 also sets +0x9d34 = now + 2 and +0x9d38 = 0x4182c0(car) before 0x418500 overwrites both (now + 4, and the
  heading of nose x the new direction): no effect.
- 0x474bf0 at a standstill (speed +0xac not over 1): the engine's push is power (engine +0x10) x 1/mass (+0xa8) x
  +0x128, not divided by the speed, against the rear tyres' grip x friction x load / 4 - so 0x474eb0 hands back about
  0.06 - 0.09 for the cars watched (T01 - T03) and 0x4189c0's four readings all fall under 0.1 until the car passes 1 unit a
  second. Per frame in the original as in the port (KNOWN_ISSUES "Drivers locked in row 18").
- "Far from the camera" (0x42b810 -> 0x4042c0(car, 25)): more than 25 + camera record +0x18 from the record's position
  +0x160 (0x4a85e8); 0x43ca60 sets +0x18 = 600 x zoom x sqrt(1 + (+0x2c)^2) and +0x14 = far plane (+0x10) x zoom x
  sqrt(1 + (+0x2c)^2). 0x404170 grades every object by the same two distances (2 beyond +0x18, 1 beyond +0x14).

## The vehicle steps, the drivers' frame and the traction ring (the "routes3" work)

Read to settle whether the drivers locked in row 18 (routes2) are the original's.
- **The steps (0x429c70).** 0x4294e0 (a car's set-up) calls 0x451210(vehicle +0x444, 0.05): +0x444 = 1 / 0.05 = 20.
  Each frame 0x451250 sets the count n = ftol(20 x dt) + 1 (dt = 0x4db12c), at most 20, and the step dt x table[n]
  (0x55f748 + 4n: 1 / n, filled for n = 1 .. 19 by 0x450e90); 0x4512d0 hands the step out n times, each time
  0x42b830 (controls) then 0x472360 (dynamics). So the frame is cut into n EQUAL steps, all under 0.05: 1/30 s and
  1/60 s are one step, 0.05 s (20 frames a second) is two of 0.025, 0.06 two of 0.03. The port cut pieces of at most
  0.05 and the rest (one step of 0.05 at 20 fps); `game.c` now counts as 0x451250 does. A car 0x4042c0(ent, 25)
  grades 2 (or with flag 0x20) gets one 0x42b830 and the coarse step 0x473440 with the whole dt instead, and +0x444
  is set again to 20 (0x451210 at 0x429d3b).
- **The frame's order (0x401290).** 0x469db0 (collisions) at 0x401fef; ...; 0x425a20 at 0x402333 (every object's
  class +0xc function: vehicles 0x429c70, all the cars' steps); 0x425b00 at 0x40234f; 0x409020 at 0x402359 (the
  drivers); the camera's update (call [0x4a8478]) at 0x402387. The drivers run once a frame after every car has
  stepped; the camera moves after them.
- **Where the readings are taken.** 0x4189c0 is a push test of the rows (no direct callers); push tests run only in the
  dispatcher 0x40cc10, which is called from 0x40d0d0 (the script's actions: goto, follow, attack ...) and 0x408e20
  (melee). 0x40d0d0 runs under 0x40ebb0 (one machine, at most 800 instructions), 0x40ef00 (every machine), called
  once from 0x409020 (0x409368); the frame counter 0x505518 that indexes the ring goes up at 0x40937c (0x40fad0),
  after the script. 0x42b830 (the per-step controls) calls none of them. So the four readings are four FRAMES, one
  per pass of 0x401290, with n steps between them: at 30 or 60 frames a second one step of the frame's dt, as the
  port has it.
- **0x474eb0 has no dt.** Its six halvings call 0x474bf0 with the car's speed +0xac (written by 0x472360 at 0x47243b
  from 0x473600's speed, or 0x473440 at 0x4734d9) and no time; 0x42b810 (0x4042c0(car, 25) == 2) hands back dir
  itself, as does class 9 (0x474ecc). 0x474fb0 the same (0x474fd5, 1.0).
- **"Far" (0x4042c0).** +0x2c of the camera record is tan(fov / 2): 0x43c8a0 calls 0x452a70(fov x 0.5), which hands
  back sin in eax and cos in edx (fsincos), and stores sin / cos at local +0x8c = record +0x2c. With 0x43ca60's
  +0x18 = 600 x zoom x sqrt(tan^2 + 1) = 600 x zoom / cos(fov / 2), a car is "far" beyond 25 + 848.5 = 873.5 units of
  the camera at zoom 1 and a field of view of pi / 2. ASSUMPTIONS' "more than 25 from the camera" (the predict row)
  was this misread.
- **The harness's own car.** i76sim's -chase / -attack / -goto ran the player's car's driver before that car's step
  (game_tick); the original runs every driver from 0x409020 after all the steps. It now runs after the script's
  machines (`pilot_order`). The computer's cars were already stepped first and driven after.
- **So the lock is the original's at 30 frames a second and more.** From a standstill the readings go up one step a
  frame (0, 0.23 - 0.31, 0.48 - 0.62, 0.69 - 0.93 units a second for the cars watched in T03 and T08), all four under
  0.1, and row 18 is pushed; nothing in the steps, the readings' timing or the order differs from the port. At 20
  frames a second (two steps of 0.025 a frame) the fourth reading comes at about 1.4 units a second, as routes2 found.
  The ring is reset to 1 only by 0x418ad0 (row 18's leave); a restart of the stack (a new target, 0x40cc10 at
  0x40ce8d) runs no leaves, so the ring keeps its last readings and the next reading can push 18 at once - as the
  port does.

## Helicopters (class 9; the "heli" work) - `heli.c`

The class table 0x4d3c20's class-9 row: create 0x431390, set-up 0x4313f0, frame (+0xc) 0x4314a0, +0x1c 0x431d70 (the
car's 0x42a740), physical record (+0x20) 0x431d90 (copies 0xf dwords from vehicle +0xa4: mass, speed, velocity ... -
the car's), collisions (+0x24) 0x431dc0 (falls into 0x431dcc -> the car's 0x42a7a0, which keeps the contact at +0x38),
damage (+0x28) 0x431c60, free (+0x30) 0x431c30. 0x431840 (from 0x464fc0) is the network copy of 0x4314a0 - not rebuilt.
A helicopter never runs the car step 0x472360.

| Address | What it does | In the port |
|---|---|---|
| 0x431390 | 0x429170 (the car's record), then +0x508 = a 0x18-byte record: +0 = +4 = 600, +8 = 1.0 / +4 (1 / 600), +0xc = +0x10 = +0x14 = 0; vehicle flags (+0x454) = 0x81 | `heli_new` |
| 0x4313f0 | +0 = 0x424060(ent) (the collision record); record +0 = +4 = vehicle +0x138 (the front armour); 0x4761b0 (engine); the entity raised to the terrain (0x491f00) if under it; the player's (0x42e620) radar / HUD calls | `heli_new` (not the player's calls) |
| 0x4314a0 | dt = 0x450e50. Vehicle +0x38 set (a contact 0x42a7a0 kept) and flags & 0x30 clear: record +0 = 0, flags \|= 0x10, spin +0xc8 = (0.2, 0, -0.5), 0x4540d0("x1_bldx1" 0x4d539c, ent, its place, 0). Flags & 0x20: done. Flags & 0x80 with throttle +0xe4 over 0.0001 (`cmp 0x38d1b717`): +0x14 = 20, 0x80 off. 0x431de0(ent, &flags, +0xbc, +0xac, &W, +0xc8, ent + 0x18, dt). Became 0x20: 0x4286c0(+0) (collision record +0x68 = -1, +0x70 = 0); the radar target / player calls (0x423fc0 ...); 0x4540d0("x1_bldx1") at 0x432a70(matrix) and again at +0x40 .. +0x50 (with ent as the last argument); 0x432920 / 0x4329b0(veh, side 0 .. 4, level 4) (the car's side state and paint tables 0x4d5ce8 / 0x4d5d00 / 0x4d5d18 - the same as 0x4d5428 / 0x4d5458 / 0x4d5470); 0x42e2d0(ent, 0x201); 0x45b0a0 on each child; ten 0x45c780(rand() % 2 ? "CHUNK1" : "CHUNK2", its place, (0, 0, 0), 15.0); 0x455370; 0x408bf0 (every driver's +0xa714 = 1); 0x4683c0(7, ent, 0); not the player's and not networked: 0x42b7d0(veh) (0x4763b0, 0x476480, 0x423eb0, 0x455370, 0x41f4b0(ent, "vhcl"): the entity freed), else 0x469cd0 and 0x4763b0 | `heli_tick`, `start_dying`, `died` (no skins: the body is hidden that frame; no 0x45b0a0, 0x408bf0, radar or network calls) |
| 0x431de0 | the flight. P = place, V = A = velocity +0xbc, s = speed +0xac; F = the nose (+0x30) with y = 0, unit in x-z (0x4529a0); R = the right axis (+0x18) x and z, unit (y never set or read); W = 0. **Falling** (flags & 0x10): A = P, T = V; 0x4719a0(A, T, -9.8, dt); ground (0x477290) at A: unless ground + 0.5 < A.y, A.y = ground, T.y = 0; M = the matrix at A (0x432ab0) turned by the spin (0x471d40); V = T; P = M's place; ground at P equal to P.y: flags \|= 0x20. **Landed** (0x80): nothing moves. **Flying**: P.y under 10 (`cmp 0x41200000`, the world's y): record +0xc = +0x10 = 0; else each follows +0xe4 / +0xe0: within 0.005 (0x4a5d48), or dt negative or over 0.95, at once; else += (want - now) x dt. thr = +0xc x 20.2 (0x4a5d50), st = +0x10 x -20.2 (0x4a5d54). thr > 0 or the player's: W = F thr + R st (y = F.y thr = 0). Else -thr < s: W = A / s x thr + R st (y: A.y / s x thr); else s > 1: W = (R.x st - A.x, -A.y, R.z st - A.z); else s > 0: W = -A; else s = 0, A = 0, W = 0. s > 1: W += A s x -0.00155 (0x4a5d58). V = A; 0x471730(P, V, W, dt): P += (V + W dt / 2) dt, V += W dt. Not the player's and +0xc negative with V . A < 0: V = W = 0. G1 = ground at P: P.y < G1 -> V = W = 0, flags \|= 0x20. G2 = ground at P + 2 V; Y = +0x14 + (G2 > G1 ? G2 : G1); k = dt / 2: k negative or over 0.95 or \|Y - P.y\| < 0.005: P.y = Y, else P.y += (Y - P.y) dt / 2. **Not falling**: spin = 0; U = unit(W + (0, 19.6, 0)) (0x4a5d60); s >= 1 and F . V > 0: M = 0x452170(U, V), else 0x452170(U, F). Out: &W, +0xbc = V, +0xac = \|V\| (fsqrt), M's place = P (doubles), flags, matrix = M | `fly` |
| 0x452170 | (up u, forward f): right = unit(u x f) (0x4529a0), up = u as given, forward = right x u, place 0 | `frame_from` |
| 0x4719a0, 0x471730, 0x471d40, 0x432ab0, 0x432a70 | ballistic step (a.x += v.x dt, a.z += v.z dt, a.y += (v.y + g dt / 2) dt, v.y += g dt); the step with an acceleration; the turn by a spin (as wreck.c's); a matrix's place from floats; a matrix's place as floats | `fly`, `turn` |
| 0x431c60 | damage: with a record and flags & 0x30 clear, for each type bit 0 .. 3 of the record's word +4 in turn: amount (+8 + 4k) over hit points (`cmp; jg`): hit points 0, flags \|= 0x10, spin (0.2, 0, -0.5), 0x4540d0("x1_bldx1", ent, its place, 0), return 1; else hit points -= amount | `heli_damage` (combat.c's vehicle_damage hands class 9 to it) |
| 0x4328f0 | setHeliHeight: +0x14 = height; positive: flag 0x80 off | `heli_set_height` (sact.c) |
| 0x40aea1 (0x40aae0, class 9) | health: +4 under 1: 100; else +0 x +8 x 100 (+8 stays 1 / 600 after 0x4313f0 changes +0 / +4) | `heli_health` (combat.c) |
| 0x474ecc, 0x474fe5 | the tyres' limits: class 9 hands back the argument (0x474eb0) and 1 (0x474fb0) | `dyn.c` (`dyn_car.heli`) |
| 0x4085b2 | the driver set-up: class 9 gets +0x9d14 = 0 (no look ahead) and skips 0x409be0 | `ai_car_ready` |
| 0x409cdf | speed: 0x425be0's speed; thr = ((want - speed) x 1/dt (0x450e60) x 0.15 + speed^2 x 0.00155) x 0.0495049 (1 / 20.2); under -1: -0.999 (0xbf7fbe77); over 1: 0.999 | `heli_speed` |
| 0x40a13d -> 0x409fe0 | heading: h into -pi .. pi once (`cmp 0x40490fdb`, `cmp 0xc0490fdb` unsigned); cur = 0x42e3f0 (0x422020); d = h - cur; cur < h: a = d, b = d - 2 pi, else b = d, a = d + 2 pi; x = the one of smaller size (b on \|b\| < \|a\|); e = -0.15 x; steer = sin(e) x (thr x dt x 20.2 + speed) x dt / (dt^2 x 20.2) (`fdivp` DE F9: st1 / st0); held to +-0.999 as the speed | `heli_steer` |
| 0x40f6e3 | the route heading's look ahead is 24 for class 9 | `route_heading` |
| 0x41d4ec | goto's search frame, class 9: +0x94 = 0, the route is one node (+0xa8 = 0, +0xac = 1, +0xb0 / +0xb4 = the path point +0xa0's x and z, +0xb8 = 0), state +0x84 = 0 | `heli_route` |
| 0x41d6aa, 0x41d8a2, 0x41d43b | goto / evade / race: class 9 always asks the script's speed (+0x80), never the cruising speed for a turned wheel | `ai.c` |
| 0x47bb20, 0x47ca60, 0x47eac0, 0x47ec60 | the texture loader: a .TMT whose flags (+0x2c) have bit 0 starts an animation - bit 1: 0x47eac0(ent, name, 1 / rate (+0x28), 0, the last dimension's size, 1): mode 0 (wraps), frame 0 shown, next = now + interval; each frame while now > next: next += interval, frame + 1. The rotors' blade101 / blade201 (flags 3, rate 10, 3 frames) | `rotor_scan`, `rotor_tick` (only flags 3; only on helicopters' models) |
| 0x408d30 | (from the keys, 0x480800) every class-9 car but the player's gets setHeliHeight 25, 35, 45 ... in list order - a cheat key | not rebuilt |

The drivers' other class-9 cases were already in ai.c / ai_combat.c (0x409c90 cruise 10, 0x418a50, 0x419450 /
0x4195a0 720, 0x41a580, 0x41c250); 0x41c5c0 (class 9: 0) is a row of table 10 (0x4b555c), which nothing reaches.
0x455560's x 6 turret rate for class 9 is turret.c's.

## The terrain lookup, read again (the "tune4" work)

Read while re-tuning the scenario runs, because S01's ground steps by up to 5 units along z 49280 and x 640 (zone
edges); nothing rebuilt or changed.

| Address | What it does | Port |
|---|---|---|
| 0x491f00 | height at (x, z): x and z times 1 / 5 (0x5e30c4), floored (the control word's rounding set to down), plus 0xc00; zone = index >> 7, cell = index & 0x7f; the zone's pointer from the table at 0x5e3178 (128 x 128 pointers, row stride 0x200); the four corners' low 12 bits, bilinear, x 0.1 | `msn_height`: the same, without the 0xc00 offset (the port's zone map is the file's own 80 x 80) |
| 0x48e860 | fills 0x5e3178 with the empty zone (0x5824c0), then copies the 80 x 80 ZMAP's zones (0x494d10: the zone's 0x8000 bytes) in from row and column 24 (0x5e61d8 = 0x5e3178 + 24 x 0x200 + 24 x 4) | `msn_cell`'s zmap lookup |
| 0x494c10 | ZMAP: the zone count (a signed byte), then 0x1900 bytes of map; a zone number at or above the count is refused | `msn_load` |

So the steps at the zone edges are in the .TER data (each zone's heights are smooth inside it); the roads cross them
smoothly. Whether the original smooths them anywhere else was not found.

## T12's way out and T14's cop3 (the "tune3" work; script and data, no code rebuilt)

- **T12 (t12.msn script)**: machine 0 (user): isKeypress ends the intro's hide(user) loop, reveal(1), v47 = 1;
  within 50 of "pneumati": success(1); v43 (the copter dead, machine 8) and 13 s: success(2), reveal 3 / 4; airborne
  (isAirborne) within 15 of "gotair" (3705, 47240, its first point) with v53 (Disco dead): successAll + success(4),
  without v53: failAllObj. Machine 11 (speedy): goto its intro path at 30 until isArrived - or, on isKeypress,
  teleport(speedy, path, 35, 345) and on; then its legs at 35, 15, 40, 30; within 50 of the player or attacked at any
  leg sets v48 (failure, and the copter's machine 30 sends it up: setHeliHeight 45, 30 s, failAllObj); at the end it
  sits until v46. Machine 21: speedy within 50 of "nostro" with the player not within 300 sets v51 and v46 (gate1
  opens for 6 s, machine 1); the player within 50 of "nostro" first (v51 unset) fails all; then the player within 30
  of "nostro" sets v50: machine 1 opens the gate and sets v55, which ends machine 30 (the copter stays on its pad) and
  machine 29 (truckexit's death no longer fails). Machine 23: within 15 of gotair before v43 destroys the player;
  machine 33: within 10 (square) of "cheater" (3675, 47125, by the truck exit) destroys the player and fails all.
- **bcaik8.sdf** (class 12): 11 parts - three garages ca1_08c1 (kind 0x3000, 800 hit points), ca1_08l1 / ca1_08r1
  (boxes), the central door ca1_d08c (child of ca1_08c1, 400 hit points, kind from its object), the deck ca1_zrd8
  (class 13, kind 0x3000, half 3.81 x 1.35 x 7.85, 0 hit points), lights and signs. Placed at (3740, 47210) turned
  half round, the deck is a ramp at x 3703 - 3709 from z 47187 (30.4) to 47201 (32.5) behind the door at z ~47182;
  the north wall (bcaikwl1: half 15 x 1.2 x 0.5, top 32.4) is at z 47225, and the terrain north of it is a pit (1.0)
  round gotair. With the door shot away the ramp carries a car at 30 - 40 units a second over the wall.
- **T14 machine 5** (cop3 = t14cp04; machine 4 is cop2 the same): timeGreater 90 (or the player within 450, or
  attacked) then attack(8, 1, 1) - cop3 goes for Taurus, cop2 (attack(7, 0, 1)) for the player. The SWAT vans
  (machines 2, 3) attack Taurus and turn on whoever attacks them for 20 s.

## Movies in the game, the window's focus (the "window" work) - `tools/i76.c`, `tools/i76win.c`

Smacker is SMACKW32.DLL, imported by ordinal (0x608678 2, 0x60867c 32, 0x608684 6, 0x608688 7, 0x60868c 14,
0x608698 23, 0x6086a4 19, 0x6086a8 17, 0x6086ac 21, 0x6086b0 18; the names were not looked up, their use is read from
the calls). 0x4dafa8 is the open movie, 0x4dafac its buffer, 0x4db008 the game state (0x44f7d0(s): s, or 1 when it
already is s), 0x4a80e8 "the window is active".

| Address | What it does | Port |
|---|---|---|
| 0x44e6e0(world, name) | start a movie, only when none is open: 0x468a50 (when 0x4dc8ac is set - 0x4689d0 sets it after 0x478af0 / 0x469b40 - a jump through 0x5e2a28 of a function table at 0x5e29f8 ..; what it pauses is not traced), flushes the key (0x100 - 0x108) and mouse (0x200 - 0x209) messages, 0x477ff0(sound system, 0x5622); the name is put after a folder from 0x4dafb8 / 0x4dafc0 (0x484bc0 chooses) and opened (ordinal 14, flags 0xfa000 \| 0x60 \| 0x2000 / 0x4000 by 0x44f2b0's look at the file); if it fails, the other folder; still nothing: back to state 1, the display mode restored, 0 returned (the game goes on). Opened: display mode 5 (640 x 480: 0x58dc68(0x58d860, 640, 480, 0)), or 9 when the movie is 320 wide; the buffer (ordinal 2); state 0x20 (0x44eb6a), 0x4688d0 (every playing sound paused: 0x4679a0 -> 0x4676d0 / 0x467c10), the first frame's place (ordinal 23), 1 returned | `play_movie` (the picture stretched to 640 x 480 as both modes fill the screen) |
| 0x401290 0x401f22 .. 0x401f6e | each pass of the main loop: 0x450fa0 (the frame time), 0x480290 (the controls); when the window is not active, or the state has any of 0x3e (2 menu, 4 map, 8 notepad, 0x10, 0x20 movie) and the game is not networked (0x461900): no game frame - the messages are pumped and, active, 0x44fab0 and in state 0x20 the movie's frame 0x44ed90, else 0x466b70(1) (the sounds) | `script_movie`: the game is not stepped while the movie plays; the focus pause |
| 0x450fa0 | in a state with 0x3e (not networked) the frame time is 0 (0x4db138 = 0, 1/dt = 0x7149f2ca) and the last tick count is updated - the game's clock stands through a movie, a menu, the map or the notepad, with no jump after | the port's `last` and `acc` reset after the movie |
| 0x44ed90 | the movie's frame: 0 when none; ordinal 32 non-zero (not time yet) -> 1; else the frame decoded (ordinal 23 into the buffer, 19), a new palette set from the movie's (+0x68, +0x6c) through 0x43c170; not the last frame (+0xc frames - +0x374 the frame number != 1): ordinal 21 (on to the next), 1. The last: closed (6, 18), state 1, the display mode back, 0x477ff0(0x2b11) twice, 0x4688e0 (the sounds go on), 0x468a40 (0x468a50's partner, through 0x5e29f8), the key and mouse messages thrown away, 0 | `play_movie`; `script_movie` lets every control go |
| 0x44f170 | the movie stopped (0x402c90 in state 0x20: WM_KEYDOWN of Esc, code 0x1b through 0x4e8e90 at 0x402d42; WM_LBUTTONDOWN at 0x402fe3): the same end as 0x44ed90's last frame. Pause (0x1ff) in state 0x20 -> 0x44fc00 (pause, which holds the movie: 0x44f570 / 0x44f5a0 = ordinal 17 off / on). No other key reaches the game in state 0x20 (0x402d5e returns before 0x480f60) | `play_movie`: Esc, left button, Pause |
| 0x40d0d0 case 51 -> 0x44e6e0 | the script's playMovie (sact.c) | `script_movie` from the tick loop |
| 0x401cf2 | after loading: 0x44e6e0(0x58dc90), the WRLD's first name (0x492fd0 copies WRLD +4 there, +17 to 0x58dca0), played to its end in a loop of 0x44ed90 before the first frame | `play_movie` before the mission (as before) |
| 0x40258e .. 0x4026bb | after the mission, outcome 0x4a80f4 == 1 (won): if 0x4e8a78 (a cheat option: I76PLYR.DEF / the in-game options' flags & 0x1c, 0x44d660 / 0x44b9c0) the outcome becomes 0xb; still 1: (not "t04": 0x58dc84 = mission is "t12", 0x488e60, the car saved as addon\vehscn.vsf - not rebuilt), 0x43b570(0.01, 0x20, 0, 0, 0) (not read), and 0x44e6e0(0x58dca0) - the WRLD's second name - played to its end. Other outcomes: no movie | the end movie after a won mission, not when a cheat flag is on |
| 0x4015cb / 0x40169c | the game's own start (before the shell): introf01.smk, then credf01.smk, each played to its end | not done by i76 (its -movie plays one) |
| 0x402c90 WM_ACTIVATEAPP (0x1c, 0x402efe) | going inactive: 0x44f570 (a movie's sound off) or, with none, 0x4688d0 (the sounds paused); ShowWindow(SW_MINIMIZE); 0x4a80e8 = 0; SetPriorityClass(GetCurrentProcess(), 0x20 normal); in state 1 0x468a50 and 0x47ba70. Coming back: ShowWindow(SW_RESTORE), 0x58dc6c (the display), 0x44f5a0 (the movie's sound on) or, with no movie and no 0x3e state, 0x4688e0 (the sounds); in state 0x10 a redraw; 0x4812b0 (four key words at 0x5e2fb0 / 0x5e2fc0 zeroed), 0x4a80e8 = 1; in state 1 0x468a40 and 0x47ba00 | the focus pause (`unfocused`): no tick, the sound device paused, the controls let go; no minimising (the port's window is not the display's mode) |

The retail missions that call playMovie: T05 (`Ang05f01.smk`, before a teleportOffset) and T06 (`ang06f01.smk`).
Outros named by the WRLDs: T01 - T04, T08, T12, T15, T17 `outNNf01.smk`, T14 `preview.smk`, T16 `ang16f01.smk`.

## Cutscene looks (the "vidfx" work) - `tools/i76movie.c`, `src/vidfx.c` (port-own)

Nothing rebuilt: the looks and fits are the port's own presentation option (from the MechWarrior 2 port). Read to place
the V / F keys:

| Address | What it does | Port |
|---|---|---|
| 0x402c90 0x402cae .. 0x402d67 | WM_KEYDOWN .. 0x108 (0x100 - 0x108): in state 2 only the Pause key (0x1ff through 0x4e8e90) is acted on; in state 0x20 (a movie) Esc (0x1b) -> 0x44f170 (stop) and Pause (0x1ff) -> 0x44fc00, every other key returns 0 at 0x402d5e; only other states pass the message to the controls (0x480f60, 0x402d75) | V / F (the port's look and fit keys) are taken only in `play_movie`, where the original ignores them |

## SPLASH.EXE, the CD's launcher (the "splash" work) - `tools/i76splash.c`, `tools/i76avi.c`

AUTORUN.INF opens `splash.exe` (its context menu adds `Help.hlp`, `register.exe` and `directx\dxsetup.exe`, which
SPLASH.EXE itself has no button for). SPLASH.EXE: 68,096 bytes, image base 0x400000, entry 0x404490 (MSVC runtime),
WinMain 0x403b50. Read with `re/spdis.py` (capstone + pefile like re/sdis.py; function bounds from angr's CFGFast,
cached in re/out/splashcg.json). Imports: KERNEL32, USER32, GDI32, ADVAPI32 (registry), WINMM (PlaySoundA only),
WSOCK32 (WSAStartup only) and VIDDLL.dll by ordinal (the AVI player: 0x403f2a open, 0x403f36 play, 0x403f3c
is-playing, 0x403f42 stop, 0x403f30 close - named from their use). Its resources: IDB_BITMAP (a 42 x 32 all-black
8-bit DIB, "Movie.bmp"), an icon group numbered 111 (32 x 32 and 16 x 16 at 4 bits, 32 x 32 and 48 x 48 at 8 bits),
a string table and eight dialogs (CD_DLG, SYSREQ_DLG, UNINST_DIALOG, ...) that nothing uses (no DialogBox import).
Its strings still name "Ghost Bear's Legacy" and mw2.ini: it is the MechWarrior 2 expansion's launcher re-dressed.

| Address | What it does | Port |
|---|---|---|
| 0x403b50 | WinMain: quits if a window "Windows95 Ghost Bear's Legacy" or "MS-DOS Prompt - ZORKDOS" exists or hPrevInstance is set; registers 0x4039d0 / 0x403950, creates 0x403a50, message loop | - (more than one launcher may run) |
| 0x4039d0, 0x403950 | window classes "Start Interstate '76 Control Screen" (DefWindowProc) and "Start Interstate '76" (0x403510), both with LoadIcon(hInst, "IDI_ICON1") - which the file does not have (its group is number 111) - the arrow cursor and the black stock brush | the black canvas; the window's icon from group 111 (else the CD's ICON.ICO) |
| 0x403a50 | FindWindow of the control screen: bring it to the top and quit; else a popup (0x80880000) the size of the screen (GetSystemMetrics 0, 1) and on it a 640 x 480 popup (0xc0880000) at ((sw - 640) / 2, (sh - 480) / 2), titled with the class name | full screen black, the 640 x 480 picture centred (largest whole multiple); title "Start Interstate '76" |
| 0x403510 | the window procedure: WM_CREATE 0x4024b0, WM_DESTROY 0x403500 (0x4034b0 frees, PostQuitMessage), WM_PAINT 0x402420, WM_ACTIVATEAPP 0x402420, WM_DRAWITEM 0x403470, WM_KEYDOWN VK_SPACE and WM_LBUTTONDOWN: the movie stopped (0x403f42, 0x403f30), WM_COMMAND 0x403000 unless 0x412080 (something started) or 0x412068 (the second after MORE) is set, WM_TIMER 0x29a: 0x412068 = 0; WM_TIMER 0x309: while VIDDLL says not playing, 0x402bf0, the timer killed, music.wav again; 0x30f WM_QUERYNEWPALETTE: SetForegroundWindow and a repaint (0x402420), 0x310 / 0x311 (palette changing / changed) for its own window: InvalidateRgn (0x311 after SelectPalette / RealizePalette), 0x401 (WM_USER + 1) plays the opened movie at 0x40f440 (else "Can't play the movie!" and WM_CLOSE) with SetCapture and the 100 ms timer 0x309; 0x3b9 MM_MCINOTIFY successful -> 0x402 -> 0x412060 = 1 | `mouse_down`, `key_down`, `command`, the main loop's movie poll |
| 0x4024b0 | WM_CREATE: GetDeviceCaps(BITSPIXEL) 4 -> "This product does not support 16 color mode." and close; <= 8 -> 0x40a144 = 0 (WINDOW then asks for 16-bit colour); IDB_BITMAP; the current directory (the CD) at 0x40e0a8; the palette from SP256\SCREEN.BMP's colour table (0x401000, CreatePalette); bitmaps SP256\screen.bmp (0x410fa4 - "Can't find the background" and close if missing), about.bmp (0x410fa8), abti76.bmp (0x40e3dc, not on the CD); installed = 0x4019e0 && 0x401a80 (0x41206c); 0x401d60, 0x4020c0; the background = SCREEN; creates PLAY (installed) or INSTALL, EXIT, set 0; 0x401250 (WSAStartup 1.1) then the browser commands 0x401860 / 0x4018c0; PlaySound("music.wav", SND_FILENAME \| SND_LOOP \| SND_ASYNC) | `use_game`, `load_art`, `start_main`, `music_start` (MUSIC.WAV looped through SDL) |
| 0x401d60 | the 23 button objects (0x403c80: up and dn bitmap names, id, x, y, w, h; +0 id, +4 up, +0x108 dn, +0x20c x, +0x210 y, +0x214 w, +0x218 h, +0x21c window, +0x224 / +0x228 the bitmaps): BACK 0x7b, BACK 0x7c, abti 0x6a, ABOUT ACTIVISION 0x6b, INSTALL 0x70, ELECTRONIC REGISTRATION 0x69, UNINSTALL 0x6d, I'76 HELP 0x6c, MORE 0x67, EXIT 0x68, PLAY 0x65, PREVIEWS 0x83, TIME COMMANDO DEMO 0x85, DARK REIGN AVI 0x86, MERCENARIES DEMO 0x87, HYPERBLADE DEMO 0x88, A 10 CUBA AVI 0x89, HEAVY GEAR AVI 0x8a, ACTIVISION WEBPAGE 0x96, sinfo 0x97 (no bitmaps on the CD), FULL SCREEN 0x98, WINDOW 0x99, BACK 0x9a; the places and sizes are `BTN[]` | `BTN[]` (same order and values) |
| 0x40a110 / 0x40a120 | the four sets (lists at 0x40a0c0): 0 {MORE}; 1 {UNINSTALL, PREVIEWS, E-REG, ABOUT ACTIVISION, HELP, WEBPAGE}; 2 {TIME, DARK REIGN, MERCS, HYPERBLADE, CUBA, HEAVY GEAR, BACK 0x7c}; 3 {FULL SCREEN, WINDOW, BACK 0x9a}. BACK 0x7b, abti and sinfo are in none: never shown | `SETS[]` |
| 0x403da0, 0x403e20 | a button's window: CreateWindowEx("button", 0x5000000b = WS_CHILD \| WS_VISIBLE \| BS_OWNERDRAW) at (x, y + 2), w x (h - 2), its id the command; DestroyWindow and the bitmaps freed | `create`, `destroy`; the hit area is (x, y + 2, w, h - 2) |
| 0x403470 -> 0x401bf0, 0x403e80 | WM_DRAWITEM: the object for the id (0x401bf0, a switch); the dn bitmap when itemState & 1 (ODS_SELECTED: the mouse holds the button down and is on it), else the up one, BitBlt from the bitmap's (0, 2), w x (h - 2) | `draw`: up normally, dn while held (the flames) - no hover state |
| 0x402420 -> 0x4023a0 | WM_PAINT: the background 0x41205c BitBlt 640 x 480 at (0, 0) | `draw` |
| 0x403000 | WM_COMMAND by id: 0x65 0x402ad0; 0x66 (no button) 0x401940 (5 MB free on the disc) and "i76.exe net"; 0x67 0x412068 = 1, 0x402a60; 0x68 PlaySound off, WM_CLOSE; 0x69 WinExec("%s\register.exe"); 0x6a background abti76; 0x6b background about.bmp (0x412074 = 1, never read); 0x6c WinExec("help.exe readme.hlp"); 0x6d installed: "Any files created after Interstate '76 is launched will not be uninstalled ..." then 0x401af0 (the UninstallString of ...\Uninstall\I76DeinstKey run, WM_CLOSE), else "Interstate '76 is not installed."; 0x70 0x402ea0 (WinExec("%s\setup.exe"), WM_CLOSE); 0x79 (no button) WinHelp(help.hlp, 0x1e); 0x7b 0x402910; 0x7c 0x402990; 0x83 0x402840("i76.exe") then 0x402b60; 0x85 / 0x87 / 0x88 the CD's Demo\Time\setup.exe, Demo\Mercs\splash.exe, Demo\Hyper\splash.exe through 0x402f20; 0x86 / 0x89 / 0x8a 0x402e60 (16-bit colour or "Game Preview can only be viewed at 16 bit color mode or higher."), 0x4028e0, 0x402d70(dark.avi / cuba.avi / gear.avi); 0x96 WinExec(the browser command + " http://www.activision.com"); 0x98 0x402f20(the App Paths i76.exe); 0x99 with 0x40a144: the same + " /GDI", else 0x402ef0 ("Your system must be in 16 bit color mode to play Interstate '76 in a window. ..." -> control.exe desk.cpl); 0x9a 0x402c80 | `command` (ASSUMPTIONS.md "splash" for each choice) |
| 0x402a60 | MORE: 0x412098 = 1, screen 1, set 0 destroyed, set 1 created, timer 0x29a (1 s) | `more` |
| 0x402ad0 | PLAY: the current set, PLAY and EXIT destroyed; screen 3; set 3 (the background is not reset: after ABOUT ACTIVISION it stays) | `play` |
| 0x402c80 | BACK 0x9a: set 3 destroyed; screen = 0x412098 ? 1 : 0; background SCREEN; EXIT, PLAY (always PLAY) and the screen's set created | `back_play` |
| 0x402840, 0x401840 -> 0x401600 | PREVIEWS: the CD-ROM's drive letter from the registry (Enum\...\CDROM ... CurrentDriveLetterAssignment), "%s:\i76.exe" opened, else "Please insert Interstate '76 Disc 1" | the game folder's AVI folder, else the same message |
| 0x402b60 | screen 2: set 1, PLAY / INSTALL and EXIT destroyed, set 2 created | `previews` |
| 0x402990 | BACK 0x7c: screen 1, background SCREEN, set 2 destroyed, set 1, PLAY / INSTALL and EXIT created | `back_more` |
| 0x402910 | BACK 0x7b (unreachable): screen 0, background SCREEN, set 1 destroyed, set 0 created | `back_main` |
| 0x4028e0, 0x402d70 | screen 7, background IDB_BITMAP (black), set 2 destroyed; PlaySound off; "%s:\AVI\%s" opened through VIDDLL (else "Couldn't open the video driver!" and WM_CLOSE), centred in the client rect, WM_USER + 1 | `movie_screen`, `movie` (tools/i76avi.c decodes; a file that fails goes back to the previews) |
| 0x402bf0 | the movie over: bitmaps, screen 2, background SCREEN, set 2, timer 0x29a, music.wav again | `movie_done` |
| 0x402f20 | start a program: CreateProcess(NULL, the command, ..., 0x20 NORMAL_PRIORITY_CLASS, the program's folder as the current directory) - "CreateProcess == 0; ErrorCode:%u" on failure; SetActiveWindow of "Ghost Bear's Legacy"; WM_CLOSE (the launcher ends at once) | `launch` (SDL_CreateProcess in the game folder; the launcher waits, hidden) |
| 0x4019e0, 0x401a80 | installed: HKLM\...\App Paths\i76.exe (its folder's mw2.ini, "%s net" for 0x66) and HKLM\Software\Activision\Interstate '76 both there, and the exe opens | the game folder holds I76.ZFS and the game program is beside the launcher |
| 0x401860, 0x4018c0, 0x401250 | the browser: HKCR\http\shell\open\command, else NetscapeMarkup\shell\open\command (cut after its first '"'), + " http://www.activision.com"; only when WSAStartup(1.1) succeeds | SDL_OpenURL |

## Cars far from the camera (the "far" work) - `far.c`, `dyn.c` (`dyn_coarse`, `dyn_uncoarse`)

The camera record 0x4a8488's place and its "far" radius, and what the cars do beyond it.

| Address | What it does | Port |
|---|---|---|
| 0x43cf00 | the camera record from a matrix: +0x160 .. +0x174 (0x4a85e8: three doubles) = the matrix's place (+0x28 .. +0x3c) | `far_camera` (the front end hands the place in) |
| 0x43ca60 | (record, zoom): zoom held within 0.5 .. 8 (`cmp; jge` / `jle` on the bits) into +0x34; +0x8 = screen x zoom / 2c, +0xc = -(+0x30 / c x screen x zoom / 2), +0x14 = sqrt(f^2 z^2 (1 + c^2)) (f = far +0x10), +0x18 = sqrt((600 z)^2 (1 + c^2)) (c = +0x2c = tan(fov / 2)), then 0x43cb40 | `far_camera` (+0x18 only) |
| 0x4042c0 | (ent, d): dx, dy, dz = ent +0x40 .. +0x50 less +0x160 .. (each stored as a float), d2 = their squares' sum (as a double); (d + +0x18)^2 < d2 -> 2; (d + +0x14)^2 < d2 -> 1; else 0. Callers: 0x429c70 and 0x42b810 | `far_beyond` (2 only) |
| 0x42b810 | 0x4042c0(ent, 25) == 2. Callers: 0x473590, 0x474eb0, 0x474fb0, 0x464fc0 (network) | `far_car`, `far_mark` (dyn_car.far) |
| 0x429c70 | (the car's frame) 0x4042c0(ent, 25) == 2 or entity flag 0x20: 0x42b830 (controls) once with the frame's dt (0x450e50); without flag 0x20 0x473440(ent, dt); 0x451210(+0x444, 0.05). Else: vehicle flag 0x20000 -> 0x475b40 first; then the n steps (routes3). Both end with 0x475ee0 (sounds) | `game.c` `car_steps` (flag 0x20 not rebuilt) |
| 0x473440 | entity flag 0x20: nothing. 0x475c10(ent, flags, 0) (sliding off; the rear tyres' 0x4301f0(.., 0)). Flag 0x20000 clear: normal +0x460 = (0, 1, 0), load +0x46c = 9.8. 0x474750(ent, &flags, &velocity, &s, &spin +0xc8, the matrix, dt). +0xac = \|s\|, +0xb0 = 1 / that (1e30 at 0.0001 or under); surface +0x45c = 2; normal (0, 1, 0); flags \|= 0x20000; 0x42f640(engine, +0xe4, s, flags, +0xe8 < 0, +0x104 (0x42d4f0)) | `dyn_coarse` |
| 0x474750 | T = +0xe4; -1 with +0xf0 (handbrake) or no gear +0x104; T < 0 (bits above 0x80000000) and +0xf4: T x 2. flags = +0x454 & 0xfffffdf9; the spin +0xc8 = 0. Speed +0xac == +-0 and T not above 0 (`cmp; jg` on the bits): velocity 0, s 0, the matrix as it was: done. F = the forward row; velocity . F < 0: s = -s. a = 0x474bf0(ent, +0xe4 (not T), 0, &F, flags, &a, &grip); yaw = 0x4759b0(ent, s, &spin.y, &grip, &fade) (grip and fade are not read again). P = the place (floats), V = F s, A = right x (-yaw s) + F a; 0x471730(P, V, A, dt). T < 0 and V . velocity < 0: V = 0, s = 0, P = the old place. Else s = \|V\|; T not above 0 and s under 1 (`cmp 0x3f800000; jge`): s = 0, V = 0; else V . F < 0: s = -s. M = 0x452170(+0x460, F); M = 0x451820(-(yaw dt)) x M (0x4527c0); M's place = P (doubles); velocity = V; *s | `coarse` (dyn.c; also the look ahead's step) |
| 0x473590 | the look ahead's step: dt = 0x450e50; 0x42b810: 0x474750 with the caller's records, else 0x473600 | `dyn_predict` |
| 0x475b40 | ground (0x477290) under the place: y = its height, normal +0x460 = its normal; 0x470030(ent, (0, 0, 0), 0, 1, dt); flags &= ~0x20000 | `dyn_uncoarse` |
| 0x470030's fourth argument | 1 (only from 0x475b40): the tipping test is skipped and the car stands on the wheels' plane at once (0x470a8c), the plane's normal turned over first if its y is negative (0x470b3c) | `attitude`'s `snap` |
| 0x474eb0 / 0x474fb0 | 0x42b810 at 0x474ebc / 0x474fd5: dir / 1.0 at once | `dyn_max_throttle`, `dyn_max_steer` (c->far) |

So a far car drives level at its height (the normal stays (0, 1, 0)): no terrain, no wheels, no 0x472890, no resistances,
no grip loss; it turns about its middle. Nothing else in 0x429c70's coarse path moves it (0x42b830 writes no place). The
camera moves after the cars and the drivers (0x401290: 0x425a20 at 0x402333, 0x409020 at 0x402359, call [0x4a8478]
at 0x402387), so the steps and the drivers test against the camera of the frame before; the drivers' tests
(0x474eb0, 0x474fb0, 0x473590) use the cars' places after their steps.

## Visual QA fixes (the "glitch" work) - `src/gunmodel.c`, `src/scene.c`, `src/debris.c`

**The guns on the cars (0x486db0, jump table 0x486f68).** After 0x493c10 has split the GDF's GGEO chunk (u32 parts,
then 12 groups of 100-byte part records) into twelve group pointers at esp+0x10 .. +0x3c, 0x486e2a jumps on the
hardpoint's type - 3 whenever GDFC +0x14 (the index) is 10 or more, else the HLOC type (+0xb8 of 0x487020's record):
type 1 -> 0x486e3e (lea esp+0x10: groups 0 - 2, the "..p11gn" parts), type 2 -> 0x486e44 (esp+0x1c: groups 3 - 5,
"..s11gn"), type 3 -> 0x486e4a (esp+0x28: groups 6 - 8, the turret's "..t11tu" / "..t11gn"), type 4 -> 0x486e56
(mov edx, [esp+0x40] - a stray load, unused: 0x486e5a skips the build for type 4), type 5 -> 0x486e50 (esp+0x34:
groups 9 - 11, "..i11mz"). The three groups (detail levels) are built under W+8 (context +0x11c, the weapon's root
entity whose matrix is the HLOC frame) by 0x493c90(groups, W+8, 3, 1, parts, 0). Every one of the 43 GDFs has parts in
these groups; the retail VDFs' 100 hardpoints are of types 1 (35), 2 (20), 4 (25) and 5 (20). Before this the port
drew only the turrets' parts (turret.c).

**Ground pads (0x491650, called at the end of 0x491180).** For each entity of the ground list 0x5e3018 (next at
+0x60): skipped when +0x68 is set or the class (+0x6c) is 5 (the backdrop); its middle (+0x84 through +0x18's matrix,
0x4525c0) into view space (0x43d2d0) and culled by 0x43d180 with radius +0x90; 0x47dc70(e, 0) must return 1; the
model (+0x5c) needs 3 or more vertices and a face list. M = 0x4527c0(e's matrix, camera +0x40); the vertices through
M (0x452740 into 0x58dcb0); for each face (+0x30 next): 0x452890(face plane +0xc, M) - the plane's normal through M's
rows and d - n . position - and the face is skipped when the result's x is above 0; a record (0x48e060) of type 1,
n = face +4 corners, kind 0xf4 when option 0x5e14d3 is on (else 0); with kind bit 4 the texture 0x47c320(e, face
+0x20), or without one the colour face +8 and kind & ~0x14; each corner (16 bytes from face +0x40: vertex, ?, u, v)
gets its view-space point, u, v and the shade min(1, max(0, 0x43a0c0() x strength 0x5e0464) x haze(its depth) +
0x43a0b0()); the key is the nearest corner's depth (+0x10) and 0x48db50 files it - as a road polygon, so it leaves
ranges (0x48d0c0) and the shadows and objects over it are painted after it. The class-81 parts (DECOMP "Ground
pads") are the ground list's entities; the port drew them as parts of their structure (a type-6 record), so the
pad's record, nearer than a car's shadow (type 3), painted over the shadow.

**The cockpit's own car (0x424550).** 0x4247ed .. 0x4247f9 compare each world-list entry's address with the followed
object (0x4a8660, set in a cockpit view) and skip it whole - its children with it, so the muzzle flashes that
0x493300 hangs under the gun's muzzle (debris.c) are not drawn in the cockpit either.

## The cockpit's sounds, the damage diagram's components and the mirror's modes (the "cockpit" work) - `hud.c`, `dash.c`, `sfx.c`, `scene.c`

| Address | What it does | In the port |
|---|---|---|
| 0x481c10 (sound part) | after the hands (0x4339d0 in kinds other than 0): in a kind other than 0 and 2 (0x4a8480) and with an object in the followed slot ([0x4a8660] +0), 0x4685d0("ADWIND.WAV" 0x4e935c, it, 0) - a shared loop asked for every frame; in kinds 0 and 2, 0x467770(the name, that object) -> 0x4e923c and, when found, 0x467480 lets it go. 0x481be0 clears 0x4e9238 .. 0x4e9250 and sets the glance state 0x4e9254 = 2 | `dash.c` cockpit_sounds |
| 0x4765d0(name, part, 0) | the dashboard's sounds: nothing without the part, or when its root (0x42e6b0) lacks entity flag 0x10 (the player's car); else 0x467260(name, part, 0, 0) - which adds 20 to the priority by that same root flag | `sfx.c` sfx_dashboard (at the player's car) |
| 0x425e50 (from 0x426b60's first call, latch 0x54fa10) | the damage diagram's scales: armour +0x158 .. +0x164 and chassis +0x168 .. +0x174 as 100 / value (0x54f940 .., 0x54f9b8 ..); the components 100 / the maximum their getter gives: engine +0x3c4 0x42f480 -> 0x54f8cc, suspension +0x3c8 0x430650 -> 0x550170, brakes +0x3cc 0x4304a0 -> 0x54fa08, tyres +0x3b8 / +0x3bc / +0x3a8 / +0x3ac (wheel slots 4, 5, 0, 1) 0x42fd90 -> 0x54f890, 0x54fa0c, 0x54f8c8, 0x54fa14 | `hud.c` systems (comp_scale) |
| 0x42f480, 0x430650 (record +0, +4), 0x4304a0, 0x42fd90 (record +4, +8) (component, &hp, &max) | the hit points and the maximum from the class record (+0x70); 300 / 300 with no record; nothing written for no component | `wreck_components` |
| 0x4274d0 (from 0x426b60 every frame) | with the zsy panel part (vehicle +0x424): each component's ftol(hp x scale + 0.5) against five rows (24 bytes, name[16], lo, hi) - engine 0x4d46e8, suspension 0x4d4760, brakes 0x4d47d8, every tyre 0x4d4850 (`3tire_off` 100, `_grn` 67 - 99, `_ylw` 34 - 66, `_red` 1 - 33, `_drk` 0; the leading "3" skipped at hi-res, 0x4d4b8c) - outer loop the rows, inner the seven parts; a part whose state differs from the last drawn (0x54fa20 .. 0x54fa38) gets the row's piece at its place (0x4d4228 engine, 0x4d4238 suspen, 0x4d4248 brakes, 0x4d4258 rrtire, 0x4d4268 rltire, 0x4d4278 frtire, 0x4d4288 fltire) by 0x481420(part, zsy panel 0x4d48e2 + 13 x 0x4d4b8c, place, piece, 0x550110); entering row 4 also 0x4765d0("CWSTAT.WAV" 0x4d5280, part) and the part's voice: engine "GDSGC21.WAV" 0x4d52b0, suspension "GDSGC24.WAV" 0x4d52a4, brakes "GDSGC23.WAV" 0x4d5298, each tyre "GDSGC22.WAV" 0x4d528c | `hud.c` systems |
| 0x427090 | the armour and chassis the same way (places 0x4d41a8 .., rows 0x4d4328 .., last drawn 0x550180 ..; through 0x550140), with CWSTAT.WAV alone on entering `_drk` (0x4271ea ..) | `hud.c` systems (the sound added) |
| 0x4208f0 (sounds) | 0x420978: returns unless the kind 0x4a8480 is 0 (the radar camera's branch before it). The sweep's angles: a = +0xc x 2 pi / +4 less 2 pi past pi; b = +8 x the same less 2 pi when a is negative (an integer test of a's bits, 0x420e57), otherwise less 2 pi only past pi; a blip whose atan2(x, z) lies in b .. a and is not the target: row 0 and 0x4765d0("CRADAR.WAV" 0x4d3af4, the radar entity +0x7c) (0x420f61); the no-target path walks the list only when the picture has pixels (+0x90 = descriptor +0x80's +0x10). After the walk: a vehicle (or the target) listed -> `radled_1` and, when 0x4d3aa0 is clear, 0x4765d0("CGROWL.WAV" 0x4d3b00, the radar part), 0x4d3aa0 = 1; none -> `radled_2`, 0x4d3aa0 = 0 (0x41fbc0 clears it). The free-running path does all this only on the frames the sweep steps | `hud.c` radar_follow (the angle rule: before, the frame before's angle was wrapped alone, so the step across pi lit nothing) |
| 0x471040 | eax = 0x5e2a80 when 0x4dd928 is set, else 0 - the 2D dashboard's ninth piece (0x4279c0) | `hud_mirror` from `dash_draw` |
| 0x471390 (modes) | after the option (0x5e14dd), the surface (0x5e2b18, +0x28) and 0x4dd928: the followed slot (0x423fc0 if none), the camera 0x5e2ae0 from 0x4715d0, 0x439390(surface, 0xea); byte 1: 0x5f31a4 = -10, 0x5f319c = 500, 0x424550, 0x46c5e0, 0x46e950, 0x46d3d0, 0x48d820(cam, 0), 0x427db0(cam, 1); any other: 0x407480(cam), 0x48e8d0, 0x491180, 0x46d3d0, 0x424550, 0x46c5e0, 0x46e950, 0x407b40(cam, 0xef, 0x5e14d1 ? 2 : 1), 0x48d820(cam, 1), 0x427db0(cam, 1); then the blit (above). 0x424550 and 0x46c5e0 / 0x46e950 are called only from here and the radar camera 0x4210b0; 0x42edc0 (the ground scatter) only from 0x407550 | `dash.c` mirror_draw, `scene_draw_objects` |

The dashboard's parts and the damage states: 0x47dc70(child, 4) picks the part's model for detail 4 at its state
(VGEO group 16 + state, 0x485b80); in all 31 VDFs with cockpit parts (class 29 or 34 in group 16) groups 16, 17 and 18
name the same models and group 19 (the hulk) none, so there is no cracked or broken dashboard art: what the
dashboard shows of damage is the zsy panel above. I76.EXE names no crack or glass picture.

## The car carried between T.R.I.P. missions (I76.EXE / I76SHELL.DLL; the "carry" work) - `vsf.c`, `vsffile.c`, `shell.c`

Corrections to "The shell between T.R.I.P. missions": 0x488e60 is the field salvage from the mission's .FSI, not the
car saved; 0x48c290 (after 0x4878b0) only registers "vehscn.vsf" in the addon file list.

| Address | What it does | In the port |
|---|---|---|
| I76.EXE 0x484410 | a mission's name: 0x606e24 = 1 for "m", 2 for "t" (3 letters + ".msn"), 0x606e20 = its number | `trip_number` |
| 0x4025ba .. 0x402644 | a won mission, not "t04" (strncmp 3): 0x58dc84 = "t12"; 0x488e60(mission); 0x4878b0("addon", "vehscn.vsf") | `vsf_mission_won` (tools after a won mission) |
| 0x488e60 | salvage management on (0x5e14e4 & 2 clear): "<mission>.fsi", lines of up to 255 (0x453a70); '#' lines out, the rest cut at the first space (0x496df0(c, 8)), 0x488a40(line, -1, 1) | as read |
| 0x488950 (car) | from 0x429eb0 / 0x42ac90 / 0x42c580 when the dead car is not the player's (0x42e620): 0x4883f0 dump, records 0 .. 0x12 with a value above 0 and a name not "null": 0x488a40(name + .wdf / .gdf / "" (table 0x488a2c), value, 0) | `vsf_car_died` from wreck.c's car_died |
| 0x488a40 (name, cond, kind) | off with 0x5e14e4 & 2; kind by extension .wdf 0 / .gdf 1, else "eng" 2, "sus" 3, "bra" 4, "spc" 5 ("Unknown Salvage type %s found"); wheels' first 7 characters "wauto_0"; 0x489120(name, kind, 0x606e20 + 1, 0x606e24); appended to kind's node of 0x4e9c24 (made in first-met order): 0x1c bytes {next, name[16], +0x14 cond, +0x18 kind} | `salvage_add` |
| 0x489120 | table 0x4ea8f0 {records (28 bytes: name, +0x10 first mission in mode 2, +0x14 in mode 3, +0x18 1 = the kind's lowest), compare offset, count}: kinds 0 (+7: a 1, b 3, c 7, d 11), 1 (39 .gdf), 2 eng / 3 sus / 4 bra (+3: 01 - 04), 5 spc (+3); the first record matching; walking back to a lowest one, the first allowed (first mission <= the number) replaces the name; no match: refused | `allowed`, the table as data |
| 0x4883f0 (vehicle, out) | 96 records of 0x60 (+0x40 value, +0x44 second, +0x50 mount, +0x58 name "null"): 0 - 5 wheels (+0x3a8 .., 0x42fd90 +4), 7 engine (+0x3c4, 0x42f480 +0, "eng%02d" row + 1), 8 suspension (+0x3c8, 0x430650 +0, "sus"), 9 brakes (+0x3cc, 0x4304a0 +4, "bra"), 0xa - 0x10 weapons (0x454f80 / 0x4551d0: W+0xc, W+0x18, the mount), 0x11 - 0x13 add-ons (+0x3ec .. +0x3f4 present: 1; "spc%02d"), 0x40 - 0x4f from +0x138, 0x50 - 0x5f from +0x148 (16 dwords each). The player's car (0x42e620): components / 4.0, armour / 2.0 (ftol) | `dump_car` |
| 0x4878b0 (folder, file) | mode 2 only (0x606e24); VCST (0x4c: fname + ".vcf", records 7 / 9 / 8 at +0x3d / +0x41 / +0x45, 0x11 - 0x13 bytes at +0x49, records 0x40 and 0x50 both to +0x0d), WLST (records 0 - 5), WPST {+0x50, +0x40, +0x44} for weapon records with a name (last first), then 0x488db0 (SALV 24 bytes per item, kind by kind, then EXIT; nothing for "t12") | `vsf_mission_won`, `vsf_build(.., 0, ..)` |
| 0x4848d0 / 0x484980 / 0x484a30 | a BWD2 file opened ("BWD2" 8, "REV" 12 = 2), a chunk (tag byte-swapped: "VCST", "WLST", "WPST", "SALV", "EXIT"; size + 8), closed | `vsf_build` |
| 0x485030 (tail) | mode 2: after the .VCF, "<car>.vsf" if it exists (0x4928c0) through 0x4e9ff8: VCST 0x487570, WLST 0x487730, WPST 0x487810, SALV and ECNK none | `vsf_load` from game_new_car |
| 0x487570 | VCST: a name other than the car's prints 0x4eaa9c; +0x0d -> +0x138 and +0x158, +0x1d -> +0x148 and +0x168, engine +0x3d -> its record +0, brakes +0x41 -> +4, suspension +0x45 -> +0, +0x2d .. velocity (+0xbc, speed +0xac), +0x39 -> entity +0x48 | the components; armour / velocity / height not (ASSUMPTIONS) |
| 0x487730 / 0x487810 | WLST: each fitted wheel's record +4; WPST: 0x4552a0(car, mount, ammunition (-1 kept), hit points) | `wreck_component_set`, `combat_weapon_set` |
| 0x48b420 / 0x487710 / 0x4877e0 / 0x487840 / 0x487880 | the shell's read: a 0xc0 buffer (VCST +0, WLST +0x4c, WPST from +0x64, count +0xbc), SALV to the callback; copied to the shell's 0x101098e0: +0 engine, +4 brakes, +8 suspension, +0xc .. +0x20 wheels, +0x24 mounts, +0x9c conditions, +0x114 the add-on bytes, +0x118 / +0x128 armour / chassis | `vsf_parse`, `vsf_read_shell` |
| 0x48b540 / 0x48b700 / 0x487c90 | the shell's write: VCST name fname + ".vcf", velocity / height 0, +0x0d and +0x1d both from +0x118; WPST {mount, cond, -1} last first, those with cond -1 left out; EXIT | `vsf_build(.., 1, ..)`, `vsf_write_shell` |
| 0x1001fdf0 / 0x1001fe10 | SALV: a node at the list's end (where 4) for the catalogue record whose +0x3b is the name; condition as given, or (-1, kind 1) rand() % 100 < 5 full, < 30 full x 3 / 4, < 50 full / 4, else full / 2; else full | `part_new` |
| 0x10020fb0 / 0x10021370 | the conditions onto / from the car record's parts: types 2, 4, 3, the wheels (+0xc, +0x10, then six: +0x14 .. +0x20, four: +0x1c / +0x20), the weapons by mount; armour / chassis 0x1008ba68 / 0x1008ba50 | `vsf_read_shell` / `vsf_write_shell` |
| 0x100206a0 / 0x10020070 | the record's armour (+0x7fc) / chassis (+0x80c) into 0x1008ba68 / 0x1008ba50; NEW TRIP's sets 0x101099f8 / 0x10109a08 from 0x1008ba74 / 0x1008ba5c only | `car_parts`; ASSUMPTIONS |
| 0x1001cc10 / 0x1001c7a0 | user.rpr: u32 count, u32 in repair, per part a 32-byte node + 84-byte record; after a won mission (the outcome 1) the first ones (in repair) come back whole (+0xc = record +0x4c) into the van (+0x10 = 2); then six lists | `van_add` / `van_keep` (in memory) |
| 0x1000eb00 | the PARTS box: a press right of x1 - 12; line 0 / 1 / 2 -> 0x1000d6d0(DATABASE 36, frame 0 / 1 / 2, ENGINES / SUSPENSIONS / BRAKES list, hot records 0x1005f828 / 38, 0x1005f8a8 / b8, 0x1005f888 / 98); 3 + -> 0x10007930 (tires) | `parts_picker` |
| 0x1000d6d0 / 0x1000d4c0 | the picker at (0xea, 240 - h / 2), 172 x h (0x1005f8c8: 136, 136, 152, 252, 252, 220); shadows; the list's parts with bars and "{ %s" / "| %s" / "} %s" at (x + x0 + 3, y + y0 + 1 + line x 0x1006af60) in font 69; a press in the list: the PARTS line's part to the van (2), the picked one into the car (1), out of the repair order; CANCEL; closing restores (x, y, w + 10, h + 10) | `pick_draw`, `pick_frame` |
| 0x1000e7d0 / 0x1000da90 / 0x1000ed10 / 0x1000e640 | SELECT REPAIRS (481 < x < 605, 240 < y < 259 in box 4): frame 6 at (16, 96) 608 x 288, hot records 0x1005f908 .. 0x1005f9b0 (6 lists, DONE, CANCEL); a list's line: not whole -> into repair (old +0x10 kept at +0x18) if the time (0x10008190: weight 0x1005cbc0[type] x 3 / 2 / 1 by thirds of full) stays within 32 (0x1006b328 from 0x10003c80); in repair -> back; DONE: the repair order 0x1005c904 = those in repair, 0x10006f50 empties their PARTS lines; CANCEL: +0x18 back | `repair_picker`, `pick_frame`, `repair_cost` |
| 0x100064a0 | the REPAIR ORDER box (0x1005cac0: 450 .. 616, 48 .. 263): cleared, ten lines from 0x1006b0f8 at (x0 + 1, y0 + line + 2), bars, names; 0x10010e70(time / 2) | `repair_order_draw` (no time bar) |
| 0x10006320 | the form's PARTS / SPCL. lines' bars | `repair_draw` |
| 0x100337c0 / 0x10033880 (0xc00d) | the car before mission 17: DATABASE 27, shapes 64, hot list 0x10066b60 (4 records), highlight places 0x10066bb0; a press: I76PLYR.DEF, vcgcourf / vgoonf / vstankf / vhelif.vcf into the record, the catalogue, addon\vehscn.vcf, vehscn.vsf, the block's car -> 0xc010 | `car_choice`, `car_choice_frame` |
| I76.EXE 0x4015cb / 0x40169c | introf01.smk, then credf01.smk, each through 0x44ed90 until 0x44ed50 says it ended (WM_QUIT ends the program) | `tools/i76.c` |

## The drivers' clear line and the other cars' radar targets, landed (aiclear2) - `ai_combat.c`, `ai.c`, `ai_aim.c`

Both were read before (t0913, aimtests) and held back because they change the fights; aiclear2 lands them as the
original has them (ported from the aiclear work on 0.16.0, re-read against the disassembly on 0.17.0). The scripts'
runs are not re-tuned here (CHANGELOG "aiclear2").

| address | what it does | port |
|---|---|---|
| 0x413570 (car, target) | p = 0x4223e0(car), q = 0x4223e0(target) (the bounding spheres' centres), both + 1.5 in y (0x4a53a8). The ground: 0x45cfd0(a copy of the car's entity from +0x18 with its position y + 1.5 (0x4a53b0, a double), q) - from the car's *origin*, not p; a hit refuses. Then v = (q - p) x 0x450e60 (1 / dt) and, for each object of the collision lists (0x46b1e0 / 0x46b230: 0x57717c then 0x577180) that 0x42e570 does not call a vehicle (classes 1, 8, 9) and that is not the target: its record's sphere (0x471b30: 0x4240e0's centre, 0x425be0's velocity) with radius [+0x10] + 3 (0x4a53b8) against the point p moving at v for dt (0x46a1d0, the frame's time from 0x450e50), then 0x476610(p, v, the record, ..., grow 3.0 = 0x40400000, faces 0); the first hit refuses. 1: clear | `line_clear` (the objects through `ai_line_object`, ai.c) |
| 0x42e570 (entity) | 1 for classes 1, 8 and 9 (+0x6c), else 0 (0 for no entity) | (in `line_clear`) |
| 0x46b1e0 / 0x46b230 | the first / next list node of the moving list 0x57717c, then the fixed list 0x577180 (cursor 0x57716c, which list 0x577174); the node's +8 is the record handed back, whose +0 is the entity (0x4136e8) and +0x10 the sphere's radius (0x413707) | the port's solid entities (ASSUMPTIONS "ai.c object lists") |
| 0x471b30 (record) | 0x425be0(entity) (velocity) and 0x4240e0(entity) (sphere centre) into one 0x18-byte point-and-velocity | `sphere_of`, `motion_of` |
| 0x420170 (car, radar record) | (re-read for aiclear2; as in "The aim tests by family") no player's car (0x423fc0): nothing. Class 8: the player's car unless destroyed (flag 0x200) or jammed (0x421e30); any other class: the driver's (+0x70 -> +0x108) +0xa9b4 refreshed by 0x41f890 unless jammed. Not tied to the camera: 0x425b00 calls it for every radar every frame, near or far (0.17.0's far step does not touch it) | `aia_radar_tick`, every tick |
| 0x421ba0 (car) | the radar target: vehicle +0x434 (the radar entity) -> its record +0x54 -> [+0] (for a computer car, 0x420170's pointer to the driver's +0xa9b4, so the driver's current order target) unless its handle word +8 is not 0 | `proj_radar_target` |

The ground test's segment runs from the car's origin, the objects' from its sphere centre; the port had both from
the origins and the target's origin. The objects' test is the one 0x4158c0 makes for the buildings ahead (ai.c
`point_hits`: kind 3 parts by their sphere + grow, poles and signs on the sphere, the rest on the part's box grown,
faces never), so `ai_line_object` shares it.

### Which cars have a radar (aiclear2)

| address | what it does | port |
|---|---|---|
| 0x494790 (part record, ...) | making a model part's entity (from the part walkers 0x493ed0 and others): with its flag argument set, 0x425700(entity, record +0x5c) - the part's class (VDF/SDF part record +92) is the entity's class and puts it on 0x425b00's list | `def_part.cls` |
| 0x4d3c20 row 15 | class 0x22 (34): record maker 0x41ff50 (the 0xb0-byte radar record), set-up 0x41fff0, frame 0x4202d0 | - |
| 0x41fff0 (radar entity) | +0x78 = 0x42e6b0(entity) (the vehicle it hangs under), +0x7c = itself; the vehicle's record +0x434 = the radar entity; for the player's car also the HUD's radar (0x482ea0, 0x47e8b0 with 0x4208f0) | `game_entity.has_radar` (car_setup: a class-34 part in the VDF's group 0) |
| 0x421ba0 (car) | record +0x434 0 (no radar entity): 0 - no radar target, so a turret rests (turret.c 0x455560) and a radar missile flies straight; else +0x70 -> +0x54 -> [+0] unless its word +8 is not 0 | `aia_radar_tick` leaves a car without one at -1 |

So a car without a class-34 part has no radar record at all: 0x4202d0 / 0x420170 never run for it and its turrets
never aim. On the disc that is vdillo1 (varmdilo.vdf, the Armadillo) and the trailers (vxcargo, vxtanker, no .VCF);
no mission's .MSN and no melee list names vdillo1, so no run changes from it. The player's car is left to radar.c
(every car the player can drive has the part).

## T12's turrets and Disco (the "rt2" work; script only, no code rebuilt)

Read from t12.msn's script with `i76tool <dir> fsm t12` (entity numbers are the script's; v = script variable):
- **Machines 25 - 27** (start 4012; entities 13, 14, 15 = gun1 sp1turr, gun2 c3turr, gun3 flm4turr): setArtillery(0)
  at once; then, until the turret is dead: v43 == 1 (the copter dead, machine 8) starts a timer and 15 s later
  setArtillery(1); v48 == 1 (speedy's failure flag) or v54 == 1 sets it at once; isAttacked with whoShot == the player
  sets it and v54 = 1, waking the other two.
- **Machine 3** (start 2991; entity 2 = DISCO, t12fp03, placed at 3352, 47938): sit until v43; then setSkill,
  setAgg(3), teleport onto path 18 (at 270; it lands at 3790, 46895 by the gate "nostro"), sit 13 s, attack the
  player; dead at any point: v53 = 1 and success(3). Machine 32 (start 4274, entity 9 = speedy) is alike but with
  teleportOffset (0, 270, 2000, 0) before its 13 s and attack (not traced further).
- In the port the player's car stands still for the 13 s after the copter dies (until objective 2, 278.0 s when the
  copter dies at 265.5 s); machine 20 (start 3646, among its arguments v43) has pushCam / popCam - presumably that
  cut-away. Not traced further (a harness observation only).

## The rest of the build and repair form, user.mel, the channel list (I76SHELL.DLL; the "fidshell" work) - `shell.c`

Corrections: the form's hot list in a T.R.I.P. has no record 8 (the vehicle's name: 0x10005ca0 takes 0x1005cb40 out,
0x10005d52), so the name is not edited there; 0x10034c60 (the car choice's and the scrolled lists' hit) is strict (x0
< x < x1, y0 < y < y1) and returns the record's id; the form's line lists hold capacity +0 / count +4 / array +8
(0x10034920), and 0x10006320 walks the capacity.

| Address | What it does | In the port |
|---|---|---|
| 0x100043d0 (cases) | the form's frame: 0 PARTS -> 0x1000eb00; 1 the weapons box (0x1005ca60, list 0x1005c908): x < 0xfe the line's part to the van (+0x10 = 2, even the placeholder) and, when its code (+0x2e) is not "null", the line = the placeholder 0x1005c920 (type 7); x >= 0xfe and a line there: 0x10007590(line, 1); 2 the droppers' box (0x1005ca80, 0x1005c90c): the same without the +0x10 = 2, 0x10007590(line, 2); 3 SPCL. (0x1005c910): x < 0xfe as 1 (type 0xc), else 0x1000f310; 4 REPAIR ORDER: SELECT REPAIRS (481 < x < 605, 240 < y < 259) 0x1000e7d0, else 0x10007040 and 0x100064a0 when it answers 1; 5 DEFENSE 0x1001ee50 / 0x1001eec0 / 0x100065e0; 6 nothing; 7 FIELD SALVAGE; 8 the name (melee only); 9 DONE; 11 SAVE BOOKMARK | `repair_frame`, `form_press` |
| 0x10005ca0 / 0x10005ba0 | the form's start / refresh: 0x10006c20; the hot list from 0x1005ca40 .. 0x1005cb60 (+ 0x1005cba0, less 0x1005cb40 in a T.R.I.P.; 0x1005cb80 in a melee); line lists PARTS 7, weapons 6, droppers 4, SPCL. 3; the weapons box's y1 = 165 + (Fwd + Top + Rear) x line, the droppers' y0 / y1 under it; the lines filled by the callbacks 0x1006b0ac / 0x1006b238 / 0x1006b128 (refresh 0x1006b04c / 0x1006b12c / 0x1006b1b0) - the T.R.I.P.'s set by the salvage screen's ACCEPT (0x10035760: 0x10036ec0, 0x10036fc0, 0x10037910, 0x10037400, 0x100374b0, 0x10037960), the melee's by 0x100136c7 (0x10018ba0 ...) | `repair_form` -> `form_hardpoints` |
| 0x10006c20, 0x10006110, 0x10006bd0 | the weapons labels from the car record's hardpoints (+0x864 count, +0x868 {mount, side, type}): type 1 / 3 "#n Top" (0x1006b100), 2 / 5 side 1 "#n Fwd" (0x1006b208), side 2 "#n Rear" (0x1006af40), 4 "#n Dropper" (0x1006b0b0); mounts Fwd, Top, Rear at 0x1006b2a8 (0x10006bd0: a mount's line, else count - 1). Drawn at (x0 - 0x4b, y + 3) in font 71 with the arrow at (0xfe, y), Fwd, Top, Rear, Dropper from y0 + 1; then "Hand" (x0 - 0x4b, 0xff) font 71 and ".45 CAL" (0x6c, 0xfb) font 69 | `form_hardpoints`, `weapons_draw` |
| I76.EXE 0x489cf0 (weapons) | one part record per HLOC hardpoint in order: type by the hardpoint's (4 -> 8, 6 -> 10 / 9 by side 3 / 4 - else "ERROR weapon has handgun class", 3 -> 11, else 7), +0x14 / +0x18 the record's words, name the weapon's or "EMPTY" (0x4eacfc), mount at +0x784; the hardpoints {mount, side, type} at +0x868 | `car_parts` (slot = mount) |
| 0x10036fc0 | the T.R.I.P.'s weapons lines: per record part of type 6 / 7 / 11 (0x1001c690) the WEAPONS list's first node of its name in the car not yet on a line, at 0x10006bd0(mount) (the placeholder when "EMPTY" or none); type 8 (0x1001c6b0) likewise appended to the droppers; then the WEAPONS list split: catalogue type 8 to 0x1005c918 in order, the rest to 0x1005c914 by 0x1001bb40 | `weapon_on`, `ls_open` |
| 0x10037910 / 0x10037960 | SPCL. lines = the SPECIALS list's first three when in the car, else the placeholder; refresh: a line whose node left the list becomes the placeholder | `form_parts` (slot = line) |
| 0x10006320 / 0x100063e0 | a line box drawn: its place (x0, y0, x1 - x0 - 0xe, y1 - y0 + 1) from the picture; each line's bar (0x10036600) and catalogue name at (x0 + 1, y0 + 2 + line) font 69 (0x10006320: every line of the capacity, empty ones too; 0x100063e0: the count, non-empty only) | `weapons_draw` |
| 0x100064a0, 0x10010e70 | REPAIR ORDER: from 0x1006b0f8 at most ten nodes of 0x1005c904, their times (weight 0x1005cbc0[type] x 3 / 2 / 1) summed, at most 32, halved -> 0x10010e70: frame t of DATABASE 63 (0x1005fb50, 0x10010fe0) at (0x26a, 0x30) | `repair_order_draw` |
| 0x10007040 | a REPAIR ORDER press: 0x10036980 with the scroll record 0x1005ca10 ({scroll}, up {0, 450, 468, 48, 64}, down {0, 450, 468, 235, 264}); -3 / -2 move 0x1006b0f8 too; a line's node +0x10 = 2, out of 0x1005c904 | `repair_order_press` |
| 0x10003c80 | (from 0x10012d90 only) the form's state cleared; the placeholder's record 0x1006b250 = "Empty" / "null" / "null"; 0x1006b328 = 32 (the repair limit) | ASSUMPTIONS (the limit) |
| 0x1000f5e0, 0x1000dc30 | the scrolled list: record {x, y, w, h, list x0, y0 (made absolute), lines, scroll, count, pick +0x24, draw +0x28, hot list +0x2c, picked +0x30}; opening draws the shadows (x + 6, y + h, w, 6), (x + w, y + 6, 6, h), the frame (DATABASE 36), keeps the screen (0x1002fa48 -> 0x1006c2e0), scroll = the given if count > it; its frame: a press, the hot record (0x10034c60 from the corner): 0 up / 1 down (while the button is held, Sleep(100) a step: the kept screen back over (x0, y0, w, h), the list drawn), 2 a line below the count (an optional refusal 0x1005f814 first) -> +0x30 and close, 3 close; closing: (x, y, w + 10, h + 10) from the picture, +0x24 | `ls_open`, `ls_frame`, `ls_close` |
| 0x10007930 / 0x100076c0 / 0x100077f0 | tires: record 0x1005cc48 (x 234, y 106, 172 x 268, list (17, 48), 11 lines), hot 0x1005cbf8 (18..36 8..24, 18..36 235..251, 17..155 48..231, 88..158 241..257), frame 10, the WHEELS list, scroll 0x1006b120; pick: +0x10 = 1, off any PARTS line 3 - 7, the line's old node +0x10 = 2, out of the repair order, 0x1006b204 = 1, 0x10006780; draw: bar and "{ %s" / "| %s" / "} %s" at (x0, y) | `ls_*` (LS_TIRES) |
| 0x10007590 / 0x10007120 / 0x10007220 / 0x10007360 / 0x10007450 | weapons (kind 1: 0x1005c914) and droppers (2: 0x1005c918): the same record, frame 8, scroll 0x1006b1f8; the picks as the tires' on the weapons / droppers lines | `ls_*` |
| 0x1000f310 / 0x1000f0b0 | specials: x > x1 - 12 -> 0x1000d6d0(frame 5, the SPECIALS list, hot 0x1005f848 {13, 158, 29, 182}, 0x1005f858 {89, 158, 194, 208}), +0x10 = the SPCL. line; a pick: "Empty" refused; the line's node +0x10 = 2; the picked one off its line, or the first line of its name emptied (+0x10 = 2); on the line, +0x10 = 1 (not out of the repair order) | `specials_pick`, `specials_frame` |
| 0x10007d70 (turrets) | after the wheels: along the weapons lines, catalogue +0x22 == 11: a second -> note 0x1a; one whose mount's hardpoint record (+0x868 + mount x 12 + 8) is not type 1 -> note 0x1c | `turret_note` |
| I76.EXE 0x489930 | a weapon's catalogue record from its GDF (GDFC = the record + 0x14): +0 name, +0x2e code (GDFC +0x38), +0x3b the file, +0x4c GDFC +0x30, +0x50 GDFC +0x34 (float); family (+0x10) 1 -> type 9, +0x22 = 10; 2 - 5 -> 7, +0x22 = 11 when the index (+0x14) >= 10; 6 -> 8; else an error and exit | `gdf_kind` |
| 0x100065e0 | the total weight: "%d LBS" at (0x21a, 0x1a4), see ASSUMPTIONS | not rebuilt |
| 0x1002c470 / 0x1002c3b0 | user.mel (80 bytes): +0 the list entry 0x1006cbe4, +4 the car (the record's +0x38), +8 the variant (0x1006c79c), +0xc the slots (0x1008a524; reset after reading), +0x10 char[32] the entry's name (0x1006c7c0), +0x30 char[32] the driver (0x1008a500); the reader copies +0x34 to 0x1006c750 (a name 0x100298b8 takes in the network set-ups). Read by 0x10012d90 at every entry of the set-up (none: "Unnamed", entry 0, variant 1, car 0, "The Crater"); written at 0x1001544f when the set-up is left other than by CANCEL (an instant melee's driver = slot 0's name first) | `mel_read`, `mel_write` |
| 0x1000c020 / 0x1000af20 | Control Configuration's left click: the channel list from the game's device objects, ASSUMPTIONS ("ctlcfg.c channel list") | not rebuilt |

# Changelog

## 0.18.0 - the computer drivers fight as the original's do; the picture without a depth buffer

Toward 100 % of the original. Still a very early work in progress (README).

- The drivers' clear line before firing (0x413570: every structure class, sphere + 3, shape grown by 3) and every
  car's radar target (0x420170; a car has a radar exactly when its .VDF has a class-34 part) are in. Turrets on
  computer cars now track their targets and their radar missiles home: the enemies hit about twice as hard.
- The picture is painted as the original paints it: no depth buffer while the buckets paint, the bucket links
  (a car's faces drawn in the face tree of the structure it touches), junction plates drawn as ground, headlight
  masks brightening the ground through 0x5af150, the guns' detail levels, guns thrown off wrecks, effects' and muzzle
  flashes' night lights, radar frame 30, the mirror and radar camera filing objects as 0x424550 does.
- The build and repair form: the weapons and droppers boxes, the tires / weapons / specials pickers, taking parts
  off, the repair order and REPAIR TIME bar, DONE's turret checks; the car written for the game carries fitted
  weapons and specials; user.mel for the melee set-up.
- Headless runs re-tuned for the harder enemies: 22 of 24 win. T03, T12, T15, S02 with the mission's own car;
  T07, T10, T11, T13, T14, T17, S01, S03, S04, S05 only with turret salvage put on the player's car by the test
  harness (marked LAST RESORT in the scripts - the game is unchanged). S06 and S07 are not won.

## fidshell - the build and repair form's boxes and pickers, the repair order, user.mel

- **The form's weapons and droppers boxes** (0x10006c20, 0x10006110, 0x10036fc0, 0x10006320, 0x100063e0): the labels
  "#n Fwd / Top / Rear / Dropper" from the car's .VDF hardpoints (HLOC type and side), "Hand" / ".45 CAL", and the
  weapon on each mount; the weapons box's and droppers' places as 0x10005ca0 makes them.
- **The pickers**: tires (0x10007930), weapons and droppers (0x10007590) through the scrolled list 0x1000f5e0 /
  0x1000dc30 (frames 10 / 8 of DATABASE 36, the screen kept at opening, the arrows), the specials (0x1000f310 /
  0x1000f0b0); a press left of a weapons, droppers or SPCL. line's arrow takes its part off (0x100043d0's cases 1 - 3,
  a dropper keeping its +0x10 as the original does). The car handed over is written from the lines: WEPN {mount, .GDF}
  and SPEC chunks, the wheel sets' .WDF names.
- **The repair order** in the order the parts went in (0x1005c904), its arrows and line presses (0x10007040: a part
  back to the van) and the REPAIR TIME bar (0x10010e70: DATABASE 63, the shown lines' times, at most 32, halved).
- DONE's turret checks (0x10007d70: notes 26 / 28). A weapon's catalogue type is the original's (0x489930: 9 hand guns,
  8 droppers, 7 the rest; turrets by GDFC index); a weapon part's slot is its mount. The form's vehicle name is not a
  press in a T.R.I.P. (0x10005d52); press 6 does nothing.
- **user.mel** (0x1002c470 / 0x1002c3b0) read at every entry to the melee set-up (which starts over each time, as
  0x10012d90 does) and written by ENTER AREA, in the save folder.
- Read, not rebuilt (ASSUMPTIONS / DECOMP): the total weight 0x100065e0, the car's damage picture 0x100114d0,
  Control Configuration's channel list 0x1000c020 / 0x1000af20; the repair limit 0x1006b328 is 0 in a T.R.I.P. that
  has not been to the melee set-up (kept at 32 by the port, to be checked).
- Verified: `i76shot -shell` pictures of the form (weapons box on vppt01: #1 Top 30cal mg, #2 Top firerite rkt, #1
  Rear 30cal mg, #1 Dropper oil slick), the tires / weapons / specials pickers, a weapon moved and DONE -> T02 loads
  "[0] oil slick [1] 30cal mg [2] firerite rkt" (i76sim shell); a made vehscn.vsf (damaged parts): SELECT REPAIRS in
  click order, the REPAIR TIME bar, a repair order press; user.mel written (80 bytes) and read back (Air Base).
  scripts/*.sh outputs and T01's objective 1 (165.93 s) byte-identical to the baseline; make check: twelve
  "interpreter errors: 0".

## fidrender - the picture without a depth buffer, the bucket links, the original's mirror, masks and guns

The rendering rows of ASSUMPTIONS.md burnt down against the disassembly (docs/DECOMP.md "The picture without a depth
buffer"). Pictures only: every `scripts/*.sh` output and T01's objective 1 (165.93 s) are byte-identical to 0.18.0-pre.

- **No depth buffer** (`swr.c`): while the buckets paint nothing is depth tested - every record over what is there,
  far to near, as 0x48d820 does. Before, the depth buffer still decided between records.
- **The bucket links** (`bucket.c`, `scene.c`, a hook in `col.c`): 0x48d530 / 0x48d400 / 0x48d820 - a mover whose
  reach overlaps a fixed object's in the broad phase (0x469db0) joins that object's group (20 groups of 8, a table of
  20); its record is not filed, its faces go into the fixed object's face tree at the group's level (0x4356f0), and
  the group's record is painted in the nearest of its own and its members' buckets (filed again, 0x48d8f6, with the
  original's key / index mix). A group whose object is out of view is dropped (0x424fd7).
- **Junction plates** (`scene.c`): an OBJ of class 80, 82 or 83 is not a world object but its first part on the ground
  list (0x494316), drawn as a road polygon by 0x491650 - a car on a junction was painted under the plate.
- **Effects as 0x48cef0 draws them** (`scene_draw_facing`, `fx.c`): level 0, every corner at shade 0.9, faces in
  order. **Flame streams** into the buckets (type 8, nearest corner: 0x46d3d0; `flame_set_sink`). **Muzzle flashes**
  in their car's face tree (`scene_draw_attached`; they are children of the gun, 0x493300).
- **Headlight masks as 0x48cd80 draws them**: faces in order, turned-away ones left out, shade 0.85, kind 0xc4 -
  0x4424e0 through 0x5af150, 0x43b690's sixteen brightening rows (`shadow_bright`), so the beams brighten what they
  fall on instead of the TBL's wash.
- **The 3D dashboard** (`dash.c`, `scene_tree_begin` / `_end`): all its faces in one face tree, painted with no depth
  test (0x435be0).
- **The mirror and the radar camera** (`scene_draw_side`): their objects as 0x424550 files them - no shadows,
  headlight masks or ground scatter; the mirror's option 2 clears to 0xea as option 1 does; the radar camera fills its
  greys first and paints only the objects, effects and smoke (0x4210b0 draws no terrain, roads or sky).
- **The radar's frame 30** (`hud.c`): alone while the radar is off (flag 1 clear or 4), and for the sweep's frame with
  flag 2 (0x4208f0) - neither state is reached by the player's radar in the port yet.
- **The fixed guns' detail levels** (`gunmodel.c`, `scene_object_model_levels`): GGEO groups 0 - 2 for levels 0 - 2,
  level 3 = level 2 (0x493c90 under a class-0x32 parent).
- **Guns thrown off wrecks** (`debris.c` gun_off, `gunmodel_note`): 0x42c580's case 1 - the first weapon component
  from 10 + rand() % 6 on, its gun's models off the car as a piece at 15 along its place (one rand() as before).
- **Night lights**: every effect a point light of 20 (0x4540d0), a muzzle flash one of 25 (0x454940).

Verified: the six regression scripts and T01 compared byte for byte with the 0.18.0-pre binary; `make check` twelve
"interpreter errors: 0"; before / after frames of T01 (town, fight, flamer, cockpit with both mirror modes), T06 by night
(muzzle flashes, masks) and M01 (wrecks) looked at; `scripts/perfbench.sh` within a few percent of before.

## rt1 - T03, T07, T10 and T11 re-tuned for the clear line and the radar targets

The headless runs of T03, T07, T10 and T11 re-tuned for aiclear2's drivers' clear line (0x413570) and the computer cars'
radar targets (0x420170), at 30 frames a second. Harness (scripts) only: no game code and no i76sim code changed. All
four win; T07, T10 and T11 only with the player's 25mm cannon slot given a heavy turret cannon (`-gdf 3 tcheavy.gdf
-turretat 8`, a T.R.I.P. car's salvage) - a LAST RESORT, flagged in each script block: the stock Piranha's fixed guns
hit too little of the turning police and cannot reach the helicopters (each block says what was tried). T01's
objective 1 stays at 165.93 s; T02, T04, T05, T06, T08 and T09 still win (T12 / T13 lose as on the baseline).

| run | before (baseline) | now | what changed |
|---|---|---|---|
| T03 | lost 330.5 s (the attack driver held in the ditch by enemy1 / enemy3; died on its roof) | won 622.9 s (obj 2 225.5, obj 1 299.5, obj 3 607.9) | the keys' gunner takes enemy1 / enemy3 from 61 s (25, lead 175, -aimtest), then the chase again; stock car |
| T07 | lost 212.5 s | won 351.0 s (obj 2 226.1, obj 1 327.2) | + `-gdf 3 tcheavy.gdf -turretat 8` (the rest as before); tcheavy wins with the gunner at 20 - 40, released at 4 - 6 |
| T10 | lost 60.0 s (at the roadblock) | won 505.0 s (obj 1 100.6, obj 2 236.0, obj 3 501.0) | stages: cop1 / cop3 at 80 on road 2, cop4 / cop5 / cop2 at the roadblock from 100, then road 5 at 25 - 30; + tcheavy turret |
| T11 | lost 121.3 s (the helicopters' missiles) | won 733.1 s (obj 1 546.4, obj 2 725.1) | wait on the first bridge 60 - 150 s while a tcheavy turret downs the helicopters; route at 30 from the riverbed's (3412, 48033); after the ramp south by road 0's valley (z 46860) and north at x 3860 instead of past the guns on z 47115 |

T11's win is narrow (the route at 25, 28, 32 or 35 instead of 30 loses); the others won at neighbouring settings too.

## rt2 - T12, T13, T14, T15 and T17 re-tuned for aiclear2

Harness only (`scripts/missions_t09_t13.sh` T12 / T13, `scripts/missions_t14_t17.sh` T14 / T15 / T17); no game or
i76sim code changed. All five win at 30 fps; the other runs in the two scripts are as they were (T09, T16, A01 win;
T10, T11 lose, as on the baseline). T01's objective 1 stays at 165.93 s. Each script block says why it changed.

- **T12** (mission's car and loadout): won at 316.07 s (objectives 244.80, 278.00, 297.93, 314.07). The compound's
  turrets (gun1 sp1turr, fire, 120 a hit; gun2 c3turr, 150) killed the car at 314.5 s with Disco alive. Read from the
  script (docs/DECOMP.md "T12's turrets and Disco"): the turrets wake 15 s after the copter dies (or when one is shot),
  and Disco only comes into play when the copter dies. So the garage door is shot out first, the copter 15 s after
  objective 1, then Disco is met by the gate, out of the turrets' reach (gunner leading 150, holding fire while a
  structure is in the line), and the car runs straight back up road 6 over the ramp.
- **T15** (mission's car and loadout): won at 227.77 s (objective 222.77). The raiders' cars chasing it (7.62 turrets,
  24 a hit) killed it at 220.7 s; the route is driven at 45 instead of 25 (42, 45, 46, 50 win; at 30, 35, 44, 48, 55
  the car died, at 40 it stuck on the far side of the canyon).
- **T13, T14, T17 - LAST RESORT, other weapons on the player's car** (a T.R.I.P. car's turret salvage, `-gdf` and
  `-turretat`, as aiclear's T05 / T07 / T10 / T17 had it). The stock Piranha lost every run tried: T13 about 40 gunner
  settings (best: dead at 755 s, four raiders left), T14 about 40 (the car dead by 31 - 61 s or the van by 26 - 84 s),
  T17 about 70 (dead at 41 - 107 s; Malocchio killed once).
  - T13: a heavy turret cannon (tcheavy) in the 25mm cannon's slot on the gunner's mark, aiclear's gunner settings
    (lead 120, -aimground, closing at 8, cone 0.2), holding 30, firing within 300: won at 413.80 s.
  - T14: the same turret, firing within 300, nearest mark first; after cop3 / cop2 the car drives at 60 ahead of the
    van to cop7 / cop6 (they shot the van at 226 - 246 s while the gunner closed at 8 behind it): won at 341.63 s
    (objectives 50.00, 320.87).
  - T17: aiclear's salvage command (Cherub missile and heavy cannon turrets, released at 14): won at 239.30 s
    (Malocchio dead 38.43 s).

## aiclear2 - the drivers' clear line and the other cars' radar targets, as the original has them

The aiclear work (done on 0.16.0) ported onto 0.17.0 and re-read against the disassembly: the drivers' clear line
before they fire (0x413570) and the radar targets of every car but the player's (0x420170) are in the game. The
scripts' runs are NOT re-tuned here (that follows separately): of the 24 headless runs 8 win (T02, T04, T05, T06,
T08, T09, T16, A01) against 23 on 0.17.0 (S05 lost there already). T01's objective 1 stays at 165.93 s.

- **0x413570, the drivers' clear line** (`ai_combat.c` `line_clear`, new `ai.c` `ai_line_object`): the ground test
  runs from 1.5 above the car's *origin* to 1.5 above the target's bounding-sphere centre (0x4223e0; the port had the
  target's origin); then every object of the collision lists but classes 1 / 8 / 9 (0x42e570) and the target - not
  only structure classes 2, 7, 10 - is tested against the point moving from 1.5 above the car's sphere centre to the
  target's over one frame: its bounding sphere + 3 (0x41370a, 0x46a1d0), then its shape grown by 3 with faces off
  (0x476610, as 0x4158c0's buildings-ahead test already had it in `ai.c`). `combat_blocked` is left for the harness.
  docs/DECOMP.md "The drivers' clear line and the other cars' radar targets, landed (aiclear2)".
- **0x420170, the other cars' radar targets** (`ai_aim.c`, rebuilt in aimtests and held back behind i76sim -radars)
  runs every frame: a driver's turrets turn to its order target, a class-8 object's to the player's car, and their
  radar missiles home. It does not depend on the camera, so 0.17.0's far step (far.c) leaves it alone.
  Only a car whose .VDF has a class-34 part has a radar (0x494790 -> 0x425700 makes the part a class-34 entity;
  0x41fff0 hangs it on the vehicle's +0x434, which 0x421ba0 reads): `game_entity.has_radar`, set in car_setup. A car
  without one keeps no radar target (its turrets rest). On the disc only the Armadillo (vdillo1 / varmdilo.vdf) and
  the trailers lack the part, and no mission uses them, so no run changes from this.
- **i76sim** (harness): a summary line "computer shooters: clear line asked / refused; trigger pulls, shots, hits,
  damage dealt"; `-noradars` (without 0x420170; -radars is still taken); `-turretat mask` - the car nearest the
  gunner's mark is the player's radar target (its turret weapons turn to it, turret.c) and the weapons in mask fire
  whenever their shot would meet it (combat_sweep, as -aimtest), wherever the nose points; `-turretnames "a,b"` - the
  turret's mark is the nearest live one of these instead, whatever the keys are doing. With -gdf they give the
  player's car turret weapons (the salvage a T.R.I.P. car carries by the later missions).
- **The scripts' runs, unchanged commands** (0.17.0 / the clear line alone, -noradars / both):

  | lost with both | T03, T07, T10 - T15, T17, S01 - S07 (16; S05 was lost on 0.17.0 already) |
  |---|---|
  | lost with the clear line alone | T03, T05, S01, S03, S04, S05, S07 |
  | so lost by the radar targets | T07, T10 - T15, T17, S02, S06 (T05 wins with both, loses with the clear line alone) |

## 0.17.0 - the car carried between missions, guns on cars, the coarse step, better sound

Six pieces of work done side by side and merged (below). Still a very early work in progress (README).

- The T.R.I.P.'s car is carried between missions as the original carries it (vehscn.vsf: component damage, ammunition,
  field salvage from the mission and from wrecks); the van, repairs and installing engines, suspension and brakes in
  the build and repair form; the car choice before mission 17; the start-up movies.
- Every car's fixed guns are drawn (only turrets were); parking lots and aprons are drawn as the original's ground
  pads, so cars' shadows fall on them; the player's own muzzle flash no longer covers the cockpit view.
- Cars far from the camera take the original's coarse step (0x473440 / 0x474750).
- The cockpit's damage diagram follows the components, with its warning voices; the wind sound outside the car; the
  radar's sounds (and the radar only runs in the cockpit view, as in the original); the mirror's objects-only mode
  (the default detail preset's) and the mirror in the 2D gauges.
- Sound: a windowed-sinc music resampler (about 88 dB THD+N instead of 9 - 40), loops played whole as DirectSound plays
  them, a 32-tap sample interpolator, the device's own output rate, underrun and device-change handling.
- isKeypress as the original (Esc or a left click while a script asks), the end page after a lost mission (Replay /
  Reconfigure / Abort / Exit), sounds held under the in-game menu, gamepads plugged in before start-up.
- Headless runs re-tuned for the coarse step: everything wins but S05 (its bus is shot by a far ambusher; not won).
- Held back: the drivers' clear line over every structure class (0x413570) and the other cars' radar targets
  (0x420170) - both rebuilt, but with them seven test runs lose and others need the player's car given turret weapons.

### The car carried between missions: damage, salvage, the van, repairs, parts (carry)

- **The car carried between T.R.I.P. missions** (`src/vsf.c`, `src/vsffile.c`, `src/vsf.h`; `src/shell.c`): after a
  won T.R.I.P. mission (not T04) the game writes `addon\vehscn.vsf` as I76.EXE does (0x4025ba .. 0x402644: 0x488e60,
  0x4878b0, 0x4883f0) - the player's engine, suspension, brakes, wheels (a quarter of the hit points: ftol) and
  weapons (hit points, ammunition, mount), and the mission's field salvage: the .FSI's lines (0x488e60) and what is left
  of every car not the player's that died (0x488950 from the car's death), each through the mission tiers of 0x489120
  (table 0x4ea8f0; wheels renamed "wauto_0x"); no SALV after T12. The shell reads it (0x48b420, 0x10020fb0): the
  parts' conditions (the salvage screen's and the form's bars), the field salvage (0x1001fe10: an .FSI part's condition
  by rand() % 100). DONE / NEXT MISSION write the shell's own vehscn.vsf (0x10021370, 0x48b540 -> 0x487c90) and the game
  reads it when it loads the player's car in a T.R.I.P. mission (0x485030 -> 0x487570 / 0x487730 / 0x487810: the
  components' hit points, the weapons' by mount). NEW TRIP writes one for the new car (0x100017b0).
- **The van and repairs** (user.rpr, 0x1001c7a0 / 0x1001cc10, kept in memory): parts moved out of field salvage and
  parts taken off the car stay in the van; SELECT REPAIRS on the build and repair form (0x1000e7d0, 0x1000da90,
  0x1000ed10: DATABASE 36 frame 6, the six car / van lists, a repair time of at most 32 by 0x1005cbc0's weights) puts
  damaged parts in repair (R) - a car part leaves the car - and the REPAIR ORDER box lists them (0x100064a0); after the
  next won mission they come back whole into the van.
- **Installing parts** on the form: the arrow right of the PARTS box's engine, suspension and brakes lines opens the
  original's picker (0x1000eb00 / 0x1000d6d0 / 0x1000d4c0: DATABASE 36 frames 0 - 2 with the car and van's parts);
  the part picked goes into the car, the one it replaces into the van, and the .VCF handed over gets its rows (VCFC
  +42 / +46 / +50). The PARTS and SPCL. lines show their condition bars (0x10006320).
- **The car choice before mission 17** (0xc00d: 0x100337c0 / 0x10033880): DATABASE 27 with the highlighted car
  (DATABASE 64), vcgcourf / vgoonf / vstankf / vhelif.vcf; also after a bookmark of mission 16 won.
- **The start-up movies** (0x4015cb / 0x40169c): `i76` plays introf01.smk then credf01.smk before the menu (not with
  `-nomovies` or `-movie`).
- Bookmarks (.cmp) carry each part's catalogue code, armour and chassis after the parts ("CRY1"; older ones still read).
- Tools: `shell_script`'s "v:path" (a file as the game's vehscn.vsf); `i76sim` with `I76_VSF_OUT=path` copies the
  vehscn.vsf a won mission leaves (also without the shell).
- Verified: T05 won headless (scripts/missions_t02_t05.sh, the mission's own car) leaves a vehscn.vsf of 2,176 bytes
  (engine 276 / 300, brakes 148, suspension 199, wheels 93 / 99 / 100 / 100, a weapon at 0, 63 salvage records from
  the .FSI and the wrecks). Put into a shell T.R.I.P. at mission 5 (`i76shot -shell`, "v:"): the salvage screen shows
  the damage bars and the field salvage; a field-salvage 305ci V-8 moved to the van, installed with the engine picker,
  the damaged 261ci sent to repair; `i76sim ... shell 3 -shell "...|"` then starts T06 with "305ci v-8 138 kW" and the
  vsf's engine 300, against "261ci 6 cyl 104 kW" and engine 276 without the repair; after T06 (won) the 261ci is in the
  van whole. The car choice before T17 shown and launching T17. T01's objective 1 at 165.93 s; T05 still won by the
  script.

### Sound quality: resampler, loops, DirectSound rules, the audio device (audioqa)

- **Music resampler** (`src/resamp.c`, new; the port's own): a windowed-sinc converter (Kaiser, about 100 dB stop
  band, 80 taps at the lower rate, no fold-back below its half rate) replaces music.c's averaging. THD+N of -6 dBFS
  test tones (`build/musictest` + `tools/thdn.py`), into the 22,050 mix: 32 kHz rip 30.8 / 16.0 / 9.1 dB at 1 / 5 /
  9 kHz before, 87.4 / 87.4 / 87.5 after; 48 kHz 30.9 / 16.6 / 10.7 -> 88.5 / 88.4 / 88.6; 96 kHz 39.5 / 24.9 / 18.4
  -> 89.7 / 89.8 / 90.2; 44.1 kHz 85.3 -> 88.3 (the 16-bit tones' own limit). A 15 kHz tone in a 44.1 / 48 / 96 kHz
  rip came out folded into the 22,050 mix at -6.4 / -5.9 / -7.4 dB; now -89.8 / -90.2 / -96.9 dB. The 9 kHz tone's
  level was -1.9 to -2.4 dB down; now 0.0.
- **Effects** (`src/snd.c`, `src/sfx.c`), compared with I76.EXE's DirectSound calls (docs/DECOMP.md "The
  DirectSound set-up"): a looping sample now loops on its whole buffer as DirectSound does (it went from frame n - 2
  to 0, a frame short: 1 / n sharp and a step at every joint - e.g. eihp 24 instead of the data's 11, vhorn2 114
  instead of 76, fdmg1 33 instead of 6, in 8-bit steps); a one-shot plays its last frame; SetVolume's whole
  hundredths of a dB (the table's value truncated, 0x466ea0's ftol). The voices are read through a 32-tap windowed
  sinc instead of between two frames: the images of an 11,025 Hz sample in the 22,050 mix were -7.8 dB (4 kHz tone),
  -34 dB (1 kHz); now -66 / -74 dB (`build/sndtest`); a looped tone's THD+N went from -27 dB (the short loop's pitch
  error) to 45 dB, the 8-bit sample's own limit. The mix rate stays 22,050 (the original's DirectSound primary
  buffer was 11,025 Hz 8-bit stereo - 0x477c10 / 0x477ff0; ASSUMPTIONS.md says why the port does not copy that).
  T01 to 405 s (`-release 168 200 -aim 4215 38691 60 -fire "185-195:4"`): 92 clipped samples in 5 seconds (68
  before), the loudest at 319 s (the diner fight's explosions); hard clipping is kept, as DirectSound's mixer saturates.
- **Output rate**: `snd_set_output` - the effects mixed at 22,050 and converted, the music from its own rate straight to
  the output's. A T01 minute at 22,050 and at 44,100 has the same energy in every band to 9 kHz (63.1 / 58.6 / 51.6 /
  23.5 dB in 0-1, 1-3, 3-6, 6-9 kHz). `i76sim -wavrate n` writes the WAV at n Hz; `-wav` alone is as before.
- **The game's sound device** (`tools/i76audio.c`, new): opened at the device's own rate (SDL3's converter measured
  40 dB THD+N at 15 kHz, 18 dB at 18 kHz from 44,100 to 48,000 - resamp.c 86 dB), a 60 ms lead that grows on
  underruns (to 400 ms) and shrinks when calm, SDL3's device events handled (a lost device reopened on the default or
  when one is added; the rate followed when the default moves), and no audio subsystem no longer stops the game. With
  SDL's disk driver and a 150 ms hitch every 2 s (an LD_PRELOAD on SDL_RenderPresent), T01's first 30 s: 43 silent
  gaps, 2,308 ms in all before; 5 gaps, 263 ms after (all while the lead grew).
- `tools/wrecktest.c` mixed 735 stereo frames into a 735-sample buffer (an overflow); fixed.
- New test benches `build/musictest`, `build/sndtest` (`make build/musictest build/sndtest`) and `tools/thdn.py`,
  `tools/wavstat.py`, `tools/gaps.py` (numpy) for the numbers above.

### The cockpit: damage diagram, wind, radar sounds, the mirror's modes (cockpit)

- The damage diagram's engine, suspension, brakes and tyre labels follow the components' hit points (I76.EXE 0x4274d0,
  scales 0x425e50): off / green / yellow / red / dark, on the 2D gauges and the 3D dashboard's panel; a part going dark
  plays CWSTAT.WAV and its voice (GDSGC21 - 24), an armour or chassis side going dark CWSTAT.WAV (0x427090), through
  the dashboard's sound 0x4765d0 (`sfx_dashboard`).
- The wind: ADWIND.WAV as a shared loop at the followed object in every view but the cockpit and the binoculars, the
  script's camera included, and let go in those two (0x481c10).
- The radar's sounds: CRADAR.WAV for each blip the sweep lights, CGROWL.WAV once when contacts appear (latch
  0x4d3aa0); the radar picture and its sweep now stop outside the cockpit view and under the script's camera
  (0x420978). Fixed: the sweep's step across pi lit nothing (the frame before's angle is now wrapped by the original's
  rule, 0x420e53).
- The mirror's option (0x5e14dd): Low (1, the preset's) draws the objects only on a clear of index 0xea, buckets -10
  .. 500 (0x471390; `scene_draw_objects`), High (2) the whole scene, 0 none; the mirror's picture is the 2D gauges'
  ninth piece (0x471040). The dashboard parts' VGEO damage states were read: they name the same models in states 0 -
  2 in every VDF, so they change nothing.

### Visual QA: guns on cars, ground pads, the cockpit's own muzzle flash (glitch)

A visual QA pass: i76sim frames along every scripted winning run (T02 - T17, A01, S01 - S07; T01's regression run,
M01 / M06 / M11) in the harness's own view, the cockpit (`-view cockpit`) and the chase camera (`-view chase`), every
40 / 90 s, plus the intros, the notepad and the map screens. Three faults found and fixed from the original's code
(docs/DECOMP.md "Visual QA fixes"); `scripts/*.sh` give the same results line for line and T01's objective 1 still
comes at 165.93 s.

- **The cars' guns** (`src/gunmodel.c`, new): 0x486db0 builds a weapon's GGEO parts for hardpoint types 1, 2 and 5
  (groups 0 - 2, 3 - 5, 9 - 11; type 4 nothing) as well as for turrets (6 - 8). The port drew only the turrets, so
  every car - the player's Piranha with its two roof pods included - drove without its guns. They are drawn now, in
  the car's scene object at the hardpoint's frame; they take no part in shots or collisions (ASSUMPTIONS.md).
- **Ground pads** (`src/scene.c` draw_pads): the class-81 parts (parking lots, gas-station and truck-stop aprons) are
  drawn as 0x491650 draws the ground list - road polygons (bucket type 1, road-style shade) that leave ranges - not as
  parts of their structure. Before, a pad's record was painted after the cars' shadows and hid them: no car had a
  shadow on a lot. The pads also cast no shadow of their own any more (they are not in their object's tree).
- **Muzzle flashes in the cockpit** (`src/debris.c`): 0x424550 leaves the whole followed object out of the draw list,
  the flashes under its guns' muzzles with it. The port drew the player's own flashes in the cockpit view, as big
  blocky sprites just above the eye.

### isKeypress, the hand guns' aim, gamepads at start-up, the end page, sounds under the menu (fixes)

- isKeypress as the original (0x480720 / 0x480870 / 0x402c90): only the key whose GAMEKEY.MAP code is 0x20
  (MAIN_MENU, Esc) or a left click sets it, and it stays set while a script keeps asking; Esc while a script asks
  goes to the script instead of opening the in-game menu (T01's opening is skipped with Esc, as on Windows).
  `i76sim -anykey` is now that key. The original's other half - the player's keys not read the frame after a poll -
  is rebuilt but held back (`i76sim -keyfreeze`): with it eight harness runs no longer win (ASSUMPTIONS.md).
- T12: traced that nothing in the original restores the engine and gear selector after the intro's hide(user)
  (0x40a600); the port already leaves them, so nothing changed (ASSUMPTIONS.md, DECOMP.md).
- The hand guns' frontal picks (0x45d4d0's +0x70 / +0x74, `radar.c`) and the muzzle's pitch toward them (0x455560 ->
  0x4333f0, `handgun.c`): up to 10 degrees, eased at 4 x dt.
- `tools/i76.c`: gamepads and joysticks connected before the game starts are opened (the shell's loop dropped SDL's
  added events), before each shell visit and each mission.
- The in-game menu stops the sounds while it is up (0x4679a0: the engines play on, the radio holds its place) and
  plays the held ones again on closing (0x467a20) - `sfx_menu`, `snd_hold`.
- The page after a lost mission or a cheater's win (0x44dc80, extgme1): the failure line or the cheater's
  congratulations, Turn off Cheater Options, Replay, Reconfigure, Abort Mission, Exit Game. The save-point page
  (0x4d97b0) is never opened by the retail EXE.
- Read, not rebuilt: Control Configuration's left-click channel list (0x1000c020, 0x1000af20, 0x1000f5e0,
  0x1000b4d0, 0x1000bf70, 0x1000bff0) - DECOMP.md "The fixes work".

### Cars far from the camera take the coarse step (far)

- **Cars far from the camera** (`src/far.c`, `dyn.c`): the original's coarse step for a car more than 25 + the
  camera record's +0x18 (600 x zoom / cos(fov / 2): 873.5 units at zoom 1 and pi / 2) from the camera (0x429c70 ->
  0x4042c0(car, 25) == 2 -> 0x473440 / 0x474750): one step of the whole frame with no wheels, terrain, resistances or
  grip loss, the car laid level and turned about its middle; set back on the ground by 0x475b40 (0x470030 with its
  "stand at once" argument) when it is near again. The drivers' tyre-limit searches (0x474eb0 / 0x474fb0) answer at
  once and their look ahead (0x473590) takes the coarse step for such a car (0x42b810), so far cars no longer lock in
  row 18. The game logic is handed the camera after each tick (`far_camera`, the camera record's place +0x160 and
  0x43ca60's +0x18) by i76sim (its frames camera, now worked out every tick) and the windowed game (the view's
  camera); the original moves its camera after the cars and the drivers, so both test against the frame before's.
- Game tick time (perfbench with PERFBENCH_FROM past the end - no drawing - CPU ms a tick, mean of two runs): T03 on
  the chase, 300 s (about 8 far cars a tick) 0.151 -> 0.135; T06's perfbench "night" run, 300 s, 0.161 -> 0.153;
  T07 on the chase, 300 s, 0.107 -> 0.103; M01 melee, 120 s, 0.036 -> 0.037 (the runs themselves differ once the far
  cars drive differently).
- T01's objective 1 stays at 165.93 s (the three cars far from the camera there stand still: 0x474750 moves none at
  speed 0 without throttle). The far cars' fights changed most other headless runs; re-tuned (scripts/*.sh, each
  with a "far:" comment): T02 (-release 93), T03 (-goto radar@52), T06 (-release 35), T07 (-release 5), T11 (the
  attack driver at attackers within 500, else following Taurus, at the via's end), T13 (-aimlead 150), T14
  (-aimlead 175), T16 (-release 6), T17 (-release 16), S01 (-aimtest), S02 (-aimlead 175), S03 (75 -> 65), S04
  (-release 2), S06 (-release 2), S07 (70 after the truck). Not re-tuned: S05 (see KNOWN_ISSUES).

## 0.16.0 - the original's launcher, FLAC / MP3 / Ogg music, cutscene looks

- The CD's autorun launcher, SPLASH.EXE, is rebuilt (`tools/i76splash.c`) with its own art, buttons, music and
  trailers read from your disc: PLAY -> FULL SCREEN / WINDOW starts the game on its main menu. It is what the
  packaged builds open (the macOS app, `I76.exe` on Windows - the game itself is `i76game.exe` there - and the Linux
  menu entry). A small PORT SETTINGS line holds the port's own options.
- Music from FLAC, MP3 and Ogg Vorbis rips as well as WAV (miniaudio and stb_vorbis, decoders only; THIRD_PARTY.md).
- Cutscenes can be shown in the MechWarrior 2 port's looks (`original`, `smooth`, `scanlines`, `crt`, `crt_curved`)
  and fits (`4:3`, `fill`, `stretch`): V and F during a cutscene, `videos=` / `video_fit=` in I76PORT.CFG.

### The original's launcher, SPLASH.EXE (splash)

- **The launcher**: the CD's autorun program `SPLASH.EXE` rebuilt from its code as `tools/i76splash.c`
  (`build/i76splash`, built by `make i76`): the full-screen black backdrop with the 640 x 480 start screen in its
  middle, the owner-drawn buttons (dim, and in flames while held: 0x403e80), its four sets of buttons - main (PLAY or
  INSTALL, EXIT, MORE), more (UNINSTALL, PREVIEWS, ELECTRONIC REGISTRATION, ABOUT ACTIVISION, I'76 HELP, ACTIVISION
  WEBPAGE), previews (three trailers, three demos, BACK) and play (FULL SCREEN, WINDOW, BACK) - with the same places,
  transitions and quirks (MORE blocks commands for a second; ABOUT's picture stays behind PLAY's screen; once MORE
  was pressed BACK returns there), and MUSIC.WAV looping. Everything is read at run time from the game folder:
  SP256\*.BMP, MUSIC.WAV, AVI\*.AVI, BASE6X7.FNT and SPLASH.EXE's own IDB_BITMAP and icon (docs/DECOMP.md
  "SPLASH.EXE", by address; read with the new `re/spdis.py`).
- PLAY -> FULL SCREEN / WINDOW starts the port's game as a child process (`i76 <game folder> -fullscreen` /
  `-windowed`, in the game folder), which opens on the rebuilt main menu; the launcher hides and ends with the game
  (comes back with a message if the game fails). PREVIEWS plays the CD's three AVIs through a new Cinepak decoder
  (`tools/i76avi.c`, the port's own) with their sound. I'76 HELP opens README.TXT (the WinHelp file cannot be shown
  today); ACTIVISION WEBPAGE opens the browser. INSTALL, UNINSTALL, ELECTRONIC REGISTRATION and the demos keep their
  art and say in a message box why they run nothing (ASSUMPTIONS.md "splash").
- **PORT SETTINGS**, the port's own, a small line in the game's BASE6X7.FNT under PLAY: the game folder (change it),
  the music folder's state, whole-multiple scaling, the cutscenes' look and shape (the game's I76PORT.CFG, every
  other line kept) and the launcher's own full screen (also Alt+Enter / Cmd+F; `launcher_fullscreen=`).
- No game folder found (argument, I76_DIR, the remembered one, the game's I76-game places): a folder chooser
  (SDL_ShowOpenFolderDialog), the choice checked for I76.ZFS and kept as `launcher_game_folder=` in the per-user
  I76PORT.CFG. A folder without the CD's SP256 art gets a plain screen (P play, F choose, Esc quit).
- Packaging: the launcher is the entry point. macOS: `I76-Port.app`'s CFBundleExecutable is `i76splash`, the game
  `i76` beside it in Contents/MacOS (signed separately). Windows zip: `I76.exe` is the launcher, `i76game.exe` the
  game (renamed in the workflow: one folder cannot hold both I76.exe and i76.exe on Windows). Linux: the zip, `.deb`
  and `.rpm` carry `i76splash` and their menu entry starts it. The Linux CI job also starts the launcher off-screen
  with no game data and checks it asks for a folder.
- `tools/i76win.c`: the game keeps `launcher_*` lines when it rewrites I76PORT.CFG (the same file when the game folder
  is read-only).
- Checked (SDL off-screen, `-test` scripts): screenshots of every screen and every button held - the composed main,
  more, previews, play and about screens equal SP256's bitmaps pasted by the original's rule pixel for pixel (outside
  the PORT SETTINGS line); a trailer playing and stopped; the settings panel and its changes written; no folder ->
  chooser -> remembered; a folder without art; no game program (INSTALL shown); the full-screen backdrop at
  1024 x 768. The game started through the launcher (built tree and the unpacked Linux zip) reached its main menu
  and quit with 0 (I76_SHELL_SCRIPT clicking EXIT), the launcher then ending; a failing game brought it back. The
  three AVIs decode to the end (720, 565, 454 frames). Under ASan + UBSan: no finding in the launcher (only the
  off-screen EGL driver's own leak). Windows (MinGW) builds with no warnings; macOS packaging not run here.

### FLAC, MP3 and Ogg Vorbis music (miniaudio)

- The music plays from FLAC, MP3 and Ogg Vorbis rips as well as WAV: `music/TrackNN.wav`, `.flac`, `.mp3`, `.ogg`
  (any case, formats mixed freely; a track in several formats plays the WAV, then FLAC, Ogg, MP3). They are decoded
  by miniaudio 0.11.26 and stb_vorbis 1.25 (public domain, unmodified in `third_party/`; THIRD_PARTY.md has their
  licences), decoders only - no audio device code; SDL still plays the mix. WAVs the port's own reader takes play
  exactly as before (byte-identical i76sim mix); other WAVs (32-bit float, ADPCM, ...) now play through miniaudio
  instead of being skipped. A file that does not decode is skipped as a missing track is.
- `src/musicdec.c` / `musicdec.h` wrap the decoders; the Makefile builds it once as `build/musicdec.o`
  (`build/musicdec-win.o` with WINDOWS=1) with `third_party/` as system include folders, linked wherever
  `src/music.c` is. No new libraries are linked (no -ldl or -lpthread: `MA_NO_RUNTIME_LINKING`, `MA_NO_THREADING`).

### Cutscene looks and fit from the MechWarrior 2 port (vidfx)

- **Cutscene looks and shapes** (a port presentation option, not the original's): the MechWarrior 2 port's movie
  options brought over. `I76PORT.CFG` `videos=original|smooth|scanlines|crt|crt_curved` (FMV ORIGINAL / SMOOTH /
  SCANLINES / CRT / CURVED CRT) and `video_fit=4:3|fill|stretch` (FMV 4:3 / FILL / STRETCH), the command-line options
  `-videos=<look>` / `-video_fit=<fit>`, and in the game the keys **V** (next look) and **F** (next shape) while a
  cutscene plays - named on the picture for two seconds, written to I76PORT.CFG at once. They apply to every cutscene
  (`play_movie`: the intro, the scripts' playMovie, the end movie, `-movie`). The default (original, 4:3) is drawn
  exactly as before.
- Why keys and not a menu entry: the original's OPTIONS and Graphic Detail pages (rebuilt in shell.c / igmenu.c) are
  its own art with its own rows - a port row on them would change them - while in a cutscene the original passes no
  key but Esc and Pause on (I76.EXE 0x402c90 state 0x20, 0x402d23 .. 0x402d67), so V / F take nothing from it.
- `src/vidfx.c` / `vidfx.h`: the MW2 port's src/vidfx.c (v2.55, github.com/BatMahn/MW2-Port, same owner and licence)
  with its looks' constants and arithmetic unchanged, credited in the files. Added: the names, the fits and their
  geometry (the MW2 port's portcfg.c names and tools/mw2shell.c movie_fit_rect / movie_frame sizing), and
  vidfx_prepare split into vidfx_prepare_begin / vidfx_prepare_part so the source-sized work - 4.8 times the MW2
  port's, as I76's movies are 640 x 480 - is shared over threads too. Checked byte for byte against the MW2 port's
  vidfx.c: all five looks at 640x480, 1440x1080, 1920x1080, 2880x2160, 701x503, 3840x1600 and a 320x200 source into
  1440x1080, whole and in bands (5 source bands, 7 output bands) - identical.
- `tools/i76movie.c` / `.h` (new): the MW2 port's movie_present / movie_rows / movie_test_shot adapted - the looks drawn
  at the window's real pixels (presentation off for the frame, back after), into an ARGB8888 texture (the RGB24 rows
  packed by the same threads, as an RGB24 texture would be converted by SDL in one thread), the bands on the game's
  existing drawing pool (`pool_run`, swr.h's runner), the slow-machine step-down (x 3/4 to 1/2 for the rest of the
  movie after two frames over 60 % of the frame time); ORIGINAL with FILL / STRETCH is the movie's texture scaled by
  the renderer; a window smaller than 640 x 480 pixels shows the plain picture.
- `tools/i76win.c`: `videos=` / `video_fit=` read and written in I76PORT.CFG, `-videos=` / `-video_fit=` through
  win_option, win_movie_look / win_movie_next. `tools/i76.c`: play_movie calls movie_view_draw instead of its clear +
  copy, V / F redraw the frame at once (also while paused); the runner set after pool_start; the usage line.
- Test hook: `I76_MOVIE_SHOT=WxH:file.png[:n] I76_MOVIE_FRAME=f [I76_MOVIE_KEYS=vf..] i76 <dir> -movie introf01.smk
  -videos=crt` draws frame f as a W x H window would (into a target texture with the window's presentation, read
  back) and prints the time; `I76_MOVIE_LOG=1` logs every frame's geometry and time.
- Verified: INTROF01 frames 300 (the "This is a time for vigilantes." title) and 1200 through all 5 looks x 3 fits at
  1920x1080 and the looks at 2880x2160 / 3840x2160, read as PNGs (scanlines' beams, CRT bloom + grille, the curved
  tube's soft edges, FILL's crop, STRETCH, the V / F label); a 500x400 window (plain picture fallback), a 1000x2000
  one (FILL cropping the sides), 701x503. I76PORT.CFG written by V / F and read back by the next run. ASan + UBSan:
  the hook through 75 look / fit / size runs and real-time playback (the window path) - clean (LeakSanitizer reports
  only Mesa's EGL allocations from SDL_EGL_InitializeOffscreen). Native and SDL3 / Windows (MinGW) builds without
  warnings; T01's objective 1 at 165.93 s, the same as the 0.15.0 baseline; make check: twelve "interpreter errors: 0".
- Speed (this machine: 2 cores; the look's own CPU time for a 4:3 picture, best of 10; a pthread bench of the same
  code, the in-game numbers agree with Mesa's llvmpipe threads off): 1440x1080 (a 1080p screen) 1 / 2 threads - smooth
  7.5 / 3.9 ms, scanlines 4.8 / 2.4, crt 19.2 / 9.4, crt_curved 29.0 / 14.5; 2880x2160 (4K) - smooth 24.5 / 12.5,
  scanlines 15.6 / 7.3, crt 42.5 / 21.6, crt_curved 81.7 / 41.0. A frame lasts 66.7 ms (15 fps movies). The renderer's
  upload and drawing come on top (here SDL's off-screen driver on llvmpipe: about 11 ms at 1080p, 50 ms at 4K - CPU
  rendering; not measured on a GPU).

## 0.15.0 - every mission won headless, the in-game menu, a proper window

- Every mission is won headless by the test drivers at 30 fps: T01 - T17 (T12 for the first time), A01, and S01 -
  S07 (S05 and S06 for the first time). No game change was needed: the runs were re-tuned for 0.14.0's game.
- Esc in a mission opens the original's in-game menu (I76.EXE 0x44b8f0 / 0x44b9c0: resume, Play Options, Graphic
  Detail, Audio, Replay, Reconfigure, Abort Mission, Exit Game), drawn with its own art and fonts; the shell's
  Control Configuration page rebinds keys and writes INPUT.MAP.
- The window: full screen with Alt+Enter (and Cmd+F on macOS), always 4:3 with black bars, optional integer scaling,
  size, place and full screen remembered in I76PORT.CFG, the game paused while the window is in the background, the
  pointer hidden in a mission. The scripts' own cutscenes (T05, T06) and the won missions' end cutscenes play, with
  the game stopped as the original stops it; a cutscene stops on Esc or the left button, as the original's.

### The in-game menu and Control Configuration (igmenu)

- **The in-game menu** (I76.EXE 0x44b8f0 / 0x44b9c0, `src/igmenu.c`): Esc (GAMEKEY.MAP's MAIN_MENU) in a mission
  opens Spanner's Cafe's order pad over the stopped game, drawn as the original draws it (0x44ce70 / 0x44d090: the
  page's `6<name>.map` in the middle of the screen, a text picture over it with the items in the original's fonts,
  the selected item boxed, the check marks and the sound levels' marks from `6x1.map`, the page code): the main page
  (Abort Mission, Play Options, Graphic Detail, Audio Control, Exit), the abort page (Replay, Reconfigure - not for
  t01 / t13 / t17 or without salvage management -, Abort Mission, Exit Game, Cancel), the "Are you gonna leave me,
  Sweetheart?" question, Play Options (the six flags, the cheater's page), Graphic Detail (the 10 options, Reset,
  Done, Cancel) and Audio Control (the levels by their marks, Done, Cancel), with the original's handlers (events
  6 / 7 / 8 / 9 and the screen mode's step). Closing writes I76PLYR.DEF and applies the sound bytes as 0x44b9c0 does;
  the options take effect in the game (scene, mirror, brightness, sound levels, arcade physics). Replay plays the
  mission again without the shell (Reconfigure for t17), Reconfigure goes to the build and repair form, Abort Mission
  to the shell, Exit Game quits (0x401290's outcomes 7, 8, 2, 10). The game stands still while the menu is up.
- **TrueType text** (`src/ttf.c`): the in-game menu's GDI fonts (Lee from the CD's LEE_____.TTF, Arial Bold from the
  system) drawn without smoothing, sized as GDI sizes a positive height, advances from hdmx.
- **Control Configuration** (I76SHELL.DLL 0x100093a0, `src/ctlcfg.c` and a screen in `shell.c`): the page with every
  binding read from INPUT.MAP as the original reads it (0x10009cb0; KEYBOARD.MAP copied to it when it is missing), a
  right click and a press to rebind (0x1000b180 / 0x1000c160 with the original's key names), DONE writing INPUT.MAP
  as 0x1000a6c0 writes it (INPUT.DEF appended), RESTORE (keyboard.map / joystick.map), CANCEL and Esc. The game reads
  the controls again before every mission (0x480250 from 0x401808), from the INPUT.MAP the page wrote.
- Tools: `i76sim -igmenu t "events"` opens the menu at t seconds, clicks and saves PNGs; `i76shot -shell` scripts take
  "r:x,y" (a right click) and "kc:n" (a key); `i76` takes I76_MENU_SCRIPT="seconds:events" as a test hook.

### The window: full screen, 4:3, focus, mid-mission and end cutscenes (window)

The game's window for players, and the movies inside a mission (tools/i76.c, the new tools/i76win.c; the Makefile's
i76 line builds it in). Read from I76.EXE: 0x44e6e0 / 0x44ed90 / 0x44f170 (a movie started, played a frame a pass,
stopped), 0x401290's frame gate (0x401f22: no game frame in state 0x20 or while inactive), 0x450fa0 (dt 0 then),
0x402c90's handling of WM_ACTIVATEAPP, WM_KEYDOWN and WM_LBUTTONDOWN in state 0x20, and the end movie after a won
mission (0x4026bb); docs/DECOMP.md "Movies in the game".

- **The script's playMovie plays.** T05's and T06's cutscenes (when their files are in the game folder) play in the
  mission; the game waits - no ticks, its sound held - and every control is let go after. `-nomovies` skips them.
- **The end movie.** A won mission plays its WRLD's second cutscene (out01f01.smk ...), not when a cheat option is
  on (0x4e8a78).
- **Cutscenes stop as the original's do:** Esc or the left button (and, the port's own, a gamepad button); Pause holds
  them; other keys no longer stop them.
- **Full screen:** Alt+Enter (and Cmd+F on macOS) anywhere - not bound in the shipped INPUT.MAP / GAMEKEY.MAP; the
  Enter of Alt+Enter is kept from weapon_cycle. The desktop's own mode, no resolution change.
- **4:3 with black bars** in any window (SDL's logical presentation); `-integer` for whole-multiple scaling (falls back
  to bars below 1x), `-smooth` back; the menus' and INPUT.MAP's mouse go through the bars to the picture.
- **I76PORT.CFG** beside I76PLYR.DEF keeps the window's size, place, full screen and scaling (README "The window"); a
  place no longer on a display is dropped. Default size: 4:3, 85 % of the display's usable height, centred.
- **Focus:** a mission waits while the window is not in front (the original runs no game frame while inactive),
  its sound device paused, the controls let go; the mouse pointer is hidden over a mission. High pixel density
  windows (Retina).
- Test hook `I76_TEST_WINDOW="<s>:blur <s>:focus <s>:altenter <s>:movie=<file> <s>:quit"` (real seconds) and
  `tools/wintest.c` (not built by "all"; its header has the command).

Verified headless only (SDL offscreen + dummy audio, Linux): wintest all passed (default size 869 x 652 on the
1024 x 768 offscreen display; 1000 x 500 -> picture 666 x 500 at x 167; 600 x 700 -> 600 x 450 at y 125; -integer
1000 x 700 -> 640 x 480, 400 x 300 -> fitted; Alt+Enter full screen, Enter / Ctrl+Alt+Enter / F11 not taken; the
file written and read back). `i76 t01` / `t05` with I76_TEST_WINDOW: the game clock stood at 4.8 s / 3.2 s from blur
to focus, Alt+Enter on / off, a 903-frame stand-in movie (CREDF01.SMK as ANG05F01.SMK) played 61 s with the clock
standing at 5.8 / 6.2 s, I76PORT.CFG written and the full-screen start restored; under ASan / UBSan: no report but
three leaks inside SDL's offscreen EGL / GL driver. Windows cross-build without warnings. Not seen: a real desktop,
Retina, macOS (Cmd+F is not compiled here), the scripts' own trigger of playMovie in the windowed game (the movie
files are not on the image tried; sact.c's side was not changed) and the end movie after a real win.

### T02 - T05 re-tuned (tune1)

`scripts/missions_t02_t05.sh` re-tuned for 0.14.0 (harness only; the game is not changed). At 30 fps T02 - T05 win:
T02 820.97 s, T03 562.50 s, T04 759.17 s (unchanged command), T05 833.00 s.

- T02 (lost: no result in 1500 s): released at 93 the keys backed into Taurus on the start line (he now leaves at
  about 100 s) until 110 s; at 55 the car flew off the crest at (7835, 43985) at 178 s and lay on its side, and once
  that was eased it rolled at the finish (8846, 44495) at 198 s; then the gunner fired 3179 shots for 100 hits and ran
  its guns dry with ledsled and wingman1 untouched at the school. Now: released at 97, 35 / 28 up the crest, 50 / 30
  over the finish, `-aimtest -aimlead 175`. Race at 198.77 s, gang dead at 803.00 s.
- T03 (lost: Taurus died, 464 s): the fight2 path at 230 s left enemy1 alive with Taurus (objective 2 at 389 s);
  following Taurus instead it comes at 258.6 s. Fighting the Bar-D's defenders first, the car's 50cal and cannon were
  shot off as components (`-wreck`: "weapon 3 / 4 is gone" by 915 s) and the Bar-D was never destroyed, and Taurus,
  driving his "overdone" path past the Bar-D once it falls, rolled among the attack drivers. The script's success
  (m8@2999 - 3037) wants the Bar-D dead and every enemy dead: two `-stage`s shoot the Bar-D first as soon as the car
  reaches it (329.5 s), then the keys' gunner takes the defenders (547.5 s).
- T05 (lost: no objective 2 in 1500 s): enemy10 closed on the gunner holding 40 and the two circled within 10 units,
  the gunner firing only within 0.05 of its mark; the gunner now holds 30, fires within 0.3 (`-aimcone 0.3`) and
  closes at 25 (ENEMY1 waits 1,300 units north, and counts for objective 2); the keys' route starts with a stage on
  objective 2 instead of at 400 s. Objective 2 at 608.63 s, the field at 808.00 s (196 s after objective 3).
- No i76sim options added. Not re-run: `make check`, the T01 regression and the sanitizers (no source file changed).

### T14 re-tuned; T12 won (tune3)

Headless runs re-tuned on 0.14.0 (harness only: `scripts/missions_t14_t17.sh` T14, `scripts/missions_t09_t13.sh` T12;
no game or i76sim code changed, no new i76sim options).

- **T14 wins again** (30 fps): 343.03 s (objective 2 at 322.30 s). On 0.14.0 the van died at 130.5 s: the gunner
  had followed the SWAT vans into the truckstop's span, where `-aimclear` held its fire (no kill by 130 s; 0x46b480's
  structure in the line), and cop3 (t14cp04), sent after Taurus at 90 s by machine 5 (timeGreater 90, then
  attack(8, 1, 1)), now fires guided rockets at the van (220 a hit, 0.14.0's "whole arsenal"). Now the gunner closes
  to 15 and adds the gas launcher within 15 (`-aimclose 2 15`: both SWAT vans dead by 66.9 s), then (`-stage "dead
  swat1,swat2"`) drives road 0 south ahead of the van at 60 and takes cop3 (dead 124.2 s), cop2 and the rest. Road
  speeds 50 - 70 win (343.03 - 343.23 s), 45 loses (cop3 reaches the van first). T15, T16, T17, A01 unchanged and
  still win (341.13, 152.87, 762.17, 614.00 s).
- **T12 won for the first time** (30 fps): 370.03 s - objectives at 244.80, 260.00, 323.27, 368.03 s. What does it:
  - The intro skipped with a key at 0.5 s (`-anykey`): machine 11's isKeypress branch teleports speedy (0x40f0d0:
    path, speed 35, heading 345) already moving, so the row 18 lock that turned it over from a standstill at 17.8 s
    (routes3: the original's own at 30 ticks) does not come into it. Not a game change: the original's script.
  - The intro's hide(user) leaves the player's engine off in selector 0 (0x40a600): `-keys` start_engine and three
    shift_up (ASSUMPTIONS: not traced whether the original restores them by itself).
  - Speedy is not tailed (within 50 of it, attacking it, or reaching "nostro" before it fail): the keys wait on road 15
    470 off "nostro" while the gate lets speedy in (112.9 s), then come within 30 of "nostro": the gate opens again
    and sets v55, which ends the copter's machine 30 before it takes off. The copter is shot on its pad (247.8 s).
  - The way out (DECOMP "T12's way out"): bcaik8 (class 12) has a class 13 deck (ca1_zrd8) inside its central garage,
    a ramp to 32.5 facing the compound's 2.4-high north wall and the pit at "gotair" (3705, 47240). The gunner shoots
    out the garage door (ca1_d08c, 400 hit points; gone at 270.1 s), kills Disco with the gas launcher within 15,
    then runs up the ramp at 35: airborne within 15 of gotair with Disco dead is machine 0's successAll. Run-up
    speeds 30 - 40 all win (370.0 - 371.9 s), Disco at 15 / 20 / 25 too (370.03 / 333.23 / 432.23 s).
- Verified: both scripts' runs as above; T01 `-chase taurus` objective 1 at 165.93 s (as 0.14.0 - 0.07 s under the
  window, pre-existing); `make check` twelve "interpreter errors: 0"; ASan/UBSan build (Makefile's CORE/DRAW/GAME +
  src/shell.c) clean on t01, t03, t06, a01 (200 s) and on the T12 and T14 script commands.

### Every scenario won, S05 and S06 for the first time (tune4)

The scenario runs (`scripts/scenarios.sh`) re-tuned for 0.14.0 at 30 frames a second, and S05 and S06 won for the
first time. Harness only: no game source, no i76sim option changed (the runs use options and stage actions i76sim
already had). Each scenario's script was read again (`i76tool <dir> fsm s0n`) for what it counts.

- **S01** (lost: "objective 3" only, then stuck in the trailer park's ditch with the runner for 1,500 s): since the
  computer cars fire every weapon family, enemy6 and the runner each carry Cherub missiles (gscherub.gdf: 3,200 a hit,
  three each) and enemy1 a flamer; the gunner closing to 30 died or stuck in the ditch ring (z 49550 - 49590, 12
  deep), and the runner (raced along "flee" once the car is in the square of 200 about runnav, near him or he is
  shot) fled at 134 mph. Now: the gunner takes the three creepers that follow the car in the open ground at
  (1800, 49900), holding 80 off; the keys then trigger the runner from road 4 and drive his own flee path (road 5)
  ahead of him to its end - arrived with the player within 400 he turns to attack instead of being teleported away
  (machine 11, 3589) - and the gunner takes him at 40; then road 5 back, the bridge and road 13 into the park for the
  ten trailers and the last two creepers. Won, 16 min 37.3 s.
- **S03** (lost: "You Died!" at 275.8 s - enemy1's mines): the gunner holds 75 off, closes at up to 12 and leads for
  shots of 250 a second. Won, 8 min 9.3 s (13 of the 20 oil wells lost; the script fails at 18).
- **S04** (lost: killed by enemy5 / enemy6, not among the wrecking crew, after the fourth kill): the gunner closes at
  up to 20 (was 30). Won, 7 min 29.9 s.
- **S07** (lost: three escorts down, "You Died Sucker" at 577.5 s): once the truck is down the gunner holds 60 off
  the escorts with `aimtest`. Won, 4 min 31.5 s.
- **S05** (never won): the gunner waits at the start, where the two ambushers pass at 93 mph at 26 s on path
  "overtake", and draws them off the bus (its roof holds 100: it died at 45 - 48 s in most tries); with ambush2 dead
  the keys follow the bus's roads and take the jump at the end of road 9 at up to 50 a second (aaramp5 at (3080,
  49930) to (3205, 49915) across the canyon: cleared at 91 mph; at 40 the car falls in), which puts the player in
  "nobridge"'s square (v18) so enemy3 does not blow the bridge; then roads 6 and 4 towards the school, the gunner at
  enemy3 - 6 and Plato (v11 = 5), and the car follows the bus to the school. Won, 9 min 20 s.
- **S06** (never won): the route of `scen` (road 4, 36, pMaze's dirt roads, the chicane - in by the gate the script
  opens at the start, z 44130 - 44140 - roads 5 and 41); at the border the gunner shoots the grain hopper's legs
  (bcrhopr1 at (3085, 44045); shots meet every structure class since 0.14.0) and its destroyed bin (cr1abin1, class
  11) lies as a ramp rising west from 10.3 to 14.5 over x 3086 - 3068, z 44045 - 44055; the keys take it at up to 25 a
  second over the fence into New Mexico. Won, 5 min 33.6 s. At 30 or 40 a second the turn into the run-up was not
  straight enough; 22 - 26 win.
- S02 unchanged (wins, 7 min 9 s). T01's objective 1: 165.93 s at 30 fps, as 0.14.0.
- Found, not changed (no port bug traced): the terrain's zones meet in steps of up to 5 units (S01: along z 49280
  and x 640, e.g. 3 / 8 either side at (600, 49275)); 0x491f00 (and 0x48e860's zone table, 24 zones in) reads the
  .TER exactly as msn_height does, so the steps are the data's. Several of S01's roads (road 5 east of x 1000, road 0
  near (2145, 49300)) stand 5 - 8 above or below the ground beside them, which the keys cannot cross.

## 0.14.0 - route links, helicopters, faster drawing, detail options, the computer cars' whole arsenal

Seven pieces of work done side by side and merged (below). Still a very early work in progress (README).

- The drivers' route links across bridges and round closed roads, and the original's equal-step frame split, are
  in; so are the helicopters' flight, following, firing and crashing (both held back since 0.11.0 / 0.13.0).
- The computer drivers fire every weapon family as the original decides (mortars, guided rockets, flame, droppers).
- Weapons and add-ons take damage as components; the passive specials (Blower, Structo Bumper, Mud Flaps, Curb
  Feelers, Heated Seats, Cup Holders) work; the dashboard's specials panel.
- hpLesser compared the wrong argument and was never true - Calisto could not be disabled, ENEMY7 and Malocchio never
  reacted; fixed.
- OPTIONS' Graphic Detail and Audio pages, and the game obeys them: model detail levels, shadows, terrain resolution
  and textures, clouds, visibility, brightness, mirror, sound levels; the ground scatter.
- Drawing takes about 35 - 39 % less CPU with an identical picture; the window draws once per tick on several
  threads with vsync, and a slow machine plays slower rather than falling behind.
- A robustness pass: every mission and the shell under sanitizers and valgrind, damaged archives, cutscenes, music
  and bookmarks refused with a message; a melee crash and several undefined behaviours fixed.
- The headless test runs are being re-tuned for the merged game (KNOWN_ISSUES.md lists which win now).

### tune2

T06, T07 and T13's headless runs re-tuned for 0.14.0 (harness commands only; the game and i76sim are not changed).
All at 30 fps; times of "mission over: success".

- T06 (`scripts/missions_t06_t08.sh`): the gunner (30 from its mark) spent all 300 cannon rounds and 1,469 machine
  gun rounds, killed enemy1 - 4 and died at 948.2 s with enemy5 / enemy6 alive. It now leads its marks
  (`-aimlead 175`) and fires only on shots that would meet the mark's box (`-aimtest`). 786.00 s (objectives 2 / 3
  at 774.67, 1 at 784.00). At 25 also won (775.00), at 35 lost (898.07).
- T07 (`scripts/missions_t06_t08.sh`): both guns ran dry with cop6 / cop7 alive (cop1 - 5 and the chopper dead) and
  the police killed the car at 1472.77 s. `-aimlead 175 -aimtest` at 40: 1053.00 s (objective 2 at 949.57, 1 at
  1028.73); also won at 35 (830.00) and 45 (932.00); at 30 the time ran out.
- T13 (`scripts/missions_t09_t13.sh`): the raiders' mortar / rocket hits (150 each: ENEMY2 2,850, ENEMY5 2,100 to the
  player in the run) wore the armour to 0 on every side and the car died at 738.33 s in the truck stop fight
  (ENEMY5 alive). The gunner holds 20 (was 30) from ENEMY10 / ENEMY1, ENEMY2 / ENEMY3 and ENEMY4 - 6: 531.40 s
  (objective 1 at 449.73, 3 at 525.70). The fight is sensitive to the distance: 25 (1714.07 s) and 50 (681.17 s) also
  win; 18 (time out, stuck after the first stage), 22, 30, 45 and 60 lose.
- T08 - T11 unchanged and still won (307.27, 897.63, 714.80, 49.63 s).

### Route links and helicopters landed (land)

routes3 (the drivers' route links across bridges and the closed-road walk, the original's equal-step frame split,
the harness car's driver after the steps) and heli (the helicopters' flight), both made on 0.12.0, landed together on
0.13.0, and the headless runs re-tuned for them. The game is not changed for the runs: harness changes only.

- **Ported** by hand where 0.13.0 had moved on: the Makefile's GAME list has `src/route.c` and `src/heli.c`; ai.c
  includes both headers; i76sim keeps 0.13.0's options and gains `-viapath name n:speed` (routes3) and `-hurt name t
  amount` (heli, through `combat_hurt` over the mission's own script entities); game.c has both pieces' hooks in
  0.13.0's frame (the cars' equal steps, class 9 left to `heli_tick`, the harness car's driver ordered after the
  script's machines). ASSUMPTIONS, KNOWN_ISSUES and DECOMP took both pieces' rows and sections; the "still to read"
  list no longer has the route links or the helicopters' flight. Builds with no warnings.
- **Runs re-tuned** (30 fps; every one that won in 0.13.0 wins again):
  - T05: the helicopters enemy14 / enemy15 now take off 175 s after objective 3 is given (403.5 s) and from about
    630 s hover 25 / 40 over Skeeter at Fisher's Field, where the script's success wants no enemy within 250 of the
    player (m0@2872 isWithinEnemy) and the Piranha's guns cannot reach them - "Hurry!": the keys' route now starts at
    road 1's bend west of the car (it drove east to the road's end first), from 400 s, damped (`-viadamp 0.2`: it
    fishtailed along road 0 at 13 units a second) and at 30 / 35 where it was 20 / 25. 10 min 23 s (598 s at the field).
  - T07: the gunner holds 40 from its mark again (heli's 60 lost the car to the police at 1023 s). 13 min 51 s.
  - T08: the attack drivers (and routes3's wait at whcam) killed none of the creepers before enemy3 shot the
    warehouse down (489 s); the keys' gunner takes them at 20, leading its marks (`-aimlead 175`), closing at up to
    15 and holding fire while a structure is within 40 behind the mark (its own shots had put 755 into the
    warehouse). 6 min 5 s.
  - T10: the escort stayed by the fence while Taurus drove on alone and cop2 was shut in among the walls north of
    it, out of the 420 s gunner's reach; the keys' gunner takes the police from the end of the drive at 20, leading
    (`-aimlead 175`). 7 min 28 s.
  - T14: the two SWAT vans shot the van to pieces by 76 s; the gunner takes them first (`-aimfirst`). 5 min 43 s.
  - T17: Malocchio out-fought the gunner at 40 (328 s); it holds 60. 6 min 46 s.
  - S01: the runner now drives out of the park over the bridge at 60 a second once the trailers are fired on and
    gets away (553 s); the gunner takes him first. 14 min 34 s.
  - S02: Taurus's goto (mntrace at 63, mntrace2 at 65) now keeps to the roads at up to 100 mph and finishes at
    122.7 s - the keys on roads 9, 11 and 8 could not beat him (128 s at best; on his own track faster than him they
    crashed at the bends); the keys cross the low ground west of the hills instead (115 s). 9 min 6 s.
  - S07: the truck keeps a steady 30 a second with its escorts close about it, and the gunner closing at 60 was
    boxed in against the warehouse and garage at (3365, 50252); it closes at up to 50. 3 min 16 s.
  - Win as they are: T02 11 min 16 s, T03 20 min 19 s, T04 15 min 52 s, T06 17 min 24 s, T11 11 min 39 s, T15 5 min
    41 s, T16 2 min 30 s, A01 10 min 7 s, S03 7 min 51 s (S03 loses in 0.13.0 as shipped: "You Died!" at 370.3 s).
- **Not won:** T09 (Calisto got away, 136 s), T12 (at 30 fps speedy still turns over at 17.8 s - row 18, the
  original's own lock at 30 ticks; at 20 fps it gets away and turns over at 204.7 s; the helicopter's objective is
  not reached), T13 (the player dies at 440 s), S04 (no objective in 1500 s), S05 (the bus now gets to its bridge
  with the ambushers fought off, but enemy3 blows the bridge at 191 s because the player has not taken the jump at
  (3080 -> 3205, 49920); the harness's tries at the jump stuck on the run-up or fell short, so the bus crossing was
  not seen), S06 (not tried).
- **T01**: `-chase taurus` objective 1 at 167.00 s (20 fps), 165.93 s (30 fps), 169.27 s (60 fps) - **30 fps is
  0.07 s under the 166 - 170 window**, as routes3 found on 0.12.0. Taurus decides it (isArrived on his goto, then the
  player within 90, which the following car always is); his drive stays within a few units of the 0.13.0 one to 90 s and is then 10 mph faster
  along z 38050 at 96 - 102 s with the routes, arriving 1.07 s earlier (0.13.0: 167.00 s). Not traced to a port bug;
  not changed. The README's T01 win command: won at 25 fps (735.76 s) and 30 (651.87 s); at 20 Taurus dies (529.9 s;
  0.13.0 also loses at 20, at 398.5 s).

#### routes3

The held-back route links (routes, routes2) landed on 0.12.0, and the row 18 lock traced to its cause
(docs/DECOMP.md "The vehicle steps, the drivers' frame and the traction ring").

- **routes2 ported onto 0.12.0** unchanged (`src/route.c`, `src/route.h`, `tools/routetest.c`, the hooks in `ai.c`,
  `ai.h`, `game.c`, i76sim's `-viapath name n:speed`); the Makefile's GAME list has `src/route.c`.
- **The vehicle steps (0x429c70, 0x451210 / 0x451250 / 0x4512d0)**: a frame is cut into n = ftol(20 dt) + 1 equal
  steps (at most 20), not pieces of at most 0.05 s and the rest. Only frames of 0.05 s or longer change: at 20 fps the
  cars now take two steps of 0.025 a frame, not one of 0.05 (`game.c`, `game_steps`).
- **The harness's own car's driver** (i76sim `-chase` / `-attack` / `-goto`) runs after the cars' steps with the
  script's drivers, where 0x409020 runs every driver (0x425a20 at 0x402333, 0x409020 at 0x402359); it ran before its
  car's step (`game.c`, `pilot_order`). This is what destroyed the 30 fps T01 follower at the bend (160.3 s).
- **The row 18 lock is the original's** at 30 ticks a second: 0x4189c0's readings are per frame (the dispatcher runs
  only from the script under 0x409020; the ring's index 0x505518 goes up once a frame), 0x474eb0 takes no dt, and
  between readings both games take one step at 30 and 60 fps. A car near the camera starting from rest (0, 0.3, 0.6,
  0.9 units a second at the four readings) is pushed into 18. Not changed. The original also skips the grip search
  for cars beyond 873.5 of the camera (0x42b810: 25 + 600 zoom / cos(fov / 2); ASSUMPTIONS had "25 from the camera"
  in the predict row - corrected); tried with the port's chase camera, it changes far cars only and comes with a
  coarse step the port does not have, so it is left out (ASSUMPTIONS "far cars").
- **Harness re-tuned** (the harness was at fault; the game is not changed for them), all winning at 30 fps:
  - T02: after brownfld the keys drive road 7 (all its points, at 25) to the school, where the gang now goes: the
    gunner's straight line from brownfld's end stuck on the hills. 675.97 s.
  - T03: from 230 s the script's fight2 path to the Bar-D, fighting whoever comes within 100 (the follower fell 500
    units behind Taurus and rolled at 450 s). 1219.03 s.
  - T05: a 0.4 s tap of the left key at 30 s (the script's goto now leaves the car 3 units off the old line and it
    passed Taurus more than 100 away), the keys' route from 405 s (the creepers die by 400 s), the second jump at 57
    (at full speed the car now lands too far for the turn). 760.10 s.
  - T06: the gunner holds 30 from its mark, not 40. 1363.00 s.
  - T08: from 710 s the car waits at whcam by the warehouse and attacks whoever comes within 200 (chasing the last
    creeper over the rocks it died of the ground's knocks). 1164.27 s.
  - T04 (228.43 / 941.90, success 951.90 s) and T07 (790.00 s) win as they are.
- **Verified**: T01 `-chase taurus` objective 1 at 167.00 s (20 fps), 165.93 s (30 fps), 169.27 s (60 fps). **Not
  met: 30 fps is 0.07 s under the 166 - 170 window.** Taurus's own drive decides it and is identical with and
  without the harness change (watched every 2 s to 165 s); without the routes the same build gives 168.55 / 167.00 /
  169.32. T04's racers lap as routes reports (`t04 300 -release 58 428 -viapath tofinish 5 -watch patriot`: laps end
  at 106, 152, 202, 248 s; "They won the race" at 263.13 s); T05's bridge as routes2 (`build/routetest ../../iso t05
  9500 44060 -90 closecal 30 100 30 20`: on the links at 58 and 60 s, y 101.0 / 100.3).

#### routes2

The held-back route work ("routes" below, made against 0.10.0) ported onto 0.11.0 unchanged but for the merge (the
Makefile's GAME list, README, DECOMP), and rows 16 - 19 re-read for the stuck and rolling cars (DECOMP.md "Rows 16 -
19 and the look ahead, re-read").

- **Rows 16 - 19 are as the original has them** (0x4183a0 - 0x418d80, 0x415690, 0x415080, 0x418b60, 0x418290, the 17
  pushes 0x418df0 / 0x418e70 / 0x418ee0, 0x419210, the dispatcher 0x40cc10, the reach 0x409020, the hurt time
  0x40fc80, the roof rule 0x46fe20 and row 30, 0x41a0a0). Two real differences, fixed: the look ahead's building sweep
  (0x416a80, at 0x416c25) starts 0.3 below the predicted place along its up row, not 0.3 s back along the velocity;
  rows 18 and 30 take the cruising speed through 0x409c90 (10 for class 9: 0x417987, 0x418830, 0x41a298, 0x41a540,
  0x41a55a). Neither changes T01.
- **Why cars sit in row 18 for minutes.** At a standstill the tyres take under 0.1 of the throttle (0x474bf0 does not
  divide the engine's push by a speed under 1), so 0x4189c0's four readings push row 18 until the car passes 1 unit a
  second; grip-limited from rest it gains about 0.31 a tick at 30 ticks a second and cannot do it in four. A car
  pinned from behind (T03's Taurus at (1559, 46789) for 140 s, T05's t05va02 at the bridge end (9078, 44074)) backs
  into what pins it, leaves 18 after 4 s and is pushed again. That is the original's per-frame logic at 30 frames a
  second (KNOWN_ISSUES). The 30 fps T01 death is not a rule broken either: the harness's follower, in the blocked
  cells of the bend (17 -> 18 by 0x415690's blocked-cell test), backs out at the cruising speed (row 18 past 8 units a
  second) into the slope at (3450, 38291) at 158.5 s, pitches over and comes to rest on its roof (0x46fe20, as read).
- **The harness, re-tuned where it was at fault:** T04's keys lapped the track at 20 units a second, slower than the
  racers now that they lap in 44 - 50 s; `-viapath name n:speed` (i76sim) takes a speed, and the script drives the
  laps at 45: race won at 228.4 s, Patriot and his buddies killed at 941.9 s (success). 38, 40 and 42 win the race but
  lose the fight that follows.
- **Verified:** T04's racers lap as "routes" reports (`t04 300 -release 58 428 -viapath tofinish 5 -watch patriot`:
  Patriot's laps end at 106, 152, 202, 248 s; "They won the race" at 263.13 s); T05's bridge (`build/routetest ../../iso
  t05 9500 44060 -90 closecal 30 100 30 20`: on the links at 58 and 60 s at deck height, y 101 / 100.3). T01 objective
  1: 165.30 s at 20 fps, 169.27 s at 60 fps; **not met**: 30 fps (destroyed on its roof at 160.27 s) and 20 fps is
  0.7 s under the 166 - 170 window. `make check`: twelve "interpreter errors: 0". Sanitizers clean on t01, t03, t06,
  a01 (200 s) and t01 -chase taurus (170 s).
- **Not met: T02, T03, T05** (`scripts/missions_t02_t05.sh`). T02: the Leadsled gang now drive the lanes from
  Leveland's start to the school (8377, 49472) when the player comes, where the script's gunner cannot reach them
  (adding Leveland's path to the keys' points gets wingman1 killed and ledsled's chassis to 0, 0, 0, 37, then both cars stall).
  T03: Taurus is pinned at the Bar-D and dies (705 s; 263 s on another build). T05: the opening (the script's goto on
  the player's car, before the keys) now drives the lane 3 units off the old line, lands from the jump at 26 s on a
  different line and misses objective 1's trigger, which the keys then reach only on the way to Fisher's Field (917 s);
  starting the keys' route at 60 s gets objectives 1 and 2 (94.7, 509.7 s) but Taurus dies at 573.6 s.

#### routes

The computer's drivers' route search, the parts it lacked (new `src/route.c`, `src/route.h`; hooks in `ai.c`, one line
in `game.c`; DECOMP.md "Roads and links for the route search").

- **Road pieces and the nearest road point** (0x492d20, 0x4909e0, 0x490f80): roads are cut into the original's pieces
  (up to 25 cross-sections, sharing their ends) with their centres, and the nearest road point is looked for as the
  original does - among the pieces whose centres are no farther than the first one kept, at most eight. The lane
  points take their direction within the piece (0x410b20). `aic_road_of` (ai_combat.c's "same road") uses it too.
- **Roads that close on themselves** (0x411310 with 0x41ba40, 0x4111a0, 0x4110f0, 0x411220, 0x41ac40, 0x41ada0): the
  walk along one road goes round through the seam when that is shorter in cross-sections. T04's track (road 4, 301
  cross-sections, a loop) is the case: no more 282-node routes; the racers' laps on the harness's run
  (`t04 300 -release 58 428 -viapath tofinish 5`, race from 58 s) end at 106, 152, 202, 248 s (Patriot), 118, 162,
  210 s (Bandit), 108, 156, 206 s (Knight) - 44 - 50 s a lap, before 104 - 124 s. The racers now win the race on that
  run (the keys drive the player's car at 20 units a second): "They won the race" at 263 s.
- **The shortcut along one road** (0x412a00): when the car's cell and the goal are both near the same road the route
  is that road's lane points and nothing is searched - most of the drivers' routes on roads now.
- **Links across bridges** (0x4109b0 / 0x4100a0 / 0x40fe70 at the mission's start, 0x4126b0's ninth neighbour,
  0x411a20's pass): every class 12 object's deck (its first class 13 part) gives pairs of linked grid points beyond
  its two ends; the search steps across, and the route gets points every 5 units along the deck, moved to a lane by
  which end and side they are on. Links are made in T03, T05, T07, T09, T11, T12, T15, S01, S02, S04, S05, S07, M05,
  M07, M09, M12. T05: a driver sent from road 7 to `closecal` on road 3 now crosses the bridge at deck height
  (`build/routetest ../../iso t05 9500 44060 -90 closecal 30 100 30 20`: on the deck at 58 - 60 s); before, it fell
  into the canyon beside it (wrecked at 73.2 s, from a start 2 s into the mission). The route pass for chains of
  three nodes or more now runs as 0x412420 does, whatever the number of corner points.
- `tools/routetest.c` (`make build/routetest`, not built by "all"): puts the player's car anywhere and hands it to the
  drivers' goto on a script path, printing its routes.
- **T01**: Taurus's routes change (the shortcut and the lanes); objective 1 now at 165.3 s at 20 fps and 169.3 s at
  60 fps (before 166.2 / 169.3), and at 30 fps the harness's following car (`-chase taurus`) gets stuck backing out at
  (3420, 38290) behind Taurus and is destroyed at 160.3 s ("Would you please try not to die?"). Turning each new piece
  off on its own does not bring 167.0 back; turning all of them off does - the 30 fps pass was this sensitive.

#### heli

- `src/heli.c` (new): helicopters (object class 9) rebuilt from I76.EXE instead of being stepped as cars - the class
  record (0x431390 / 0x4313f0: hit points = the front armour, flags 0x81 landed), the frame 0x4314a0 and the flight
  0x431de0 (thrust 20.2 along the level nose, a sideways push for steering, drag 0.00155 speed^2, the body tilted
  along thrust + gravity with the nose along the way it flies, the height eased by dt / 2 towards the script's
  height over the higher of the ground below and the ground 2 s ahead, take-off to 20 on throttle), the damage
  function 0x431c60 (no armour: a blow bigger than the hit points left, or any collision contact, starts the fall),
  the fall (gravity and a spin) and the end on the ground (two "x1_bldx1" explosions, ten CHUNK pieces, the
  explosion sound, the body gone), health for hpLesser (0x40aea1), and the rotors' TMT animation (blade101 /
  blade201 cycling at 10 frames a second, 0x47bb20 -> 0x47eac0).
- The drivers' class-9 cases: speed (0x409cc0) and heading (0x409fe0) as thrust and sideways push, goto flying
  straight at the path's point (0x41d4a0), routes looked 24 ahead (0x40f6d0), the script's speed kept in turns
  (0x41d650 / 0x41d760 / 0x41d2e0), no look ahead (0x408510), the tyre limits answered at once (0x474eb0 / 0x474fb0).
- Hooks: game.c (class 9 left out of the cars' step, heli_tick after it; heli_new / heli_free), game.h (`heli`),
  dyn.h / dyn.c (`dyn_car.heli`), ai.c (ai_car_ready, ai_speed, ai_steer, route_heading, goto_run, goto / evade /
  race speed), combat.c (vehicle_damage, health), sact.c (setHeliHeight), wreck.c (destroy: class 1's only),
  debris.c (`debris_chunk`), Makefile. i76sim: `-watch` prints a helicopter's height and hit points, the end
  summary its hit points, and `-hurt name t amount` deals a blow through the class's damage function.
- Seen headless: T08's chopper rises to 25 / 40 at the script's word, flies path 20 / 55 at up to 55 a second
  and climbs to 1000 on arriving; S06's two follow the player 45 up; S07's attacks and fires; a blow of 20,000 at
  T08's chopper (`-hurt chopper 108 20000`) sends it down turning in 2.2 s and it blows up on the ground. T07's
  chopper flies into a mesa where a structure surface under the cliff is the "ground" 0x477290 gives (the
  original's query does the same). No more "destroyed on its roof" for S06 / T08's helicopters.
- `scripts/missions_t06_t08.sh`: T07's gunner holds 60 from its mark (was 40). T05 and T08 no longer win with the
  scripts' drivers (KNOWN_ISSUES.md).

### The robustness pass (sweep)

A robustness pass before people play it (no new rebuilt functions; docs/DECOMP.md "The robustness pass"). What ran is
listed under "Verified"; every fix names its cause.

- **A crash in melee** (`debris.c`): when a melee car was made again (a new wave, the player at a regen point,
  `melee.c` remake -> `debris_vehicle_reset`) the old car's .MAP textures were freed while pieces thrown off it were
  still flying with them (`piece.to`), and the next frame painted them from freed memory (ASan heap-use-after-free in
  `swr.c` tri_paint; M07 and M09 when steered about). Such a texture is now kept until no piece shows it.
- **I76.ZFS** (`i76fs.c`): a directory block cut short was accepted from 40 bytes on and its missing entries taken
  from the rest of the malloc'd block as it was (uninitialised memory: found by reading the code, then a 1,000-byte
  archive); an entry past the end of the file opened and its
  file then failed as "missing" wherever it was needed; a directory whose next-block word loops was read round to the
  count. Now the archive's length is taken first and such an archive is refused when the folder is opened: "I76.ZFS is
  damaged or incomplete (its directory is cut short or loops / x lies past its end) - copy it from the CD again".
  `malloc(0)` / `realloc(.., 0)` for an empty archive no longer read as "out of memory".
- **The player's car that will not load** (`game.c`): a damaged or missing .VCF / .VDF / model left the player's
  entity with no car record (scene object -1, `car_setup` skipped) but still the player: its all-zero car went NaN on
  the first tick and the NaN camera reached `scene.c` (signed overflow: `(int)floorf(NaN) * 32`) and `bucket.c` (an
  index of -2^63 into the 4097 buckets). Such a mission is now refused: "t01: the player's car (vppirna1.vcf) cannot be
  loaded - its files are missing or damaged"; a melee map whose player car is not made likewise (the original goes on
  without it: 0x402c80 is empty - melee.c's comment corrected). `i76` shows the message in a box and goes back to the
  shell. `car_setup` no longer takes NaN or absurd wheel places, outline, drag, mass, power or suspension values from
  damaged files (ASSUMPTIONS.md).
- **Mouse axes** (`tools/i76.c`): `(2 * y - h) << 16` shifted a negative value (UB) every frame the pointer was in
  the window's upper or left half; now a multiply.
- **Cutscenes** (`smk.c`): 8-bit audio shifted a negative value (`(v - 128) << 8`, three places, UB); a damaged packet's
  unpacked size made `smk_audio` ask for up to 16 GB (and leak its buffer when realloc failed); for raw audio the size
  was a sample word read as a length; a damaged Huffman tree grew past its int16 indices with unchecked reallocs. Now
  multiplies, a 16 MiB cap per packet, the realloc kept, the trees capped at 4096 / 2^20 entries.
- **Music** (`music.c`): a TrackNN.wav claiming a rate of 2^31 - 1 overflowed the mix's int sum (UB, seen with UBSan)
  and stepped 97,000 source frames an output frame; rates above 384,000 are now refused like other unreadable WAVs.
- **Harness leaks** (`tools/i76sim.c`): the keys' input record leaked when the mission had no player car; the shell
  and the file system when a mission or the shell failed to load. `i76` freed nothing when a mission named on the
  command line failed to load.
- **Verified** (ASan + UBSan builds of the Makefile's CORE / DRAW / GAME lists with `src/shell.c`; nothing reported
  unless named above): every mission (T01 - T17, S01 - S07, A01, M01 - M15) for 600 s of game time in `i76sim` with
  frames every 20 s, `-view` going round all 22 view specs (cockpit, 2d, chase, binoculars, PRESET_VIEW_1 - 12,
  TOGGLE_REARVIEW, COCKPIT / FREEEYE / CHASE / OVER / TRACK_VIEW) every 3.7 s, `-keys` pressing each of INPUT.MAP's 49
  digital functions in turn every 1.3 s (weapon_fire with them half the time; the analog throttle held as a value) and
  `-fire` holding every weapon 4 s in 15 - twice, once on the keys alone and once steering in a set pattern (a mission
  that ended early was played again until 600 s were covered; the melee maps steered again after the debris fix);
  valgrind (memcheck, origins) on T01, T06, A01, M02, S04, T13 90 s each and the shell; the shell through a harness
  that includes shell.c: the whole T.R.I.P. (17 missions won, every form, a bookmark saved after each, three loaded
  back), 8 x 30,000 random clicks / keys / typed characters / outcomes reaching every screen, 180 rounds of damaged
  bookmark files (savegame.dir, .cmp, I76PLYR.DEF, trip4.spc, NSCR.DAT), damaged DATABASE.MW2; the SDL game with
  SDL_VIDEO_DRIVER=offscreen through I76_SHELL_SCRIPT into T01, A01, S03, M01, the mission list, a lower-case game
  folder, no CUTSCENE folder, `-movie`, `-nomovies`; I76.ZFS truncated at 10 bytes, 1,000 bytes, 30 MB, inside the
  last directory block and 1,000 bytes short, its directory looped or zeroed, and every file type in it damaged (0.5 -
  3 % of bytes, or cut) under T01, A01, M01 and the shell; missions' .MSN / .TER damaged or cut; 600 damaged or cut
  copies of CREDF01.SMK and 100 of INTROF01.SMK through `smk.c`; a music folder of broken WAVs; no INPUT.MAP,
  GAMEKEY.MAP, KEYBOARD.MAP, DATABASE.MW2 or I76CAR.DEF; a read-only game folder (run as another user) with and
  without a home folder. T01's objective 1 (167.00 s) and the output of every scripts/*.sh run and of `make check` (12
  x "interpreter errors: 0") identical to 0.13.0's. Memory stays flat: 600 s against 60 s of T05 and M01, 48 missions
  launched from the shell in one process against 6.

### Faster drawing (perf)

The game's frame made faster without changing a pixel: every picture and every line `i76sim` prints is byte for byte
what 0.13.0 gives (10 runs, 311 PNG frames and their stdout compared with cmp; a hash of every frame drawn in the six
timed scenes; drawn in 1, 5 and 7 row parts and by 4 threads, which ThreadSanitizer finds no race in).

- `tools/perfbench.c` (not in "all": `make build/perfbench`; `scripts/perfbench.sh <gamedir> [scene]`): `i76sim`
  itself with its ticks and drawing calls timed (CPU ms per tick and per drawn frame, mean and worst) and every drawn
  frame hashed; `PERFBENCH_FROM`, `_PARTS`, `_THREADS`, `_LOG`, `_PNG` (the file's head). Scenes: T01 through the
  town, T06 by night, T01's fight (160 - 205 s), M01 with seven opponents, T01 from overhead (PRESET_VIEW_10) and
  in the cockpit.
- The rasteriser (`src/swr.c`): each triangle's rows visit only the pixels that can be inside - a span from the edge
  functions widened by a bound on their float rounding, the inside test itself unchanged - instead of the whole
  bounding box; the paint's fields and the corners in locals; repeating power-of-two textures wrapped by a mask;
  float to int floor / ceil without the library call on x86 (same values, the out-of-range ones too). Smoke and
  other TBL sprites work out each texel column and row once. `swr_clear` fills rows and clears its planes at once.
- `src/scene.c`: the band under the sky works out a row's colour once when the camera does not roll;
  `scene_sky_colour` (the sky texture averaged, every frame) is kept until the sky or palette changes;
  `scene_object_bounds` (every vertex of the object, twice a frame per object and in the collisions) is kept until
  one of its models, their places or flags change; a world object wholly beyond a side of the picture keeps its
  record (key, bucket, face-tree tag) but its faces are not transformed, lit and filed; the terrain pass's level map
  is filled a leaf's row at a time. The HUD's blits visit only the rows and columns inside the picture.
- A batch (`swr.h`): from `swr_batch_begin` to `swr_batch_end` the drawing calls on a target are kept in order and
  then done per block of four rows, which can be handed to threads - every pixel gets the same operations in the same
  order, so the picture is the same for any number of parts. `scene_draw` and the 3D dashboard (`dash_draw`) draw
  through it; the band and the layer clear moved into `swr.c` (`swr_band`, `swr_clear_layer`) so that all of
  scene_draw's drawing goes through the batch.
- `tools/i76.c`: the drawing shared over up to 8 threads (SDL threads; `I76_THREADS=n`); a frame is drawn only
  after a tick ran (between ticks the picture would be the same - as `i76sim` draws once a tick), and the loop
  sleeps until the next tick is due instead of drawing it again; vsync on in a mission (the menu and the films keep
  their own pace); at most 4 ticks a frame, the rest of a backlog dropped (no spiral of death: a machine too slow
  for real time plays slower). The window's texture is ARGB8888, filled straight from the picture (SDL's Metal
  renderer has no RGB24 textures: SDL converted each frame into a copy first). The cloud drift, once a drawn frame,
  is now once a tick, as in `i76sim`.

CPU milliseconds per drawn frame (perfbench mean, one thread, on the shared 2-core x86-64 machine the work was done
on - absolute numbers are this machine's; before and after were run one after the other per scene):

| scene | 0.13.0 ms/frame | perf ms/frame | scene_draw ms | worst frame ms | game_tick ms | pictures' hash (both) |
|---|---|---|---|---|---|---|
| town | 10.98 | 7.19 (-35%) | 10.26 -> 6.77 | 19.3 -> 13.2 | 0.10 -> 0.10 | `4fca671c5be9d115` |
| night | 11.60 | 7.18 (-38%) | 10.81 -> 6.76 | 37.4 -> 22.5 | 0.19 -> 0.18 | `f646c0946241da44` |
| fight | 11.61 | 7.40 (-36%) | 10.83 -> 6.97 | 48.5 -> 47.1 | 0.07 -> 0.06 | `d62eb4158b100a4c` |
| melee | 11.52 | 6.98 (-39%) | 10.78 -> 6.55 | 28.0 -> 14.4 | 0.21 -> 0.21 | `91efb2e6385414a4` |
| overhead | 9.82 | 7.75 (-21%) | 9.34 -> 7.53 | 17.9 -> 12.9 | 0.10 -> 0.09 | `c3db3dea67e1a0a2` |
| cockpit | 13.98 | 8.87 (-37%) | 9.94 -> 6.49 | 25.1 -> 23.9 | 0.10 -> 0.10 | `a6249a272af7894d` |

The worst frame is mostly the first one drawn (its textures are loaded then: the fight's at 160 s); later in the
fight no frame takes over 14 ms. A tick is 0.06 - 0.2 ms (at most 9 ms). On the owner's machine the frame is drawn
by several cores (not measurable on this one) and only 30 times a second instead of at the display's rate.
On this 2-core machine, quiet, wall-clock with perfbench's thread runner: 1 thread -> 2 threads 9.84 -> 6.83 ms
(town), 9.97 -> 6.73 (night), 10.59 -> 8.93 (fight), with the same hashes.

### Graphic Detail and Audio options obeyed; the ground scatter (detail)

- OPTIONS' Graphic Detail (state 5, I76SHELL.DLL 0x1003e7c0 / 0x1003eef0) and Audio Control (state 6, 0x10039a90 /
  0x10039530 / 0x10039b50) pages in `src/shell.c`: every item, value table, step rule, the bars, Reset (the preset),
  Done (I76PLYR.DEF), Cancel and Esc as the original's; values redrawn over what was under them. Checked with
  `i76shot -shell` PNGs.
- The game obeys the detail options (I76.EXE 0x5e14d0; `scene_set_detail`): the parts' detail levels (0x424b90's
  pick by the SDFC / VDFC ranges, 0x47dc70's names by level and state - SGEO (3, 2), VGEO (7, 4), WGEO), shadows off /
  at level 3 / at the object's level, Terrain Resolution (0x48e300), Terrain Textures (0x48f7b0's flat colour),
  Clouds (0x407b40's two ways: without them a flat sky and the band from the eye + 80, no sun), Visibility Range
  (0x403360: the camera's far distance 150 or WRLD +298), Monitor Brightness (0x43c1e0's table), Rear Mirror on /
  off (0x471060).
- The ground scatter (0x42ed80 / 0x42edc0) rebuilt in `src/scatter.c`: the backdrop SDF's 16 quads on a 100-unit
  grid round the camera, by surface type, turned to the camera, each face its own type-4 bucket polygon.
- The sound bytes: effects / voice levels and channels (0x4671d0, 0x467100) and the music level (`sfx_set_levels`).
- `i76` and `i76sim` read I76PLYR.DEF at a mission's start without the shell too; `i76sim -detail <hex>` sets the
  14 bytes and prints scene_draw's time and the objects' levels for each frame written.
- Read: the in-game menu (MAIN_MENU 0x20 -> 0x44b8f0 / 0x44b9c0, its pages and handlers) and Control Configuration
  (0x100093a0) - not rebuilt. docs/DECOMP.md "Graphic Detail, Audio Control, the in-game menu and the detail options".

### The car's equipment: passive specials, weapons and add-ons as components (specials2)

The car's equipment from I76.EXE: the passive specials, the add-ons' and the weapons' damage, the specials panel.

- `src/special.c`: every car keeps its add-ons (one set per entity; `special_of`, `special_peek`), read again when a
  car is made (wreck.c's set-up, 0x4294e0, and a melee's new car). The passive classes: Blower (3) - 0x471df0 sets
  vehicle +0x128 = 1.25 (dyn.c's power_scale: the engine's force, the drivers' planning); Heated Seats (8) - 0x456640
  gives each weapon 1.1 x its ammunition (`combat_more_ammo`); Structo Bmpr (5), Mud Flaps (7), Curb Feelers (6) -
  0x42bac0's multipliers (chassis 2 at the front and back, + 0.1 anywhere; armour 1.1) in `combat.c` vehicle_armour;
  Cup Holders (9) - 0x42bf90 turns one blow in ten aside (rand() % 100 < 10). The add-ons' damage function 0x42d8a0
  (`special_damage`: past its hit points the add-on loses hit points, uses and running); the player's car's add-ons have
  4 x 10 hit points (0x4294e0). The jammer's test (0x421e30) works for any car's add-ons.
- `src/wreck.c`: the component slots 10 - 16 (the .VCF's weapons, `combat_weapon_comp` / `combat_weapon_damage`:
  0x456890, 0x4568d0, 0x456110) and 17 - 19 (the add-ons) are in: 0x4294e0 puts the weapons into the regions by their
  group (a, b, the hardpoint's x: 0x455140, table 0x429c38) and add-ons 0 and 1 into a random region each; 0x42bf90
  reads a slot's hit points by class, hits weapons and add-ons with their own damage functions and soaks a quarter of
  a broken one's maximum; 0x42d0a0's share is over all twenty slots.
- `src/combat.c`: each weapon has its hit points (W+0xc = T+0x5c = GDFC +0x30). `src/wgroup.c`: a weapon without them
  does not fire, clicks (WMISS.WAV) when its key is held and is cycled away from (0x4579b0 -> 0x457a30, CAMMO.WAV);
  the port's direct trigger bits (`game_input.fire`, the test harness's) skip it too. `src/turret.c`: a turret turns
  at W+0xc / T+0x5c of its speed (0x455560).
- `src/hud.c`: the specials panel (0x42dfc0 at the set-up, 0x42d9d0 each frame): per add-on its diode (hit points in
  percent: off / green / yellow / red / drk), its label (`structo_off`, `radar_on` while running ...) and its uses on
  the counter wheels (0x42dcd0); the weapons' diodes follow their hit points (0x456c10, each frame).
- `i76sim -hurt "t:slot:amount ..."` deals a blow to a component of the player's car (wreck_component_hit); `-wreck`
  prints each car's weapons and add-ons at the end; `-combat` prints each blow's side, multipliers and the armour /
  chassis before and after.
- Verified (i76sim): `t01 300 -chase taurus`: objective 1 at 167.00 s. `t01 50 -keys ... -hurt "30:12:5000
  33:13:150"`: the selected 50cal's slot destroyed at 30.00 s -> CAMMO.WAV and the selection to group 1 (25mm) at
  30.03 s; hardpoint1_fire at 36 s clicks WMISS.WAV each frame and fires nothing (2000 rounds kept); the 25mm (250 /
  400) fires 7 rounds; frames: the 50cal's diode drk, the 25mm's yellow. `shell 40 -hurt "20:17:15 30:17:30"` (the
  shell's car vppt01, a Structo Bmpr): the panel shows STRUCTO BMPR, 0001, diode off; 40 -> 25 of 40 at 20 s (yellow);
  destroyed at 30 s (drk, 0000, uses 0). `shell ... -combat`: collisions of 3 at the front of the shell's car take
  ftol(3 / 2) = 1 off its chassis (multiplier 2.00), a ground hit of 1 at the back takes 0. `-wreck` on T03 / T06 /
  T14: computer cars' weapons and add-ons take blows (t03al02's Structo Bmpr destroyed at 84.27 s), cup holders turn
  blows aside (t10cp01 at 228.10 s and 236.00 s).
- The fights changed with weapons and add-ons as components (they take blows that went to the engine, wheels and
  brakes; broken ones soak a quarter of their maximum, up to 150) and with the computer cars' specials (blowers,
  bumpers, cup holders). Harness commands re-tuned (each says so in its script):
  - T03: the radar path from 52 s rather than 50 (from 50 Taurus - now with his Blower - turns over at 242 s);
    won at 1221.57 s (was 1220.67).
  - T05: `-aimat ... 50` rather than 40 (objective 2 came at 1237 s, too late); won at 1247.53 s (was 1231.47).
  - T06: `-aimfire 15` rather than 12 (enemy4 outlived the 1,500 s); won at 1120.00 s (was 1025.00).
  - T08: from 300 s the gunner on the keys (`-aimspeed 20 -stage "at 300; keys; aimat ... 30; aimfire 15"`) after the
    attack driver (alone it turned the car over at 565 s, or the warehouse fell); won at 828.27 s (was 1431.27).
  - T10: the attack driver on policemen within 60 rather than 80 (the car turned over at 289 s); won at 543.77 s (was
    486.67).
  - T14: `-aimat ... 50` rather than 40 (the swat car shot the van to death at 198 s); won at 342.83 s (as before).
  - T17: `-aimat ... 20` rather than 40 (enemy1 and enemy2 outlived the 1,500 s); won at 506.50 s (was 533.37).
  - S01: `-aimfire 15` rather than 12 (the creepers outlived the 1,500 s); won at 1097.50 s (was 956.20).
  - S02: `-aimat ... 30` rather than 40 (the MondoBurger fell at 987 s); won at 598.83 s (was 689.27).
  - S07: the fourth -via point at 22 rather than 20 (the escorts outlived the 900 s); won at 241.33 s (was 203.50).
  - Unchanged and still won: T02 (592.97 s, was 712.97), T04 (717.87, was 659.07), T07 (875.00, was 1012.00), T11
    (695.03), T15 (342.47), T16 (156.57, was 148.50), A01 (608.00, was 607.00). S03 and S04 are lost on the 0.13.0
    baseline as well (S03 "You Died!" at 370.30 s, S04 at 823.87 s) and still are; T09, T12, T13 are not won (as before).
- Also checked: `make check` twelve "interpreter errors: 0"; ASan / UBSan clean on t01, t03, t06, a01 (200 s, -wreck)
  and on the -hurt runs; `make i76` (SDL3) without warnings.

### The computer drivers fire every weapon family (aimtests)

- The computer's drivers fire every weapon family (`src/ai_aim.c`, docs/DECOMP.md "The aim tests by family"): the
  mortar tests of 0x413b64 (the ezk mortar's direct shot along the nose at 500 within 0.2 s; HE / WP / cluster bomb:
  the target where it will be in 0.3 / 0.25 / 0.4 s within 20 / 20 / 12.2 of the car's place + 80 along the gun),
  the guided rockets' of 0x413fd7 (a skill roll, within 250, the gun within acos 0.85 - 0.95 of the target, a heat
  seeker's target nose along the gun's axis, a clear line) and flame's of 0x414288 (within 20, the gun within
  acos 0.6). Aim-nein, drradar and cherub missiles, the mortars, the cluster bomb, the flamethrower, gas launcher and
  napalm are now fired by computer cars (and by class-8 objects, sact.c's artillery, through the same test).
- Fixed in the existing tests (ai_combat.c): the guns' test takes the target's bounding-sphere centre (0x4223e0), not
  its origin; the droppers' "in the air" test is on the dropping car (0x41444b), not on the target.
- 0x420170, the radar targets of the cars other than the player's (a driver's order target, the player's car for a
  class-8 object - which turn their turrets and steer their radar missiles), is rebuilt and held back (i76sim
  -radars): DECOMP's "Who sets what" said nothing else wrote the radar's target; 0x4202d0 does, every frame.
- i76sim: -radars; the summary prints the yes count of each new test.
- scripts: T03, T05, T14, T17 and S01 re-tuned (the fights went otherwise and those runs lost): T03 drives road 0 to
  the Bar-D itself after objective 2 and attacks its defenders; T05's gunner keeps 80 off and drives on once
  objective 2 is done; T14's gunner takes cop3 first and closes in at 15; T17's gunner keeps 80 off; S01's gunner
  takes on enemy1 on the way, and leaves the trailer park over the bridge for the last creepers.

### hpLesser fixed; T09 and T13 (t0913)

T09 and T13 won headless; S04's run wins again; one game bug fixed (hpLesser), the rest is the harness.

- **hpLesser read the wrong argument** (`combat.c`): the scripts call it as hpLesser(entity, 0 or 1, value) and the
  dispatcher passes all three argument slots (0x40d840 .. 0x40d851: +0x1000 the entity, +0x1004, +0x1008); 0x40af00
  compares the health (0x40aae0) with the *third* (`[esp + 0xc]` on entry; `value > health`). The port compared with
  the second (0 or 1), so hpLesser was never true: Calisto never counted as disabled (T09), ENEMY7 never turned on
  the player (T13), Malocchio never broke off (T17), the T08 creepers and T03's Bar-D defenders never reacted.
- **Read again, found as the port has them (no change):** 0x42bf90's roll (a blow that picks an already destroyed
  component kills the car when sum x 2.5 (0.1 for the player in single player) > (rand() % 100) x the share of all
  component hit points left - so a car with a destroyed component does die to the next blows there); 0x42bac0 (types
  1 / 2 wear the side's armour, type 4 - flame - passes straight to the components, the top passes everything);
  the flame stream (0x46d090 adds a point per shot up to 19, 0x46d300 takes two off a record whose gun did not fire,
  both once per drawn frame: 0x46d300 is the first call of 0x407550, which 0x401290 calls once a loop after
  0x455d90 - so at 30 frames a second and 20 shots a second the stream is 2 - 3 points, a point a unit along the
  gun's forward axis, and it is freed every third frame); the gas launcher's burn (max(1, ftol(30 x dt)) of type 4 a
  tested segment a frame); 0x458340's shot timing (the remainder under 0.01 s dropped) and 0x458710's ammunition (one
  a shot; an option at 0x4db474 spares the player's - not rebuilt, off).
- **T09** (`scripts/missions_t09_t13.sh`, 50.6 s): the Piranha's gas launcher faces backwards (its hardpoint at
  z -2.34, forward (0, 0.09, -1)), so `-pursue calisto 60 -6` (a negative gap: overtake and keep 6 ahead along his
  heading) with the flame held while he is behind within 0.4 rad and 12: one burn of 1 point damages his brakes
  (149 / 150, health 27.9 < 32) at 40.0 s, he sits, objective 1 at 42.0 s.
- **T13** (665.6 s): the gunner (-aimlead 175, -aimclear, -aimtest) takes ENEMY10 / ENEMY1, then ENEMY2 / ENEMY3
  (they start when the player comes within 50 of the path "dirt"), then ENEMY4 - 6 at the truck stop (objective 1 at
  seven), then waits 250 from ENEMY7's hiding place facing it; the kamikazes start and are blown up at "nukeme", the
  ninth death starts ENEMY7, which goes for the truck stop until hurt below 50 and is killed. Before, the gunner kept
  firing with none of its marks left (at its own place) and had spent 1,900 rounds that way.
- **S04** (`scripts/scenarios.sh`, 623.9 s): it lost because the harness's -aimclear / -aimsafe line test
  (`combat_blocked`) knew structure classes 2, 7, 10 only while shots now meet every class: the gunner fired into
  trees, signs and houses and the wreckers (s04vc02) levelled the post office (6,915 of its 5,000 points by them, 75
  by the player). The harness now tests the line against every class (`combat_shot_blocked`) and S04 runs with
  -aimtest -aimlead 175.
- **Re-tuned for the hpLesser fix** (the game's runs changed): T03 (the gunner at the defenders left once the Bar-D is
  down: 1,256.7 s), T08 (to within 80 of the warehouse first, then from 20 s after objective 1 the gunner at the
  creepers: 1,020.3 s), T17 (-aimspeed 20 -aimlead 175: 321.9 s). The others win at the times they did.
- **i76sim** (harness only): `-pursue name v -gap` leads; `-aimcone a` (and stage "aimcone"); `-aimtest` (and stage
  "aimtest": each weapon fires only while its straight shot at the GDF speed would meet the mark's car box,
  `combat_sweep`); stage "aimsafe d"; -aimat holds fire with no mark left. `combat_gun` carries the GDF's speed and
  life; `col_line_part` (col.c) tests a part against a line with a growth (0x413570's test, used with 0 for now).
- **Found, not changed:** 0x413570 (the drivers' clear line before they fire) walks the same collision lists as the
  shots - every structure class 0x46b480 gives a kind - with each object's sphere + 3 (0x41370a) and 0x476610 grown
  by 3, faces off (0x413762 / 0x413768), skipping classes 1, 8, 9 (0x42e570) and the target; the port's
  `combat_blocked` (ai_combat.c's `line_clear`) still tests classes 2, 7, 10 with no growth. Changed in a trial it
  turned T06, T08, S01 and S07 (the drivers hold fire behind trees and signs), so it is left for whoever owns the
  drivers' combat. S03's run already lost in 0.13.0 (the player dies at 6 min 10 s), contrary to its notes.
- Verified: T01 objective 1 at 167.00 s; every script in `scripts/` wins but T12 (not won before) and S03 (lost
  before); `make check` twelve "interpreter errors: 0"; ASan / UBSan clean on t01, t03, t06, a01 (200 s) and the
  T09 / T13 / S04 option paths.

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

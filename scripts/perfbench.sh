#!/bin/sh
# The heavy scenes timed by tools/perfbench.c (CHANGELOG, "perf"): CPU milliseconds per drawn frame and per game tick,
# and a hash of every frame's pixels (the same hash before and after a speed-up proves the pictures unchanged).
#   make build/perfbench && sh scripts/perfbench.sh <gamedir> [scene ...]   (from the source folder)
# scenes: town (T01 through the town on the chase), night (T06 by night on the road north), fight (T01's fight at the
# end of the chase), melee (M01 with seven opponents), overhead (T01 under PRESET_VIEW_10), cockpit (T01 in the car)
set -eu
DIR=$1
shift
BENCH=${BENCH:-build/perfbench}
ALL=${*:-"town night fight melee overhead cockpit"}
F=/tmp/perfbench_$$_
EVERY=0.0333333
for s in $ALL; do
  echo "== $s"
  case $s in
    town)     $BENCH "$DIR" t01 60 $F $EVERY -chase taurus ;;
    night)    PERFBENCH_FROM=34 $BENCH "$DIR" t06 100 $F $EVERY -release 34 3000 -via "9260:41650:30 9260:41750:30 \
9260:41850:30 9260:41900:25 9258:41946:25 9241:41996:25 9211:42038:25 9172:42073:25 9129:42100:25 9081:42124:25 \
9031:42144:25 8979:42159:25 8929:42171:25 8878:42180:25 8827:42185:25 8776:42186:25" ;;
    fight)    PERFBENCH_FROM=160 $BENCH "$DIR" t01 205 $F $EVERY -chase taurus -release 168 200 -aim 4215 38691 60 \
                -fire "185-195:4" ;;
    melee)    $BENCH "$DIR" m01 60 $F $EVERY -melee "vppirna1 vgoon1 vcpolic1 vfcoupe1 vdstag1 vugcobr1 vmxmarx1 vazamz1" \
                -attack vgoon1 ;;
    overhead) $BENCH "$DIR" t01 60 $F $EVERY -chase taurus -view "PRESET_VIEW_10" ;;
    cockpit)  $BENCH "$DIR" t01 60 $F $EVERY -chase taurus -view "cockpit" ;;
    *) echo "unknown scene $s" >&2; exit 2 ;;
  esac > /dev/null
done

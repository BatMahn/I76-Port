#!/bin/sh
# The headless runs that win T02, T03, T04 and T05 with i76sim's test drivers (CHANGELOG, "missions2"). The game is
# not changed for them: the points are the missions' own roads (I76_ROADS=1 i76tool <dir> msn <m>) and script paths
# (I76_PATHS=1), driven on the keys or by the original's drivers.
#   sh scripts/missions_t02_t05.sh <gamedir> [t02|t03|t04|t05]      (from the source folder, after "make")
set -eu
DIR=$1
ONLY=${2:-all}
SIM=build/i76sim
show() { grep -E "objective [0-9]+ done|mission (over|FAILED)" || true; }

if [ "$ONLY" = all ] || [ "$ONLY" = t02 ]; then
  # the race on the keys through the race's own paths (racing1 .. racing4) at up to 55 units a second, then brownfld
  # to the Leadsled gang, who sit at leveland's start until the player comes; the gunner fires only while aimed
  R="8460:43590:55 8585:43470:55 8505:43335:55 8375:43410:55 8190:43395:55 8110:43395:55 7960:43395:55 7860:43395:55"
  R="$R 7575:43390:55 7520:43570:55 7680:43700:55 7835:43985:55 7750:44190:55 8140:44270:55 8385:44310:55 8430:44315:55"
  R="$R 8750:44475:55 8960:44475:55 8985:44625 8985:44785 8965:44940 8835:45230 8695:45430 8605:45740 8605:46075"
  echo "t02:"; $SIM "$DIR" t02 1500 -chase taurus -goto wtrtank@85:10 -release 93 3000 -via "$R" \
    -aimat "ledsled,wingman1,wingman2" 40 -aimfire 12 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t03 ]; then
  # the script's own fight1 / radar paths to where objective 2 starts, then with Taurus, fighting whoever comes within
  # 100; once objective 3 is done, the gunner north of the Bar-D
  A=""
  for e in enemy1 enemy3 enemy4 enemy5 enemy6 enemy2; do A="$A -attack $e@61~100"; done
  echo "t03:"; $SIM "$DIR" t03 1600 -goto fight1@0:30 -goto radar@50:30 -chase taurus@60 $A \
    -release 1130 3000 -via "1613:46690" -aim 1630 46555 125 -fire "1200-3000:12" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t04 ]; then
  # five laps on the keys through the track's own path, then the gunner at Patriot and his buddies
  echo "t04:"; $SIM "$DIR" t04 1500 -release 58 3000 -viapath tofinish 5 -aimat "patriot,bandit,knight" 40 -aimfire 12 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t05 ]; then
  # the gunner at the three creepers; from 830 s the roads 1, 0, 7 (over the bridge), 3 (Oil Well Road) and 4 to the
  # second jump at full speed (70 units a second wanted: the car reaches about 58) and on along road 5 to Fisher's Field
  V="10970:44390:25 10953:44441:25 10928:44485:25 10892:44521:25 10848:44546:25 10798:44555:25 10747:44555:25"
  V="$V 10696:44555:25 10644:44556:25 10603:44582:25 10549:44590:25 10495:44590:25 10470:44565:25 10470:44465:30"
  V="$V 10470:44365:30 10470:44265:30 10470:44165:30 10470:44065:25 10415:44060:30 10310:44060:30 10198:44060:30"
  V="$V 10091:44060:30 9977:44060:30 9880:44065:25 9828:44083:25 9782:44104:25 9731:44099:25 9681:44085:25"
  V="$V 9632:44071:25 9580:44061:25 9529:44054:25 9484:44030:25 9449:43993:25 9429:43947:25 9435:43897:25"
  V="$V 9454:43849:25 9449:43800:25 9417:43760:25 9370:43738:25 9319:43736:25 9269:43746:25 9224:43770:25"
  V="$V 9192:43810:25 9175:43859:25 9164:43911:25 9144:43966:25 9112:44021:25 9065:44060:25 9020:44070:25"
  V="$V 8945:44070:25 8890:44070:25 8841:44052:20 8805:44015:20 8791:43965:20 8785:43914:20 8768:43865:20"
  V="$V 8724:43840:20 8677:43855:20 8649:43898:20 8630:43947:20 8611:43995:20 8577:44032:20 8530:44022:20"
  V="$V 8501:43982:20 8451:43979:20 8411:44009:20 8368:44034:20 8325:44015:20 8310:43967:20 8268:43946:20"
  V="$V 8236:43982:20 8227:44033:20 8211:44082:20 8166:44099:20 8127:44071:20 8110:44023:20 8099:43973:20"
  V="$V 8070:43935:20 8028:43959:20 8006:44006:20 7970:44035:25 7918:44034:25 7866:44032:25 7814:44030:25"
  V="$V 7763:44027:25 7716:44008:25 7676:43976:25 7639:43941:25 7592:43920:25 7541:43912:25 7488:43910:25"
  V="$V 7436:43910:25 7382:43910:25 7370:43910:70 6885:43910:70 6620:43905:70 6580:43889:25 6536:43865:25"
  V="$V 6500:43829:25 6474:43785:25 6458:43737:25 6449:43687:25 6445:43637:25 6446:43586:25 6448:43535:25"
  V="$V 6452:43485:25 6455:43434:25 6455:43385:25 6470:43335:10"
  echo "t05:"; $SIM "$DIR" t05 1500 -drive "0:1:0 60:-1:0" -release 60 3000 -aimat "enemy10,enemy11,ENEMY1" 40 -aimfire 12 \
    -viafrom 830 -via "$V" | show
fi

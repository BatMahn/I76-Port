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
  R="$R 7575:43390:55 7520:43570:55 7680:43700:35 7835:43985:28 7750:44190:45 8140:44270:55 8385:44310:55 8430:44315:55"
  R="$R 8750:44475:50 8960:44475:30 8985:44625 8985:44785 8965:44940 8835:45230 8695:45430 8605:45740 8605:46075"
  # routes3: then road 7 (Leveland's road, all its points, at 25) north to the school - with the routes the gang drive
  # it to the school when the player comes, and the gunner's straight line from brownfld's end sticks on the hills
  L="8605:46140:25 8605:46155:25 8605:46205:25 8605:46255:25 8605:46305:25 8605:46352:25 8605:46408:25 8605:46466:25 8605:46527:25"
  L="$L 8605:46593:25 8605:46659:25 8605:46722:25 8605:46777:25 8605:46834:25 8603:46885:25 8592:46935:25 8567:46979:25 8530:47014:25"
  L="$L 8486:47038:25 8437:47056:25 8387:47068:25 8336:47078:25 8285:47088:25 8235:47099:25 8186:47115:25 8142:47140:25 8109:47178:25"
  L="$L 8096:47226:25 8098:47278:25 8112:47327:25 8142:47368:25 8185:47396:25 8233:47412:25 8284:47421:25 8336:47423:25 8387:47423:25"
  L="$L 8439:47420:25 8492:47415:25 8542:47410:25 8593:47404:25 8644:47399:25 8697:47394:25 8748:47391:25 8800:47391:25 8851:47394:25"
  L="$L 8902:47403:25 8949:47423:25 8986:47457:25 9008:47504:25 9035:47546:25 9072:47582:25 9113:47612:25 9156:47638:25 9200:47663:25"
  L="$L 9245:47687:25 9290:47712:25 9333:47739:25 9374:47769:25 9410:47804:25 9439:47846:25 9457:47893:25 9463:47944:25 9458:47994:25"
  L="$L 9444:48043:25 9421:48088:25 9384:48123:25 9338:48143:25 9288:48152:25 9237:48152:25 9187:48147:25 9137:48138:25 9087:48127:25"
  L="$L 9037:48114:25 8988:48100:25 8939:48085:25 8890:48069:25 8840:48053:25 8790:48038:25 8741:48022:25 8692:48008:25 8642:47995:25"
  L="$L 8593:47984:25 8543:47974:25 8492:47968:25 8441:47967:25 8391:47972:25 8343:47988:25 8301:48017:25 8270:48057:25 8252:48104:25"
  L="$L 8243:48154:25 8240:48205:25 8243:48256:25 8254:48307:25 8275:48353:25 8305:48394:25 8345:48426:25 8390:48450:25 8439:48467:25"
  L="$L 8488:48479:25 8540:48486:25 8590:48491:25 8640:48494:25 8692:48497:25 8743:48500:25 8794:48505:25 8844:48513:25 8892:48528:25"
  L="$L 8932:48559:25 8949:48606:25 8944:48656:25 8926:48705:25 8903:48751:25 8874:48795:25 8842:48836:25 8806:48873:25 8768:48907:25"
  L="$L 8728:48938:25 8685:48966:25 8642:48991:25 8598:49015:25 8550:49038:25 8502:49060:25 8455:49081:25 8408:49102:25 8361:49124:25"
  L="$L 8315:49147:25 8271:49172:25 8229:49202:25 8192:49238:25 8164:49281:25 8151:49330:25 8150:49385:25 8150:49435:25"
  # tune1 (0.14.0): released at 97, not 93 (Taurus now starts at about 100 and the keys, released beside him, backed
  # into him until 110); 35 / 28 up the crest at (7835, 43985) and 50 / 30 over the finish (at 55 the car flew off the
  # crest at 178 s and rolled at the finish at 198 s); the gunner tests and leads its shots (-aimtest -aimlead 175:
  # 3179 shots, 100 hits, the guns ran dry with ledsled and wingman1 untouched at the school)
  # far: with the far cars' coarse step (far.c) the car circles Taurus at the line until 86 s and, released at 97,
  # crossed the line early ("You gotta line-up to race", 100.9 s); released at 93 it lines up
  echo "t02:"; $SIM "$DIR" t02 1500 -chase taurus -goto wtrtank@85:10 -release 93 3000 -via "$R $L" \
    -aimat "ledsled,wingman1,wingman2" 40 -aimfire 12 -aimtest -aimlead 175 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t03 ]; then
  # the script's own fight1 / radar paths to where objective 2 starts, then with Taurus, fighting whoever comes within
  # 100 (tune1: then the Bar-D and its defenders, below)
  # tune1 (0.14.0): no fight2 path at 230 s - enemy1 lived on, Taurus stayed with him and objective 2 came at 389 s;
  # following Taurus it comes at 258.6 s. Then the Bar-D is shot down first, as soon as the car reaches it (the
  # script's success, m8@2999 - 3037, wants the Bar-D dead and every enemy dead, in either order): fighting the
  # defenders first, the car's 50cal and cannon were shot off (weapons as components: "weapon 3 / 4 is gone" by 915 s)
  # and it had nothing left for the Bar-D; then the gunner, not the attack driver, takes the defenders (with the
  # attack driver, Taurus - now driving his "overdone" path past the Bar-D - rolled in the brawl at 700 - 740 s)
  # far: with the far cars' coarse step (far.c) enemy1 and enemy3 held the attack driver in a ditch at (900, 48940)
  # from 100 s to the end; the radar goto from 52 s instead of 50 meets the fight elsewhere
  # rt1: with the drivers' clear line (0x413570) and the computer's radar targets (0x420170) the attack driver fought
  # enemy1 / enemy3 in the ditch at (900, 48900) from 61 s for 270 s without killing either and the car died on its
  # roof at 330.5 s; now the keys' gunner takes them from 61 s (at 25, leading by 175, firing only on shots that
  # would meet: objective 2 at 225.5 s), then the chase entry again (Taurus; the -attack entries for whoever comes within
  # 100 are gone) to the Bar-D as before
  echo "t03:"; $SIM "$DIR" t03 1600 -goto fight1@0:30 -goto radar@52:30 -chase taurus@60 \
    -stage "at 61; keys; aimat enemy1,enemy3 25; aimfire 12; aimlead 175; aimtest" -stage "dead enemy1,enemy3; auto" \
    -stage "near 1598 46774 80; keys; aim 1630 46555 125; aimfire 12; aimcone 0.1" \
    -stage "dead barD; aimat enemy4,enemy2,enemy5,enemy6 30; aimfire 12; aimcone 0.1" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t04 ]; then
  # five laps on the keys through the track's own path at 45 units a second (the racers now lap in 44 - 50 s: routes,
  # routes2), then the gunner at Patriot and his buddies
  echo "t04:"; $SIM "$DIR" t04 1500 -release 58 3000 -viapath tofinish 5:45 -aimat "patriot,bandit,knight" 40 -aimfire 12 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t05 ]; then
  # the gunner at the three creepers; from 400 s the roads 1, 0, 7 (over the bridge), 3 (Oil Well Road) and 4 to the
  # second jump at 57 units a second and on along road 5 to Fisher's Field. routes3: with the routes the script's goto
  # leaves the car 3 units off the old line, so the keys tap left at 30 s to pass Taurus within 100 (objective 1); the
  # creepers die by 400 s, not 825; at full speed the car now lands too far for the turn after the second jump.
  # land: the keys' route starts at road 1's bend west of the car (not its east end), from 400 s, damped (-viadamp:
  # it fishtailed along road 0 at 13 units a second), at 30 / 35 where it was 20 / 25 - with the helicopters flying
  # (heli.c) enemy14 / enemy15 leave their pad 175 s after objective 3 is given (403.5 s) and hover over Skeeter at
  # the field from about 630 s, and the script's success wants no enemy within 250 of the player there (m0@2872
  # isWithinEnemy): "Hurry!" - the car now arrives at 598 s
  V="10603:44582:35 10549:44590:35 10495:44590:35 10470:44565:35 10470:44465:30 10470:44365:30 10470:44265:30"
  V="$V 10470:44165:30 10470:44065:35 10415:44060:30 10310:44060:30 10198:44060:30 10091:44060:30 9977:44060:30"
  V="$V 9880:44065:35 9828:44083:35 9782:44104:35 9731:44099:35 9681:44085:35 9632:44071:35 9580:44061:35 9529:44054:35"
  V="$V 9484:44030:35 9449:43993:35 9429:43947:35 9435:43897:35 9454:43849:35 9449:43800:35 9417:43760:35 9370:43738:35"
  V="$V 9319:43736:35 9269:43746:35 9224:43770:35 9192:43810:35 9175:43859:35 9164:43911:35 9144:43966:35 9112:44021:35"
  V="$V 9065:44060:35 9020:44070:35 8945:44070:35 8890:44070:35 8841:44052:30 8805:44015:30 8791:43965:30 8785:43914:30"
  V="$V 8768:43865:30 8724:43840:30 8677:43855:30 8649:43898:30 8630:43947:30 8611:43995:30 8577:44032:30 8530:44022:30"
  V="$V 8501:43982:30 8451:43979:30 8411:44009:30 8368:44034:30 8325:44015:30 8310:43967:30 8268:43946:30 8236:43982:30"
  V="$V 8227:44033:30 8211:44082:30 8166:44099:30 8127:44071:30 8110:44023:30 8099:43973:30 8070:43935:30 8028:43959:30"
  V="$V 8006:44006:30 7970:44035:35 7918:44034:35 7866:44032:35 7814:44030:35 7763:44027:35 7716:44008:35 7676:43976:35"
  V="$V 7639:43941:35 7592:43920:35 7541:43912:35 7488:43910:35 7436:43910:35 7382:43910:35 7370:43910:57 6885:43910:57"
  V="$V 6620:43905:57 6580:43889:35 6536:43865:35 6500:43829:35 6474:43785:35 6458:43737:35 6449:43687:35 6445:43637:35"
  V="$V 6446:43586:35 6448:43535:35 6452:43485:35 6455:43434:35 6455:43385:35 6470:43335:10"
  # tune1 (0.14.0): enemy10 closed in on the gunner at 40 and the two danced within 10 units of each other (it fired
  # only within 0.05 of its mark): the gunner holds 30, fires within 0.3 and closes at up to 25 (ENEMY1 waits 1,300 to
  # the north); the keys' route starts once objective 2 is done (a stage) rather than at 400 s - objective 2 came at
  # 608.6 s, after which the route reaches the field 196 s after objective 3 is given, as before
  echo "t05:"; $SIM "$DIR" t05 1500 -drive "0:1:0 30:1:-1 30.4:1:0 60:-1:0" -release 60 3000 -aimat "enemy10,enemy11,ENEMY1" 30 -aimfire 12 \
    -aimcone 0.3 -aimspeed 25 -viadamp 0.2 -stage "obj 2; via $V" | show
fi

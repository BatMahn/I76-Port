#!/bin/sh
# The headless runs that win the scenarios with i76sim's test drivers (CHANGELOG, "scen"). As for the T.R.I.P.
# missions (scripts/missions_t02_t05.sh, missions_t06_t08.sh) the points are the missions' own roads
# (I76_ROADS=1 i76tool <dir> msn <m>) and script paths (I76_PATHS=1), driven on the keys; what each scenario asks
# for is read from its script (i76tool <dir> fsm <m>).
#   sh scripts/scenarios.sh <gamedir> [s01|s02|s03|s04|s05|s06|s07]      (from the source folder, after "make")
set -eu
DIR=$1
ONLY=${2:-all}
SIM=build/i76sim
show() { grep -E "objective [0-9]+ done|mission (over|FAILED)" || true; }

if [ "$ONLY" = all ] || [ "$ONLY" = s01 ]; then
  # a key at 1 s skips the intro (the script then puts the car at userport1); the keys east on road 36, north on 34,
  # west along 25 and 26, round road 24 past the truck stop and off it into the open ground at (1800, 49900), where
  # the gunner (holding 80 off) takes the three creepers that have followed the car (enemy2, 6 and 1). tune4: since the
  # computer cars fire every weapon family (0.14.0) enemy6 and the runner each carry Cherub missiles (gscherub.gdf: 3200
  # a hit) and enemy1 a flamer; the gunner closing to 30 in the trailer park's ditch ring (z 49550 - 49590, 12 deep)
  # stuck there or died, and the runner (raced along path "flee" once the car is in the square of 200 about runnav,
  # 960:49420, near him or he is shot) fled at 134 mph while the gunner fought the creepers
  V="3337:49755:30 3388:49755:30 3448:49755:30 3519:49755:30 3581:49755:30 3638:49755:30 3680:49758:30 3700:49799:30"
  V="$V 3700:49859:30 3700:49912:30 3700:49970:30 3700:50027:30 3700:50084:30 3700:50139:30 3700:50191:30 3700:50245:30"
  V="$V 3700:50265:30 3697:50307:30 3687:50356:30 3673:50405:30 3655:50453:30 3635:50500:30 3611:50545:30 3583:50588:30"
  V="$V 3552:50629:30 3517:50666:30 3479:50700:30 3443:50736:30 3410:50774:30 3375:50812:30 3336:50845:30 3294:50875:30"
  V="$V 3250:50901:30 3202:50918:30 3152:50925:30 3096:50925:30 3037:50925:30 2971:50925:30 2917:50925:30 2857:50925:30"
  V="$V 2792:50925:30 2722:50925:30 2649:50925:30 2573:50925:30 2494:50925:30 2414:50925:30 2332:50925:30 2250:50925:30"
  V="$V 2168:50925:30 2086:50925:30 2006:50925:30 1928:50925:30 1852:50925:30 1780:50925:30 1712:50925:30 1648:50925:30"
  V="$V 1589:50925:30 1536:50925:30 1469:50925:30 1411:50925:30 1355:50925:30 1305:50925:30 1247:50925:30 1190:50925:30"
  V="$V 1133:50925:30 1072:50925:30 1011:50925:30 955:50925:30 896:50925:30 860:50925:30 815:50925:30 765:50925:30"
  V="$V 734:50925:30 681:50925:30 629:50925:30 575:50925:30 525:50923:30 475:50912:30 427:50895:30 380:50873:30"
  V="$V 341:50841:30 309:50802:30 278:50762:30 252:50718:30 236:50670:30 235:50620:30 248:50570:30 256:50521:30"
  V="$V 243:50472:30 244:50421:30 268:50376:30 300:50337:30 330:50294:30 375:50271:30 426:50267:30 477:50261:30"
  V="$V 523:50241:30 574:50236:30 626:50235:30 676:50224:30 721:50200:30 772:50190:30 822:50180:30 861:50149:30"
  V="$V 910:50137:30 961:50140:30 1011:50152:30 1061:50170:30 1110:50191:30 1161:50214:30 1211:50236:30 1255:50258:30"
  V="$V 1302:50276:30 1352:50288:30 1402:50294:30 1454:50295:30 1505:50296:30 1557:50294:30 1609:50289:30 1657:50275:30"
  V="$V 1704:50253:30 1746:50222:30 1775:50180:30 1784:50125:30 1785:50067:30 1783:50011:30 1779:49959:30 1765:49908:30"
  V="$V 1742:49861:30 1800:49900:20"
  T="trailer1,trailer2,trailer3,trailer4,trailer5,trailer6,trailer7,trailer8,trailer9,trailer10"
  # then the keys back down road 24 and west on road 4 into runnav's square (the runner starts his race) and on along
  # road 5 - the runner's own "flee" path - ahead of him to its end; arrived there with the player within 400 he turns
  # to attack (machine 11, 3589: beyond 400 he is teleported away and the mission fails, "That runner got away!"), and
  # the gunner takes him at 40. Then road 5 back, the bridge at (960, 49530) and road 13 into the park, and the gunner at
  # the nearest of the ten trailers and of the park's two creepers (enemy3, enemy4): the fifth creeper's death and the
  # tenth trailer's give objectives 2 and 1 (machine 27)
  R4="1718:49818:20 1711:49768:25 1710:49716:25 1710:49663:25 1710:49605:25 1710:49580:25 1701:49537:25 1665:49500:30"
  R4="$R4 1621:49472:30 1574:49452:30 1522:49445:30 1468:49440:30 1415:49437:30 1359:49434:30 1300:49431:30 1241:49428:30"
  R4="$R4 1183:49426:30 1128:49424:30 1074:49422:25 1021:49421:20 975:49418:15"
  R5="1022:49218 1063:49187 1108:49163 1156:49145 1206:49132 1256:49121 1307:49111 1362:49101 1416:49091 1467:49081"
  R5="$R5 1517:49072 1573:49063 1628:49053 1683:49044 1738:49034 1794:49023 1848:49011 1899:49002 1951:48993 2001:48984"
  R5="$R5 2053:48975 2104:48968 2155:48960 2206:48957 2258:48954 2310:48952 2362:48950 2413:48947 2466:48942 2519:48936"
  R5="$R5 2574:48930 2629:48925 2682:48921"
  OUT=""; for p in $R5; do OUT="$OUT $p:30"; done
  OUT="960:49380:20 965:49330:25 989:49260:30$OUT 2800:48870:20 2950:48810:10"
  BACK=""; for p in $R5; do BACK="$p:30 $BACK"; done
  BACK="2800:48900:20 ${BACK}989:49260:30 965:49330:30"
  BACK="$BACK 960:49380:30 960:49425:15 960:49482:15 960:49530:15 960:49590:15 980:49638:15 1029:49655:15 1079:49664:15"
  BACK="$BACK 1130:49668:15 1182:49670:15"
  # rt3: LAST RESORT, NOT THE MISSION'S OWN LOADOUT. Since aiclear2 (the computer cars' radar targets, 0x420170) the
  # Cherub missiles home: enemy6 (s01cg01, at the truck stop, 977:51097) and the runner each fire one every ~8 s and a
  # hit (3200) takes a side's armour and the car with it (the player's component roll, wreck.c); enemy2's cannon
  # (60 a hit) met the stock car head-on on road 26 and the old run died at 263.9 s with no kill. The 25mm cannon and
  # 50cal slots take turrets (-gdf 3 tcheavy.gdf, -gdf 2 tmheavy.gdf: a T.R.I.P. car's salvage) firing within 165
  # (-turretat 12; -aimrange 165: passing the truck stop 172 from enemy6 they leave it asleep - shot, it wakes) at
  # enemy2 / enemy1 / enemy6 (-turretnames) on the drive, then at the gunner's mark (stage action "turretnames -");
  # on road 5 the keys steer damped (stage action "viadamp 0.15": undamped the -via driver weaves at 30 mph and the
  # runner fled past it and got away), and in the park the turrets take enemy3 / enemy4 ("turretnames") while the
  # gunner closes on them and the trailers at 20 with every weapon (aimfire 15: the oil slick and gas launcher too)
  echo "s01:"; $SIM "$DIR" s01 1500 -anykey 1 -release 1 9999 -via "$V" -gdf 3 tcheavy.gdf -gdf 2 tmheavy.gdf -turretat 12 \
    -turretnames "enemy2,enemy1,enemy6" -aimat "enemy2,enemy6,enemy1" 30 -aimfire 0 -aimspeed 20 -aimclear -aimtest \
    -aimrange 165 -aimturn 6 -stage "near 1800 49900 40; turretnames -; aimat enemy2,enemy6,enemy1 30; aimfire 12; aimclear" \
    -stage "dead enemy2,enemy6,enemy1@2; via $R4 $OUT; viadamp 0.15; aimat hate 40; aimfire 12; aimclear; aimrange 200" \
    -stage "dead hate@2; via $BACK; viadamp 0.1; aimat enemy3,enemy4,$T 20; turretnames enemy3,enemy4; aimfire 15; aimclear; aimrange 200; aimtest" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = s02 ]; then
  # the race to the MondoBurger on the keys, then the gunner at the six who come for the burger joint, holding fire
  # while a building is in the way (it had put 4,000 of the MondoBurger's hit points into it). land: with the routes
  # Taurus no longer sticks in the hills - his goto (mntrace at 63, mntrace2 at 65) keeps to the roads at up to 100 mph
  # and he finishes at 122.7 s, ahead of the keys on roads 9, 11 and 8 (128 s at best); so the keys go across the low
  # ground west of the hills (x 2000 - 2100, heights under 20: the hills' track is too rough above 40) and north past
  # the ridge's west end to the finish (115 s)
  V="2700:47550:40 2400:47700:50 2150:47900:50 2080:48300:50 2050:48800:50 2030:49200:45 1900:49450:40 1820:49800:45"
  V="$V 1800:50000:40 1780:50140:30 1700:50150:15 1670:50120:10"
  # far: with the far cars' coarse step (far.c) Taurus died at 385 s; the gunner leading its marks (-aimlead 175)
  # keeps them off him
  # rt3: since the drivers' clear line and the computer cars' radar targets (aiclear2) Taurus died at 189.4 s (enemy1's
  # flamer burnt his front wheel off: a computer car whose component is already gone dies on a roll, 2.5 x the blow
  # against rand() % 100, wreck.c). The script sits the car (sit(user), machine 0) from the race's end until enemy1
  # reaches the burger joint, so the fight is at the joint. The gunner takes enemy1 first, then the nearest of the
  # rest, holds 60, closes at up to 25, turns at up to 8 a second (-aimturn), fires only on shots that meet the mark's
  # box (-aimtest) with no structure in the line, and the gas launcher within 40 (-aimclose). The mission's own car
  # and loadout. NOTE: a narrow win - holding 50 or 70, or turning at 6 or 10, Taurus dies (210 - 250 s); about 110
  # runs of the gunner's settings found this one stock win (aiclear's turret run, -gdf 3 tcheavy.gdf -turretat 8,
  # holding 20, also wins: objective 2 at 309.0 s)
  echo "s02:"; $SIM "$DIR" s02 1500 -release 0 9999 -via "$V" -aimat "enemy1;enemy2,enemy3,enemy4,enemy5,enemy6" 60 \
    -aimfire 12 -aimspeed 25 -aimturn 8 -aimclear -aimtest -aimclose 2 40 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = s03 ]; then
  # north on roads 20, 21, 22, 26, over the jump at (615, 51100) - lined up on the ramp's middle, z 51100: its rails
  # are 4.8 either side - at 38 units a second, roads 29 and 8 to the oilfield (objective 1), then the gunner at the
  # nearest of the five, holding fire while a building stands within 40 behind its mark (the oil wells)
  V="265:50400:20 264:50438:20 261:50501:20 253:50560:20 237:50615:20 206:50655:20 180:50700:20 180:50725:20"
  V="$V 154:50771:20 140:50810:20 135:50815:20 80:50817:20 48:50855:20 46:50906:20 55:50957:20 76:51001:20 95:51025:20"
  V="$V 115:51074:20 165:51081:25 215:51081:30 267:51085:30 316:51095:40 355:51128:40 405:51134:40 454:51121:40"
  V="$V 504:51110:40 530:51100:38 560:51100:38 590:51100:38 615:51100:38 660:51100:38 705:51097:38 738:51100:40"
  V="$V 793:51100:30 846:51099:30 896:51086:30 946:51081:30 1000:51081:30 1056:51081:30 1111:51080:30 1167:51080:30"
  V="$V 1223:51078:30 1276:51077:30 1332:51076:30 1385:51070:20 1395:51039:20 1396:50987:25 1396:50935:25 1394:50882:25"
  V="$V 1392:50832:25 1386:50778:25 1376:50727:25 1350:50680:25 1334:50637:20"
  # tune4: since the computer cars fire every weapon family (0.14.0) enemy1 drops mines behind it and the gunner closing
  # to 20 at up to 20 a second drove onto them ("You Died!" at 275.8 s); it holds 75 off, closes at up to 12 and leads
  # its marks for shots of 250 a second (-aimlead). The script's success wants the five dead (v57 = 5) before more than
  # 17 of the twenty oil wells are down (v58, machine 39); this run loses 13
  # far: with the far cars' coarse step (far.c) the oilwells went at 461 s holding 75; holding 65 it wins
  # rt3: LAST RESORT, NOT THE MISSION'S OWN LOADOUT. With aiclear2 the stock car lost the oil wells (v58 over 17) at
  # 196.6 s killing none of the five: closing from the end of the keys' route at 1334:50637 it rolled over on the
  # ridge east of road 8 (heights 19 - 30 at z 50600 - 50650) and lay on its side. Along road 8 to (1331, 50485) and
  # east on the flat (1400:50470) it kills enemy1 and enemy2, and with the gunner turning at up to 10 a second
  # (-aimturn) enemy3 as well, but enemy1's machine gun (24 a hit) levels a well every 4 - 5 s from 95 s (the five
  # wake once the car has landed the jump at 65 s; a well's attacker turns on the car only while it is being shot -
  # 3 s, machine 5) and enemy4 / enemy5 come after; about 170 runs of the gunner's settings won none. As aiclear had
  # it: the 25mm cannon goes on a turret (-gdf 3 tcmedium.gdf: the same 60 a shot, a T.R.I.P. car's salvage) on the
  # gunner's mark (-turretat 8); the gunner holds 20, closes at up to 25, leads by 175 and fires only on shots that
  # meet the mark's box within 100, with neither a structure nor the ground in the line. (It keeps the keys' route
  # above: driven on to (1331, 50485) and (1400, 50470) this turret run loses the wells at 277.2 s.)
  echo "s03:"; $SIM "$DIR" s03 1500 -release 0 9999 -via "$V" -aimat "enemy3,enemy1,enemy2,enemy4,enemy5" 20 -aimfire 12 \
    -aimspeed 25 -aimsafe 40 -aimlead 175 -aimtest -aimclear -aimground -aimrange 100 -gdf 3 tcmedium.gdf -turretat 8 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = s04 ]; then
  # a key at 1 s skips the intro (isKeypress: the intro's goto drives the car off the bridge at (3635, 50610) - the
  # drivers' routes have no links across bridges, KNOWN_ISSUES), then the keys over the bridge, down road 16, north on
  # 6, west on 7, south on 8 and west on 11 into Seminole, and the gunner at the nearest of the wrecking crew, holding
  # fire while a structure stands in the line or within 40 behind its mark, leading its marks (-aimlead 175) and firing
  # only while a shot would meet the mark's box (-aimtest); the fifth kill wins. (t0913: since shots meet every
  # structure class -aimclear / -aimsafe test the line against every class too - combat_shot_blocked - and the
  # gunner had spent its rounds on trees, signs and houses and let the wreckers level the post office)
  V="3779:50577:15 3730:50595:20 3690:50616:20 3660:50615:20 3635:50613:20 3600:50614:20 3535:50615:20 3480:50615:25"
  V="$V 3428:50614:30 3376:50610:30 3324:50606:30 3270:50599:30 3220:50582:30 3173:50555:30 3126:50527:30 3075:50498:30"
  V="$V 3029:50471:30 2984:50445:30 2936:50417:30 2886:50388:30 2840:50361:30 2795:50333:30 2748:50310:30 2699:50294:30"
  V="$V 2649:50285:30 2598:50281:30 2547:50280:30 2500:50280:25 2480:50300:20 2478:50339:25 2478:50390:25 2485:50440:25"
  V="$V 2503:50487:25 2528:50532:25 2523:50582:25 2498:50627:25 2468:50669:25 2440:50712:25 2425:50765:20 2364:50774:25"
  V="$V 2311:50779:25 2260:50777:25 2211:50761:25 2164:50740:25 2115:50726:25 2065:50732:25 2035:50735:20 2030:50674:25"
  V="$V 2028:50623:25 2022:50571:25 2015:50518:25 2009:50466:25 2008:50414:25 2020:50364:25 2006:50314:25 2000:50265:20"
  V="$V 1939:50241:20 1888:50230:20 1836:50220:20"
  # tune4: on 0.14.0 enemy5 and enemy6 (the Stryder and the Pony, not among the script's wrecking crew - v38, machine 37)
  # shot the gunner closing at up to 30 to pieces after the fourth kill (536.4 s); it closes at up to 20
  # far: with the far cars' coarse step (far.c) the car died at 441 s released at 1; released at 2 it wins
  # rt3: LAST RESORT, NOT THE MISSION'S OWN LOADOUT. Since the drivers' clear line (0x413570) and the computer cars'
  # radar targets (0x420170) landed (aiclear2) the rammer (s04vcv01: armour 800 a side, its machine gun 24 a hit - it
  # wakes when the car comes within 100 of it at (1852, 50399) or into the square of 100 about path "town", which the
  # only road into Seminole crosses: the canyons south are the script's exits, "Wrong way to Seminole") shot the stock
  # car dead at 221 s with no kill; random sweeps of the gunner's settings (about 30 runs, with -aimturn / -aimany)
  # scored no kill either. The 25mm cannon and 50cal slots take turrets (-gdf 3 tcheavy.gdf, -gdf 2 tmheavy.gdf: a
  # T.R.I.P. car's salvage, as aiclear had it) on the gunner's mark (-turretat 12) within 300; the gunner holds 60,
  # turns at up to 6 a second (-aimturn), leads by 120 and fires its fixed guns too (and the gas launcher within 20)
  echo "s04:"; $SIM "$DIR" s04 1500 -anykey 1 -release 2 9999 -via "$V" -aimat "rammer,enemy1,enemy2,enemy3,enemy4,enemy7" 60 \
    -aimfire 12 -turretat 12 -aimrange 300 -aimspeed 15 -aimturn 6 -aimlead 120 -aimsafe 40 -aimtest -aimclose 2 20 \
    -gdf 3 tcheavy.gdf -gdf 2 tmheavy.gdf | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = s05 ]; then
  # tune4. What the script asks (machines 3, 5, 10, 12, 29): the bus drives path school1 to the school; the two
  # ambushers race path "overtake" after it and ram and shoot it from 45 s (its roof holds 100); enemy3 blows the
  # bridge at (3930, 50520) once the bus or the player comes within 60 of it, unless the player has been in the square
  # of 40 about path "nobridge" (3195, 49920: across the canyon from the jump at road 9's end - v18); five kills
  # (enemy3 - 6 and Plato, v11) and the player within 40 of the bus at the school win.
  # The gunner waits at the start, where the ambushers pass at 93 mph at 26 s, holding 60 off and leading (-aimlead 250,
  # -aimtest), and draws them off the bus; once ambush2 is dead (87.6 s) the keys go the bus's way along roads 12, 11
  # and 8, round the farm to road 9 and up it at up to 50 a second over the ramp at (3080, 49930) - aaramp5, its middle
  # line z 49924 - across the canyon (cleared at 91 mph, landing beyond the far ramp at x 3219; at 40 a second the car
  # falls in), then road 6 and road 4 towards the school, and the gunner at the nearest of the five (and ambush1) at 40;
  # the bus crosses the standing bridge. With the five dead it follows the bus to the school, holding fire
  TOJ="640:50335:30 695:50335:30 1140:50280:30 1415:50280:30 1725:50310:30 1970:50280:30 2025:50280:30 2260:50165:30"
  TOJ="$TOJ 2450:50185:30 2580:50150:30 2675:50120:25 2715:50095:20 2755:50085:20"
  JUMP="2803:50063:50 2830:50025:50 2877:49994:50 2923:49970:50 2969:49949:50 3019:49932:50 3060:49926:50 3092:49923.5:50"
  JUMP="$JUMP 3190:49919:50 3240:49920:25 3290:49923:25 3341:49931:25 3392:49940:25 3444:49950:25 3497:49960:25"
  JUMP="$JUMP 3546:49969:25 3597:49979:25 3650:49988:25 3701:49996:25 3752:50002:25 3803:50005:25 3855:50005:25"
  JUMP="$JUMP 3910:50005:20 3954:49952:20 4000:49924:20 4048:49902:20 4096:49882:20 4146:49862:20"
  # rt4 (0.18.0-pre: the drivers' clear line 0x413570 and every car's radar target 0x420170): NOT ON THE MISSION'S OWN
  # LOADOUT. ambush1's 7.62 turret (tmheavy.gdf: 20 rounds a second of 24, turned to its target by 0x420170) takes the
  # Piranha apart in the 5 s it answers each hit (the script's whoAttacked, 2902 - 2949); left alone the two kill the
  # bus at about 54 s (its armour side 3 holds 90). With the Piranha's own guns the car died at 48.9 s (the tune4
  # command) or the gunner hit 11 of 172 rounds and the bus died at 57 - 71 s (holding 100 - 250, either order, the
  # original's attack driver, oil on the overtake path). LAST RESORT, NOT THE MISSION'S LOADOUT: the gas launcher (weapon 1, rear)
  # is swapped for a 7.62 turret (-gdf 1 tmheavy.gdf, -turretat 2) that fires at ambush1 / ambush2 / enemy6 whenever a
  # shot would meet them. The gunner then goes back down the gully to the road and runs the bus's way at up to 45 a
  # second to enemy6 (it ambushes the bus near check1, (2700, 50100), at about 110 s), then the old route and jump; the
  # turret is handed to the gunner's mark ("turretnames -") for the jump (it must not shoot across the ramp) and the
  # parked four; a keep-out circle at the canyon's south rim (3550, 50230, 190) stops the gunner chasing them into it;
  # with the five dead the keys go round the hill to the school (x 4300) and follow the bus, the turret held
  # ("turretnames enemy3", dead: it would follow the bus as the mark otherwise)
  TOJ45=$(echo $TOJ | sed 's/:30/:45/g'); TOJA=$(echo $TOJ45 | cut -d' ' -f1-8); TOJB=$(echo $TOJ | cut -d' ' -f9-)
  echo "s05:"; $SIM "$DIR" s05 900 -release 0 9999 -gdf 1 tmheavy.gdf -turretat 2 -turretnames "ambush1,ambush2,enemy6" \
    -aimat "ambush1,ambush2" 60 -aimfire 12 -aimspeed 25 -aimclear -aimlead 250 -aimtest -keepout 3550 50230 190 \
    -stage "dead ambush2,ambush1; via 450:50560:15 400:50420:20 385:50375:20 $TOJA; aimat enemy6 40; aimfire 12; aimclear" \
    -stage "dead enemy6; via $TOJB $JUMP; aimat enemy4,enemy5,plato,enemy3 40; aimfire 12; aimclear; turretnames -" \
    -stage "dead enemy3,enemy4,enemy5,enemy6,plato; via 3900:50000:20 4000:49880:20 4250:49800:20 4300:49650:15 4310:49450:12 4320:49320:10; turretnames enemy3; aimat bus 15; aimfire 0" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = s06 ]; then
  # tune4. The script (machine 31) wants the player within the square of 100 about path "finishline" (2905, 44065),
  # beyond the border fence at x 3035 - 3040 (afence4 / afence5 pieces) with a police roadblock behind it. A key at 1 s
  # skips the intro; the keys west on road 4, north on 36, the dirt roads of pMaze (0, 27, 25, 23, 21, 20, 18, 16, 15
  # and 6: road 42 / 7 is fenced and guarded at x 6890), through the fenced chicane at (4335 - 4390, 44110 - 44165) -
  # in by the gate the script opens at the start (afence5 "nowayback", z 44130 - 44140), round the middle fence at
  # z 44151, out at z 44132 - and roads 5 and 41 west to x 3167; the gunner (holding 60 off) shoots the grain hopper's
  # legs at (3085, 44045) (bcrhopr1: shots meet every structure class since 0.14.0) and its bin falls on its side as a
  # ramp (cr1abin1: x 3086 - 3068, z 44045 - 44055, rising west from 10.3 to 14.5); 10 s after arriving the keys turn
  # back east and take it at up to 25 a second along z 44050 (52 mph on the ramp), over the fence (13.9 high at x 3034)
  # and down at x 3017 in New Mexico. At 30 or 40 a second the turn into the run-up was not straight enough
  V="8755:44060:25 8691:44060:25 8634:44060:25 8580:44060:25 8530:44060:25 8480:44060:25 8424:44061:25 8373:44064:25"
  V="$V 8321:44067:25 8270:44070:25 8219:44068:25 8166:44063:25 8115:44060:25 8063:44061:25 8010:44063:25 7957:44064:25"
  V="$V 7905:44065:25 7856:44065:25 7850:44065:25 7845:44090:25 7845:44127:25 7847:44178:25 7849:44229:25 7850:44281:25"
  V="$V 7847:44332:25 7843:44384:25 7840:44440:25 7835:44445:25 7780:44446:25 7728:44448:25 7675:44450:25 7645:44450:25"
  V="$V 7605:44460:25 7595:44460:25 7545:44469:25 7498:44490:25 7453:44517:25 7410:44548:25 7367:44579:25 7325:44608:25"
  V="$V 7279:44632:25 7225:44640:25 7185:44630:25 7162:44630:25 7111:44623:25 7060:44617:25 7009:44615:25 6959:44624:25"
  V="$V 6911:44642:25 6863:44662:25 6815:44679:25 6760:44685:25 6720:44695:25 6697:44696:25 6645:44702:25 6596:44717:25"
  V="$V 6562:44754:25 6515:44770:25 6460:44770:25 6420:44760:25 6365:44751:25 6345:44745:25 6345:44745:25 6310:44733:25"
  V="$V 6255:44725:25 6215:44735:25 6184:44736:25 6131:44741:25 6079:44747:25 6026:44752:25 5970:44755:25 5930:44745:25"
  V="$V 5895:44742:25 5851:44714:25 5819:44673:25 5791:44630:25 5757:44592:25 5708:44590:25 5674:44627:25 5625:44645:25"
  V="$V 5585:44635:25 5541:44632:25 5490:44630:25 5439:44621:25 5396:44594:25 5365:44553:25 5347:44506:25 5337:44455:25"
  V="$V 5335:44400:25 5335:44350:25 5325:44305:25 5325:44274:25 5304:44231:25 5257:44206:25 5204:44191:25 5152:44183:25"
  V="$V 5095:44177:25 5043:44173:25 4991:44171:25 4940:44170:25 4889:44170:25 4831:44171:25 4777:44173:25 4723:44174:25"
  V="$V 4670:44175:25 4618:44170:25 4566:44161:25 4512:44151:25 4461:44141:25 4405:44135:25 4420:44135:12 4392:44135:8"
  V="$V 4375:44138:8 4366:44151:8 4352:44151:8 4345:44138:8 4335:44132:8 4315:44130:15 4280:44126:25 4234:44104:25"
  V="$V 4199:44074:25 4195:44070:25 4175:44055:25 4160:44055:25 4110:44055:25 4056:44056:25 3998:44057:25 3946:44058:25"
  V="$V 3888:44059:25 3827:44060:25 3763:44061:25 3697:44062:25 3631:44063:25 3565:44064:25 3501:44065:25 3440:44066:25"
  V="$V 3383:44067:25 3330:44068:25 3274:44069:25 3219:44070:25 3167:44070:25"
  R="3300:44044:20 3250:44046:25 3200:44047:25 3150:44048:25 3100:44049.5:25 3086:44050:25 3060:44051:25 3020:44053:25"
  # far: with the far cars' coarse step (far.c) the car never got across (900 s) released at 1; at 2 it does
  # rt4: LOST on 0.18.0-pre ("Can't outrun the long arm of the law", 126.2 s, at x 7014 in pMaze). The four cops
  # teleported 20 behind the car carry HADES turrets (tchades.gdf: 165 a hit, 2 a second) and attack while within 250
  # (machines 2 - 5, 2432) from the key: 2,382 in the first 25 s; then the chopper (s06vu01, 40 - 80 s: 1,784) and the
  # pillboxes' turrets along pMaze (vxturr1, the player's car as their radar target since aiclear2: 1,608 by 126 s);
  # the rear armour goes in the first 10 s and the wheels, brakes and suspension behind it. Not won by: road 4 at
  # 20 - 65 a second, pMaze at 25 / 30, released at 2 - 5, -viadamp 0.3 (32 runs; the farthest got to x 5602 at
  # 148 s), the key held back to 8 - 16 s, the oil slick and gas launcher dropped behind, nor (tried as a last resort,
  # not kept) a 7.62 turret on the car at the cops, choppers and pillboxes (dead at 93 - 102 s)
  echo "s06:"; $SIM "$DIR" s06 900 -anykey 1 -release 2 9999 -via "$V" -aimat "#3085:44045" 60 -aimfire 12 -aimspeed 8 \
    -stage "near 3150 44060 30@10; via $R 2990:44055:20 2950:44060:10" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = s07 ]; then
  # down road 15 to the convoy's road, then the gunner runs the munitions truck down at up to 50 units a second
  # (it is hit from behind until it blows up), then the escorts one by one; the 50cal held from 89 s on, the oil
  # slick and the gas launcher (rear) dropped behind whenever the gunner is on its mark
  V="2340:50100:20 2339:50136:20 2372:50174:20 2408:50210:20 2410:50265:20 2450:50290:30"
  # land: with the routes the truck keeps a steady 30 a second along the road with its escorts close about it, and the
  # gunner closing at 60 was boxed in by them against the warehouse and the garage at (3365, 50252) until the convoy
  # got home (261 s); it closes at up to 50
  # tune4: on 0.14.0 the escorts out-fought the gunner at 20 (the third kill at 512 s, "You Died Sucker" at 577.5 s);
  # once the truck is down (objective 1) the gunner holds 60 off the escorts and fires only while a shot would meet the
  # mark's box (-aimtest); the script's second objective wants all five dead (v38 = 5, machine 34)
  # far: with the far cars' coarse step (far.c) the car died at 248.5 s holding 60 from the five after the truck;
  # holding 70 it wins
  # rt4: LOST on 0.18.0-pre ("You Died Sucker", 75.5 s, the car never fired). The escorts (s07fd01) each carry a 7.62
  # turret (tmheavy.gdf: 20 rounds a second of 24) and race the convoy's road with the player as their target from the
  # moment he is within 200 of them or the truck is alarmed (machines 5 - 9, 2701 - 2857: within 200 of the truck, the
  # truck hit, or the first escort dead - var 38, machine 3's 2486); 4,533 in 10 s at 60 s. The copter (machine 4) and
  # the truck at 55 a second come with the alarm. Not won by: the escorts first from 70 (dead at 65.3 s), the
  # parked truck from the start (the gunner never fired from 150; the copter killed the car at 59 s), going round the
  # south side to meet the truck head on (the river along road 7 at x 3780 - 3860 and the ridge south of the road stop
  # the car), nor - as a last resort, not kept - a 7.62 turret on the car: it kills the copter (46.9 / 69.5 s) and the
  # truck (objective 1 at 81.1 s) but the five escorts kill the car 3 - 7 s later; at the escorts first the truck
  # reaches the compound at 171.7 s
  echo "s07:"; $SIM "$DIR" s07 900 -release 0 9999 -via "$V" -aimat "mlktrk,enemy1,enemy2,enemy3,enemy4,enemy5" 20 -aimfirst \
    -aimspeed 50 -aimfire 15 -fire "89-900:4" -stage "dead mlktrk; aimat enemy1,enemy2,enemy3,enemy4,enemy5 70; aimfire 15; aimtest" \
    | show
fi

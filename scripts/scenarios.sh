#!/bin/sh
# The headless runs that win the scenarios with i76sim's test drivers (CHANGELOG, "scen"). As for the T.R.I.P.
# missions (scripts/missions_t02_t05.sh, missions_t06_t08.sh) the points are the missions' own roads
# (I76_ROADS=1 i76tool <dir> msn <m>) and script paths (I76_PATHS=1), driven on the keys; what each scenario asks
# for is read from its script (i76tool <dir> fsm <m>).
#   sh scripts/scenarios.sh <gamedir> [s01|s02|s03|s04|s07]      (from the source folder, after "make")
set -eu
DIR=$1
ONLY=${2:-all}
SIM=build/i76sim
show() { grep -E "objective [0-9]+ done|mission (over|FAILED)" || true; }

if [ "$ONLY" = all ] || [ "$ONLY" = s01 ]; then
  # a key at 1 s skips the intro (the script then puts the car at userport1); the keys east on road 36, north on 34,
  # west along 25 and 26, round road 24 to the truck stop, back along road 4 and over the bridge at (960, 49530) into
  # the trailer park (the park stands in a ditch's ring: the bridge is the way in); then the gunner at the runner, the
  # nearest of the ten trailers and, once they are all down, at the nearest of the creepers (enemy3, 4, 1, 2, 6)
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
  V="$V 1742:49861:30 1718:49818:30 1711:49768:30 1710:49716:30 1710:49663:20 1710:49605:20 1710:49580:20 1701:49537:20"
  V="$V 1665:49500:25 1621:49472:25 1574:49452:25 1522:49445:25 1468:49440:25 1415:49437:25 1359:49434:25 1300:49431:25"
  V="$V 1241:49428:25 1183:49426:25 1128:49424:25 1074:49422:25 1021:49421:20 975:49420:15 960:49440:15 960:49482:15"
  V="$V 960:49530:15 960:49590:15 980:49638:15 1029:49655:15 1079:49664:15"
  T="trailer1,trailer2,trailer3,trailer4,trailer5,trailer6,trailer7,trailer8,trailer9,trailer10"
  # land: with the routes the runner ("hate", parked in the park) drives out over the bridge at 60 a second once the
  # trailers come under fire (objective 4, "Stop that runner!") and gets away (553 s); the gunner takes him first
  echo "s01:"; $SIM "$DIR" s01 1500 -anykey 1 -release 1 9999 -via "$V" -aimat "hate;$T;enemy3,enemy4,enemy1,enemy2,enemy6" 30 \
    -aimfire 12 -aimspeed 12 -aimclear | show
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
  echo "s02:"; $SIM "$DIR" s02 1500 -release 0 9999 -via "$V" -aimat "enemy1,enemy2,enemy3,enemy4,enemy5,enemy6" 40 \
    -aimfire 12 -aimclear | show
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
  echo "s03:"; $SIM "$DIR" s03 1500 -release 0 9999 -via "$V" -aimat "enemy3,enemy1,enemy2,enemy4,enemy5" 20 -aimfire 12 \
    -aimspeed 20 -aimsafe 40 | show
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
  echo "s04:"; $SIM "$DIR" s04 1500 -anykey 1 -release 1 9999 -via "$V" -aimat "rammer,enemy1,enemy2,enemy3,enemy4,enemy7" 20 \
    -aimspeed 30 -aimfire 12 -aimsafe 40 -aimtest -aimlead 175 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = s07 ]; then
  # down road 15 to the convoy's road, then the gunner runs the munitions truck down at up to 50 units a second
  # (it is hit from behind until it blows up), then the escorts one by one; the 50cal held from 89 s on, the oil
  # slick and the gas launcher (rear) dropped behind whenever the gunner is on its mark
  V="2340:50100:20 2339:50136:20 2372:50174:20 2408:50210:20 2410:50265:20 2450:50290:30"
  # land: with the routes the truck keeps a steady 30 a second along the road with its escorts close about it, and the
  # gunner closing at 60 was boxed in by them against the warehouse and the garage at (3365, 50252) until the convoy
  # got home (261 s); it closes at up to 50
  echo "s07:"; $SIM "$DIR" s07 900 -release 0 9999 -via "$V" -aimat "mlktrk,enemy1,enemy2,enemy3,enemy4,enemy5" 20 -aimfirst \
    -aimspeed 50 -aimfire 15 -fire "89-900:4" | show
fi

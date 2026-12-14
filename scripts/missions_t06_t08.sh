#!/bin/sh
# The headless runs that win T06, T07 and T08 with i76sim's test drivers (CHANGELOG, "missions3"). As for T02 - T05
# (scripts/missions_t02_t05.sh) the game is not changed for them: the points are the missions' own roads
# (I76_ROADS=1 i76tool <dir> msn <m>), driven on the keys (-via) or by the original's drivers (-attack).
#   sh scripts/missions_t06_t08.sh <gamedir> [t06|t07|t08]      (from the source folder, after "make")
set -eu
DIR=$1
ONLY=${2:-all}
SIM=build/i76sim
show() { grep -E "objective [0-9]+ done|mission (over|FAILED)" || true; }

if [ "$ONLY" = all ] || [ "$ONLY" = t06 ]; then
  # from the leap (the script's teleport when the intro ends, 33 s) north on road 15, over the jumps on roads 14 / 6,
  # 5 / 0 / 7 / 13 / 2 and 12 / 11 (held on the accelerate key from well before each lip) and down road 9 to the
  # pumps (fillup); then the gunner at the six creepers
  V="9260:41650:30 9260:41750:30 9260:41850:30 9260:41900:25 9258:41946:25 9241:41996:25 9211:42038:25 9172:42073:25 9129:42100:25"
  V="$V 9081:42124:25 9031:42144:25 8979:42159:25 8929:42171:25 8878:42180:25 8827:42185:25 8776:42186:25 8726:42191:25 8676:42201:25"
  V="$V 8629:42218:25 8584:42242:25 8543:42271:25 8505:42304:25 8467:42337:25 8428:42369:25 8387:42398:25 8342:42423:25 8296:42443:25"
  V="$V 8247:42458:25 8198:42470:25 8148:42479:25 8097:42485:25 8047:42488:25 7995:42490:20 7950:42490:15 7935:42530:15 7935:42565:70"
  V="$V 7935:42615:70 7935:42665:70 7935:42715:70 7935:42830:70 7935:42865:25 7935:42913:25 7941:42965:20 7960:43012:20 8003:43037:20"
  V="$V 8054:43038:40 8105:43032:50 8160:43030:70 8180:43045:70 8227:43075:70 8277:43084:70 8327:43088:70 8377:43099:70 8406:43138:70"
  V="$V 8417:43188:70 8447:43229:70 8494:43240:70 8545:43235:70 8595:43235:70 8630:43235:70 8705:43235:70 8740:43235:70 8790:43235:70"
  V="$V 8840:43235:70 8930:43235:70 8980:43235:30 9015:43235:30 9085:43235:70 9120:43235:70 9165:43235:30 9215:43235:25 9265:43235:20"
  V="$V 9314:43249:30 9346:43288:40 9356:43339:70 9356:43390:70 9355:43445:70 9355:43505:70 9355:43555:70 9355:43600:70 9355:43650:25"
  V="$V 9365:43704:20 9399:43741:20 9437:43774:20 9462:43818:20 9465:43865:20 9455:43900:20 9400:43901:20 9349:43906:20 9299:43917:20"
  V="$V 9252:43937:20 9214:43970:20 9186:44012:20 9168:44060:20 9158:44110:20 9152:44161:20 9148:44212:20 9146:44263:20 9145:44314:20"
  V="$V 9145:44366:20 9145:44417:20 9145:44465:20 9145:44515:15 9145:44565:10 9150:44615:8 9185:44665:6"
  # routes3: the gunner holds 30 from its mark (was 40: with the routes the creepers out-fight it there). tune2: 0.14.0
  # (the creepers' whole arsenal, weapons as components) - it spent all 300 cannon rounds and most of the 2,000 machine
  # gun rounds on misses, killed four of the six and died at 948 s; now it leads its marks (-aimlead 175) and fires
  # only while a shot would meet the mark's box (-aimtest)
  # far: with the far cars' coarse step (far.c) the traffic is elsewhere and the car, released at 34, was turned
  # round at 180 s and stuck on the bank at (8297, 42487); released at 35 it goes through
  echo "t06:"; $SIM "$DIR" t06 1500 -release 35 3000 -via "$V" -aimat "enemy1,enemy2,enemy3,enemy4,enemy5,enemy6" 30 \
    -aimfire 12 -aimlead 175 -aimtest | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t07 ]; then
  # west on road 8 (through gate1, which the script opens at the start: triggerGate) and road 4 to the roadblock;
  # the gunner at the police until six are dead (the script then opens gateblock and gate1 again), then, once the
  # gate has had 20 s to slide open, road 5 west to navblock. (heli: the gunner held 60 from its mark, not 40 - with
  # the helicopter flying (heli.c) the old 40 lost the car to the police at 1005 s. land: with the routes as well the
  # 60 lost it at 1023 s, and 40 wins again. tune2: on 0.14.0 both guns ran dry with cop6 and cop7 still alive and the
  # police killed the car at 1473 s; the gunner now leads its marks (-aimlead 175) and fires only on shots that would
  # meet the mark's box (-aimtest))
  V="2827:48007:25 2774:48006:25 2722:48000:25 2670:47992:25 2621:47980:25 2571:47967:25 2522:47950:25 2475:47931:25 2424:47924:25"
  V="$V 2374:47930:25 2324:47943:25 2274:47957:25 2223:47967:25 2172:47970:25 2123:47959:25 2078:47934:25 2031:47914:25 1981:47906:25"
  V="$V 1930:47914:25 1883:47932:25 1838:47957:25 1792:47977:25 1743:47969:25 1698:47946:25 1653:47923:25 1606:47905:25 1556:47892:25"
  V="$V 1506:47886:25 1450:47885:25 1400:47885:25 1355:47885:25 1307:47882:25 1257:47871:25 1209:47852:25 1165:47828:25 1122:47800:25"
  V="$V 1080:47771:25 1039:47741:25 997:47711:25 954:47683:25 910:47658:25 864:47637:25 816:47619:25 766:47607:25 716:47601:25"
  V="$V 660:47600:25"
  # far: with the far cars' coarse step (far.c) the police held the car at the roadblock to the end released at 4;
  # released at 5 it wins
  # rt1: LAST RESORT, NOT THE MISSION'S OWN LOADOUT - with the drivers' clear line (0x413570) and the computer's radar
  # targets (0x420170) the police cars' 20mm turrets (tclight, 45 a shot) follow the car and hit about every other
  # shot; the stock Piranha died at 212.5 s. About 60 stock runs (the gunner at 10 - 200, cone 0.1 - 0.3, lead 120 -
  # 200, with and without -aimtest, stopping short of the roadblock, the gas launcher, the original's attack driver,
  # -pursue) killed 0 - 5 of the six police the script wants; the one that killed six had wedged the car on the
  # canyon wall at (715, 47587) and could not drive on. So, as aiclear did, the 25mm cannon slot takes a heavy turret
  # cannon (-gdf 3 tcheavy.gdf: a T.R.I.P. car's salvage) on the gunner's mark (-turretat 8); the medium turret
  # (tcmedium, the stock cannon on a turret) won only at -release 5 with the gunner at 20, tcheavy wins at 20 - 40
  # released at 4 - 6. Objective 2 at 226.1 s, objective 1 at 327.2 s, won at 351 s
  echo "t07:"; $SIM "$DIR" t07 1500 -release 5 3000 -gdf 3 tcheavy.gdf -turretat 8 -via "$V" \
    -aimat "cop1,cop2,cop3,cop4,cop5,cop6,cop7,cop8,cop9,cop10,cop11,chopper" 40 -aimfire 12 -aimlead 175 -aimtest \
    -thenvia 2@20 "816:47650:10 766:47615:10 716:47605:10 660:47600:10 610:47600:10 550:47600:15 500:47600:15 444:47600:15 393:47604:10" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t08 ]; then
  # roads 13 and 8 west to Plains and the warehouse (within 80: objective 1), then the gunner at the creepers
  V="3952:47656:30 3900:47657:30 3849:47662:30 3798:47672:30 3750:47695:30 3709:47721:30 3659:47733:30 3608:47729:30 3559:47714:30"
  V="$V 3513:47692:30 3468:47666:30 3425:47638:30 3382:47611:30 3337:47589:30 3288:47575:30 3237:47570:30 3187:47572:30 3136:47574:30"
  V="$V 3085:47575:30 3030:47575:30 2951:47575:30 2900:47573:30 2849:47574:30 2806:47598:30 2781:47642:30 2755:47685:30 2708:47707:30"
  V="$V 2657:47716:30 2604:47720:30 2552:47720:30 2499:47719:30 2448:47716:30 2395:47712:30 2343:47709:30 2293:47705:30 2239:47702:30"
  V="$V 2187:47700:30 2135:47700:30 2084:47706:30 2034:47721:30 1982:47729:30 1927:47732:30 1870:47732:30 1814:47730:30 1761:47725:30"
  V="$V 1708:47720:30 1657:47713:30 1610:47697:25 1566:47673:20 1510:47670:20 1460:47670:15 1400:47670:12 1380:47640:10 1380:47600:10"
  V="$V 1380:47580:8 1345:47575:8"
  # land: with the routes and the helicopter the original's attack driver (-attack, and routes3's wait at whcam) killed
  # none of them before enemy3's shots brought the warehouse down (489 s); instead the keys' gunner stays on the keys
  # after the drive, at the nearest creeper, leading its marks (-aimlead 175), closing in at up to 15 and holding fire
  # while a structure stands within 40 behind the mark (-aimsafe: its own shots had put 755 into the warehouse)
  echo "t08:"; $SIM "$DIR" t08 1800 -release 4 3000 -via "$V" -aimat "enemy1,enemy2,enemy3,enemy4,enemy5,enemy6,enemy7" 20 \
    -aimfire 12 -aimlead 175 -aimsafe 40 -aimspeed 15 | show
fi

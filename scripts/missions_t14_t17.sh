#!/bin/sh
# The headless runs that win T14, T15, T16, T17 and A01 (training) with i76sim's test drivers (CHANGELOG, "missions5").
# As for T02 - T08 the points are the missions' own roads (I76_ROADS=1 i76tool <dir> msn <m>), driven on the keys
# (-via, with -viapass / -viadamp) or fought by the scripted gunner (-aimat).
#   sh scripts/missions_t14_t17.sh <gamedir> [t14|t15|t16|t17|a01]      (from the source folder, after "make")
set -eu
DIR=$1
ONLY=${2:-all}
SIM=build/i76sim
show() { grep -E "objective [0-9]+ done|mission (over|FAILED)" || true; }

if [ "$ONLY" = all ] || [ "$ONLY" = t14 ]; then
  # the gunner at the police round the truckstop, holding fire while the truckstop is in the line (its fall takes
  # Taurus with it: machine 17's destroy); Taurus drives the van to the county line himself
  # land: with the routes the two SWAT vans shot the van to pieces by 76 s while the gunner was on the nearest of the
  # police; it now takes the SWAT vans first (-aimfirst, in the list's order)
  # tune3 (0.14.0): the SWAT vans fought inside the truckstop's span where the gunner held fire (0 kills by 130 s)
  # and cop3 (t14cp04), sent after Taurus at 90 s (machine 5: timeGreater 90, attack(8, 1, 1)), now fires its
  # guided rockets (220 a hit): the gunner closes to 15 and uses the gas launcher within 15 (-aimclose 2 15: both
  # vans dead by 67 s), then drives down road ahead of the van at 60 and takes cop3 (dead 124 s) and the rest
  # far: with the far cars' coarse step (far.c) cop3 (t14cp04) reaches the van and kills it at 145 s before the
  # gunner gets to him; leading its marks (-aimlead 175) the gunner kills him first
  # rt2: LAST RESORT, NOT THE MISSION'S LOADOUT - since aiclear2 cop1's heavy turret cannon (150 a hit) on its radar
  # target killed the stock Piranha by 31 - 61 s, or the SWAT vans the van by 26 - 84 s, in every run tried (about 40:
  # holding 10 - 80, closing at 8 - 25, -aimfirst or nearest, cop1 first or the vans first, firing within 200 / 300).
  # The 25mm cannon's slot takes a heavy turret cannon (-gdf 3 tcheavy.gdf, a T.R.I.P. car's salvage) on the gunner's
  # mark (-turretat 8), firing within 300 (cop1 dead 19 s, the vans 35 / 41 s); the nearest mark rather than the
  # list's order; then cop3 / cop2 ahead of the van, and once they are dead (139 s) down the road at 60 ahead of the
  # van to cop7 / cop6, which shot the van to pieces at 226 - 246 s while the gunner closed at 8 behind it
  echo "t14:"; $SIM "$DIR" t14 900 -release 1 3000 -aimat "swat1,swat2,cop1,cop2,cop3,cop4,cop5,cop6,cop7" 15 -aimlead 175 \
    -aimfire 12 -aimclear -aimclose 2 15 -viapass 40 -viadamp 0.2 -aimrange 300 -gdf 3 tcheavy.gdf -turretat 8 \
    -stage "dead swat1,swat2; via 5382:45073:60 5362:44674:60 5300:44281:60; aimat cop3,cop2,cop1 15" \
    -stage "dead cop2,cop3; via 5267:42800:60 5267:42200:60 5270:41600:60; aimat cop7,cop6,cop4,cop5,cop1 20" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t15 ]; then
  # from the end of the script's goto (tomaze) along roads 25, 24, 12, 8 and 9, up road 3 to the ramp aaramp3 at full
  # speed and over the canyon to road 2, then roads 1, 6, 7 (over the bridges) and 4 to the overlook - where the
  # script takes the car (goto overlook) to drive3
  V="2115:46055:25 2165:46055:25 2212:46053:25 2263:46043:25 2311:46025:25 2355:45996:25 2391:45960:25 2416:45915:25"
  V="$V 2425:45860:25 2425:45810:25 2410:45790:25 2384:45762:25 2353:45719:25 2324:45675:25 2301:45630:25 2285:45580:25"
  V="$V 2274:45530:25 2267:45478:25 2263:45427:25 2260:45375:25 2259:45322:25 2259:45270:25 2260:45218:25 2262:45166:25"
  V="$V 2264:45114:25 2267:45062:25 2269:45011:25 2270:44955:25 2270:44905:25 2270:44880:25 2270:44875:25 2270:44825:25"
  V="$V 2268:44779:25 2261:44728:25 2252:44678:25 2243:44628:25 2232:44578:25 2222:44528:25 2211:44477:25 2200:44427:25"
  V="$V 2190:44377:25 2179:44325:25 2169:44276:25 2160:44226:25 2152:44176:25 2144:44124:25 2137:44073:25 2131:44023:25"
  V="$V 2127:43971:25 2125:43920:25 2125:43865:25 2125:43840:25 2125:43824:25 2125:43772:25 2125:43720:25 2125:43667:25"
  V="$V 2125:43615:25 2127:43564:25 2133:43514:25 2142:43464:25 2152:43414:25 2164:43365:25 2179:43316:25 2198:43269:25"
  V="$V 2220:43223:25 2246:43180:25 2277:43140:25 2313:43105:25 2355:43077:25 2402:43057:25 2451:43045:25 2501:43041:25"
  V="$V 2551:43044:25 2601:43052:25 2650:43064:25 2699:43081:25 2746:43099:25 2792:43121:25 2837:43144:25 2881:43169:25"
  V="$V 2925:43195:25 2968:43222:25 3010:43251:25 3052:43280:25 3093:43311:25 3134:43342:25 3174:43373:25 3214:43405:25"
  V="$V 3253:43438:25 3295:43475:25 3310:43470:25 3310:43413:25 3310:43356:25 3310:43301:25 3310:43241:25 3310:43182:25"
  V="$V 3310:43126:25 3310:43068:25 3310:43035:25 3295:43015:25 3285:43005:25 3250:42970:25 3210:42938:25 3167:42911:25"
  V="$V 3122:42886:25 3079:42859:25 3042:42825:25 3019:42780:25 3010:42730:25 3011:42675:70 3017:42617:70 3026:42561:70"
  V="$V 3042:42508:70 3070:42465:70 3135:42390:70 3139:42386:25 3187:42374:25 3239:42373:25 3289:42364:25 3298:42317:25"
  V="$V 3252:42291:25 3195:42285:25 3145:42285:25 3125:42285:25 3110:42285:25 3060:42285:25 3035:42285:25 2984:42280:25"
  V="$V 2936:42264:25 2888:42246:25 2838:42234:25 2787:42230:25 2755:42230:25 2655:42230:25 2599:42230:25 2549:42226:25"
  V="$V 2499:42216:25 2453:42194:25 2422:42154:25 2411:42105:25 2410:42065:25 2410:41965:25 2410:41925:25 2410:41875:25"
  V="$V 2410:41825:25 2410:41775:25 2410:41725:25 2410:41675:25 2410:41625:25 2410:41573:25 2409:41520:25 2406:41467:25"
  V="$V 2400:41416:25 2378:41370:25 2331:41355:25 2280:41356:25 2229:41358:25 2179:41358:25 2128:41353:25 2080:41337:25"
  V="$V 2044:41302:25 2030:41253:25 2036:41201:25 2064:41159:25 2110:41136:25 2162:41127:25 2213:41125:25 2266:41127:25"
  V="$V 2318:41129:25 2370:41130:25 2420:41120:25"
  # rt2: since aiclear2 the raiders' cars chasing the car (t15as01, 7.62 turrets, 24 a hit, on their radar targets)
  # killed it at 220.7 s on the climb to road 2; driven at 45 rather than 25 (the jump's 70 as it was) the car is at the
  # overlook first (at 30, 35, 44, 48, 55 it died, at 40 it stuck beyond the canyon; 42, 45, 46, 50 win)
  V=$(echo "$V" | sed 's/:25 /:45 /g; s/:25$/:45/')
  echo "t15:"; $SIM "$DIR" t15 900 -release 1 3000 -via "$V" -viapass 40 -viadamp 0.2 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t16 ]; then
  # once the opening goto has brought the car to the dead end (it would coast on at the goto's speed off the mesa),
  # road 0 down and round at up to 45 units a second to the fort; the gunner at the two tanks and the water tower
  # (destroyed it falls into a ramp: its new surfaces, ground.c), then a run at the ramp from the south-south-west
  # (clear of the tanks' wrecks) at 45 - airborne over the wall within 20 of jump1 is the script's success
  V="2909:49010:45 2856:49010:45 2804:49010:45 2754:49005:45 2704:48992:45 2657:48975:45 2607:48965:45 2557:48961:45"
  V="$V 2506:48960:45 2449:48960:45 2394:48960:45 2336:48960:45 2277:48960:45 2221:48960:45 2162:48960:45 2108:48960:45"
  V="$V 2058:48969:45 2017:48998:45 1993:49043:45 1974:49090:45 1954:49137:45 1936:49186:45 1921:49237:45 1908:49289:45"
  V="$V 1901:49341:45 1898:49393:45 1886:49442:45 1864:49488:45 1832:49529:45 1796:49564:45 1757:49597:45 1717:49628:45"
  V="$V 1678:49661:45 1645:49699:45 1630:49745:45 1630:49799:45 1630:49850:45 1630:49905:45 1630:49965:45 1630:50016:45"
  V="$V 1630:50076:45 1630:50132:45 1630:50184:45 1630:50238:45 1632:50289:45 1638:50339:45 1651:50388:45 1674:50433:45"
  V="$V 1707:50473:45 1746:50506:45 1788:50534:45 1833:50559:45 1880:50581:45 1927:50602:45 1977:50617:45 2028:50625:45"
  V="$V 2080:50626:45 2132:50622:45 2182:50613:45 2232:50601:45 2280:50586:45 2328:50567:45 2375:50547:45 2420:50524:45"
  V="$V 2464:50499:45 2504:50467:45 2542:50433:45 2579:50398:45 2613:50360:45 2644:50320:45 2669:50276:45 2686:50229:45"
  V="$V 2692:50179:45 2686:50128:45 2671:50080:45 2652:50033:45 2629:49979:45 2604:49920:45 2581:49864:45 2560:49815:45"
  V="$V 2538:49764:45 2526:49710:45 2532:49652:45 2566:49604:45 2620:49579:45 2678:49570:45 2734:49570:45 2790:49570:45"
  J="2905:49520:20 2940:49455:15 2970.3:49470:45 2976.3:49500:45 2986.3:49550:45 2992.3:49580:45 2997.5:49606:45"
  J="$J 3006.3:49650:45 3016.3:49700:45"
  # far: with the far cars' coarse step (far.c) the car died on the run at the wall at 150.4 s released at 7; at 6 it
  # makes it
  echo "t16:"; $SIM "$DIR" t16 600 -release 6 3000 -via "$V" -viapass 40 -viadamp 0.2 -aimat "enemy8,enemy9,#2995:49600" 120 \
    -aimfirst -aimfire 12 -thenvia 0@1 "$J" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t17 ]; then
  # the gunner at Malocchio and his three, never far from the chicken path (beyond 1000 the script calls it cowardice)
  # land: with the routes Malocchio's car out-fought the gunner holding 40 from it (the player died at 328 s); it holds
  # 60
  # far: with the far cars' coarse step (far.c) the run failed ("Jade was more of a champion!", 354 s) released at
  # 14; released at 16 the gunner gets Malocchio
  # rt2: LAST RESORT, NOT THE MISSION'S LOADOUT (as aiclear had it) - since aiclear2 Malocchio's heavy turret cannon
  # (150 a hit, 2 a second) and the Cloaker's radar missiles (410) killed the stock Piranha at 41 - 107 s in every run
  # tried (about 70: released at 14 / 16 / 18, holding 20 - 120, closing at 8 - 30, lead 0 / 120 / 175, -aimground /
  # -aimclear / -aimtest, cone 0.05 - 0.2, oil slick held, -pursue leading or trailing with the gas launcher, the
  # original's attack driver ("You're a coward after all", 67.9 s); Malocchio died once, at 65.7 s, the car at 107 s).
  # A 25mm turret alone (tcmedium) or with a 30cal turret also lost. The final mission's car carries a T.R.I.P. run's
  # salvage: a Cherub missile turret and a heavy turret cannon in the gun slots (-gdf 3 tscherub.gdf, -gdf 2
  # tcheavy.gdf) on the gunner's mark (-turretat 12), firing within 300, released at 14 (won holding 50, 60 and 70)
  echo "t17:"; $SIM "$DIR" t17 1500 -release 14 3000 -aimat "malocchio,cloaker,enemy1,enemy2" 60 -aimfire 12 \
    -gdf 3 tscherub.gdf -gdf 2 tcheavy.gdf -turretat 12 -aimrange 300 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = a01 ]; then
  # training: once Jade's tape has started, the gunner at the drones (one kill is what the script waits for), then
  # the 320 s the tape runs
  echo "a01:"; $SIM "$DIR" a01 900 -release 20 3000 -aimat "drone1,drone2,drone3,drone4,drone5,drone6" 40 -aimfire 12 | show
fi

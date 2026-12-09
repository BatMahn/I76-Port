#!/bin/sh
# The headless runs for T09 - T13 with i76sim's test drivers (CHANGELOG, "missions4"). As for T02 - T08 the game is not
# changed for them: the points are the missions' own roads (I76_ROADS=1 i76tool <dir> msn <m>), driven on the keys
# (-via, -stage) or by the original's drivers (-chase / -attack).
#   sh scripts/missions_t09_t13.sh <gamedir> [t09|t10|t11|t12|t13]      (from the source folder, after "make")
# T09, T10, T11 and T13 are won. T12 is not won yet: what stops it is written beside it (and in CHANGELOG).
set -eu
DIR=$1
ONLY=${2:-all}
SIM=build/i76sim
show() { grep -E "objective [0-9]+ done|mission (over|FAILED)" || true; }

if [ "$ONLY" = all ] || [ "$ONLY" = t10 ]; then
  # west on road 2 to the roadblock (objective 1: within 50 of a policeman), north up the dirt road (road 5) to the
  # script's "road" point (4235, 48490), which opens the fence (objective 2) and sends Taurus west to Tatum; then the
  # gunner on the keys at the policemen who come (objective 3 wants none within 1000 of Taurus or the player once he
  # is in Tatum)
  V="4900:47718:25 4700:47718:25 4500:47717:25 4300:47716:25 4100:47716:20 3990:47716:12 3950:47740:10 3936:47790:15"
  V="$V 3945:47895:20 3962:47942:20 3970:48044:20 3973:48146:20 3984:48247:20 4002:48294:20 4074:48368:20 4158:48433:20"
  V="$V 4243:48497:15"
  # land: with the routes the escort (the follow / attack drivers from 113 s) stayed by the fence while Taurus drove
  # on alone, and cop2 ended up shut in among the walls north of it where the gunner from 420 s could not reach it
  # (objective 3 never came); instead the keys' gunner takes the policemen on from the end of the drive, at 20,
  # leading its marks (-aimlead 175)
  echo "t10:"; $SIM "$DIR" t10 1500 -release 12 3000 -via "$V" -aimat "cop1,cop2,cop3,cop4,cop5,cop6,cop7" 20 -aimfire 12 \
    -aimlead 175 | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t11 ]; then
  # road 19 and road 2 west onto the first bridge, then off the island in the middle of the river down its ridge
  # road (road 11) without reaching the "crash" point that blows the bridges; along the riverbed (roads 9, 10, 6, 4,
  # 7) south past the guns, up road 17 and over the bridge "ramp" to the west bank (objective 1); road 18 west and
  # road 13 north to road 0 and Taurus, who waits on 380 West (objective 2: within 200 of him, no enemy within 500)
  R="4241:49123:15 4252:49073:20 4301:49060:20 4346:49035:20 4385:49000:20 4400:48945:15 4327:48935:25 4217:48935:25"
  R="$R 4122:48964:25 4021:48958:25 3924:48936:25 3847:48991:20 3762:48938:20 3715:48935:12 3680:48935:10 3640:48935:10"
  R="$R 3600:48935:10 3570:48940:8"
  R="$R 3565:49006:10 3567:49058:12 3564:49110:12 3552:49160:12 3545:49210:12 3554:49260:12 3555:49313:12 3553:49366:12"
  R="$R 3551:49421:12 3548:49476:12 3544:49529:12 3541:49582:12 3542:49633:12 3554:49684:12 3572:49733:12 3596:49780:12"
  R="$R 3629:49820:12 3677:49818:12 3723:49798:12 3773:49799:12 3814:49831:10 3850:49869:10 3882:49910:10 3930:49905:10"
  R="$R 3945:49850:12 3930:49790:12 3905:49740:12"
  R="$R 3875:49695:15 3840:49656:15 3811:49615:15 3782:49571:15 3753:49528:15 3719:49487:15 3694:49441:15 3673:49393:15"
  R="$R 3657:49344:15 3644:49294:15 3630:49243:15 3614:49195:15 3612:49144:15 3614:49092:15 3617:49040:15 3619:48988:15"
  R="$R 3619:48937:15"
  R="$R 3613:48900:15 3591:48854:20 3566:48810:20 3542:48765:20 3521:48718:20 3504:48671:20 3491:48621:20 3483:48571:20"
  R="$R 3480:48520:20 3486:48424:20 3480:48353:20 3467:48289:20 3452:48236:20 3433:48182:20 3417:48135:20 3411:48084:20"
  R="$R 3412:48033:15 3431:47992:15 3482:47998:20 3531:48014:20 3581:48030:20 3632:48043:20 3682:48045:20 3723:48018:15"
  R="$R 3719:47969:20 3717:47918:20 3736:47871:20 3755:47824:20 3777:47777:20 3807:47736:20 3850:47709:20 3900:47705:20"
  R="$R 3930:47706:20 3984:47709:20 4037:47709:20 4085:47697:20 4125:47664:20 4151:47620:20 4160:47570:20 4163:47518:20"
  R="$R 4164:47466:20 4167:47414:20 4189:47369:20 4230:47339:20 4278:47321:20 4327:47312:20 4379:47306:20 4432:47301:20"
  R="$R 4483:47297:20 4535:47294:20 4588:47291:20 4640:47289:20 4692:47290:20 4739:47270:20 4780:47238:20 4817:47201:20"
  R="$R 4853:47165:20 4888:47127:20 4917:47084:20 4943:47039:20 4969:46993:20 4995:46949:20 5027:46908:15 4975:46881:15"
  R="$R 4935:46848:15 4893:46830:12"
  R="$R 4890:46865:15 4889:46914:20 4886:46965:20 4879:47016:20 4865:47065:20 4838:47108:15 4785:47120:45 4705:47120:20"
  R="$R 4690:47120:10"
  R="$R 4655:47120:20 4600:47120:20 4549:47119:20 4498:47117:20 4448:47110:20 4398:47106:20 4348:47105:20 4298:47115:20"
  R="$R 4253:47140:20 4214:47173:20 4178:47210:20 4145:47250:20 4112:47292:20 4082:47336:20 4052:47379:20 4024:47422:20"
  R="$R 3995:47465:20 3965:47507:20 3925:47537:20 3874:47547:20 3822:47551:20 3768:47553:20 3716:47552:20 3661:47551:20"
  R="$R 3607:47549:20 3557:47547:20 3506:47546:20 3454:47545:20 3398:47544:20 3345:47545:20 3292:47547:20 3239:47553:20"
  R="$R 3188:47564:20 3142:47588:20 3112:47629:20 3098:47678:20 3103:47728:20 3119:47777:20 3140:47823:20 3163:47868:20"
  R="$R 3184:47915:20 3195:47964:20"
  R="$R 3185:48002:20 3150:48039:20 3107:48066:20 3063:48095:20 3027:48130:20 3006:48177:20 3010:48227:20 3039:48269:20"
  R="$R 3081:48297:20 3127:48321:20 3168:48350:20 3190:48396:20 3186:48446:20 3167:48494:20 3138:48536:20 3113:48580:20"
  R="$R 3105:48635:20 3105:48685:20 3105:48735:20 3105:48785:20 3105:48835:20 3105:48885:20 3080:48935:15 3000:48935:20"
  R="$R 2900:48935:20 2800:48935:20 2700:48935:20 2600:48935:15 2520:48940:10"
  echo "t11:"; $SIM "$DIR" t11 1200 -stage "at 6; keys; via $R" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t09 ]; then
  # Calisto flees along "fleepath" and must be disabled (any damaged component: health below 32 - 0x40af00 compares
  # with its third argument, which the port did not read before t0913), not killed, and kept within 450. The
  # Piranha's gas launcher faces backwards (its hardpoint at z -2.34) and its stream reaches 2 - 3 points at 30
  # frames a second (0x46d090 / 0x46d300, per drawn frame in the original too), so the keys overtake him and keep 6
  # ahead along his heading (-pursue with a negative gap), the flame held while he is behind within 0.4 rad and 12;
  # one burn (1 point of type 4, past the armour, 0x42bac0) damages a component; he sits and 2 s later it is won
  echo "t09:"; $SIM "$DIR" t09 600 -stage "at 0; keys; via 1257:49020:30 1257:48960:20 1245:48925:15 1215:48900:18 1190:48860:22 1183:48820:25; pursue calisto 60 -6; aimfire 2; aimrange 12; aimcone 0.4; holdfire 32" | show
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t12 ]; then
  # NOT WON. Objective 2 is "Take out the helicopter" (the copter flies off on setHeliHeight and the mission fails 30 s
  # later): it needs the helicopters' flight, which is being rebuilt separately. Before that, "speedy" (the car to be
  # tailed into the Komplex) turns over at 17.8 s at 30 frames a second: from a standstill its tyres take only 0.078
  # of the throttle, so the four-frame "no traction" test (0x4189c0) sends it backing out again and again; at 15, 20,
  # 24 or 25 frames a second it gets away and drives its paths (CHANGELOG).
  echo "t12 (not won):"; $SIM "$DIR" t12 120 -watch speedy -drive "0:0:0" | grep -E "destroyed|mission" || true
fi

if [ "$ONLY" = all ] || [ "$ONLY" = t13 ]; then
  # Ten raiders must die (objective 1 at seven, then the two "kamikaze" cars, which start then and which the script
  # blows up at "nukeme", then ENEMY7, which starts at the ninth death and goes for the truck stop until its health is
  # under 50 - 0x40af00's third argument, t0913 - then for the player). The gunner leads its marks (-aimlead 175) and
  # fires only while a shot would meet the mark's box (-aimtest) and with no structure in the line (-aimclear):
  # ENEMY10 and ENEMY1 at the start, ENEMY2 and ENEMY3 (they start when the player is within 50 of "dirt"), ENEMY4 - 6
  # at the truck stop, then it waits 250 from ENEMY7's hiding place, facing it, for it to start
  R="via 5235:46948:12 5250:46860:10 5270:46780:10 5279:46700:8 5279:46620:8 5279:46540:8 5260:46470:10 5240:46400:10"
  R="$R 5209:46300:12 5205:46220:15 5214:46088:15 5244:45936:15 5282:45784:15 5320:45636:15 5357:45483:15 5368:45433:12"
  R="$R 5383:45331:10 5385:45260:6"
  echo "t13:"; $SIM "$DIR" t13 1800 -aimlead 175 -aimclear -aimtest -stage "at 15; keys; aimat ENEMY10,ENEMY1 30; aimfire 12" \
    -stage "dead ENEMY10,ENEMY1; via 5235:46948:12 5250:46860:10 5240:46780:10 5225:46700:8 5225:46615:8; aimat ENEMY2,ENEMY3 30; aimfire 12" \
    -stage "dead ENEMY2,ENEMY3; $R; aimat ENEMY4,ENEMY5,ENEMY6 30; aimfire 12" \
    -stage "dead ENEMY4,ENEMY5,ENEMY6; aimat ENEMY7 250; aimfire 12" -stage "dead enemy8,enemy9; aimat ENEMY7 40; aimfire 12" | show
fi

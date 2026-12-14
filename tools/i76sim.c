/*
 * i76sim - play a mission without a window: fixed 30 frames a second (-fps n for another rate), scripted controls, the script's messages on
 * stdout and PNG frames from the chase camera. The port's regression harness for the game runtime.
 *
 *   i76sim <gamedir> <mission> <seconds> [frames-prefix [every-seconds]] [-drive "t:throttle:steer ..."]
 *
 * -drive: key changes at times t (seconds), e.g. "0:1:0 6:1:1 9:1:0 20:-1:0": throttle 1 = the accelerate key,
 * -1 = the brake key, -2 = the emergency brake; steer 1 = the right key, -1 = the left key. Default: accelerate.
 * -trace: one line of the car's state every half second.
 * -tracefine t0 t1: one line of the car's position, velocity and spin every frame from t0 to t1 seconds.
 * mission "shell" -shell "events[|events...]": the menu shell (src/shell.h) chooses the mission with the first events
 *   (shell_script's; default "c:217,311 c:185,351", TRIP then NEW TRIP), the mission's outcome goes back to it and the
 *   next events run after; when they launch another mission (the forms between T.R.I.P. missions) it is played too,
 *   with the same options, the car the shell hands over and the next events after it; -missionselect: NEW TRIP opens
 *   the developers' mission list.
 * -chase name: the player's car follows the script entity of that name (a driver told to follow), to play a
 *   mission through without a person.
 * -wav file: the sound mix (22,050 Hz, 16-bit stereo) as a WAV. -wavrate n: written at n Hz instead (snd_set_output:
 *   the effects still mixed at 22,050 and converted, the music at n - what the game plays at 44,100).
 * -chase name@t: (repeatable) from t seconds on; of the -chase entries whose time has come, the player's car follows
 *   one whose car is still alive: of those with the latest time, the nearest (none alive: the keys drive it) - to go
 *   after a gang one by one.
 * -attack name[@t]: (repeatable, mixes with -chase entries) the same, but the driver given the player's car is told to
 *   attack the target (the original's row 6: it chases, aims and fires the player's weapons itself).
 *   An entry name@t~r is only considered while its car is within r units (x, z) of the player's car - to fight
 *   whoever comes near on the way somewhere.
 * -goto path[@t[:speed]]: (repeatable, mixes with the above) the driver given the player's car drives that script path
 *   as the script's goto does (speed in units a second, default 30).
 * -ram: with -chase, the player's car makes for the target itself instead of a place behind it. -ram@t: from t on.
 * -script: every script action call, the first time and whenever its arguments change.
 * -watch name: one line of that script entity's car and driver every two seconds ("player" for the player's).
 * -watchfine: the -watch line every frame, with the car's height, heading, pitch and roll.
 * -fire "t0-t1:mask ...": hold the triggers of the player's weapons in mask (bit k: its k-th weapon, the order of
 *   its .VCF's WEPN chunks) from t0 to t1 seconds.
 * -release t0 t1: with -chase, hand the car to the keys from t0 to t1 seconds (then the chase goes on).
 * -combat: every delivery of damage (and proj.c's explosions and flame burns).
 * -keyfreeze: a frame after a script asked isKeypress reads no keys (0x480290 / 0x480870 - held back from the game).
 * -turretat mask: (aiclear2) the car nearest the -aim / -aimat gunner's mark is the player's radar target (its turret
 *   weapons turn to it), and the weapons in mask fire whenever their shot would meet that car (as -aimtest), wherever
 *   the nose points - for a turret put on the player's car with -gdf (the salvage a T.R.I.P. car carries).
 *   -turretnames "a,b,...": the turret's mark is instead the nearest live car of these, whatever the keys are doing.
 * -noradars: (aiclear2) without the computer cars' radar targets (ai_aim.c, 0x420170 - in the game since aiclear2;
 *   -radars, which turned them on, is still taken): their turrets rest and their radar missiles fly straight.
 * -hurt "t:slot:amount ...": (specials2) at t seconds a type-1 blow of that amount to the player's component slot
 *   (0x42bf90's slots: 10 - 16 the .VCF's weapons, 17 - 19 the add-ons; wreck.c's damage function for the slot).
 * -wreck: every blow to a car's components, deaths, falls, destroyed parts and knocked signs (wreck.c), and each
 *   car's component hit points at the end.
 * -aim x z d: once released, the keys drive the car to within d of the point (x, z), turn it to face the point and
 *   hold it still there - a scripted gunner for testing weapons.
 * -keys "t0-t1:fn[+fn...] ...": hold the original's control functions by name (INPUT.MAP's: weapon_fire,
 *   weapon_cycle, weapon_link, hardpoint1_fire, throttle_up ...) from t0 to t1 seconds - the keyboard keys the game
 *   folder's INPUT.MAP binds them to are pressed, and the frame goes through input.c (0x480290) as in the game.
 *   "throttle=v" / "steer=v" set the analog functions instead (16.16: 65536 full; used while no driving key is held).
 *   Prints the player's weapon groups (wgroup.h), every change of the selection, and the rounds each weapon used,
 *   and every change of the radar's target and range (radar.h: next_target, prev_target, target_nearest_enemy,
 *   frontal_target, reset_target, radar_range_toggle ...) with its nearest contacts (object(distance), * the target).
 *   Also the driver's arms' records and their hand guns' rounds (handgun.h), the specials (special.h: special1 - 3)
 *   and the radar camera (radarcam.h) whenever they change.
 * -via "x:z[:speed] ...": once released, the keys drive the car through these points in turn (each passed within
 *   12 units), at up to speed units a second (default 20) - a scripted driver along a route picked by hand, for
 *   where the computer's drivers (which do not yet avoid structures) get stuck. After the last point, -aim if given.
 * -viafrom t: the -via (and -viapath) points are driven only from t seconds on; before that -aim / -aimat, if given.
 * -viadamp d: the -via driver steers on (heading error - d x the car's yaw rate in radians a second), which damps
 *   the fishtailing that steering on the heading error alone can keep going once the car slides.
 * -viapass r: a -via point the car misses by more than 12 units also counts as passed once the car is beyond it (past
 *   the line through it square to the leg from the point before) and within r of it - so a missed point at a sharp
 *   bend is not circled back to.
 * -viapath name n[:speed]: after the -via points, the points of the script path of that name, n times over (at 20
 *   units a second, or speed) - laps of a race track, say.
 * -aimat "name,name,..." d: as -aim, at the nearest of these script entities still alive, followed as they move;
 *   "a,b;c,d": groups taken in turn, the next only once none of the one before is left.
 * -aimspeed v: the -aim / -aimat gunner closes in at up to v units a second (default 8) - to run down a car that
 *   moves; it fires (-aimfire) on the way whenever it points at its mark.
 * -aimturn v: (rt3) the -aim / -aimat gunner turns toward its mark at up to v units a second (default 3, as before) -
 *   a car turns faster on the move than at a crawl.
 * -aimany: (rt3) each -aimfire weapon of the -aim / -aimat gunner also fires while its shot (as -aimtest) would meet
 *   any live car of the -aimat names within -aimrange, with no structure on the line (with -aimclear), wherever the
 *   gunner is steering.
 * stage actions "turretnames a,b,..." (rt3: as -turretnames; "turretnames -" back to the gunner's mark) and
 *   "viadamp d" (rt3: as -viadamp).
 * -anykey t: the MAIN_MENU key (Esc) goes down at t seconds, for one frame (what the script's isKeypress asks: a
 *   player skipping the intro; with no script asking that frame the game would have opened its menu: dropped).
 * -aimclose mask d: as -aimfire, but only within d units of the mark (short-reach weapons: the gas launcher).
 * -aimsafe d: -aimclear, and the gunner also holds fire while a structure stands within d units beyond the mark (the
 *   shots that miss it fly on: buildings to be guarded behind the enemy).
 * -pursue name[,name...] speed gap: once released, the keys drive after that script entity (of a list, the nearest live one) (a point half a second ahead of it)
 *   along its track (where it has been, until within 2 x gap of it) at up to speed units a second, at its speed + 1
 *   within gap of it and a quarter of the distance beyond the gap faster than it farther out; -aimfire weapons while pointed within 0.05 of it.
 * -holdfire h: -pursue's -aimfire weapons are held once the target's health (combat_health, 0x40aae0) is below h - to
 *   disable a car without killing it.
 *   A negative gap leads instead (t0913): the keys overtake the target 5 to one side and keep -gap ahead of it along
 *   its heading, matching its speed, and the -aimfire weapons fire while it is behind within the cone (a weapon
 *   that faces backwards: the Piranha's gas launcher in T09).
 * -aimcone a: (also a stage action) the angle within which -aimfire / -pursue fire (default 0.05 radians).
 * -aimtest: (also a stage action) each -aimfire weapon of the -aim / -aimat gunner fires only while its shot - a
 *   straight line from the muzzle at the GDF's speed for at most its life, the mark's motion taken out - would go
 *   through the box of the car nearest the mark (combat_sweep). With none of the -aimat marks left the gunner holds
 *   fire (before t0913 it kept firing at its own place).
 * stage action "aimsafe d": as -aimsafe (d 0: only -aimclear).
 * -stage "cond[@delay]; action; action ...": (repeatable) stages taken in turn: once the condition holds ("at t", "obj n"
 *   done, "dead name,name,...", "near x z r") and the delay is over, the actions replace the keys' orders: "via
 *   x:z[:v] ...", "aimat names d", "aim x z d", "aimfire mask", "aimrange r", "aimground", "aimclear", "aimlead v", "holdfire h", "pursue name v gap",
 *   "turretnames a,b,..." (rt4: as -turretnames from then on; "-" for none: the turret follows the gunner's mark), "attack names" (the
 *   original's attack driver at the nearest live one of them), "keys" (released from now), "auto" (back to the -chase / -attack entries).
 * -aimground: the -aim / -aimat gunner holds fire, and closes in, while the ground rises above the line to its mark.
 * -keepout x z r: (up to 8; also a stage action) once released, the keys brake rather than drive on into that circle
 *   (within 15 + the speed of its edge) - to keep a gunner out of a mission's exit zones.
 * -aimlead v: the -aimat gunner points where its mark will be when a shot of v units a second gets there (its
 *   velocity x distance / v ahead of it).
 *   A name "#x:z" is the fixed object (a structure: a water tower, say) standing nearest (x, z), within 30.
 * -thenvia 0@delay "points": as -thenvia n, once every -aimat mark is dead (or destroyed).
 * -aimfirst: -aimat takes the first of its names still alive (in the list's order) instead of the nearest.
 * -aimfire mask: hold the triggers of the weapons in mask (as -fire) while the -aim / -aimat gunner points within
 *   0.05 radians of its mark and is within 200 units of it (-aimrange r: within r) - to spend the ammunition on shots that can hit.
 * -detail hex: the 14 option bytes (I76PLYR.DEF +0x40, one hex digit each: resolution, clouds, ground scatter, roads,
 *   -, -, shadows, terrain resolution, 3D dashboard, object detail, visibility, terrain textures, brightness, rear
 *   mirror) over what I76PLYR.DEF (or preset 3) gave; with frames, each prints scene_draw's processor time and how
 *   many objects were drawn at each detail level (the "detail" work).
 * -view "[t:]spec ...": the original's camera views (dash.h) from t seconds on: "cockpit" (the in-car view with the
 *   3D dashboard), "2d" (the in-car view with the 2D gauges), "chase" (PRESET_VIEW_2), "binoculars"
 *   (toggle_binoculars), a GAMEKEY.MAP name ("PRESET_VIEW_1" ... "PRESET_VIEW_12", "TOGGLE_REARVIEW") or a code
 *   (0x0d ...), each as its key would choose it. The game folder's INPUT.MAP is read for the views' axes (with -keys
 *   the glances, pilot_glance_left ..., and track_yaw_plus ... can be held). Without it the frames show the port's
 *   own chase camera with the gauges, as before.
 * -screen n: what the frames show over the picture - 0 the original's gauges (hud.h; the default), 1 the notepad,
 *   2 the map; each frame's line on stdout gives what the gauges were showing.
 * -lookat name d: the frames' camera looks at that script entity from d away (going round it once in 40 s).
 * -bind fn key: (up to 4, with -keys) bind the function to that keyboard key (INPUT.MAP's key names: "F12" ...) as an
 *   INPUT.MAP control read after the game folder's - for functions the retail map leaves unbound (prev_target).
 * -gdf k file: (up to 4) the player's k-th weapon (its .VCF's WEPN order) becomes that .GDF on the same hardpoint, before the
 *   start - a turret gun (tmlight.gdf ...) on the Piranha, say, for the radar keys to aim.
 * -radar car target: the car's radar target (0x421ba0, which its turrets turn to - turret.h) is the target; both
 *   are definition names (the first car of that name) or "player". Set once, at the start.
 * -melee "player-car opponent ...": a melee map's cars (melee.h; definition names, e.g. "vppirna1 vgoon1 vcpolic1"),
 *   as the shell's melee set-up hands them over; without it the set-up's defaults. -chase / -attack also take a car's
 *   definition name, for the melee maps (no script entities).
 * -hurt name t amount: at t seconds a blow of that amount (damage type 1) to the script entity of that name, through
 *   its class's damage function - to see a helicopter (heli.h) go down.
 * -place t x z: at t seconds the player's car is put down at rest at (x, z) on the ground, facing +z (a test aid: to
 *   reach a melee map's regen points, which lie on structures the test drivers cannot find their way onto).
 * -igmenu t "events": (igmenu) at t seconds MAIN_MENU opens the in-game menu (igmenu.h) and its events run
 *   (igmenu_script: "c:x,y" a click, "d:x,y" / "u:x,y" press / release, "esc", "p:name" name.png of the frozen
 *   world with the menu over it); the game stays stopped while the menu is up and goes on when it is closed with
 *   the mission going on, else the outcome is printed and the mission ends. I76PLYR.DEF is written on closing
 *   (set I76_SAVE_DIR for the tests).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ai.h"
#include "../src/ai_aim.h"
#include "../src/ai_combat.h"
#include "../src/dash.h"
#include "../src/debris.h"
#include "../src/fx.h"
#include "../src/game.h"
#include "../src/hud.h"
#include "../src/melee.h"
#include "../src/input.h"
#include "../src/proj.h"
#include "../src/shell.h"
#include "../src/vsf.h"
#include "../src/radar.h"
#include "../src/heli.h"
#include "../src/hands.h"
#include "../src/radarcam.h"
#include "../src/special.h"
#include "../src/bookmark.h"
#include "../src/scene.h"
#include "../src/sfx.h"
#include "../src/igmenu.h"
#include "../src/far.h"
#include <time.h>

/* -radar: the first car of that definition name, or the player's */
static int car_named(const game *g, const char *name)
{
    if (!strcmp(name, "player")) return g->player;
    for (int i = 0; i < g->nent; i++)
        if (g->ent[i].has_car && !strcmp(g->ent[i].def->name, name)) return i;
    /* else a script entity's name (as -chase takes them) */
    for (int i = 0; i < g->msn->fsm.nentity; i++)
        if (!strcmp(g->msn->fsm.entity[i].name, name) && g->script_ent[i] >= 0 && g->ent[g->script_ent[i]].has_car) return g->script_ent[i];
    return -1;
}

/* -chase / -attack name@t~r: is that car within r of the player's (always, with no range) */
static int in_range(const game *g, int ent, int kind, float r)
{
    if (r <= 0 || kind == 2 || g->player < 0) return 1;
    float dx = g->ent[ent].pos[0] - g->ent[g->player].pos[0], dz = g->ent[ent].pos[2] - g->ent[g->player].pos[2];
    return dx * dx + dz * dz < r * r;
}

/* -aimat: the marks still standing - script entities by name, "#x:z" the fixed object (a structure) whose place is
 * nearest (x, z) within 30 - the nearest to the player's car (or with -aimfirst the first in the list) put in x, z;
 * returns how many stand */
/* aiclear2 -turretnames: the nearest live car of these script entities (',' or ';' between names) to the player's */
static int turret_pick(const game *g, const char *names)
{
    int best = -1;
    float bd = 3.4e38f;
    for (const char *n = names; *n;) {
        size_t len = strcspn(n, ",;");
        for (int i = 0; i < g->msn->fsm.nentity; i++) {
            int k = g->script_ent[i];
            if (k < 0 || g->ent[k].dead || !g->ent[k].has_car || strlen(g->msn->fsm.entity[i].name) != len || strncmp(g->msn->fsm.entity[i].name, n, len)) continue;
            float dx = g->ent[k].pos[0] - g->ent[g->player].pos[0], dz = g->ent[k].pos[2] - g->ent[g->player].pos[2];
            if (dx * dx + dz * dz < bd) { bd = dx * dx + dz * dz; best = k; }
        }
        n += len;
        if (*n) n++;
    }
    return best;
}

static int aimat_pick(const game *g, const char *aimat, int first, float *x, float *z)
{
    float best = 3.4e38f;
    int live = 0;
    for (const char *n = aimat; *n;) {
        size_t len = strcspn(n, ",");
        int ks[64], nk = 0;
        if (*n == '#') {
            float mx = 0, mz = 0, near = 900.0f;
            int k = -1;
            if (sscanf(n + 1, "%f:%f", &mx, &mz) == 2)
                for (int i = 0; i < g->nent; i++) {
                    const game_entity *e = &g->ent[i];
                    float dx = e->pos[0] - mx, dz = e->pos[2] - mz;
                    if (e->has_car || !e->solid || dx * dx + dz * dz >= near) continue;
                    near = dx * dx + dz * dz;
                    k = i;
                }
            if (k >= 0) ks[nk++] = k;
        } else {
            for (int i = 0; i < g->msn->fsm.nentity && nk < 64; i++)
                if (g->script_ent[i] >= 0 && strlen(g->msn->fsm.entity[i].name) == len && !strncmp(g->msn->fsm.entity[i].name, n, len)) ks[nk++] = g->script_ent[i];
        }
        for (int j = 0; j < nk; j++) {
            int k = ks[j];
            if (g->ent[k].dead) continue;
            live++;
            float dx = g->ent[k].pos[0] - g->ent[g->player].pos[0], dz = g->ent[k].pos[2] - g->ent[g->player].pos[2];
            if (dx * dx + dz * dz < best && !(first && best < 3.4e38f)) { best = dx * dx + dz * dz; *x = g->ent[k].pos[0]; *z = g->ent[k].pos[2]; }
        }
        n += len;
        if (*n == ',') n++;
    }
    return live;
}

static uint8_t *sim_reader(void *ctx, const char *name, size_t *len) { return i76fs_read((i76fs *)ctx, name, len); }

/* shell3: the cars the shell's melee set-up chose (multicar.def's) and the local driver's name, handed to melee.c */
static void shell_melee_hand(shell *sh, int melee_set)
{
    char player[16], opp[7][16];
    const char *o[7], *drv = NULL;
    unsigned seed = 1;
    int n = shell_melee_cars(sh, player, opp, &seed, &drv);
    if (n < 0) { if (!melee_set) melee_choose(shell_vehicle(sh), NULL, 0, 1); return; }
    for (int i = 0; i < n; i++) o[i] = opp[i];
    if (!melee_set) melee_choose(player, o, n, seed);
    melee_driver(drv);
    printf("shell: melee - %s against %d opponents\n", player, n);
}

/* the frames' camera: the view's (dash.h), else the harness's chase or the script's (game_camera), or -lookat's. Also
 * the camera record the game logic measures "far" from (far.h), handed in after every tick */
static void frames_camera(game *g, dash *dsh, const char *lookat, float look_d, swr_camera *cam)
{
    if (dash_camera(dsh, g, cam)) game_camera(g, cam, 11.0f, 3.5f);
    for (int q = 0; lookat && q <= g->msn->fsm.nentity; q++) {
        /* (past the script's entities: a car's definition name, for the melee maps) */
        int k = q < g->msn->fsm.nentity ? g->script_ent[q] : car_named(g, lookat);
        if (k < 0 || (q < g->msn->fsm.nentity && strcmp(g->msn->fsm.entity[q].name, lookat))) continue;
        /* -lookat: from look_d away, going round the entity once in 40 s, a third of look_d up */
        const game_entity *le = &g->ent[k];
        float a = (float)g->time * 0.157f, p[3] = { le->pos[0] + sinf(a) * look_d, le->pos[1] + look_d * 0.35f, le->pos[2] + cosf(a) * look_d };
        float dd[3] = { le->pos[0] - p[0], le->pos[1] + 0.8f - p[1], le->pos[2] - p[2] };
        swr_look(cam, p, atan2f(dd[0], dd[2]), atan2f(dd[1], sqrtf(dd[0] * dd[0] + dd[2] * dd[2])));
        break;
    }
}

/* -wreck: a car's weapons as components (W+0xc of T+0x5c) and its add-ons (class, hit points, uses, running) */
/* igmenu: the in-game menu over the frozen world (-igmenu) - the frame drawn as the shots draw it, and what the menu's
 * handlers ask of the game applied as tools/i76.c applies them */
typedef struct {
    game *g;
    dash *dsh;
    hud *hd;
    swr_target *t;
    uint8_t *bright;
    igmenu *m;
    int screen;
} igm_ctx;

static void igm_apply(igm_ctx *c)
{
    char snd[16];
    unsigned fx = igmenu_effects(c->m, snd);
    const bm_plyr *p = igmenu_plyr(c->m);
    if ((fx & IGM_FX_DETAIL) && c->g->scn) scene_set_detail(c->g->scn, p->detail);
    if (fx & IGM_FX_DETAIL) dash_mirror_option(c->dsh, p->detail[13]);
    if (fx & IGM_FX_BRIGHT) scene_brightness(p->detail[12], c->bright);
    if (fx & IGM_FX_AUDIO) sfx_set_levels(c->g, p->audio);
    if ((fx & IGM_FX_ARCADE) && c->g->player >= 0) {
        if (p->flags & 1) c->g->ent[c->g->player].car.flags |= DYN_ASSIST;
        else c->g->ent[c->g->player].car.flags &= ~DYN_ASSIST;
    }
    if (fx & IGM_FX_SOUND) sfx_play(c->g, snd, -1);
    if (fx) printf("igmenu: effects 0x%x%s%s\n", fx, snd[0] ? " sound " : "", snd);
}

static void igm_shot(void *ctx, const char *name)
{
    igm_ctx *c = ctx;
    igm_apply(c);
    static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
    swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
    uint8_t haze[3];
    if (!scene_sky_colour(c->g->scn, haze)) swr_clear(c->t, haze, haze);
    else swr_clear(c->t, sky_top, sky_low);
    if (dash_camera(c->dsh, c->g, &cam)) game_camera(c->g, &cam, 11.0f, 3.5f);
    scene_draw(c->g->scn, c->t, &cam, 700.0f);
    dash_draw(c->dsh, c->g, c->t, &cam, c->hd);
    hud_draw(c->hd, c->g, c->t, dash_hud_screen(c->dsh, c->g, c->screen));
    igmenu_draw(c->m, c->t->rgb, c->t->w, c->t->h);   /* 0x40240b: the menu over the world drawn each frame */
    for (size_t px = 0; px < (size_t)c->t->w * (size_t)c->t->h * 3; px++) c->t->rgb[px] = c->bright[c->t->rgb[px]];
    char file[300];
    snprintf(file, sizeof file, "%s.png", name);
    printf("igmenu: %s %s (menu %s, outcome %d)\n", file, swr_write_png(c->t, file) ? "not written" : "written",
           igmenu_is_open(c->m) ? "up" : "closed", igmenu_outcome(c->m));
}

static void print_equipment(game *g, int k)
{
    int hp, hpm, a, b, n = 0;
    float x;
    printf("  %-10s equipment:", "");
    for (int j = 0; j < 7; j++)
        if (combat_weapon_comp(g, k, j, &hp, &hpm, &a, &b, &x)) printf(" weapon %d %d/%d", j + 1, hp, hpm), n++;
    const special_set *ss = special_peek(g, k);
    for (int j = 0; ss && j < ss->n; j++)
        printf(" add-on %d class %d %d/%d uses %d%s", j + 1, ss->cls[j], ss->hp[j], ss->hp_max[j], ss->uses[j], ss->running[j] ? " running" : ""), n++;
    if (ss && ss->turned) printf(" (cup holders turned %d blows aside)", ss->turned);
    printf("%s\n", n ? "" : " none");
}

int main(int argc, char **argv)
{
    char err[300] = "";
    if (argc < 4) { fprintf(stderr, "usage: i76sim <gamedir> <mission> <seconds> [frames-prefix [every-seconds]] [-drive \"t:throttle:steer ...\"]\n"); return 2; }
    const char *drive = "0:1:0", *prefix = NULL, *shell_ev = "c:217,311 c:185,351";   /* TRIP, NEW TRIP */
    int shell_dev = 0;
    float every = 5;
    float igm_t = -1;           /* -igmenu */
    const char *igm_script = NULL;
    int trace = 0, script = 0, watch_ent = -1, ram = 0, watch_fine = 0;
    float fine0 = -1, fine1 = -1;   /* -tracefine t0 t1: the player's car every frame */
    float fps = 30.0f;
    const char *watch = NULL;
    const char *chase = NULL, *fire = NULL, *keys = NULL, *views = NULL;
    const char *lookat = NULL;     /* -lookat name dist: the frames' camera circles that script entity (debris tests) */
    float look_d = 12.0f;
    float release = -1, release_end = 1e30f, aim_x = 0, aim_z = 0, aim_d = 0;
    float place_t = -1, place_x = 0, place_z = 0;
    float hurt_t = -1;              /* -hurt: a blow of hurt_amount (type 1) to the script entity hurt_name at hurt_t */
    int hurt_amount = 0;
    const char *hurt_name = NULL;
    float anykey_t = -1;   /* -anykey t: a key goes down at t seconds (the script's isKeypress: skipping an intro) */
    int melee_set = 0;
    int chase_ent = -1, ctrace = 0, wtrace = 0;
    int aim = 0, screen = 0, cars = 0;
    int aim_first = 0;   /* -aimfirst: -aimat takes the first live name of its list, not the nearest */
    float aim_speed = 8.0f;   /* -aimspeed v: the -aim / -aimat gunner closes in at up to v units a second */
    int aim_any = 0, aim_ran = 0;   /* rt3 -aimany: also fire whenever a shot would meet any live -aimat mark */
    float aim_turn = 3.0f;    /* rt3 -aimturn v: the -aim / -aimat gunner turns toward its mark at up to v units a second */
    float aim_safe = 0;   /* -aimsafe d: -aimclear's line goes on d units past the mark */
    float keepout[8][3];   /* -keepout x z r (and a stage's "keepout x z r"): the keys brake short of these circles */
    int nkeepout = 0;
    float aim_lead = 0;    /* -aimlead v: the -aimat gunner leads its mark for shots of speed v */
    int aim_ground = 0;  /* -aimground: the gunner holds fire (and closes in) while the ground is in the line of fire */
    int aim_clear = 0;   /* -aimclear: the gunner holds fire (and closes in) while a structure is in the line of fire */
    unsigned aimfire = 0, aimed = 0;   /* -aimfire: the weapons held while the -aim / -aimat gunner is on target */
    unsigned aimclose = 0, close_on = 0;   /* -aimclose mask d: those only within d of the mark */
    float close_d = 0;
    const char *via = NULL, *aimat = NULL, *viapath = NULL;
    const char *pursue = NULL;   /* -pursue name speed gap: the keys drive after that script entity (missions4) */
    float aim_range = 200;   /* -aimrange r: the -aimfire weapons are held beyond r (default 200) */
    float pursue_v = 40, pursue_gap = 10, hold_fire = 0, aim_cone = 0.05f;   /* -aimcone a: the -aimfire angle (t0913) */
    int no_mark = 0;   /* -aimat with none of its marks left: no fire (t0913; it fired at the car's own place) */
    unsigned turret_at = 0;   /* aiclear2 -turretat mask: those weapons follow the gunner's mark on the player's radar */
    int turret_mark = -1, mark_live = 0;
    const char *turret_names = NULL;   /* aiclear2 -turretnames: the turret's own marks, whatever the keys do */
    int aim_test = 0;   /* -aimtest: each -aimfire weapon only while its shot would meet the mark's car (t0913) */   /* -holdfire h: -pursue holds fire once its target's health is below h */
    float trail[512][2];         /* -pursue: where the target has been (every 0.25 s), followed in turn */
    int ntrail = 0, trail_at = 0;
    float trail_next = 0;
    const char *stage[32];         /* -stage "cond; action; ...": the drivers' orders in turn (missions4) */
    int nstage = 0, stage_at = 0;
    const char *stage_attack = NULL;   /* a stage's "attack names": the original's attack driver at the nearest live one */
    float stage_go = -1;
    const char *then_via = NULL;   /* -thenvia n@delay "points": a new -via list once objective n is done, delay s later */
    int then_obj = 0;
    float then_delay = 0, then_at = -1;
    int viapath_n = 0;
    float viapath_speed = 20.0f;   /* -viapath name n:speed */
    float via_from = 0;   /* -viafrom t: the -via points only from t seconds on (-aim / -aimat before) */
    float via_damp = 0, via_yaw = 0;   /* -viadamp d: the -via driver steers on err - d x the yaw rate */
    float via_pass = 0;   /* -viapass r: a -via point is also passed once the car is beyond it (along the leg to it) within r */
    float via_pt[256][3];
    int nvia = 0, via_at = 0;
    /* -chase entries: script entity name and the time it applies from */
    const char *chase_name[16];
    float chase_from[16], ram_from = -1;
    int nchase = 0, chase_idx[16], chase_attack[16];   /* chase_attack: 0 follow, 1 attack, 2 goto (chase_idx a path) */
    float chase_speed[16], chase_range[16];
    const char *radar_car = NULL, *radar_target = NULL, *gdf_file[4], *arm_gdf = NULL;
    int arm_slot = -1;
    float kill_at = -1;
    const char *hurt = NULL;   /* -hurt "t:slot:amount ..." */
    unsigned hurt_done = 0;
    int gdf_slot[4], ngdf = 0, nbind = 0;
    const char *bind_fn[4], *bind_key[4];
    FILE *wav = NULL;
    const char *detail_arg = NULL;
    double draw_ms = 0;   /* detail: scene_draw's time over the frames written */
    int draw_n = 0;
    long wav_frames = 0, loud = 0;
    int wav_rate = 22050;   /* audioqa: -wavrate */
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "-drive") && i + 1 < argc) drive = argv[++i];
        else if (!strcmp(argv[i], "-trace")) trace = 1;
        else if (!strcmp(argv[i], "-tracefine") && i + 2 < argc) { fine0 = (float)atof(argv[i + 1]); fine1 = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-shell") && i + 1 < argc) shell_ev = argv[++i];
        else if (!strcmp(argv[i], "-missionselect")) shell_dev = 1;
        else if (!strcmp(argv[i], "-melee") && i + 1 < argc) {
            /* melee.h: "player-car opponent-car ..." as the shell hands them over (definition names) */
            static char buf[200];
            const char *cars[MELEE_OPPONENTS + 1];
            int n = 0;
            snprintf(buf, sizeof buf, "%s", argv[++i]);
            for (char *t = strtok(buf, " "); t && n < MELEE_OPPONENTS + 1; t = strtok(NULL, " ")) cars[n++] = t;
            if (n) melee_choose(cars[0], cars + 1, n - 1, 1);
            melee_set = 1;
        }
        else if (!strcmp(argv[i], "-script")) script = 1;
        else if (!strcmp(argv[i], "-ram")) ram = 1;
        else if (!strncmp(argv[i], "-ram@", 5)) ram_from = (float)atof(argv[i] + 5);
        else if (!strcmp(argv[i], "-fps") && i + 1 < argc) fps = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-igmenu") && i + 2 < argc) { igm_t = (float)atof(argv[i + 1]); igm_script = argv[i + 2]; i += 2; }
        else if (!strcmp(argv[i], "-detail") && i + 1 < argc) detail_arg = argv[++i];   /* detail: the 14 option bytes as hex digits */
        else if (!strcmp(argv[i], "-watch") && i + 1 < argc) watch = argv[++i];
        else if (!strcmp(argv[i], "-watchfine")) watch_fine = 1;
        else if ((!strcmp(argv[i], "-chase") || !strcmp(argv[i], "-attack") || !strcmp(argv[i], "-goto")) && i + 1 < argc && nchase < 16) {
            chase_attack[nchase] = argv[i][1] == 'a' ? 1 : argv[i][1] == 'g' ? 2 : 0;
            chase = argv[++i];
            const char *at = strchr(chase, '@'), *colon = at ? strchr(at, ':') : NULL;
            chase_name[nchase] = chase;
            chase_speed[nchase] = colon ? (float)atof(colon + 1) : 30.0f;
            {
                const char *tilde = strchr(chase, '~');
                chase_range[nchase] = tilde ? (float)atof(tilde + 1) : 0;
            }
            chase_from[nchase++] = at ? (float)atof(at + 1) : 0;
        }
        else if (!strcmp(argv[i], "-wav") && i + 1 < argc) wav = fopen(argv[++i], "wb");
        else if (!strcmp(argv[i], "-wavrate") && i + 1 < argc) wav_rate = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-fire") && i + 1 < argc) fire = argv[++i];
        else if (!strcmp(argv[i], "-aimfire") && i + 1 < argc) aimfire = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "-aimfirst")) aim_first = 1;
        else if (!strcmp(argv[i], "-aimclear")) aim_clear = 1;
        else if (!strcmp(argv[i], "-aimsafe") && i + 1 < argc) { aim_clear = 1; aim_safe = (float)atof(argv[++i]); }
        else if (!strcmp(argv[i], "-aimspeed") && i + 1 < argc) aim_speed = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-aimturn") && i + 1 < argc) aim_turn = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-aimany")) aim_any = 1;
        else if (!strcmp(argv[i], "-anykey") && i + 1 < argc) anykey_t = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-aimclose") && i + 2 < argc) { aimclose = (unsigned)atoi(argv[i + 1]); close_d = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-aimground")) aim_ground = 1;
        else if (!strcmp(argv[i], "-aimlead") && i + 1 < argc) aim_lead = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-keepout") && i + 3 < argc && nkeepout < 8) {
            keepout[nkeepout][0] = (float)atof(argv[i + 1]); keepout[nkeepout][1] = (float)atof(argv[i + 2]); keepout[nkeepout++][2] = (float)atof(argv[i + 3]);
            i += 3;
        }
        else if (!strcmp(argv[i], "-lookat") && i + 2 < argc) { lookat = argv[i + 1]; look_d = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-keys") && i + 1 < argc) keys = argv[++i];
        else if (!strcmp(argv[i], "-hurt") && i + 3 < argc) { hurt_name = argv[i + 1]; hurt_t = (float)atof(argv[i + 2]); hurt_amount = atoi(argv[i + 3]); i += 3; }
        else if (!strcmp(argv[i], "-place") && i + 3 < argc) { place_t = (float)atof(argv[i + 1]); place_x = (float)atof(argv[i + 2]); place_z = (float)atof(argv[i + 3]); i += 3; }
        else if (!strcmp(argv[i], "-release") && i + 2 < argc) { release = (float)atof(argv[i + 1]); release_end = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-combat")) ctrace = 1;
        else if (!strcmp(argv[i], "-keyfreeze")) game_poll_freeze = 1;   /* fixes: isKeypress's frames without the keys (game.h, held back) */
        else if (!strcmp(argv[i], "-radars")) aia_radars = 1;   /* ai_aim.c: the computer cars' radar targets (0x420170; on already) */
        else if (!strcmp(argv[i], "-noradars")) aia_radars = 0; /* aiclear2: without them (harness only) */
        else if (!strcmp(argv[i], "-turretat") && i + 1 < argc) turret_at = (unsigned)atoi(argv[++i]);   /* aiclear2 */
        else if (!strcmp(argv[i], "-turretnames") && i + 1 < argc) turret_names = argv[++i];        /* aiclear2 */
        else if (!strcmp(argv[i], "-via") && i + 1 < argc) via = argv[++i];
        else if (!strcmp(argv[i], "-viafrom") && i + 1 < argc) via_from = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-stage") && i + 1 < argc && nstage < 32) stage[nstage++] = argv[++i];
        else if (!strcmp(argv[i], "-viapass") && i + 1 < argc) via_pass = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-viadamp") && i + 1 < argc) via_damp = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-thenvia") && i + 2 < argc) {
            then_obj = atoi(argv[i + 1]);
            then_delay = strchr(argv[i + 1], '@') ? (float)atof(strchr(argv[i + 1], '@') + 1) : 0;
            then_via = argv[i + 2];
            i += 2;
        }
        else if (!strcmp(argv[i], "-viapath") && i + 2 < argc) {
            const char *sp = strchr(argv[i + 2], ':');
            viapath = argv[i + 1];
            viapath_n = atoi(argv[i + 2]);
            if (sp) viapath_speed = (float)atof(sp + 1);
            i += 2;
        }
        else if (!strcmp(argv[i], "-aimrange") && i + 1 < argc) aim_range = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-aimtest")) aim_test = 1;
        else if (!strcmp(argv[i], "-aimcone") && i + 1 < argc) aim_cone = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-holdfire") && i + 1 < argc) hold_fire = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-pursue") && i + 3 < argc) { pursue = argv[i + 1]; pursue_v = (float)atof(argv[i + 2]); pursue_gap = (float)atof(argv[i + 3]); i += 3; }
        else if (!strcmp(argv[i], "-aimat") && i + 2 < argc) { aim = 1; aimat = argv[i + 1]; aim_d = (float)atof(argv[i + 2]); i += 2; }
        else if (!strcmp(argv[i], "-view") && i + 1 < argc) views = argv[++i];
        else if (!strcmp(argv[i], "-wreck")) wtrace = 1;
        else if (!strcmp(argv[i], "-cars")) cars = 1;
        else if (!strcmp(argv[i], "-screen") && i + 1 < argc) screen = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-radar") && i + 2 < argc) { radar_car = argv[i + 1]; radar_target = argv[i + 2]; i += 2; }
        else if (!strcmp(argv[i], "-kill") && i + 1 < argc) kill_at = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "-hurt") && i + 1 < argc) hurt = argv[++i];
        else if (!strcmp(argv[i], "-arm") && i + 2 < argc) { arm_slot = atoi(argv[i + 1]); arm_gdf = argv[i + 2]; i += 2; }
        else if (!strcmp(argv[i], "-bind") && i + 2 < argc && nbind < 4) { bind_fn[nbind] = argv[i + 1]; bind_key[nbind++] = argv[i + 2]; i += 2; }
        else if (!strcmp(argv[i], "-gdf") && i + 2 < argc && ngdf < 4) { gdf_slot[ngdf] = atoi(argv[i + 1]); gdf_file[ngdf++] = argv[i + 2]; i += 2; }
        else if (!strcmp(argv[i], "-aim") && i + 3 < argc) {
            aim = 1; aim_x = (float)atof(argv[i + 1]); aim_z = (float)atof(argv[i + 2]); aim_d = (float)atof(argv[i + 3]); i += 3;
        }
        else if (!prefix) prefix = argv[i];
        else every = (float)atof(argv[i]);
    }
    for (const char *vp = via; vp && *vp && nvia < 256;) {
        float x, z, v = 20;
        int used = 0;
        if (sscanf(vp, " %f:%f%n", &x, &z, &used) != 2) break;
        vp += used;
        if (*vp == ':') { int u2 = 0; if (sscanf(vp, ":%f%n", &v, &u2) == 1) vp += u2; }
        via_pt[nvia][0] = x; via_pt[nvia][1] = z; via_pt[nvia++][2] = v;
    }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    /* mission "shell": the menu shell (src/shell.h) picks it - -shell "events|events": the first part's events choose
     * the mission, the second runs after it ends (shell_script) */
    const char *mname = argv[2];
    shell *sh = NULL;
    if (!strcmp(argv[2], "shell")) {
        sh = shell_new(fs, shell_dev, err, sizeof err);
        if (!sh) { fprintf(stderr, "%s\n", err); i76fs_close(fs); return 1; }
        char part[512];
        snprintf(part, sizeof part, "%.*s", (int)(strchr(shell_ev, '|') ? strchr(shell_ev, '|') - shell_ev : (long)strlen(shell_ev)), shell_ev);
        int r = shell_script(sh, part, NULL, NULL);
        const char *note = shell_note(sh);
        if (note[0]) printf("shell: %s\n", note);
        if (r != SHELL_LAUNCH) { printf("shell: %s, no mission\n", r == SHELL_QUIT ? "quit" : "still in the menu"); shell_free(sh); i76fs_close(fs); return 0; }
        mname = shell_mission(sh);
        printf("shell: launch %s (car %s)\n", mname, shell_vehicle(sh));
        shell_melee_hand(sh, melee_set);   /* a melee map: the set-up's cars (shell3), or vehscn.vcf (melee.h) */
    }
    const char *shell_next = strchr(shell_ev, '|');   /* the events for after each mission */
    int chain_errors = 0;
next_mission:;
    game *g = game_new_car(fs, mname, sh ? shell_vehicle(sh) : NULL, err, sizeof err);   /* the shell's car (0x485030) */
    if (!g) { fprintf(stderr, "%s\n", err); shell_free(sh); i76fs_close(fs); return 1; }   /* sweep: (they leaked) */
    uint8_t opt_detail[14] = { 0 };
    opt_detail[8] = 1;
    /* detail: the options at the start of a mission (I76.EXE 0x44d660): preset 3, then I76PLYR.DEF over them (the
     * shell's when there is one, else the file in the save folder), then -detail */
    bm_plyr plyr;
    bm_plyr_defaults(&plyr);
    if (!sh) {
        char folder[1024];
        if (bm_folder(i76fs_dir(fs), folder, sizeof folder) >= 0 && !bm_plyr_read(folder, &plyr)) { if (detail_arg) printf("I76PLYR.DEF read from %s\n", folder); }
        memcpy(opt_detail, plyr.detail, 14);
    } else shell_audio(sh, plyr.audio);
    if (sh) {
        /* shell3: I76PLYR.DEF's options - arcade physics (0x5e14e4 & 1: the player's car's 0x10000, I76.EXE 0x472293),
         * the 3D dashboard (0x5e14d8) */
        uint32_t fl = 0;
        shell_options(sh, opt_detail, &fl);
        vsf_set_flags(g, fl);                      /* carry: 0x5e14e4 (salvage management) */
        if ((fl & 1) && g->player >= 0) g->ent[g->player].car.flags |= DYN_ASSIST;
    }
    for (int k = 0; detail_arg && k < 14 && detail_arg[k]; k++) {
        char c = detail_arg[k];
        opt_detail[k] = (uint8_t)(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0);
    }
    if (g->scn) scene_set_detail(g->scn, opt_detail);
    sfx_set_levels(g, plyr.audio);
    uint8_t bright[256];
    scene_brightness(opt_detail[12], bright);
    if (detail_arg) {
        printf("options: detail");
        for (int k = 0; k < 14; k++) printf(" %d", opt_detail[k]);
        printf(", sound %d %d %d %d\n", plyr.audio[0], plyr.audio[1], plyr.audio[2], plyr.audio[3]);
    }
    int resolved = 0;
    for (int i = 0; i < g->msn->fsm.nentity; i++) resolved += g->script_ent[i] >= 0;
    printf("%s: %d entities, player %s, script entities resolved %d of %d, %d objectives, %d machines\n", g->msn->name, g->nent,
           g->player >= 0 ? g->ent[g->player].def->name : "(none)", resolved, g->msn->fsm.nentity, g->nobjective,
           g->msn->fsm.nmachine);
    if (g->player >= 0) {
        const dyn_car *c = &g->ent[g->player].car;
        printf("  car: %.0f kg, %s %.0f kW, wheelbase %.2f m, track %.2f m, rear axle at %.2f\n", c->mass, g->ent[g->player].engine_name,
               c->engine.peak / 1000, c->wheelbase, c->track, c->pivot);
    }
    for (int i = 0; i < g->nobjective; i++) printf("  objective %d%s: %s\n", i + 1, g->objective_state[i] & OBJ_HIDDEN ? " (hidden)" : "", g->objective[i]);
    if (g->player >= 0) {
        char names[8][17];
        int ammo[8], n = combat_weapons(g, g->player, names, ammo, 8), arm[4], ch[4];
        printf("  weapons:");
        for (int k = 0; k < n; k++) printf(" [%d] %s (%d)", k, names[k], ammo[k]);
        if (!combat_vehicle(g, g->player, arm, ch)) printf("; armour %d %d %d %d, chassis %d %d %d %d", arm[0], arm[1], arm[2], arm[3], ch[0], ch[1], ch[2], ch[3]);
        printf("\n");
    }
    for (int i = 0; viapath && i < g->msn->fsm.npath; i++)
        if (!strcmp(g->msn->fsm.path[i].name, viapath)) {
            const fsm_path *p = &g->msn->fsm.path[i];
            for (int r = 0; r < viapath_n; r++)
                for (int k = 0; k < p->npoints && nvia < 256; k++) {
                    via_pt[nvia][0] = p->pts[k * 3];
                    via_pt[nvia][1] = p->pts[k * 3 + 2];
                    via_pt[nvia++][2] = viapath_speed;
                }
            viapath = NULL;
        }
    if (viapath) fprintf(stderr, "no script path named %s\n", viapath);
    for (int c = 0; c < nchase; c++) {
        size_t len = strcspn(chase_name[c], "@");
        chase_idx[c] = -1;
        if (chase_attack[c] == 2) {
            for (int i = 0; i < g->msn->fsm.npath; i++)
                if (strlen(g->msn->fsm.path[i].name) == len && !strncmp(g->msn->fsm.path[i].name, chase_name[c], len) && chase_idx[c] < 0) chase_idx[c] = i;
            if (chase_idx[c] < 0) fprintf(stderr, "no script path named %.*s\n", (int)len, chase_name[c]);
            continue;
        }
        for (int i = 0; i < g->msn->fsm.nentity; i++)
            if (strlen(g->msn->fsm.entity[i].name) == len && !strncmp(g->msn->fsm.entity[i].name, chase_name[c], len)) chase_idx[c] = g->script_ent[i];
        if (chase_idx[c] < 0) {   /* else a car's definition name (melee maps have no script entities) */
            char nm[24];
            snprintf(nm, sizeof nm, "%.*s", (int)len, chase_name[c]);
            chase_idx[c] = car_named(g, nm);
        }
        if (chase_idx[c] < 0) fprintf(stderr, "no script entity named %.*s\n", (int)len, chase_name[c]);
        if (chase_from[c] <= 0 && chase_idx[c] >= 0) { g->autopilot = chase_idx[c]; g->autopilot_attack = chase_attack[c]; }
    }
    /* with -attack, the test driver given the player's car drives and shoots with the best skills (setSkill 1, 1:
     * 0x40b480) */
    for (int c = 0; c < nchase; c++)
        if (chase_attack[c] && g->player >= 0 && g->ent[g->player].ai) ai_set_skill(g->ent[g->player].ai, 1, 1);
    g->script_trace = script;
    combat_trace(g, ctrace);
    proj_trace(g, ctrace);   /* the other weapons too (proj.c: explosions, the flame stream) */
    wreck_trace(g, wtrace);
    if (ram) g->autopilot_gap = 0;
    if (arm_gdf && g->player >= 0 && combat_load_weapon(g, g->player, arm_slot, arm_gdf))
        fprintf(stderr, "-arm: weapon %d cannot become %s\n", arm_slot, arm_gdf);
    for (int k = 0; k < ngdf; k++)
        if (g->player < 0 || combat_load_weapon(g, g->player, gdf_slot[k], gdf_file[k])) fprintf(stderr, "-gdf: cannot put %s in slot %d\n", gdf_file[k], gdf_slot[k]);
    if (radar_car) {
        int rc = car_named(g, radar_car), rt = car_named(g, radar_target);
        if (rc < 0 || rt < 0) fprintf(stderr, "-radar: no car named %s\n", rc < 0 ? radar_car : radar_target);
        else proj_set_radar_target(g, rc, rt);
    }
    for (int i = 0; watch && i < g->msn->fsm.nentity; i++)
        if (!strcmp(g->msn->fsm.entity[i].name, watch)) watch_ent = g->script_ent[i];
    if (watch && !strcmp(watch, "player")) watch_ent = g->player;
    int watch_every = (int)(fps * 2);   /* -watchfine: every frame */
    if (watch_fine) watch_every = 1;
    swr_target *t = prefix ? swr_new(640, 480) : NULL;   /* the original's 640 x 480 layout (hud.c) */
    hud *hd = prefix ? hud_new(g) : NULL;
    dash *dsh = views ? dash_new(g, opt_detail[8]) : NULL;
    dash_mirror_option(dsh, opt_detail[13]);   /* detail */
    if (views && !dsh) fprintf(stderr, "no cockpit for this mission's player\n");
    const char *vp = views;
    float seconds = (float)atof(argv[3]), next_shot = 0;
    unsigned seen = 0;
    int shots = 0;
    game_input in = { 0 };
    const char *dp = drive;
    /* -keys: the game folder's INPUT.MAP, the keyboard driven through it */
    input *inp = keys ? input_new() : NULL;
    int hand_last[2][4] = { { -9 }, { -9 } }, spec_last[4] = { -1, -1, -1, -1 }, cam_last = 0;
    int kb_held[KB_CHANNELS] = { 0 }, ammo0[16] = { 0 }, last_sel[7] = { -2, -2, -2, -2, -2, -2, -2 }, last_linked = -1, groups_shown = 0, last_target = -1, last_range = 1, last_flags = 1;
    if (inp && !input_load(inp, sim_reader, fs)) fprintf(stderr, "-keys: no INPUT.MAP in the game folder\n");
    /* -view without -keys: the game folder's INPUT.MAP read all the same, for the axes the views read (dash_input) */
    input *vin = inp ? inp : dsh ? input_new() : NULL;
    if (vin && vin != inp && !input_load(vin, sim_reader, fs)) { input_free(vin); vin = NULL; }
    for (int k = 0; inp && k < nbind; k++) {
        /* -bind: one more INPUT.MAP control, read after the game folder's (prev_target has no key in the retail map) */
        char text[160];
        int n = snprintf(text, sizeof text, "%s {\n + keyboard %s\n}\n", bind_fn[k], bind_key[k]);
        if (n <= 0 || n >= (int)sizeof text || !input_parse_map(inp, text, (size_t)n)) fprintf(stderr, "-bind: cannot read %s %s\n", bind_fn[k], bind_key[k]);
    }
    float dnext = 0;
    /* -cars: every car's place at the start, for the summary at the end (the port's own test output) */
    float (*start)[3] = calloc((size_t)g->nent + 1, sizeof *start);
    for (int i = 0; start && i < g->nent; i++) for (int k = 0; k < 3; k++) start[i][k] = g->ent[i].pos[k];
    for (int frame = 0; (float)frame / fps < seconds && !g->ended; frame++) {
        float now = (float)frame / fps;
        if (igm_script && now >= igm_t) {
            /* igmenu: MAIN_MENU (0x4809b0 -> 0x44b8f0); the game stands still while the menu is up (0x450fa0) */
            uint8_t pal[768];
            char folder[1024];
            igmenu *m = NULL;
            if (!tex_palette(fs, g->msn->palette, pal)) {
                pal[0] = pal[1] = pal[2] = 0;   /* as scene.c and hud.c */
                m = igmenu_new(fs, pal, mname, bm_folder(i76fs_dir(fs), folder, sizeof folder) >= 0 ? folder : NULL);
            }
            if (!m) printf("igmenu: the menu's art is not in the game folder\n");
            else {
                bm_plyr mp = plyr;   /* I76PLYR.DEF's bytes as the game has them (0x5e1490) */
                memcpy(mp.detail, opt_detail, 14);
                if (sh) shell_options(sh, NULL, &mp.flags);
                swr_target *mt = t ? t : swr_new(640, 480);
                hud *mh = hd ? hd : hud_new(g);
                igm_ctx c = { g, dsh, mh, mt, bright, m, screen };
                igmenu_open(m, &mp);
                printf("igmenu: open at %.2f s\n", g->time);
                igmenu_script(m, &mp, igm_script, igm_shot, &c);
                if (igmenu_is_open(m)) { printf("igmenu: still up after the events: closed (MAIN_MENU)\n"); igmenu_close(m); }
                igm_apply(&c);
                int outcome = igmenu_outcome(m);
                printf("igmenu: closed at %.2f s, outcome %d\n", g->time, outcome);
                if (mt != t) swr_free(mt);
                if (mh != hd) hud_free(mh);
                igmenu_free(m);
                if (outcome != 5) break;   /* 0x401290's loop runs while 0x4a80f4 is 5 */
            }
            igm_script = NULL;
        }
        while (dp && *dp && now >= dnext) {
            float tt = 0, th = 0, st = 0;
            int used = 0;
            if (sscanf(dp, " %f:%f:%f%n", &tt, &th, &st, &used) != 3) { dp = NULL; break; }
            if (now < tt) { dnext = tt; break; }
            in.up = th > 0.5f;
            in.down = th < -0.5f;
            in.right = st > 0.5f;
            in.left = st < -0.5f;
            in.ebrake = th < -1.5f;
            dp += used;
            dnext = 0;
        }
        if (nchase > 1 || (nchase && (chase_from[0] > 0 || chase_attack[0]))) {
            /* (a -goto entry drives through g->autopilot_path; follow and attack entries through g->autopilot) */
            /* the latest -chase entry whose time has come and whose car still lives */
            int pick = -1, path = -1;
            float latest = -1, near = 3.4e38f;
#define LIVE(c) (now >= chase_from[c] && chase_idx[c] >= 0 && (chase_attack[c] == 2 || !g->ent[chase_idx[c]].dead) && in_range(g, chase_idx[c], chase_attack[c], chase_range[c]))
            for (int c = 0; c < nchase; c++)
                if (LIVE(c) && chase_from[c] >= latest) latest = chase_from[c];
            for (int c = 0; c < nchase && g->player >= 0; c++)
                if (LIVE(c) && chase_from[c] == latest) {
                    const float *p = g->ent[g->player].pos, *q = chase_attack[c] == 2 ? g->msn->fsm.path[chase_idx[c]].pts : g->ent[chase_idx[c]].pos;
                    float d = (p[0] - q[0]) * (p[0] - q[0]) + (p[2] - q[2]) * (p[2] - q[2]);
                    if (d < near) {
                        near = d;
                        if (chase_attack[c] == 2) { path = chase_idx[c]; pick = -1; g->autopilot_speed = chase_speed[c]; }
                        else { pick = chase_idx[c]; path = -1; g->autopilot_attack = chase_attack[c]; }
                    }
                }
#undef LIVE
            g->autopilot_path = release >= 0 && now >= release && now < release_end ? -1 : path;
            if (pick != chase_ent) {
                if (pick < 0) in.up = in.down = in.left = in.right = 0;
                chase_ent = pick;
                if (!(release >= 0 && now >= release && now < release_end)) g->autopilot = pick;
            }
        }
        if (ram_from >= 0 && now >= ram_from) g->autopilot_gap = 0;
        if (chase_ent < 0) chase_ent = g->autopilot;
        if (release >= 0 && now >= release && now < release_end && g->autopilot >= 0) { g->autopilot = -1; in.up = in.down = in.left = in.right = 0; dp = NULL; }
        if (release >= 0 && now >= release_end && g->autopilot < 0 && chase_ent >= 0) { g->autopilot = chase_ent; in.up = in.down = in.left = in.right = 0; }
        in.reverse = 0;
        if (stage_at < nstage && g->player >= 0) {
            /* -stage: the next stage's condition (first word: "at t", "obj n", "dead a,b,...", "near x z r", then
             * optionally "@delay"); once it holds and the delay is over, its actions replace the drivers' orders */
            char cond[200];
            const char *semi = strchr(stage[stage_at], ';');
            size_t cl = semi ? (size_t)(semi - stage[stage_at]) : strlen(stage[stage_at]);
            if (cl >= sizeof cond) cl = sizeof cond - 1;
            memcpy(cond, stage[stage_at], cl);
            cond[cl] = 0;
            char *at = strchr(cond, '@');
            float delay = at ? (float)atof(at + 1) : 0;
            if (at) *at = 0;
            char kw[16] = "", arg[160] = "";
            sscanf(cond, " %15s %159[^\n]", kw, arg);
            int holds = 0;
            if (!strcmp(kw, "at")) holds = now >= (float)atof(arg);
            else if (!strcmp(kw, "obj")) { int o = atoi(arg); holds = o >= 1 && o <= g->nobjective && (g->objective_state[o - 1] & OBJ_SUCCEEDED); }
            else if (!strcmp(kw, "near")) {
                float x = 0, z = 0, r = 0;
                sscanf(arg, "%f %f %f", &x, &z, &r);
                const float *pp = g->ent[g->player].pos;
                holds = (pp[0] - x) * (pp[0] - x) + (pp[2] - z) * (pp[2] - z) < r * r;
            } else if (!strcmp(kw, "dead")) {
                holds = 1;
                for (char *nm = strtok(arg, ", "); nm; nm = strtok(NULL, ", "))
                    for (int i = 0; i < g->msn->fsm.nentity; i++)
                        if (!strcmp(g->msn->fsm.entity[i].name, nm) && g->script_ent[i] >= 0 && !g->ent[g->script_ent[i]].dead) holds = 0;
            }
            if (holds && stage_go < 0) stage_go = now + delay;
            if (stage_go >= 0 && now >= stage_go) {
                /* the actions: "via x:z[:v] ...", "aimat names d", "aim x z d", "aimfire mask", "pursue name v gap",
                 * "holdfire h", "attack names", "keys" (released to the keys from now), "auto" (back to the -chase / -attack entries) */
                nvia = via_at = 0;
                aim = 0; aimat = NULL; pursue = NULL; stage_attack = NULL;
                static char *acts[32];   /* kept: aimat points into it */
                acts[stage_at] = strdup(semi ? semi + 1 : "");
                for (char *a = acts[stage_at]; a && *a;) {
                    char *next = strchr(a, ';');
                    if (next) *next++ = 0;
                    while (*a == ' ') a++;
                    if (!strncmp(a, "via ", 4)) {
                        for (const char *tp = a + 4; *tp && nvia < 256;) {
                            float x, z, v = 20;
                            int used = 0;
                            if (sscanf(tp, " %f:%f%n", &x, &z, &used) != 2) break;
                            tp += used;
                            if (*tp == ':') { int u2 = 0; if (sscanf(tp, ":%f%n", &v, &u2) == 1) tp += u2; }
                            via_pt[nvia][0] = x; via_pt[nvia][1] = z; via_pt[nvia++][2] = v;
                        }
                    } else if (!strncmp(a, "aimat ", 6)) {
                        char *sp = strrchr(a, ' ');
                        aim_d = (float)atof(sp + 1);
                        *sp = 0;
                        aimat = a + 6;
                        aim = 1;
                    } else if (!strncmp(a, "aim ", 4)) { aim = 1; sscanf(a + 4, "%f %f %f", &aim_x, &aim_z, &aim_d); }
                    else if (!strncmp(a, "aimfire ", 8)) aimfire = (unsigned)atoi(a + 8);
                    else if (!strncmp(a, "holdfire ", 9)) hold_fire = (float)atof(a + 9);
                    else if (!strncmp(a, "aimcone ", 8)) aim_cone = (float)atof(a + 8);
                    else if (!strcmp(a, "aimtest")) aim_test = 1;
                    else if (!strncmp(a, "aimsafe ", 8)) { aim_safe = (float)atof(a + 8); aim_clear = 1; }
                    else if (!strncmp(a, "aimrange ", 9)) aim_range = (float)atof(a + 9);
                    else if (!strcmp(a, "aimground")) aim_ground = 1;
                    else if (!strncmp(a, "viadamp ", 8)) via_damp = (float)atof(a + 8);   /* rt3 */
                    else if (!strncmp(a, "turretnames ", 12)) turret_names = strcmp(a + 12, "-") ? a + 12 : NULL;   /* rt3 */
                    else if (!strcmp(a, "aimclear")) aim_clear = 1;
                    else if (!strncmp(a, "aimlead ", 8)) aim_lead = (float)atof(a + 8);
                    else if (!strncmp(a, "keepout ", 8) && nkeepout < 8) {
                        sscanf(a + 8, "%f %f %f", &keepout[nkeepout][0], &keepout[nkeepout][1], &keepout[nkeepout][2]);
                        nkeepout++;
                    }
                    else if (!strncmp(a, "pursue ", 7)) {
                        static char pn[32][40];
                        sscanf(a + 7, "%39s %f %f", pn[stage_at], &pursue_v, &pursue_gap);
                        pursue = pn[stage_at];
                        ntrail = trail_at = 0;
                    } else if (!strncmp(a, "attack ", 7)) { stage_attack = a + 7; release = now; release_end = now; }
                    else if (!strcmp(a, "keys")) { release = now; release_end = 1e30f; g->autopilot = -1; chase_ent = -1; }
                    else if (!strcmp(a, "auto")) release_end = now;
                    a = next;
                }
                printf("  [%6.2f] -stage %d: %s\n", (double)now, stage_at + 1, stage[stage_at]);
                stage_at++;
                stage_go = -1;
            }
        }
        if (stage_attack && g->player >= 0) {
            /* a stage's "attack names": the nearest live one of them is the attack driver's target */
            int pick = -1;
            float best = 3.4e38f;
            char buf[400];
            snprintf(buf, sizeof buf, "%s", stage_attack);
            for (char *nm = strtok(buf, ", "); nm; nm = strtok(NULL, ", "))
                for (int i = 0; i < g->msn->fsm.nentity; i++) {
                    int k = g->script_ent[i];
                    if (k < 0 || g->ent[k].dead || strcmp(g->msn->fsm.entity[i].name, nm)) continue;
                    float dx = g->ent[k].pos[0] - g->ent[g->player].pos[0], dz = g->ent[k].pos[2] - g->ent[g->player].pos[2];
                    if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; pick = k; }
                }
            if (pick != g->autopilot) { g->autopilot = pick; g->autopilot_attack = 1; chase_ent = pick; in.up = in.down = in.left = in.right = 0; }
        }
        if (then_via && ((then_obj >= 1 && then_obj <= g->nobjective && (g->objective_state[then_obj - 1] & OBJ_SUCCEEDED)) ||
                         (then_obj == 0 && aimat && g->player >= 0 && !aimat_pick(g, aimat, aim_first, &aim_x, &aim_z)))) {
            /* -thenvia: the new points replace the old once the objective is done and the delay is over */
            if (then_at < 0) then_at = now + then_delay;
            if (now >= then_at) {
                nvia = via_at = 0;
                for (const char *tp = then_via; *tp && nvia < 256;) {
                    float x, z, v = 20;
                    int used = 0;
                    if (sscanf(tp, " %f:%f%n", &x, &z, &used) != 2) break;
                    tp += used;
                    if (*tp == ':') { int u2 = 0; if (sscanf(tp, ":%f%n", &v, &u2) == 1) tp += u2; }
                    via_pt[nvia][0] = x; via_pt[nvia][1] = z; via_pt[nvia++][2] = v;
                }
                then_via = NULL;
                printf("  [%6.2f] -thenvia: %d points\n", (double)now, nvia);
            }
        }
        if (via_at < nvia && now >= via_from && release >= 0 && now >= release && now < release_end && g->player >= 0) {
            /* the scripted driver: steer for the next point, slower the more the heading is off */
            const game_entity *e = &g->ent[g->player];
            float dx = via_pt[via_at][0] - e->pos[0], dz = via_pt[via_at][1] - e->pos[2], err = atan2f(dx, dz) - e->yaw;
            while (err > 3.14159265f) err -= 6.2831853f;
            while (err < -3.14159265f) err += 6.2831853f;
            float want = via_pt[via_at][2] * (fabsf(err) > 0.5f ? 0.4f : 1.0f), steer_err = err;
            if (via_damp > 0) {
                /* -viadamp: less the turn the car is already making (its yaw rate since the last frame) */
                float rate = e->yaw - via_yaw;
                while (rate > 3.14159265f) rate -= 6.2831853f;
                while (rate < -3.14159265f) rate += 6.2831853f;
                steer_err = err - via_damp * rate * fps;
            }
            via_yaw = e->yaw;
            in.right = steer_err > 0.03f;
            in.left = steer_err < -0.03f;
            in.up = e->car.speed < want;
            in.down = e->car.speed > want + 3.0f;
            if (dx * dx + dz * dz < 144.0f) via_at++;
            else if (via_pass > 0 && via_at > 0 && dx * dx + dz * dz < via_pass * via_pass) {
                /* -viapass: beyond the point along the leg from the one before (missed by more than 12 units) */
                float lx = via_pt[via_at][0] - via_pt[via_at - 1][0], lz = via_pt[via_at][1] - via_pt[via_at - 1][1];
                if (-dx * lx - dz * lz > 0) via_at++;
            }
            in.reverse = e->car.mode == DYN_MODE_REVERSE;   /* handed over backing out: the reverse_direction key once */
        } else if (pursue && now >= via_from && release >= 0 && now >= release && now < release_end && g->player >= 0) {
            /* -pursue: steer for a point a little ahead of the script entity (its speed x 0.5 s along its heading),
             * at up to the speed, matching its speed within the gap; the -aimfire weapons while pointed at it */
            const game_entity *e = &g->ent[g->player];
            int k = -1;
            {
                /* a list "a,b,...": the nearest live one (its track starts again when it changes) */
                static int last_k = -1;
                float best = 3.4e38f;
                char buf[400];
                snprintf(buf, sizeof buf, "%s", pursue);
                for (char *nm = strtok(buf, ","); nm; nm = strtok(NULL, ","))
                    for (int i = 0; i < g->msn->fsm.nentity; i++) {
                        int q = g->script_ent[i];
                        if (q < 0 || g->ent[q].dead || strcmp(g->msn->fsm.entity[i].name, nm)) continue;
                        float dx = g->ent[q].pos[0] - e->pos[0], dz = g->ent[q].pos[2] - e->pos[2];
                        if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; k = q; }
                    }
                if (k != last_k) { ntrail = trail_at = 0; last_k = k; }
            }
            if (k >= 0 && !g->ent[k].dead) {
                const game_entity *t = &g->ent[k];
                float ts = t->has_car ? t->car.speed : 0;
                float tx = t->pos[0] + sinf(t->yaw) * ts * 0.5f, tz = t->pos[2] + cosf(t->yaw) * ts * 0.5f;
                if (now >= trail_next) {
                    /* its track: kept every quarter second (the oldest half dropped when full) */
                    if (ntrail == 512) { memmove(trail, trail + 256, 256 * sizeof trail[0]); ntrail = 256; trail_at = trail_at > 256 ? trail_at - 256 : 0; }
                    trail[ntrail][0] = t->pos[0]; trail[ntrail++][1] = t->pos[2];
                    trail_next = now + 0.25f;
                }
                /* points of the track passed within 12, farther from the car than the next or than the target, or within 30
                 * and off to the side or behind (inside the turning circle), are done */
                while (trail_at < ntrail - 1) {
                    float ax = trail[trail_at][0] - e->pos[0], az = trail[trail_at][1] - e->pos[2];
                    float bx = trail[trail_at + 1][0] - e->pos[0], bz = trail[trail_at + 1][1] - e->pos[2];
                    float cx = t->pos[0] - e->pos[0], cz = t->pos[2] - e->pos[2];
                    float off = atan2f(ax, az) - e->yaw;
                    while (off > 3.14159265f) off -= 6.2831853f;
                    while (off < -3.14159265f) off += 6.2831853f;
                    if (ax * ax + az * az < 144.0f || bx * bx + bz * bz < ax * ax + az * az || cx * cx + cz * cz < ax * ax + az * az
                        || (fabsf(off) > 1.2f && ax * ax + az * az < 900.0f)) trail_at++;
                    else break;
                }
                float ox = t->pos[0] - e->pos[0], oz = t->pos[2] - e->pos[2];
                if (ox * ox + oz * oz > pursue_gap * pursue_gap * 4.0f && trail_at < ntrail) { tx = trail[trail_at][0]; tz = trail[trail_at][1]; }
                float dx = tx - e->pos[0], dz = tz - e->pos[2], err = atan2f(dx, dz) - e->yaw;
                float rx = t->pos[0] - e->pos[0], rz = t->pos[2] - e->pos[2], d = sqrtf(rx * rx + rz * rz);
                float aerr = atan2f(rx, rz) - e->yaw;
                while (err > 3.14159265f) err -= 6.2831853f;
                while (err < -3.14159265f) err += 6.2831853f;
                while (aerr > 3.14159265f) aerr -= 6.2831853f;
                while (aerr < -3.14159265f) aerr += 6.2831853f;
                float want = fminf(pursue_v, (ts > 0.5f ? ts + 1.0f : 0.0f) + fmaxf(0.0f, d - pursue_gap) * 0.25f);
                if (fabsf(err) > 0.5f) want *= 0.5f;
                if (ox * ox + oz * oz > pursue_gap * pursue_gap * 4.0f && trail_at < ntrail) {
                    /* a corner on the track ahead (its turn between here -> the point and the point -> 25 on): slow
                     * for it from two seconds out */
                    int j = trail_at;
                    while (j < ntrail - 1 && (trail[j][0] - tx) * (trail[j][0] - tx) + (trail[j][1] - tz) * (trail[j][1] - tz) < 625.0f) j++;
                    float ax = tx - e->pos[0], az = tz - e->pos[2], bx = trail[j][0] - tx, bz = trail[j][1] - tz;
                    float la = sqrtf(ax * ax + az * az), lb = sqrtf(bx * bx + bz * bz);
                    if (la > 1.0f && lb > 1.0f && la < e->car.speed * 2.0f + 10.0f) {
                        float turn = acosf(fmaxf(-1.0f, fminf(1.0f, (ax * bx + az * bz) / (la * lb))));
                        if (turn > 0.4f) want = fminf(want, fmaxf(12.0f, 45.0f * (1.0f - turn / 1.6f)));
                    }
                }
                int rear = 0;
                if (pursue_gap < 0 && d < 60.0f) {
                    /* t0913: a negative gap leads instead - the car keeps -gap ahead of the target along its heading
                     * (overtaking 5 to the side it is already on), for a weapon that fires backwards (the Piranha's
                     * gas launcher); the -aimfire weapons while the target is behind within the cone */
                    float fx = sinf(t->yaw), fz = cosf(t->yaw), lead = -pursue_gap;
                    float along = -(rx * fx + rz * fz), lat = -(rx * fz - rz * fx);
                    float side = along < lead - 2.0f ? (lat >= 0 ? 5.0f : -5.0f) : 0.0f, ahead = lead + ts * 0.6f + 8.0f;
                    float cx = t->pos[0] + fx * ahead + fz * side - e->pos[0], cz = t->pos[2] + fz * ahead - fx * side - e->pos[2];
                    err = atan2f(cx, cz) - e->yaw;
                    while (err > 3.14159265f) err -= 6.2831853f;
                    while (err < -3.14159265f) err += 6.2831853f;
                    want = ts + (lead - along) * 0.6f;
                    if (along < lead - 2.0f && want < ts + 6.0f) want = ts + 6.0f;
                    want = fmaxf(0.0f, fminf(pursue_v, want));
                    rear = 1;
                }
                in.right = err > 0.03f;
                in.left = err < -0.03f;
                in.up = e->car.speed < want;
                in.down = e->car.speed > want + 3.0f;
                in.reverse = e->car.mode == DYN_MODE_REVERSE;
                if (rear) { aerr += aerr > 0 ? -3.14159265f : 3.14159265f; }
                aimed = fabsf(aerr) < aim_cone && d < aim_range && !(hold_fire > 0 && combat_health(g, k) < hold_fire);
            } else in.up = in.right = in.left = 0, in.down = 1;
        } else if (aim && release >= 0 && now >= release && now < release_end && g->player >= 0) {
            if (aimat) {
                /* the nearest live one of the -aimat names */
                float best = 3.4e38f;
                if (strchr(aimat, '#')) best = aimat_pick(g, aimat, aim_first, &aim_x, &aim_z) ? 0 : 3.4e38f;   /* "#x:z" marks */
                else {
                    /* (groups separated by ';': the first group with one alive) */
                    for (const char *n = aimat; *n && best == 3.4e38f;) {
                        for (; *n && *n != ';';) {
                            size_t len = strcspn(n, ",;");
                            for (int i = 0; i < g->msn->fsm.nentity; i++) {
                                int k = g->script_ent[i];
                                if (k < 0 || g->ent[k].dead || strlen(g->msn->fsm.entity[i].name) != len || strncmp(g->msn->fsm.entity[i].name, n, len)) continue;
                                float dx = g->ent[k].pos[0] - g->ent[g->player].pos[0], dz = g->ent[k].pos[2] - g->ent[g->player].pos[2];
                                if (dx * dx + dz * dz < best && !(aim_first && best < 3.4e38f)) {
                                    best = dx * dx + dz * dz; aim_x = g->ent[k].pos[0]; aim_z = g->ent[k].pos[2];
                                    if (aim_lead > 0 && g->ent[k].has_car) {
                                        /* -aimlead v: where it will be when a shot at v units a second gets there */
                                        float tt = sqrtf(best) / aim_lead;
                                        aim_x += g->ent[k].car.vel[0] * tt;
                                        aim_z += g->ent[k].car.vel[2] * tt;
                                    }
                                }
                            }
                            n += len;
                            if (*n == ',') n++;
                        }
                        if (*n == ';') n++;
                    }
                }
                if (best == 3.4e38f) { aim_x = g->ent[g->player].pos[0]; aim_z = g->ent[g->player].pos[2]; no_mark = 1; }   /* none left: stop (and hold fire: t0913) */
            }
            /* the scripted gunner: turn toward the point at a crawl, then stand on the brake */
            const game_entity *e = &g->ent[g->player];
            float dx = aim_x - e->pos[0], dz = aim_z - e->pos[2], want = atan2f(dx, dz), err = want - e->yaw;
            while (err > 3.14159265f) err -= 6.2831853f;
            while (err < -3.14159265f) err += 6.2831853f;
            int far = dx * dx + dz * dz > aim_d * aim_d, turning = fabsf(err) > 0.01f, blocked = 0, past = 0;
            if (aim_clear) {
                /* combat_blocked: a structure part on the line from the car to the mark (1 unit up at both ends) */
                const float p0[3] = { e->pos[0], e->pos[1] + 1.0f, e->pos[2] };
                const float p1[3] = { aim_x, msn_height(g->msn, aim_x, aim_z) + 1.0f, aim_z };
                blocked = combat_shot_blocked(g, p0, p1, -1);
                if (aim_safe > 0 && !blocked && dx * dx + dz * dz > 1.0f) {
                    /* -aimsafe: nor beyond the mark, where the shots that miss it go */
                    float l = sqrtf(dx * dx + dz * dz), bx = aim_x + dx / l * aim_safe, bz = aim_z + dz / l * aim_safe;
                    const float p2[3] = { bx, msn_height(g->msn, bx, bz) + 1.0f, bz };
                    if (combat_shot_blocked(g, p1, p2, -1)) { blocked = 1; past = 1; }
                }
                if (blocked && !past) far = 1;
            }
            if (aim_ground && !blocked) {
                /* the ground above the line from the car to the mark (1 unit up at both ends), every 2 units */
                float y0 = e->pos[1] + 1.0f, y1 = msn_height(g->msn, aim_x, aim_z) + 1.0f, len = sqrtf(dx * dx + dz * dz);
                for (float t = 2.0f; t < len - 2.0f && !blocked; t += 2.0f) {
                    float f = t / len;
                    if (msn_height(g->msn, e->pos[0] + dx * f, e->pos[2] + dz * f) > y0 + (y1 - y0) * f) blocked = 1;
                }
                if (blocked) far = 1;
            }
            in.right = turning && err > 0;
            in.left = turning && err < 0;
            in.up = (far || turning) && e->car.speed < (far ? aim_speed : aim_turn);
            in.down = (!far && !turning) || e->car.speed > (far ? aim_speed + 2.0f : aim_turn + 1.0f);
            in.reverse = e->car.mode == DYN_MODE_REVERSE;
            aimed = fabsf(err) < aim_cone && dx * dx + dz * dz < aim_range * aim_range && !blocked && !no_mark;
            mark_live = !no_mark;
            aim_ran = 1;
            no_mark = 0;
            close_on = aimed && dx * dx + dz * dz < close_d * close_d;
        }
        for (int q = 0; q < nkeepout && g->player >= 0 && release >= 0 && now >= release && now < release_end; q++) {
            /* -keepout: heading into the circle within 15 of its edge: off the accelerator and on the brake */
            const game_entity *e = &g->ent[g->player];
            float dx = keepout[q][0] - e->pos[0], dz = keepout[q][1] - e->pos[2], d = sqrtf(dx * dx + dz * dz);
            float along = e->car.vel[0] * dx + e->car.vel[2] * dz;
            if (d < keepout[q][2] + 15.0f + e->car.speed && along > 0) { in.up = 0; in.down = 1; }
        }
        in.fire = (aimed ? aimfire : 0) | (close_on ? aimclose : 0);
        if (aim_test && in.fire && g->player >= 0) {
            /* -aimtest: the car nearest the mark (within 15 of it, or the -pursue target) is the one to meet; each
             * weapon fires only while its shot - a straight line from the muzzle at the type's speed, the two cars'
             * motion taken out - would go through that car's box within the shot's flight (combat_sweep) */
            const game_entity *e = &g->ent[g->player];
            int tk = -1;
            float best = 225.0f;
            for (int i = 0; i < g->nent; i++) {
                const game_entity *o = &g->ent[i];
                if (i == g->player || !o->has_car || o->dead) continue;
                float dx = o->pos[0] - aim_x, dz = o->pos[2] - aim_z;
                if (pursue) { dx = o->pos[0] - e->pos[0]; dz = o->pos[2] - e->pos[2]; }
                if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; tk = i; }
            }
            if (pursue) tk = -1;   /* (the pursuer's own aim stands) */
            if (tk >= 0) {
                combat_gun gun[16];
                int ng = combat_guns(g, g->player, gun, 16);
                const game_entity *t = &g->ent[tk];
                for (int k = 0; k < ng && k < 16; k++) {
                    if (!(in.fire & (1u << k))) continue;
                    float sp = gun[k].speed > 1.0f ? gun[k].speed : 200.0f, v[3], when, lp[3];
                    int part;
                    for (int j = 0; j < 3; j++) v[j] = gun[k].fwd[j] * sp - t->car.vel[j];   /* (the shot does not take the car's velocity: 0x458f40) */
                    float dx = t->pos[0] - gun[k].pos[0], dz = t->pos[2] - gun[k].pos[2];
                    float fly = fminf(sqrtf(dx * dx + dz * dz) / sp + 0.5f, gun[k].life);
                    if (!combat_sweep(g, tk, gun[k].pos, v, fly, &when, lp, &part)) in.fire &= ~(1u << k);
                }
            }
        }
        if (aim_any && aim_ran && mark_live && aimat && g->player >= 0) {
            /* rt3 -aimany: each -aimfire weapon also fires while its shot (as -aimtest: a straight line from the muzzle,
             * the mark's motion taken out) would meet any live car of the -aimat names within -aimrange, with no
             * structure on the line to it (combat_shot_blocked) - a player holding the trigger whenever a mark is in
             * the sights, wherever the gunner is steering */
            const game_entity *e = &g->ent[g->player];
            combat_gun gun[16];
            int ng = combat_guns(g, g->player, gun, 16);
            for (int i = 0; i < g->msn->fsm.nentity; i++) {
                int tk = g->script_ent[i];
                if (tk < 0 || tk == g->player || g->ent[tk].dead || !g->ent[tk].has_car) continue;
                const char *nm = g->msn->fsm.entity[i].name;
                size_t nl = strlen(nm);
                int listed = 0;
                for (const char *n = aimat; *n && !listed;) {
                    size_t len = strcspn(n, ",;");
                    listed = len == nl && !strncmp(n, nm, len);
                    n += len;
                    if (*n) n++;
                }
                if (!listed) continue;
                const game_entity *t = &g->ent[tk];
                float hx = t->pos[0] - e->pos[0], hz = t->pos[2] - e->pos[2];
                if (hx * hx + hz * hz > aim_range * aim_range) continue;
                for (int k = 0; k < ng && k < 16; k++) {
                    if (!(aimfire & (1u << k)) || (in.fire & (1u << k))) continue;
                    float sp = gun[k].speed > 1.0f ? gun[k].speed : 200.0f, v[3], when, lp[3];
                    int part;
                    for (int j = 0; j < 3; j++) v[j] = gun[k].fwd[j] * sp - t->car.vel[j];
                    float dx = t->pos[0] - gun[k].pos[0], dz = t->pos[2] - gun[k].pos[2];
                    float fly = fminf(sqrtf(dx * dx + dz * dz) / sp + 0.5f, gun[k].life);
                    if (!combat_sweep(g, tk, gun[k].pos, v, fly, &when, lp, &part)) continue;
                    if (aim_clear && combat_shot_blocked(g, gun[k].pos, t->pos, -1)) continue;
                    in.fire |= 1u << k;
                }
            }
        }
        aim_ran = 0;
        if (turret_at && g->player >= 0) {
            /* aiclear2 -turretat: the car nearest the gunner's mark (within 15) becomes the player's radar target (its
             * turrets turn to it: turret.c), and each weapon in the mask fires while its shot would meet that car's
             * box within range (combat_sweep, as -aimtest) - wherever the car's nose points */
            const game_entity *e = &g->ent[g->player];
            int tk = -1;
            float best = 225.0f;
            if (turret_names) { tk = turret_pick(g, turret_names); mark_live = 0; }
            for (int i = 0; mark_live && i < g->nent; i++) {
                const game_entity *o = &g->ent[i];
                if (i == g->player || !o->has_car || o->dead) continue;
                float dx = o->pos[0] - aim_x, dz = o->pos[2] - aim_z;
                if (dx * dx + dz * dz < best) { best = dx * dx + dz * dz; tk = i; }
            }
            if (tk != turret_mark) { proj_set_radar_target(g, g->player, tk); turret_mark = tk; }
            if (tk >= 0) {
                combat_gun gun[16];
                int ng = combat_guns(g, g->player, gun, 16);
                const game_entity *t = &g->ent[tk];
                float hx = t->pos[0] - e->pos[0], hz = t->pos[2] - e->pos[2];
                for (int k = 0; k < ng && k < 16 && hx * hx + hz * hz < aim_range * aim_range; k++) {
                    if (!(turret_at & (1u << k))) continue;
                    float sp = gun[k].speed > 1.0f ? gun[k].speed : 200.0f, v[3], when, lp[3];
                    int part;
                    for (int j = 0; j < 3; j++) v[j] = gun[k].fwd[j] * sp - t->car.vel[j];
                    float dx = t->pos[0] - gun[k].pos[0], dz = t->pos[2] - gun[k].pos[2];
                    float fly = fminf(sqrtf(dx * dx + dz * dz) / sp + 0.5f, gun[k].life);
                    if (combat_sweep(g, tk, gun[k].pos, v, fly, &when, lp, &part)) in.fire |= 1u << k;
                }
            }
            mark_live = 0;
        }
        aimed = close_on = 0;
        for (const char *fp = fire; fp && *fp;) {
            float t0 = 0, t1 = 0;
            unsigned mask = 0;
            int used = 0;
            if (sscanf(fp, " %f-%f:%u%n", &t0, &t1, &mask, &used) != 3) break;
            if (now >= t0 && now < t1) in.fire |= mask;
            fp += used;
        }
        if (inp) {
            /* the keys of the functions held now (the first keyboard binding of each) */
            int want[KB_CHANNELS] = { 0 }, axis_set[2] = { 0, 0 }, axis[2] = { 0, 0 };
            for (const char *kp = keys; *kp;) {
                float t0 = 0, t1 = 0;
                char names[200];
                int used = 0;
                if (sscanf(kp, " %f-%f:%199s%n", &t0, &t1, names, &used) != 3) break;
                kp += used;
                if (!(now >= t0 && now < t1)) continue;
                for (char *nm = strtok(names, "+"); nm; nm = strtok(NULL, "+")) {
                    char *eq = strchr(nm, '=');
                    if (eq) {
                        *eq = 0;
                        int a = !strcmp(nm, "throttle") ? 0 : !strcmp(nm, "steer") ? 1 : -1;
                        if (a >= 0) { axis_set[a] = 1; axis[a] = atoi(eq + 1); }
                        continue;
                    }
                    int ch[8], n = input_binding(inp, input_fn_find(nm), INPUT_KEYBOARD, ch, 8);
                    if (!n && frame == 0) fprintf(stderr, "-keys: %s has no keyboard binding in INPUT.MAP\n", nm);
                    for (int k = 0; k < n; k++) want[ch[k]] = 1;
                }
            }
            for (int c = 0; c < KB_CHANNELS; c++)
                if (want[c] != kb_held[c]) { input_key(inp, INPUT_KEYBOARD, c, want[c]); kb_held[c] = want[c]; }
            input_frame(inp, 1.0f / fps);   /* 0x480290, once a frame */
            dash_input(dsh, inp);
            game_input k;
            memset(&k, 0, sizeof k);
            input_game(inp, &k);
            if (axis_set[0]) k.throttle_axis = axis[0];
            if (axis_set[1]) k.steer_axis = axis[1];
            in.throttle_axis = k.throttle_axis;
            in.steer_axis = k.steer_axis;
            in.up |= k.up; in.down |= k.down; in.right |= k.right; in.left |= k.left; in.ebrake |= k.ebrake;
            in.shift_up = k.shift_up; in.shift_down = k.shift_down; in.reverse = k.reverse;
            in.weapon_fire = k.weapon_fire; in.weapon_cycle = k.weapon_cycle; in.weapon_link = k.weapon_link;
            in.horn = k.horn; in.start_engine = k.start_engine;
            memcpy(in.hardpoint_fire, k.hardpoint_fire, sizeof in.hardpoint_fire);
        }
        if (vin && vin != inp) {
            input_frame(vin, 1.0f / fps);
            dash_input(dsh, vin);
        }
        if (kill_at >= 0 && now >= kill_at && g->player >= 0) { wreck_destroy_vehicle(g, g->player); kill_at = -1; }
        {   /* -hurt: each entry once, when its time comes */
            const char *p = hurt;
            for (int k = 0; p && *p && g->player >= 0 && k < 32; k++) {
                float t = -1;
                int slot = -1, amount = 0, used = 0;
                if (sscanf(p, " %f:%d:%d%n", &t, &slot, &amount, &used) < 3 || used <= 0) break;
                if (!(hurt_done & (1u << k)) && now >= t) { wreck_component_hit(g, g->player, slot, amount); hurt_done |= 1u << k; }
                p += used;
            }
        }
        int touched = g->collisions;
        float before = g->player >= 0 ? g->ent[g->player].car.speed : 0;
        while (dsh && vp && *vp) {
            /* the next "[t:]spec" whose time has come */
            char tok[40] = "";
            int used = 0;
            if (sscanf(vp, " %39s%n", tok, &used) != 1) { vp = NULL; break; }
            float at = 0;
            char *colon = strchr(tok, ':'), *spec = tok;
            if (colon && colon != tok && strchr("0123456789.", tok[0])) { *colon = 0; at = (float)atof(tok); spec = colon + 1; }
            if (now < at) break;
            vp += used;
            dash_state ds;
            dash_get_state(dsh, &ds);
            int rc;
            if (!strcmp(spec, "cockpit") || !strcmp(spec, "2d")) {
                int want3d = spec[0] == 'c';
                rc = ds.cockpit ? 0 : dash_key_view(dsh, g, DASH_PRESET_1);
                dash_get_state(dsh, &ds);
                if (!rc && ds.dash3d != want3d) rc = dash_key_view(dsh, g, DASH_PRESET_1);   /* 0x404380: F1 again */
            } else {
                int code = !strcmp(spec, "chase") ? DASH_PRESET_2 : !strcmp(spec, "binoculars") ? DASH_BINOCULARS : dash_code(spec);
                if (code < 0) code = (int)strtol(spec, NULL, 0);
                rc = dash_key_view(dsh, g, code);
            }
            dash_get_state(dsh, &ds);
            printf("  [%6.2f] view %s: %s (code 0x%x, kind %d, cockpit %d, 3D dashboard %d, stack %d, mirror %d)\n", now, spec,
                   rc > 0 ? "refused" : rc ? "not set" : "set", ds.view, ds.kind, ds.cockpit, ds.dash3d, ds.stack, ds.mirror_on);
        }
        if (inp) radar_keys(g, radar_input(inp), 1.0f / fps);   /* 0x481d00: the radar's range and target keys */
        if (inp) special_keys(g, special_input(inp));          /* 0x481d00 -> 0x4821e0: special1 - 3 (special.h) */
        if (place_t >= 0 && g->time >= place_t && g->player >= 0) {
            /* -place: the player's car put down at (x, z), at rest, facing +z */
            game_entity *pe = &g->ent[g->player];
            dyn_world pw;
            game_dyn_world(g, &pw);
            pe->pos[0] = place_x; pe->pos[2] = place_z; pe->pos[1] = msn_height(g->msn, place_x, place_z);
            for (int k = 0; k < 3; k++) {
                pe->car.pos[k] = pe->pos[k]; pe->car.vel[k] = pe->car.angvel[k] = 0;
                pe->car.right[k] = k == 0; pe->car.up[k] = k == 1; pe->car.fwd[k] = k == 2;
            }
            dyn_place(&pe->car, &pw);
            printf("  [%6.2f] -place: the player's car put at %.1f %.1f\n", g->time, place_x, place_z);
            place_t = -1;
        }
        if (hurt_t >= 0 && g->time >= hurt_t) {
            /* -hurt: through the class's damage function (combat.c's 0x45db40 path), at the object's middle */
            for (int q = 0; q < g->msn->fsm.nentity; q++) {
                int k = g->script_ent[q];
                if (k < 0 || strcmp(g->msn->fsm.entity[q].name, hurt_name)) continue;
                dmg_info hd_ = { 0 };
                const float mid[3] = { 0, 1, 0 };
                hd_.attacker = -1;
                hd_.types = 1;
                hd_.amount[0] = hurt_amount;
                combat_hurt(g, k, -1, &hd_, mid);
                printf("  [%6.2f] -hurt: %d to %s\n", g->time, hurt_amount, hurt_name);
            }
            hurt_t = -1;
        }
        in.any_key = anykey_t >= 0 && now >= anykey_t;
        if (in.any_key) anykey_t = -1;
        game_tick(g, &in, 1.0f / fps);
        hud_tick(hd, g);
        if (inp && g->player >= 0 && g->radar && (g->radar->target != last_target || g->radar->range != last_range || (int)g->radar->flags != last_flags)) {
            /* the radar's target (radar.h) and range, on every change */
            const radar_state *rs = g->radar;
            int t = rs->target;
            printf("  [%6.2f] radar target: ", g->time);
            if (t >= 0) {
                const char *sn = g->ent[t].def->name;
                for (int i = 0; i < g->msn->fsm.nentity; i++)
                    if (g->script_ent[i] == t) sn = g->msn->fsm.entity[i].name;
                float dx = g->ent[t].pos[0] - g->ent[g->player].pos[0], dz = g->ent[t].pos[2] - g->ent[g->player].pos[2];
                printf("%s (object %d, %s, team %d, %.0f away)", sn, t, g->ent[t].def->name, g->ent[t].def->team & 7, sqrtf(dx * dx + dz * dz));
            } else printf("none");
            printf("; range %.0f; flags %x; %d contacts:", rs->range ? 600.0 : 100.0, rs->flags, rs->ncon);
            for (int k = 0; k < rs->ncon && k < 8; k++) printf(" %d(%.0f%s)", rs->con[k].ent, rs->con[k].dist, rs->con[k].ent == t ? "*" : "");
            printf("\n");
            last_target = t;
            last_range = rs->range;
            last_flags = (int)rs->flags;
        }
        if (inp && g->player >= 0 && g->radar && g->radar->target >= 0 && frame % (int)fps == (int)fps - 1) {
            /* each second while the radar holds a target: the player's turret guns against it - where the
             * gun points in the world (heading, pitch) and the bearing / elevation of the target's centre from it */
            combat_gun gn[16];
            int ngun = combat_guns(g, g->player, gn, 16), t = g->radar->target;
            for (int k = 0; k < ngun; k++) {
                if (!gn[k].turret) continue;
                float hd = atan2f(gn[k].fwd[0], gn[k].fwd[2]) * 57.29578f, pt = asinf(gn[k].fwd[1] < -1 ? -1 : gn[k].fwd[1] > 1 ? 1 : gn[k].fwd[1]) * 57.29578f;
                float car = g->ent[g->player].yaw * 57.29578f;
                printf("  [%6.2f] turret [%d]: heading %6.1f pitch %5.1f (car %6.1f)", g->time, k, hd, pt, car);
                if (t >= 0) {
                    const game_entity *te = &g->ent[t];
                    float c[3];
                    for (int i = 0; i < 3; i++)
                        c[i] = te->pos[i] + te->right[i] * te->bound_centre[0] + te->up[i] * te->bound_centre[1] + te->fwd[i] * te->bound_centre[2];
                    float dx = c[0] - gn[k].pos[0], dy = c[1] - gn[k].pos[1], dz = c[2] - gn[k].pos[2];
                    float b = atan2f(dx, dz) * 57.29578f, el = atan2f(dy, sqrtf(dx * dx + dz * dz)) * 57.29578f, err = hd - b;
                    while (err > 180) err -= 360;
                    while (err < -180) err += 360;
                    printf("; target %d at bearing %6.1f elevation %5.1f, %.0f away: off by %.1f", t, b, el, sqrtf(dx * dx + dz * dz), err);
                }
                printf("\n");
            }
        }
        dash_tick(dsh, g, 1.0f / fps);
        {   /* far.h: the camera record after the frame (0x4a8478 runs last in 0x401290), for the next frame's tests */
            swr_camera fc = { .focal = 1.2f, .znear = 0.2f };
            float fov = 1.5707964f, zoom = 1.0f;     /* 0x43c8a0's pi / 2 and zoom 1 without the views */
            frames_camera(g, dsh, lookat, look_d, &fc);
            if (dsh) {
                dash_state fs_;
                dash_get_state(dsh, &fs_);
                fov = fs_.fov;
                zoom = fs_.zoom;
            }
            far_camera(g, fc.pos, fov, zoom);
        }
        if (inp && g->player >= 0) {
            /* handgun.h / special.h / radarcam.h: the arms' records, the specials and the radar camera as they change */
            for (int k = 0; g->hands && k < 2; k++) {
                const hand *hh = &g->hands->h[k];
                int now4[4] = { hh->state, hh->row, hh->cur, hh->target };
                if (hh->on && memcmp(now4, hand_last[k], sizeof now4)) {
                    char names[16][17];
                    int ammo[16], n = combat_weapons(g, g->player, names, ammo, 16), used = 0;
                    for (int w = 0; w < n; w++)
                        if (!strcmp(names[w], ".45 Handgun") && groups_shown && g->wgroup.group_of[w] == (k == 0 ? 6 : 5)) used = ammo0[w] - ammo[w];
                    printf("  [%6.2f] hand %d: state %d row %d frame %d target %d (shown %d; out %d, away %d); its gun's rounds used %d\n", g->time,
                           k + 1, hh->state, hh->row, hh->cur, hh->target, hh->shown, hands_out(g->hands, k + 1), hands_away(g->hands, k + 1), used);
                    memcpy(hand_last[k], now4, sizeof now4);
                }
            }
            const special_set *ss = special_get(g);
            int sp[4] = { (int)(g->ent[g->player].car.flags & 0x800u) != 0, (int)(g->ent[g->player].car.flags & 0x40000u) != 0,
                          g->ent[g->player].car.brake_boost, ss ? ss->pressed[0] + ss->pressed[1] + ss->pressed[2] : 0 };
            if (memcmp(sp, spec_last, sizeof sp)) {
                printf("  [%6.2f] specials:", g->time);
                for (int k = 0; ss && k < ss->n; k++)
                    printf(" [%d] class %d uses %d hp %d running %d", k, ss->cls[k], ss->uses[k], ss->hp[k], ss->running[k]);
                printf("; nitro (0x800) %d, jammer (0x40000) %d, brake boost (+0xf4) %d; %.1f mph; radar flags %x, %d contacts\n", sp[0], sp[1], sp[2],
                       g->ent[g->player].car.speed * 2.23694f, g->radar ? g->radar->flags : 0, g->radar ? g->radar->ncon : 0);
                memcpy(spec_last, sp, sizeof sp);
            }
            if (radarcam_active(g) != cam_last) {
                cam_last = radarcam_active(g);
                printf("  [%6.2f] radar camera %s (0x4208f0: target %d, flags %x, gun matrix %d)\n", g->time, cam_last ? "on" : "off",
                       g->radar ? g->radar->target : -1, g->radar ? g->radar->flags : 0, g->radar ? g->radar->gun_set : 0);
            }
        }
        if (inp && g->player >= 0 && g->wgroup.built) {
            const wgroup_set *ws = &g->wgroup;
            char names[16][17];
            int ammo[16], n = combat_weapons(g, g->player, names, ammo, 16);
            if (!groups_shown) {
                groups_shown = 1;
                printf("  weapon groups (0x454c20's order; hardpointN_fire = group N-1):");
                for (int gi = 0; gi < WG_GROUPS; gi++)
                    if (ws->g[gi].weapon >= 0)
                        printf(" %d: [%d] %s (mount %d, a %d, b %d, family %d, facing %d)", gi, ws->g[gi].weapon, names[ws->g[gi].weapon],
                               ws->g[gi].mount, ws->g[gi].a, ws->g[gi].b, ws->family[ws->g[gi].weapon], ws->facing[ws->g[gi].weapon]);
                printf("\n");
                for (int k = 0; k < n; k++) ammo0[k] = ammo[k];
            }
            if (memcmp(last_sel, ws->sel, sizeof last_sel) || last_linked != ws->linked) {
                printf("  [%6.2f] weapon selection:", g->time);
                for (int k = 0; k < 7 && ws->sel[k] >= 0; k++) printf(" group %d [%d] %s", ws->sel[k], ws->g[ws->sel[k]].weapon, names[ws->g[ws->sel[k]].weapon]);
                printf("%s; rounds used so far:", ws->linked ? " (linked)" : "");
                for (int k = 0; k < n; k++) printf(" [%d] %d", k, ammo0[k] - ammo[k]);
                printf("\n");
                memcpy(last_sel, ws->sel, sizeof last_sel);
                last_linked = ws->linked;
            }
        }
        if (g->collisions != touched && g->player >= 0 && trace)
            printf("  [%6.2f] objects touched (%d so far): the player's car %.1f -> %.1f mph\n", g->time, g->collisions, before * 2.23694f,
                   g->ent[g->player].car.speed * 2.23694f);
        {
            int16_t pcm[9600 * 2];
            if (wav_rate != snd_output_rate(g->sound)) snd_set_output(g->sound, wav_rate < 8000 || wav_rate > 192000 ? 22050 : wav_rate);
            int ns = (int)((float)snd_output_rate(g->sound) / fps);
            if (ns > 9600) ns = 9600;
            snd_mix(g->sound, pcm, ns);
            for (int i = 0; i < ns; i++) loud += pcm[2 * i] > 200 || pcm[2 * i] < -200 || pcm[2 * i + 1] > 200 || pcm[2 * i + 1] < -200;
            if (wav) {
                if (!wav_frames) { unsigned char h[44] = { 0 }; fwrite(h, 1, 44, wav); }
                fwrite(pcm, 4, (size_t)ns, wav);
            }
            wav_frames += ns;
        }
        if (trace && g->player >= 0 && frame % 15 == 14) {
            const dyn_car *c = &g->ent[g->player].car;
            printf("  t %5.1f  %6.1f mph  gear %d  %4.0f rpm  %3.0f kW  flags %05x  surface %d  pos %.1f %.1f %.1f  heading %.0f\n", g->time,
                   c->speed * 2.23694f, c->engine.gear, c->engine.rpm, c->engine.power / 1000, (unsigned)c->flags, c->surface, c->pos[0],
                   c->pos[1], c->pos[2], g->ent[g->player].yaw * 57.29578f);
        }
        if (g->player >= 0 && g->time >= fine0 && g->time <= fine1) {
            const dyn_car *c = &g->ent[g->player].car;
            printf("  t %7.3f  pos %.2f %.2f %.2f  vel %.2f %.2f %.2f  angvel %.2f %.2f %.2f  %5.1f mph  flags %05x  surface %d  pitch %.1f\n",
                   g->time, c->pos[0], c->pos[1], c->pos[2], c->vel[0], c->vel[1], c->vel[2], c->angvel[0], c->angvel[1], c->angvel[2],
                   c->speed * 2.23694f, (unsigned)c->flags, c->surface, asinf(c->fwd[1]) * 57.29578f);
        }
        if (watch_ent >= 0 && frame % watch_every == watch_every - 1) {
            const game_entity *e = &g->ent[watch_ent];
            const dyn_car *c = &e->car;
            printf("  t %5.1f  %s at %.0f %.0f  %5.1f mph  throttle %5.2f steer %5.2f  gear %d  flags %05x  surface %d", g->time, watch, c->pos[0], c->pos[2],
                   c->speed * 2.23694f, c->throttle, c->steer, c->engine.gear, (unsigned)c->flags, c->surface);
            if (watch_every < (int)(fps * 2)) printf("  y %.2f heading %.0f pitch %.0f roll %.0f", c->pos[1], atan2f(e->fwd[0], e->fwd[2]) * 57.29578f, asinf(e->fwd[1]) * 57.29578f, asinf(e->right[1]) * 57.29578f);
            if (e->ai && e->ai->depth >= 0)
                printf("  behaviour %d  state %d  point %d/%d  node %d/%d", e->ai->stack[e->ai->depth], e->ai->state, e->ai->point, e->ai->npoints, e->ai->node, e->ai->nnodes);
            {   /* heli.c: a helicopter's height over the terrain, the height it keeps and its hit points */
                int hhp;
                float hh, hg;
                if (heli_info(g, watch_ent, &hhp, &hh, &hg)) printf("  y %.1f (terrain %.1f, keeps %.0f)  hp %d%s", c->pos[1], hg, hh, hhp, e->dead ? "  dead" : "");
            }
            printf("\n");
        }
        for (; seen < g->log_total; seen++) {
            unsigned back = g->log_total - seen;
            if (back <= (unsigned)g->nlog) printf("  [%6.2f] %s\n", g->time, g->log[g->nlog - (int)back]);
        }
        if (t && now >= next_shot) {
            static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
            swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
            char name[400];
            {
                uint8_t haze[3];
                if (!scene_sky_colour(g->scn, haze)) swr_clear(t, haze, haze);
                else swr_clear(t, sky_top, sky_low);
            }
            frames_camera(g, dsh, lookat, look_d, &cam);
            clock_t t0 = clock();
            scene_draw(g->scn, t, &cam, 700.0f);
            clock_t t1 = clock();
            {
                double ms = (double)(t1 - t0) * 1000.0 / CLOCKS_PER_SEC;   /* the processor time scene_draw took */
                int lv[4] = { 0, 0, 0, 0 };
                for (int i = 0; i < g->nent; i++) {
                    int d = scene_object_detail(g->scn, g->ent[i].scene_id);
                    if (d >= 0 && d < 4) lv[d]++;
                }
                printf("  frame %02d detail: scene_draw %.1f ms; objects at levels 0 - 3: %d %d %d %d\n", shots, ms, lv[0], lv[1], lv[2], lv[3]);
                draw_ms += ms;
                draw_n++;
            }
            dash_draw(dsh, g, t, &cam, hd);
            hud_draw(hd, g, t, dash_hud_screen(dsh, g, screen));
            if (dsh) {
                dash_state ds;
                dash_get_state(dsh, &ds);
                printf("  frame %02d view 0x%x kind %d cockpit %d dash3d %d: %d of %d dashboard models drawn (%d hidden), needles %.1f / %.1f deg, "
                       "sway %.3f %.3f %.3f, camera at %.2f %.2f %.2f looking %.2f %.2f %.2f\n", shots, ds.view, ds.kind, ds.cockpit, ds.dash3d,
                       ds.drawn, ds.parts + 2, ds.hidden, ds.speed_deg, ds.rpm_deg, ds.sway[0], ds.sway[1], ds.sway[2], cam.pos[0], cam.pos[1],
                       cam.pos[2], cam.fwd[0], cam.fwd[1], cam.fwd[2]);
                printf("  frame %02d camera: fov %.4f zoom %.3f focal %.3f, look pitch %.2f yaw %.2f roll %.2f (glance state %d, aside %d), "
                       "chase dist %.3f pitch %.4f yaw %.4f, height %.2f, stack %d, wheel frame %d (target %d), mirror %d drawn %d, controls off %d\n",
                       shots, ds.fov, ds.zoom, cam.focal, ds.look[0], ds.look[1], ds.look[2], ds.glance, ds.aside, ds.chase_dist, ds.chase_pitch,
                       ds.chase_yaw, ds.height, ds.stack, ds.wheel_frame, ds.wheel_target, ds.mirror_on, ds.mirror_drawn, ds.controls_off);
            }
            if (hd && g->player >= 0) {
                hud_state hs;
                hud_get_state(hd, &hs);
                const dyn_car *c = &g->ent[g->player].car;
                printf("  frame %02d at %.2f s: %.2f mph (speedometer frame %d), %.0f rpm (tachometer frame %d), selector %d, gear %d, "
                       "heading %.1f (compass strip x %d), radar step %d range %d: %d blips\n", shots, g->time, c->engine.mph, hs.speed_frame,
                       c->engine.rpm, hs.rpm_frame, c->mode, c->engine.gear, hs.heading_deg, hs.compass_x, hs.radar_frame, hs.radar_range,
                       hs.radar_drawn);
                for (int k = 0; k < hs.ncontact; k++) {
                    int e = hs.contact_ent[k];
                    const char *who = g->ent[e].def->name;
                    for (int i = 0; i < g->msn->fsm.nentity; i++)
                        if (g->script_ent[i] == e) who = g->msn->fsm.entity[i].name;
                    const game_entity *p = &g->ent[g->player];
                    printf("    radar: %-10s %6.1f across %6.1f ahead -> pixel (%d, %d), fade %d\n", who,
                           p->right[0] * (g->ent[e].pos[0] - p->pos[0]) + p->right[2] * (g->ent[e].pos[2] - p->pos[2]),
                           p->fwd[0] * (g->ent[e].pos[0] - p->pos[0]) + p->fwd[2] * (g->ent[e].pos[2] - p->pos[2]),
                           hs.contact_px[k], hs.contact_py[k], hs.contact_age[k]);
                }
            }
            snprintf(name, sizeof name, "%s%02d.png", prefix, shots++);
            for (size_t px = 0; px < (size_t)t->w * (size_t)t->h * 3; px++) t->rgb[px] = bright[t->rgb[px]];   /* detail: 0x43c2d0 */
            swr_write_png(t, name);
            next_shot += every;
        }
    }
    if (draw_n) printf("detail: scene_draw %.1f ms a frame over %d frames\n", draw_ms / draw_n, draw_n);
    if (g->player >= 0) {
        const game_entity *e = &g->ent[g->player];
        printf("after %.1f s: player at %.1f %.1f %.1f, %.1f mph, heading %.0f\n", g->time, e->pos[0], e->pos[1], e->pos[2],
               e->car.speed * 2.23694f, e->yaw * 57.29578f);
    }
    for (int i = 0; i < g->nobjective; i++) printf("  objective %d: state %d\n", i + 1, g->objective_state[i]);
    {
        int wave, left, regens, arm[4], ch[4];
        if (melee_status(g, &wave, &left, &regens)) {
            printf("melee: wave %d, %d opponents left in it, %d regenerations%s\n", wave, left, regens, g->ended ? ", over" : "");
            char sline[96];
            melee_score_text(g, sline, sizeof sline);   /* shell3: 0x463350's line */
            printf("melee score: %s\n", sline);
            for (int i = 0; i < g->nent; i++)
                if (g->ent[i].has_car && !combat_vehicle(g, i, arm, ch))
                    printf("  %-10s armour %d %d %d %d, chassis %d %d %d %d%s\n", g->ent[i].def->name, arm[0], arm[1], arm[2], arm[3],
                           ch[0], ch[1], ch[2], ch[3], g->ent[i].dead ? ", dead" : "");
        }
    }
    for (int i = 0; cars && start && i < g->nent; i++) {
        const game_entity *e = &g->ent[i];
        if (!e->has_car) continue;
        float dx = e->pos[0] - start[i][0], dz = e->pos[2] - start[i][2];
        printf("  car %3d %-12s cls %2u moved %7.1f to %.0f %.0f, %4.1f mph, up %5.2f, surface %d, above terrain %5.1f%s",
               i, e->def->name, (unsigned)e->def->cls, sqrtf(dx * dx + dz * dz), e->pos[0], e->pos[2], e->car.speed * 2.23694f,
               e->up[1], e->car.surface, e->pos[1] - msn_height(g->msn, e->pos[0], e->pos[2]), e->dead ? ", dead" : "");
        if (e->ai) printf(", entered 16 x%ld 17 x%ld 18 x%ld 19 x%ld", e->ai->entered[16], e->ai->entered[17], e->ai->entered[18], e->ai->entered[19]);
        printf("\n");
    }
    free(start);
    for (int i = 0; i < g->msn->fsm.nentity; i++) {
        int k = g->script_ent[i];
        if (k >= 0 && g->ent[k].has_car && k != g->player) {
            const ai_car *a = g->ent[k].ai;
            printf("  %-10s at %.0f %.0f, %.0f mph", g->msn->fsm.entity[i].name, g->ent[k].pos[0], g->ent[k].pos[2], g->ent[k].car.speed * 2.23694f);
            if (a && a->depth >= 0) {
                printf(", behaviour");
                for (int d = 0; d <= a->depth; d++) printf(" %d", a->stack[d]);
                if (a->stack[0] >= 22 && a->stack[0] <= 27) printf(" (path %d point %d/%d, route node %d/%d)", a->path, a->point, a->npoints, a->node, a->nnodes);
            }
            printf("\n");
            if (a && a->entered[6]) {
                /* the drivers' fight (ai_combat.c): rows entered, triggers pulled, and as a shooter */
                long fired, hits, dealt;
                combat_shooter(g, k, &fired, &hits, &dealt);
                printf("    fight: rows entered 6 x%ld, 7 x%ld, 20 x%ld, 21 x%ld, 28 x%ld, 29 x%ld, 16 x%ld, 18 x%ld; %ld trigger pulls, %ld shots, %ld hits, %ld damage dealt\n",
                       a->entered[6], a->entered[7], a->entered[20], a->entered[21], a->entered[28], a->entered[29], a->entered[16], a->entered[18],
                       a->pulls, fired, hits, dealt);
            }
        }
    }
    if (g->player >= 0) {
        char names[16][17];
        int ammo[16], n = combat_weapons(g, g->player, names, ammo, 16);
        printf("the player's ammunition left:");
        for (int k = 0; k < n; k++) printf(" [%d] %d", k, ammo[k]);
        printf("\n");
    }
    if (inp && g->player >= 0) {
        char names[16][17];
        int ammo[16], n = combat_weapons(g, g->player, names, ammo, 16);
        printf("rounds used by the player's weapons:");
        for (int k = 0; k < n; k++) printf(" [%d] %s %d", k, names[k], ammo0[k] - ammo[k]);
        printf("\n");
    }
    if (vin && vin != inp) input_free(vin);
    input_free(inp);   /* sweep: also when the mission has no player car (it leaked) */
    {
        fx_stats fs;
        fx_get_stats(g, &fs);
        printf("effects: %d started, %d ended, %d live, %d kinds loaded\n", fs.started, fs.ended, fs.live, fs.defs);
        debris_stats ds;
        debris_get_stats(g, &ds);
        printf("debris: %d pieces (%d live), %d chunks, %d wheels off, %d car pieces, %d structure pieces, %d wreck tails, "
               "%d part states, %d wheel states, %d muzzle flashes\n", ds.pieces, ds.live, ds.chunks, ds.wheels_off, ds.thrown,
               ds.structure_thrown, ds.tails, ds.skins, ds.wheel_states, ds.flashes);
        for (int i = 0; i < g->msn->fsm.nentity; i++) {
            int k = g->script_ent[i], lv[5], wh[6];
            if (k >= 0 && debris_skin(g, k, lv, wh) && (lv[0] >= 0 || lv[1] >= 0 || lv[2] >= 0 || lv[3] >= 0 || lv[4] >= 0))
                printf("  %-10s skin levels %d %d %d %d %d, wheels %d %d %d %d %d %d\n", g->msn->fsm.entity[i].name, lv[0], lv[1], lv[2],
                       lv[3], lv[4], wh[0], wh[1], wh[2], wh[3], wh[4], wh[5]);
        }
    }
    {
        combat_stats cs;
        combat_get_stats(g, &cs);
        printf("combat: %d shots in %d projectiles, %d hits, %ld damage counted, %ld past armour and chassis, %d parts and %d objects destroyed, %d hard ground hits\n",
               cs.shots, cs.projectiles, cs.hits, cs.damage_dealt, cs.penetrated, cs.parts_destroyed, cs.objects_destroyed, cs.ground_hits);
        printf("aim tests (ai_aim.c) said yes: mortars %ld, guided rockets %ld, flame %ld\n", aia_yes(3), aia_yes(4), aia_yes(5));
        {   /* aiclear2: the computer's shooters together - shots held back by the clear line (0x413570), pulls, hits */
            long pulls = 0, fired = 0, hits = 0, dealt = 0;
            for (int k = 0; k < g->nent; k++) {
                long f, h, d;
                if (k == g->player || !g->ent[k].has_car) continue;
                combat_shooter(g, k, &f, &h, &d);
                if (g->ent[k].ai) pulls += g->ent[k].ai->pulls;
                fired += f; hits += h; dealt += d;
            }
            printf("computer shooters: clear line asked %ld, refused %ld; %ld driver trigger pulls, %ld shots, %ld hits, %ld damage dealt\n",
                   aic_line_asked, aic_line_refused, pulls, fired, hits, dealt);
        }
        for (int i = 0; i < g->msn->fsm.nentity; i++) {
            int k = g->script_ent[i], arm[4], ch[4], hp, hpm, cls;
            if (k < 0) continue;
            if (!combat_vehicle(g, k, arm, ch)) {
                printf("  %-10s armour %d %d %d %d, chassis %d %d %d %d%s\n", g->msn->fsm.entity[i].name, arm[0], arm[1], arm[2], arm[3], ch[0], ch[1], ch[2], ch[3],
                       g->ent[k].dead ? ", dead" : "");
                {   /* heli.c: a helicopter's own hit points (vehicle +0x508) */
                    int hhp;
                    float hh, hg;
                    if (heli_info(g, k, &hhp, &hh, &hg)) printf("  %-10s helicopter: %d hit points, keeps %.0f over the ground\n", "", hhp, hh);
                }
                int whp[10], wmax[10];
                if (wtrace && wreck_components(g, k, whp, wmax)) {
                    static const char *const sn[10] = { "FR", "FL", "MR", "ML", "RR", "RL", "driver", "engine", "susp", "brakes" };
                    printf("  %-10s components:", "");
                    for (int s = 0; s < 10; s++) if (wmax[s] >= 0) printf(" %s %d/%d", sn[s], whp[s], wmax[s]);
                    printf("; health %.1f%%\n", combat_health(g, k));
                }
                if (wtrace) print_equipment(g, k);   /* specials2: weapons 10 - 16 and add-ons 17 - 19 */
            }
            else if (!combat_part(g, k, 0, &hp, &hpm, &cls)) {
                printf("  %-10s parts:", g->msn->fsm.entity[i].name);
                for (int p = 0; !combat_part(g, k, p, &hp, &hpm, &cls); p++) if (hpm > 0) printf(" %d: %d/%d", p, hp, hpm);
                printf("%s\n", g->ent[k].dead ? ", destroyed" : "");
            }
        }
    }
    if (wtrace && g->player >= 0) { printf("  %-10s", "(player)"); print_equipment(g, g->player); }
    printf("script actions not implemented yet, by calls:");
    for (int i = 0; i <= FSM_ACTION_COUNT; i++)
        if (g->unhandled[i]) printf(" %s x%d", i < FSM_ACTION_COUNT ? fsm_action_name(i) : "(unknown)", g->unhandled[i]);
    printf("\n");
    if (g->collisions) printf("collisions between objects: %d\n", g->collisions);
    printf("sound: %.1f s mixed, %.1f s of it audible\n", (double)wav_frames / snd_output_rate(g->sound), (double)loud / snd_output_rate(g->sound));
    if (wav) {
        unsigned char h[44] = { 'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,0x22,0x56,0,0,0x88,0x58,1,0,4,0,16,0,'d','a','t','a',0,0,0,0 };
        unsigned long bytes = (unsigned long)wav_frames * 4, riff = bytes + 36;
        for (int i = 0; i < 4; i++) { h[4 + i] = (unsigned char)(riff >> (8 * i)); h[40 + i] = (unsigned char)(bytes >> (8 * i)); }
        for (int i = 0; i < 4; i++) {   /* audioqa: -wavrate */
            h[24 + i] = (unsigned char)((unsigned long)snd_output_rate(g->sound) >> (8 * i));
            h[28 + i] = (unsigned char)((unsigned long)snd_output_rate(g->sound) * 4 >> (8 * i));
        }
        rewind(wav);
        fwrite(h, 1, 44, wav);
        fclose(wav);
    }
    if (!sh && getenv("I76_VSF_OUT") && g->ended && g->end_success && vsf_mission_won(g, mname)) {
        /* carry, the harness: without the shell, I76_VSF_OUT=path still gets the vehscn.vsf a won mission leaves */
        size_t vl = 0;
        uint8_t *vd = i76fs_read(fs, "vehscn.vsf", &vl);
        FILE *vf = vd ? fopen(getenv("I76_VSF_OUT"), "wb") : NULL;
        if (vf) { fwrite(vd, 1, vl, vf); fclose(vf); printf("vsf: vehscn.vsf written to %s\n", getenv("I76_VSF_OUT")); }
        free(vd);
    }
    int errors = 0;
    for (int m = 0; m < fsm_machines(g->script); m++) errors += fsm_vm_of(g->script, m)->error != 0;
    printf("interpreter errors: %d\n", errors);
    if (sh) {
        /* back to the shell with the outcome (0x4a80f4: 1 won, 0 lost, 2 left) */
        int outcome = g->ended ? (g->end_success ? SHELL_WON : SHELL_LOST) : SHELL_QUIT_MISSION;
        {   /* shell3: after a melee I76.EXE's 0x463670 writes NSCR.DAT for the STANDINGS (0xc025) */
            long sc = 0;
            int kl = 0;
            if (melee_score(g, &sc, &kl)) shell_melee_result(sh, g->player >= 0 && (g->ent[g->player].dead || (g->ent[g->player].car.flags & 0x8020)), kl, sc);
        }
        if (outcome == SHELL_WON && vsf_mission_won(g, mname)) {   /* carry: 0x488e60, 0x4878b0 (vehscn.vsf) */
            printf("vsf: vehscn.vsf written after %s\n", mname);
            const char *out = getenv("I76_VSF_OUT");   /* the harness: a copy of it */
            size_t vl = 0;
            uint8_t *vd = out ? i76fs_read(fs, "vehscn.vsf", &vl) : NULL;
            FILE *vf = vd ? fopen(out, "wb") : NULL;
            if (vf) { fwrite(vd, 1, vl, vf); fclose(vf); printf("vsf: copied to %s\n", out); }
            free(vd);
        }
        int r = shell_mission_ended(sh, outcome);
        const char *note = shell_note(sh);
        if (note[0]) printf("shell: %s\n", note);
        if (r == SHELL_RUN && shell_next) {
            char part[512];
            const char *end = strchr(shell_next + 1, '|');
            snprintf(part, sizeof part, "%.*s", (int)(end ? end - shell_next - 1 : (long)strlen(shell_next + 1)), shell_next + 1);
            shell_next = end;
            r = shell_script(sh, part, NULL, NULL);
            note = shell_note(sh);
            if (note[0]) printf("shell: %s\n", note);
        }
        int scr = shell_screen(sh);
        printf("shell: after outcome %d: %s%s\n", outcome, r == SHELL_LAUNCH ? "launch " : r == SHELL_QUIT ? "quit" : "screen ",
               r == SHELL_LAUNCH ? shell_mission(sh) : r == SHELL_QUIT ? "" : scr == SHELL_MAIN_MENU ? "main menu" : scr == SHELL_SALVAGE
               ? "field salvage" : scr == SHELL_REPAIR ? "build and repair" : scr == SHELL_NOTICE ? "notice" : scr == SHELL_MELEE_SETUP
               ? "melee set-up" : scr == SHELL_SAVE_BOOKMARK ? "save bookmark" : scr == SHELL_LOAD_BOOKMARK ? "load bookmark"
               : scr == SHELL_OPTIONS ? "options" : scr == SHELL_STANDINGS ? "standings" : "mission list");
        if (r == SHELL_LAUNCH) {   /* on to the mission the shell launched, with its car */
            chain_errors += errors;
            swr_free(t);
            dash_free(dsh);
            hud_free(hd);
            game_free(g);
            mname = shell_mission(sh);
            printf("shell: launch %s (car %s)\n", mname, shell_vehicle(sh));
            shell_melee_hand(sh, melee_set);
            goto next_mission;
        }
        errors += chain_errors;
        shell_free(sh);
    }
    swr_free(t);
    dash_free(dsh);
    hud_free(hd);
    game_free(g);
    i76fs_close(fs);
    return errors != 0;
}

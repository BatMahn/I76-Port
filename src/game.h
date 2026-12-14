/*
 * game.h - a mission being played: its entities, the player's car, the mission script wired to the world, and the
 * objectives.
 *
 * From I76.EXE: the vehicle tick's shape (0x429c70: the frame's time is fed to the simulation in steps of at most
 * 0.05 s - controls 0x42b830, then dynamics 0x472360 - per vehicle), the player's vehicle being the object with
 * flag 0x10 (0x42e620), the objective state bits and their rules (0x41f130 / 0x41f1e0: 1 hidden, 2 succeeded,
 * 4 failed), and each script action implemented in game.c (noted there with its address).
 *
 * Every car runs on the rebuilt dynamics (dyn.h says which of the original's functions are in and which are not; no
 * collisions). The other cars' controls are worked by the original's drivers as far as ai.c has them (ai.h lists
 * what is in and what is not). Hit points, damage and weapons: combat.h.
 */
#ifndef I76_GAME_H
#define I76_GAME_H
#include "ai.h"
#include "combat.h"
#include "dyn.h"
#include "fnt.h"
#include "fsm.h"
#include "i76fs.h"
#include "msn.h"
#include "scene.h"
#include "snd.h"
#include "sfx.h"
#include "wgroup.h"
#include "wreck.h"

#define GAME_STEP_MAX   0.05f    /* 0x429c70: the steps handed to the vehicle code are under 0x3d4ccccd (game.c: game_steps) */
#define GAME_OBJECTIVES 32
#define GAME_LOG        16
#define GAME_FAILURES   24

enum { OBJ_HIDDEN = 1, OBJ_SUCCEEDED = 2, OBJ_FAILED = 4 };

typedef struct {
    const msn_object *def;
    int   scene_id;              /* -1: nothing to draw (spawn points, failed definitions) */
    int   vehicle, dead;
    float pos[3], right[3], up[3], fwd[3];
    float yaw;                   /* heading, from fwd */
    dyn_car car;                 /* every vehicle has one; only the player's and driven ones are stepped */
    int   has_car;
    int   has_radar;             /* aiclear2: its VDF has a class-34 part (the radar entity, 0x41fff0 -> vehicle +0x434) */
    int   solid;                 /* takes part in collisions (col.c) */
    float bound_centre[3], bound_radius;   /* the models' bounding sphere, in the object's space */
    ai_car *ai;                  /* its driver (ai.h); NULL for anything that is not a car */
    char  engine_name[17];
    int   engine_row;            /* COMPNENT.CDF's engine row: picks the engine sound */
} game_entity;

/* the original's digital controls (INPUT.MAP: throttle_up / throttle_down / steer_right / steer_left / e_brake) and
 * its gear selector keys (shift_up, shift_down, reverse_direction: act once per press) */
#define GAME_TRACE_SLOTS 8192
typedef struct game_input { int up, down, right, left, ebrake, shift_up, shift_down, reverse; int any_key, click; /* isKeypress (0x480720): the key with GAMEKEY code 0x20 (MAIN_MENU, Esc) / the left button (0x402c90) went down this frame */
                 unsigned fire; /* the port's control: bit k holds the trigger of the player's k-th weapon (combat.h) */
                 /* input.h: the analog throttle / steer (16.16, used while none of the four keys is held: 0x481d77) and
                  * the weapon functions (0x455d90: wgroup.h) */
                 int throttle_axis, steer_axis, weapon_fire, weapon_cycle, weapon_link, hardpoint_fire[5];
                 int horn, start_engine; /* honk_horn held, start_engine pressed (0x481d00: vsnd.h) */ } game_input;

typedef struct game {
    i76fs       *fs;
    msn_mission *msn;
    scene       *scn;
    fsm_run     *script;
    game_entity *ent;
    int          nent, player;   /* player: index into ent, -1 if the mission has no user vehicle */
    int          script_trace;   /* debugging: log the script's action calls */
    uint32_t     trace_key[GAME_TRACE_SLOTS], trace_sum[GAME_TRACE_SLOTS];
    int          autopilot;      /* testing: entity index a driver makes the player's car follow, or -1 */
    int          collisions;     /* pairs of objects that have touched so far */
    float        autopilot_gap;  /* testing: where it holds the car, along the target's length (-12: behind) */
    int          autopilot_attack; /* testing: the driver is told to attack the target (AI_ATTACK) instead of follow */
    int          autopilot_path; /* testing: script path the driver given the player's car drives (goto), or -1 */
    float        autopilot_speed; /* testing: goto's speed for it */
    ai_world     ai;             /* the drivers' shared state */
    int         *script_ent;     /* the script's entity table -> ent index, -1 unresolved */
    int          nscript, script_cap;   /* its rows (the mission's own, then those actions add: stab.h) and room */
    double       time;           /* seconds since the mission began */
    /* objectives: the notepad file's lines */
    int          nobjective;
    char         objective[GAME_OBJECTIVES][160];
    int          objective_state[GAME_OBJECTIVES];
    /* the notepad file's failure texts */
    int          nfailure;
    char         failure[GAME_FAILURES][200];
    /* mission end, as successAll / failAll / failAllObj set it (0x5054b0, 0x5054b4, 0x5ad258) */
    int          ending, end_success, ended, fail_reason;
    double       end_time;
    /* what the script said, newest last: radio clips ("cb") and objective changes */
    char         log[GAME_LOG][200];
    int          nlog;
    unsigned     log_total;
    double       log_time[GAME_LOG];
    fnt_font    *font;          /* BASE6X7.FNT */
    snd         *sound;         /* 22,050 Hz stereo; the front end pulls the mix with snd_mix */
    /* the script's camera (pushCam .. popCam): 0 none, 1 camObjObj (from an object, at another), 2 camPosObj /
     * camTransObj (from a path, at an object), 3 camObjDir (from an object, in a direction) */
    int          cine, cam_mode, cam_from, cam_at, cam_path, cam_arrived, key_pressed;
    int          key_polled, key_waiting, keys_off;   /* fixes: 0x4df014 (a script asked isKeypress), the key 0x480870 left to it (0x4defc8), this frame skips 0x481d00 */
    float        cam_offset[3], cam_height, cam_speed, cam_along, cam_yaw, cam_pitch;
    int          view_kind;     /* cockpit: the view's kind 0x4a8480 as dash.c last left it (0 the cockpit, 5 the
                                 * script's camera; 0 without dash.c) - read by hud.c's radar (0x4208f0) */
    int          unhandled[FSM_ACTION_COUNT + 1];   /* calls to actions the port does not implement yet */
    combat_sys  *combat;        /* hit points, damage, weapons (combat.c) */
    struct ground *ground;      /* drivable structure surfaces (ground.c, 0x5773bc) */
    sfx_sys     *sfx;           /* placed sounds (sfx.c) */
    wreck_sys   *wreck;         /* cars' insides and deaths, destroyed parts, flying signs (wreck.c) */
    struct fx_sys *fx;          /* explosions and the other .XDF effects (fx.c) */
    struct debris_sys *debris;  /* damage skins, debris, muzzle flashes (debris.c) */
    wgroup_set   wgroup;        /* the player's weapon groups (wgroup.h: 0x455d90) */
    struct radar_state *radar;  /* the player's radar: contacts and target (radar.h: 0x4202d0) */
    struct hands *hands;        /* dash.c's driver's arms (hands.h), NULL without a cockpit: the hand guns (handgun.h) */
    struct special_store *special; /* every car's specials (special.h: vehicle +0x3ec .. +0x3f4), made at the first use */
    struct melee *melee;        /* single-player melee (melee.h), NULL in other missions */
    struct vsf_game *vsf;       /* carry: the field salvage list and options (vsf.h) */
    struct sact_sys *sact;      /* sact.c: gates, structures' destroy, helicopters' height, artillery, cameras */
    struct heli_sys *heli;      /* heli.c: the helicopters (class 9) */
    int          far_known;     /* far.c: the camera record's place (+0x160) and 0x43ca60's +0x18, handed in by the */
    float        far_cam[3], far_radius;   /* front end after each tick (far_camera); none: no car is far */
} game;

/* NULL on failure with the reason in err */
game *game_new(i76fs *fs, const char *mission, char *err, size_t errn);
/* the same with the car the menu shell hands over (car: a .vcf name, e.g. "vehscn.vcf" - src/shell.h): every
 * vehicle with the player's flag is loaded from it (I76.EXE 0x485030); NULL: the mission's own */
game *game_new_car(i76fs *fs, const char *mission, const char *car, char *err, size_t errn);
void game_free(game *g);
/* melee.c: the entity's car (dynamics) made from its definition, at its place */
void game_car_setup(game *g, int ent);
/* the world as the dynamics see it (ground, surfaces) */
void game_dyn_world(game *g, dyn_world *w);
/* col.c: this frame's contacts between objects; returns how many pairs touched */
int game_collide(game *g, float dt);
/* col.c: a shot's path p + v t (0 <= t <= dt) against part k of a fixed object (0x4768c0): 1 hit (when, the face's
 * normal), 0 missed, 2 the part's box decides, -1 the part takes no part */
int col_shot_part(game *g, int ent, int k, const float p[3], const float v[3], float dt, float *when, float n[3]);
/* t0913: 0x413570's line test of one part (grown by grow, faces off): -1 no part, 0 miss, 1 hit, 2 the part's box grown */
int col_line_part(const game *g, int ent, int k, const float p[3], const float v[3], float dt, float grow);
/* a line in the script's message log (what i76sim prints and the heads-up text shows) */
void game_log(game *g, const char *line);
/* fixes: 1 - a frame after a script asked isKeypress reads none of the player's keys (0x480290 skips the controls and
 * 0x480870 skips 0x481d00 while 0x4df014 is set). Held back (0: the keys are read; i76sim -keyfreeze sets it): with it
 * eight of the scripts/ harness runs no longer win (ASSUMPTIONS.md) */
extern int game_poll_freeze;
/* advance by dt seconds of real time */
void game_tick(game *g, const game_input *in, float dt);
/* the port's own heads-up text (not the original's dashboard): speed, gear and rpm, the script's recent messages,
 * and the notepad's visible objectives when notepad is set */
void game_hud(const game *g, swr_target *t, int notepad);
/* a chase camera behind the player's car (or over the first object if there is no player) */
void game_camera(const game *g, swr_camera *cam, float distance, float height);
#endif

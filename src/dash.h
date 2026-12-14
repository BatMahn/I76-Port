/*
 * dash.h - the original's camera views and its 3D in-car dashboard.
 *
 * Cameras (docs/DECOMP.md "Camera views and the 3D dashboard" has every address). I76.EXE keeps one camera
 * (0x4a8488) moved each frame by an update function (0x4a8478). A view is chosen by a code: 0x407010(entity, code)
 * looks the code up in the table at 0x4a86e8 ({ code, setup } pairs) and calls the setup, which sets the update
 * function, the view's kind (0x4a8480) and whether it is a cockpit view (0x4a847c). The codes are GAMEKEY.MAP's
 * (name table at 0x4e6da0): PRESET_VIEW_1 .. PRESET_VIEW_12 = 0x0d .. 0x18 (keys F1, F2, F3, F6, F11, F7, F8, F9, -,
 * F10, F5, F4 in the retail GAMEKEY.MAP); 0x0c binoculars (INPUT.MAP's toggle_binoculars); 0x19 the view a mission
 * starts in (0x403360); 0xfefe the death camera. INPUT.MAP's toggle_cmbt_view (V) swaps between PRESET_VIEW_1 and the
 * last other preset chosen (0x480940). COCKPIT_VIEW, CHASE_VIEW, TRACK_VIEW (1, 3, 5) are debug keys that the
 * release build does not act on (0x4809b0 has no case for them).
 *
 * Rebuilt here (each view's setup and per-frame update; docs/DECOMP.md "Camera views" has the reading):
 * - 0x19 / 0x0d, the cockpit (0x404890 / 0x404380, update 0x404520): the camera is the player's VDF's VLOC record
 *   of type 0x28 (the driver's eye, vehicle +0x398) in the car, turned by the pilot's look (followed at 4 x dt) and
 *   by a sway from the car's acceleration (0x470d40). The car itself is not drawn (0x424550). PRESET_VIEW_1 pressed
 *   while already in the cockpit switches between the 2D gauges and the 3D dashboard (0x404380 toggles 0x5e14d8).
 *   The look comes from the glances (0x481c10 -> 0x4825c0: eight states of yaw / pitch / roll, pilot_glance_left /
 *   right / up / down; pilot_glance_target turns to the radar's target, 0x4824a0); the 2D gauges only while looking
 *   ahead (0x4d4b90).
 * - 0x0c, the binoculars (toggle_binoculars; 0x4049e0, update 0x404c60, kind 2): from the cockpit only; the zoom from
 *   zoom_factor (16.16, at most 8), followers at 2 x dt, the glances pan in steps of 29 / 31 degrees (0x482380), the
 *   zoomed reticle part (zretc_6) shown instead of zretc_1 (0x428810). Pressed again: the cockpit.
 * - 0x0e, PRESET_VIEW_2 (0x4059a0, update 0x403be0, kind 7): a chase camera behind the car's bounding sphere at
 *   radius x track_distance (at most 150), track pitch above, the car's heading followed by a quaternion slerp at
 *   2 x dt (0x451eb0), kept 0.5 above the terrain; track_pitch_delta / track_yaw_delta turn it.
 * - 0x0f, 0x14, 0x15, PRESET_VIEW_3 / 8 / 9 (0x405450, 0x405ee0, 0x406070, update 0x4055e0): the same orbit at a fixed
 *   15 degrees up and 180 / 150 / 30 degrees round, at track_distance, looking at the middle raised by 2.
 * - 0x10, PRESET_VIEW_4 (0x405000, update 0x405190): the hood, (0, 0.7, 3.5) in the car with the pilot's look, a
 *   field of view of 2 pi / 3.
 * - 0x12 / 0x13, PRESET_VIEW_6 / 7 (0x405b10 / 0x405d80, update 0x405c70): 1.5 to the left of the middle, looking
 *   ahead (0.2 forward) or back (0.25 back).
 * - 0x16, PRESET_VIEW_10 (0x406200, update 0x406340, kind 3): straight down from 100 over the car, north up;
 *   overview_zoom_delta scales the height by 1 % a step, within 4 x radius .. 0.85 x the far distance.
 * - 0x17 / 0x18, PRESET_VIEW_11 / 12 (0x406450 / 0x406950, updates 0x406560 / 0x406a60, kind 4): with a radar
 *   target, from 7.5 beyond the target looking at the car, or beyond the car looking at the target (0x4066b0); the
 *   camera before is pushed on the stack (0x58c4e0) and comes back 3 s after the target is gone, or when another view
 *   is chosen.
 * - 0x11, PRESET_VIEW_5 (0x406d40, update 0x406e80, kind 8): behind the player's last missile / rocket / mortar
 *   (kinds 2 - 5, 7, 8: proj.c) while it flies, 20 degrees above its line; 1 s after it is gone the camera before
 *   comes back.
 * - 0xfefe, the death camera (0x406bb0, update 0x403540, kind 6): when the player's car dies the game's controls go
 *   off (0x480680), the camera becomes PRESET_VIEW_2's orbit and track_yaw_delta is left at 8 (a turn of 8 degrees a
 *   frame).
 * - The 3D dashboard (0x4279c0 -> 0x435be0 when 0x5e14d8 is set, in the cockpit and the binoculars): the player's
 *   car's parts drawn at detail level 4 (VGEO group 16: <xx>51DASH, 51SYS6, 51CMP6, 51GER6, 51RADR, 51SWHL ...),
 *   placed where group 0's tree puts them, over the finished picture; the faces that name the panels the gauges paint
 *   (zsy_, zcm_, zgear101, zbk_, zbks_, the radar) show them live (hud_panel); the other resolution's panels and the
 *   unused reticle are hidden (0x426410, 0x4561f0, 0x42dc00, 0x4286e0); two needles (VLOC 0x23 / 0x24, needle.geo,
 *   0x4857d0) turn about their y axis by mph x 1.85333 degrees and rpm x 0.028125 degrees; the steering wheel
 *   (class 0x1f, zswls101.tmt) shows frame 9 - 9 s or 9 + 27 |s| for the steering s (0x4343c0), followed at 2 x dt in
 *   whole frames (0x434430).
 * - The rear-view mirror (0x471060 / 0x471390, TOGGLE_REARVIEW 0x4712e0): the inside mirror part (class 0x1d) shows
 *   its texture (zmiri101) with the view behind the eye (right and forward rows negated, a field of view of 30
 *   degrees, far 100, the picture mirrored) where the texture is black (0x58dcb8).
 *
 * - The driver's arms (classes 0x20 / 0x21; hands.h): out of the side window while glancing right or left.
 *
 * - (cockpit) The wind (0x481c10): ADWIND.WAV as a shared loop at the followed object in every view but the cockpit and
 *   the binoculars (the script's camera too), let go in those two. The mirror's option 0x5e14dd (0x471390): 0 no
 *   view, 1 the objects only on a clear of index 0xea (scene_draw_objects), 2 the whole scene; its picture is handed
 *   to the 2D gauges as their ninth piece (0x471040 -> 0x4279c0, hud_mirror). The view's kind is left in
 *   game.view_kind for hud.c's radar (0x4208f0 draws only in kind 0).
 *
 * The dashboard parts' VGEO damage states (groups 16 .. 19, 0x482f20) name the same models in states 0 - 2 in all 31
 * VDFs with cockpit parts (null in state 3, the hulk), so they change nothing on the dashboard; what it shows of
 * damage is the damage diagram's panel (hud.c: 0x427090, 0x4274d0).
 *
 * Not rebuilt: the hand guns (0x433e40, the class 0x2b / 0x2c points), the headlight mask (VLOC 0x26), the script's
 * pushCam / popCam sharing the camera stack.
 */
#ifndef I76_DASH_H
#define I76_DASH_H
#include "game.h"
#include "hud.h"

typedef struct dash dash;

enum {
    DASH_BINOCULARS = 0x0c,
    DASH_PRESET_1 = 0x0d,     /* the cockpit */
    DASH_PRESET_2 = 0x0e,     /* the chase camera */
    DASH_PRESET_12 = 0x18,
    DASH_START = 0x19,        /* the cockpit, as a mission starts (0x404890: without the 2D / 3D switch) */
    DASH_TOGGLE_REARVIEW = 0x0b,   /* GAMEKEY.MAP's TOGGLE_REARVIEW (0x4712e0) */
    DASH_DEATH = 0xfefe
};

/* for the player's car of g (NULL if the mission has none, its VDF does not load or has no eye, VLOC 0x28). The view starts as a mission
 * does (0x403360(1): the cockpit, 0x19); dash3d: 0x5e14d8's starting value (1: the 3D dashboard; the retail build
 * takes it from I76PLYR.DEF or the machine's speed preset at 0x4daf38, which gives 1 on the fastest machines) */
dash *dash_new(game *g, int dash3d);
void dash_free(dash *d);
/* detail: the Rear Mirror option (0x5e14dd: 0 off, 1 low, 2 high) at the start - 0 leaves the mirror off (0x471060);
 * low draws only the objects (0x471390 mode 1), high the terrain, roads and sky too */
void dash_mirror_option(dash *d, int option);
/* 0x407010: the view for a code (see above). 0 when done; 1 when the original's own rules refuse it (binoculars
 * outside the cockpit, PRESET_VIEW_5 without a shot in flight, 11 / 12 without a radar target, the stack full); -1
 * for a code that is not a view, for no player, and while the script holds the camera (kind 5 refuses every code) */
int dash_set_view(dash *d, const game *g, int code);
/* the keys as 0x4809b0 handles them: PRESET_VIEW_1 remembers that the cockpit was chosen by key; PRESET_VIEW_2 ..
 * 12 remember the code for toggle_cmbt_view; DASH_BINOCULARS (toggle_binoculars); DASH_TOGGLE_REARVIEW the mirror */
int dash_key_view(dash *d, const game *g, int code);
/* toggle_cmbt_view (0x480940) */
int dash_toggle_combat_view(dash *d, const game *g);
/* a GAMEKEY.MAP name ("PRESET_VIEW_1", "COCKPIT_VIEW" ...) to its code (0x4e6da0), -1 if it is not one */
int dash_code(const char *name);
/* the axes as 0x480290 leaves them each frame, before dash_tick: the pilot's look in degrees (INPUT.MAP
 * pilot_yaw_delta, pilot_pitch, pilot_roll: 0x4def70 / 78 / 80 - call it only for functions INPUT.MAP binds, as the
 * glances write the same axes), the track camera's (track_distance, track_pitch_delta, track_yaw_delta: 0x4def8c /
 * 94 / 9c), zoom_factor (16.16, 0x4defa4) and overview_zoom_delta (0x4defbc), and the glances held
 * (pilot_glance_left / right / up / down / target, 0x4def87 .. 8b). All are ignored once a death turned the game's
 * controls off (0x480680). dash_input reads them all from input.c as the game does. */
void dash_look(dash *d, int yaw, int pitch, int roll);
void dash_track(dash *d, int distance, int pitch_delta, int yaw_delta);
void dash_zoom(dash *d, int zoom_factor, int overview_zoom_delta);
void dash_glance(dash *d, int left, int right, int up, int down, int target);
struct input;
void dash_input(dash *d, const struct input *in);
/* once a game frame after game_tick: the glances (0x481c10), the view's update (0x4a8478), the needles and the
 * steering wheel; a death of the player's car switches to the death camera */
void dash_tick(dash *d, const game *g, float dt);
/* the camera of the view (place, focal from the field of view and zoom; znear 0.05 in the cockpit views); 0 if it set
 * cam, -1 if the caller should use its own (no player, the script's camera). Also leaves the player's car out of the
 * scene in a cockpit view (0x424550) */
int dash_camera(dash *d, const game *g, swr_camera *cam);
/* after scene_draw: the 3D dashboard over the picture in a cockpit view (0x4a847c: the cockpit and the binoculars)
 * when 0x5e14d8 is set; the mirror's view is drawn into its part first (0x471390) */
void dash_draw(dash *d, game *g, swr_target *t, const swr_camera *cam, const hud *h);
/* which hud screen goes with the view: HUD_DRIVING's gauges only in the cockpit (not the binoculars) with the 2D
 * dashboard, looking ahead (0x4279c0) */
int dash_hud_screen(const dash *d, const game *g, int screen);

typedef struct {
    int   view, kind, cockpit, dash3d;   /* the last code set, 0x4a8480, 0x4a847c, 0x5e14d8 */
    int   parts, hidden, drawn;          /* group-16 parts with a model, of them hidden, models drawn last dash_draw */
    float speed_deg, rpm_deg;            /* the needles (record +0x44, in degrees) */
    float eye[3];                        /* VLOC 0x28's place in the car */
    float sway[3];                       /* 0x4dd918, 0x4dd91c, 0x4dd920 */
    float chase_dist, chase_pitch, chase_yaw;   /* 0x4a868c, 0x4a8680, 0x4a8684 */
    float fov, zoom, height;             /* the camera record's field of view and zoom, 0x4a866c */
    float look[3];                       /* the look's followers: pitch, yaw, roll in degrees (0x4a86c0, c8, d0) */
    int   stack;                         /* 0x4a86e0 */
    int   glance, aside, zoomed;         /* 0x4e9254, 0x4d4b90, 0x550638 */
    int   wheel_frame, wheel_target;     /* the steering wheel's record +4, +8 */
    int   mirror_on, mirror_drawn;       /* 0x4dd928; the mirror's view drawn last dash_draw */
    int   controls_off;                  /* 0x4df024 cleared by a death */
} dash_state;
void dash_get_state(const dash *d, dash_state *out);
#endif

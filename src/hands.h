/*
 * hands.h - the driver's arms in the cockpit, rebuilt from I76.EXE (docs/DECOMP.md "The driver's arms").
 *
 * The player's car's VDF has two parts of class 0x20 and 0x21 (0x433810 keeps them at vehicle +0x400 / +0x404 as
 * hand 1 and hand 2), whose detail-4 models (`<xx>51GUNR`, `<xx>51GUNL`) are one quad each textured with a 2 x 6
 * .TMT (zhr45101 / zhl45101): row 0 the arm coming out of the side window with the hand gun, frames 1 - 6; row 1 the
 * shots (zsr / zsl 101 .. 103, then frame 6 again). 0x433810 gives each a record { +0 state, +4 frame, +8 target,
 * +0xc row, +0x10, +0x14 the time of the next step } (all 0, the time now), shows row 0 frame 0 and registers
 * 0x433d10 with the texture animator.
 * - 0x433d10 (the animator's callback, each frame, only for the player's car): while the step time is not past now,
 *   it moves on 0.1 s and the frame one step toward the target (down while above 0, up while under 6 - the direction
 *   by the frame as the call began); in row 0 the frame is then at most 5; in row 1 with the target at or under the
 *   frame the call began with: back to row 0, frame and target 5, state 0, shown; else row and frame are shown.
 * - 0x4825c0 (the cockpit's glances, after the state): hand 1 goes out (0x433a80: target 5, row 0, unless state 1)
 *   while glancing right (state 4) with the look's yaw (0x4a86c8) past 1.01229 rad (0x4034f0 says 1), else comes
 *   back in (0x433af0: target 0) once out (0x433cb0: row 0, frame and target 5); hand 2 the same for glancing left
 *   (state 0) with the yaw under -0.925025 rad.
 * - 0x481c10, in any view but the cockpit's (0x4a8480 not 0): 0x4339d0 clears both records but the step time (the
 *   picture goes back to frame 0 only when target, frame, row and +0x10 were all non-zero).
 */
#ifndef I76_HANDS_H
#define I76_HANDS_H
#include "geo.h"
#include "i76fs.h"
#include "tex.h"

#define HANDS_FRAMES 12

typedef struct {
    int   on;                    /* the part and its .TMT were found */
    char  tex[16];               /* the texture its model names (0x482ea0(part, 0)) */
    tex_image *frame[HANDS_FRAMES];
    int   nframe;
    int   state, cur, target, row, x10;   /* +0, +4, +8, +0xc, +0x10 */
    float t;                     /* +0x14 */
    int   shown;                 /* the entry 0x47c200 last applied */
} hand;

typedef struct hands { hand h[2]; } hands;   /* hand 1 (class 0x20, +0x400), hand 2 (class 0x21, +0x404) */

/* dash.c, for a part of the player's car: cls 0x20 / 0x21 with its level-4 model (0x433810); now the game time */
void hands_part(hands *hs, i76fs *fs, unsigned cls, const geo_model *m, float now);
void hands_free(hands *hs);
/* 0x4825c0's calls, with the glance state (0x4e9254) and the look's yaw follower (0x4a86c8) */
void hands_glance(hands *hs, int gstate, float yaw);
/* 0x481c10 outside the cockpit view: 0x4339d0 on both */
void hands_reset(hands *hs);
/* the animator's 0x433d10 for both, once a frame */
void hands_tick(hands *hs, float now);
/* the picture shown for a face texture of that name, NULL if it is not a hand's */
tex_image *hands_tex(hands *hs, const char *name);
/* the hand guns' side (handgun.c; k = 1 hand 1, 2 hand 2): 0x433c50 put away (1 also with no hand), 0x433cb0 held
 * out and still, 0x433c10 the record's state (+0: 1 while a shot's frames play), 0x433b70 a shot (0x458710 for a
 * family-1 weapon: state 1, row 1 from frame -1 toward 2, the step time now - 0.1, row 1 frame 0 shown) */
int  hands_away(const hands *hs, int k);
int  hands_out(const hands *hs, int k);
int  hands_state(const hands *hs, int k);
void hands_shot(hands *hs, int k, float now);
#endif

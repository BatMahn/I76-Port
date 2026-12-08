/* hands.c - the driver's arms in the cockpit (hands.h; I76.EXE 0x433810, 0x433d10, 0x433a80, 0x433af0, 0x433cb0,
 * 0x4339d0, and 0x4825c0's calls of them) */
#include "hands.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 0x47c200(part, tex, 0, frame, 1) after (part, tex, 1, row, 0): the TMT's dimensions (2, 6) kept reversed, so the
 * entry is row x 6 + frame (kept within the table here: the original reads past it for row 1, frame 6) */
static void show(hand *h)
{
    int k = h->row * 6 + h->cur;
    h->shown = k < 0 ? 0 : k >= h->nframe ? h->nframe - 1 : k;
}

void hands_part(hands *hs, i76fs *fs, unsigned cls, const geo_model *m, float now)
{
    if (!hs || !m || (cls != 0x20 && cls != 0x21)) return;
    hand *h = &hs->h[cls == 0x20 ? 0 : 1];       /* 0x433810: class 0x20 -> +0x400 (1), 0x21 -> +0x404 (2) */
    if (h->on) return;
    /* 0x482ea0(part, 0): the first of the model's textures that is not a .MAP (0x47d2d0 gave it ".tmt") */
    for (int f = 0; f < m->nface && !h->on; f++) {
        const char *n = m->face[f].texture;
        if (!n[0]) continue;
        char file[32];
        snprintf(file, sizeof file, "%s.tmt", n);
        size_t len = 0;
        uint8_t *d = i76fs_read(fs, file, &len);
        if (!d) continue;
        char names[HANDS_FRAMES][9];
        int k = tex_tmt(d, len, names, HANDS_FRAMES);
        free(d);
        if (k <= 0) continue;
        snprintf(h->tex, sizeof h->tex, "%s", n);
        for (int i = 0; i < k && i < HANDS_FRAMES; i++) {
            char low[9];
            for (int c = 0; c < 9; c++) low[c] = (char)(names[i][c] >= 'A' && names[i][c] <= 'Z' ? names[i][c] + 32 : names[i][c]);
            h->frame[h->nframe++] = tex_load(fs, low);
        }
        h->on = 1;
    }
    if (!h->on) return;
    /* the record: +4 .. +0x10 = 0, +0x14 = now, state 0; row 0 frame 0 shown */
    h->state = h->cur = h->target = h->row = h->x10 = 0;
    h->t = now;
    show(h);
}

void hands_free(hands *hs)
{
    if (!hs) return;
    for (int i = 0; i < 2; i++)
        for (int k = 0; k < hs->h[i].nframe; k++) tex_free(hs->h[i].frame[k]);
    memset(hs, 0, sizeof *hs);
}

/* 0x433cb0: out of the window and still */
static int held_out(const hand *h) { return h->on && h->state != 1 && h->row == 0 && h->cur == 5 && h->target == 5; }

/* 0x433a80 / 0x433af0: toward frame 5 / 0 in row 0 (the row set, nothing shown yet) */
static void aim(hand *h, int target)
{
    if (!h->on || h->state != 0) return;
    h->target = target;
    h->x10 = 0;
    h->row = 0;
}

/* 0x4034f0: the look's yaw against a: -1 under, 0 equal, 1 over */
static int yaw_cmp(float yaw, float a) { return yaw < a ? -1 : yaw == a ? 0 : 1; }

void hands_glance(hands *hs, int gstate, float yaw)
{
    if (!hs) return;
    /* 0x482a59 .. 0x482b02: hand 1 by the right glance (state 4) past 0x3f8192c0, hand 2 by the left (state 0) under
     * 0xbf6cce68 */
    if (gstate == 4 && yaw_cmp(yaw, 1.0122910f) == 1) { if (!held_out(&hs->h[0])) aim(&hs->h[0], 5); }
    else if (held_out(&hs->h[0])) aim(&hs->h[0], 0);
    if (gstate == 0 && yaw_cmp(yaw, -0.9250245f) == -1) { if (!held_out(&hs->h[1])) aim(&hs->h[1], 5); }
    else if (held_out(&hs->h[1])) aim(&hs->h[1], 0);
}

void hands_reset(hands *hs)
{
    if (!hs) return;
    for (int i = 0; i < 2; i++) {
        hand *h = &hs->h[i];
        if (!h->on) continue;
        /* 0x4339d0: frame 0 of row 0 shown only when +8, +4, +0xc and +0x10 were all set */
        if (h->target && h->cur && h->row && h->x10) { h->row = 0; h->cur = 0; show(h); }
        h->state = h->cur = h->target = h->row = h->x10 = 0;
    }
}

void hands_tick(hands *hs, float now)
{
    if (!hs) return;
    for (int i = 0; i < 2; i++) {
        hand *h = &hs->h[i];
        if (!h->on || !(now > h->t)) continue;
        int was = h->cur;                          /* ecx: the frame as the call began (0x433d52) */
        while (!(h->t > now)) {
            h->t += 0.1f;
            if (h->target < was && h->cur > 0) h->cur--;
            if (h->target > was && h->cur < 6) h->cur++;
        }
        if (h->row == 0 && h->cur > 5) h->cur = 5;
        if (h->row == 1 && h->target <= was) {
            h->x10 = 0;
            h->row = 0;
            h->cur = h->target = 5;
            h->state = 0;
            show(h);
            continue;
        }
        show(h);
    }
}

tex_image *hands_tex(hands *hs, const char *name)
{
    if (!hs) return NULL;
    for (int i = 0; i < 2; i++)
        if (hs->h[i].on && !strcmp(hs->h[i].tex, name) && hs->h[i].nframe > 0) return hs->h[i].frame[hs->h[i].shown];
    return NULL;
}

/* ---- the hand guns' side (handgun.c) ---- */

static const hand *hk(const hands *hs, int k) { return hs && (k == 1 || k == 2) && hs->h[k - 1].on ? &hs->h[k - 1] : NULL; }

int hands_away(const hands *hs, int k)
{
    /* 0x433c50: no record (+4 clear) 1; state 1 0; row 0 with frame and target 0: 1; else 0 */
    const hand *h = hk(hs, k);
    if (!h) return 1;
    if (h->state == 1) return 0;
    return h->row == 0 && h->cur == 0 && h->target == 0;
}

int hands_out(const hands *hs, int k)
{
    const hand *h = hk(hs, k);   /* 0x433cb0 */
    return h && held_out(h);
}

int hands_state(const hands *hs, int k)
{
    const hand *h = hk(hs, k);   /* 0x433c10: no record 0, else +0 */
    return h ? h->state : 0;
}

void hands_shot(hands *hs, int k, float now)
{
    /* 0x433b70: only from state 0 */
    if (!hk(hs, k)) return;
    hand *h = &hs->h[k - 1];
    if (h->state != 0) return;
    h->state = 1;
    h->x10 = 1;
    h->row = 1;
    h->cur = -1;
    h->target = 2;
    h->t = now - 0.1f;                 /* 0x450f40() - 0.1 (0x4a5dd4) */
    /* 0x47c200(part, tex, 1, 1, 0) then (.., 0, 0, 1): row 1, frame 0 */
    h->shown = 6 < h->nframe ? 6 : h->nframe - 1;
}

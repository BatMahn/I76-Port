/*
 * i76movie.c - vidfx: the cutscenes' looks and fits on the screen (i76movie.h says what and why; all of it is the port's
 * own presentation option). Ported from the MechWarrior 2 port (github.com/BatMahn/MW2-Port, tools/mw2shell.c v2.55:
 * movie_look, movie_rows, movie_frame, movie_present, movie_test_shot - same owner, GPL-2.0-or-later), adapted: the
 * settings come from I76PORT.CFG (i76win.c) instead of mw2port.cfg, the rows' bands run on the game's drawing threads
 * (swr.h's runner) instead of new SDL threads each frame, ORIGINAL stays the port's own texture (not re-drawn on the
 * CPU), the I76 movies are 640 x 480 (the MW2 port's looks only take its 320 x 200 cinematics), and the test hook reads
 * the real drawing back from a target texture instead of re-composing it.
 */
#include "i76movie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "i76win.h"
#include "../src/vidfx.h"

static swr_runner g_run;
static void *g_run_ctx;
void movie_set_runner(swr_runner run, void *ctx) { g_run = run; g_run_ctx = ctx; }

struct movie_view {
    vidfx *v;
    SDL_Texture *mtx;          /* the look's picture (iw x rows), recreated when its size changes */
    double sc;                 /* the picture's scale (1: the window's pixels; stepped down when slow) */
    int slow;                  /* frames running that took more than 60 % of the frame time */
    Uint64 label_until;        /* the V / F label shown until (SDL_GetTicks ms) */
    double last_ms;            /* the last look's drawing time (the test hook) */
    uint8_t *rgb;              /* the look's rows as vidfx draws them (RGB24), before they go to the texture */
    size_t rgb_size;
};

movie_view *movie_view_new(void)
{
    movie_view *mv = calloc(1, sizeof *mv);
    if (mv) mv->sc = 1.0;
    return mv;
}
void movie_view_free(movie_view *mv)
{
    if (!mv) return;
    if (mv->mtx) SDL_DestroyTexture(mv->mtx);
    vidfx_free(mv->v);
    free(mv->rgb);
    free(mv);
}

/* the rows ya .. yb-1 of the prepared frame in bands (the MW2 port's movie_rows, on the runner's threads): each band
 * drawn by vidfx (RGB24, into rgb) and then put in the texture's ARGB8888 rows (out, pitch) by the same thread - an
 * RGB24 texture would be converted by SDL afterwards in one thread (the reason the game's own picture is ARGB8888) */
enum { MAXBANDS = 64 };
typedef struct { vidfx *v; uint8_t *rgb, *out; int iw, pitch, ya, yb, r[MAXBANDS]; } movie_bands;
static void band_job(void *arg, int part, int parts)
{
    movie_bands *b = arg;
    const int a = b->ya + (int)((long long)(b->yb - b->ya) * part / parts), z = b->ya + (int)((long long)(b->yb - b->ya) * (part + 1) / parts);
    const size_t row = (size_t)b->iw * 3;
    uint8_t *rgb = b->rgb + (size_t)(a - b->ya) * row;
    b->r[part] = a < z ? vidfx_rows(b->v, rgb, (int)row, a, z) : 0;
    if (b->r[part]) return;
    for (int y = a; y < z; y++, rgb += row) {
        Uint32 *o = (Uint32 *)(b->out + (size_t)(y - b->ya) * (size_t)b->pitch);
        const uint8_t *p = rgb;
        for (int x = 0; x < b->iw; x++, p += 3) o[x] = 0xff000000u | (Uint32)p[0] << 16 | (Uint32)p[1] << 8 | p[2];
    }
}
/* the source-sized half (vidfx_prepare_part's stages) in bands of source rows, the same way */
typedef struct { vidfx *v; int stage, sh; } movie_stage;
static void stage_job(void *arg, int part, int parts)
{
    const movie_stage *st = arg;
    vidfx_prepare_part(st->v, st->stage, (int)((long long)st->sh * part / parts), (int)((long long)st->sh * (part + 1) / parts));
}
static int band_count(int rows)
{
    int parts = g_run ? 4 * SDL_GetNumLogicalCPUCores() : 1;
    if (getenv("I76_MOVIE_PARTS")) parts = atoi(getenv("I76_MOVIE_PARTS"));   /* TEST ONLY: the band count */
    parts = parts < 1 ? 1 : parts > MAXBANDS ? MAXBANDS : parts;
    if (rows < 16 * parts) parts = rows / 16 > 0 ? rows / 16 : 1;
    return parts;
}
static void run_parts(swr_job job, void *arg, int parts)
{
    if (g_run && parts > 1) g_run(g_run_ctx, job, arg, parts);
    else for (int k = 0; k < parts; k++) job(arg, k, parts);
}
/* the frame m holds in a look at iw x ih, its rows ya .. yb-1 into the texture's pixels (out, pitch) */
static int movie_rows(vidfx *v, const smk *m, int look, int iw, int ih, uint8_t *rgb, uint8_t *out, int pitch, int ya, int yb)
{
    movie_bands b;
    movie_stage st;
    const int sh = smk_height(m), n = vidfx_prepare_begin(v, look, smk_pixels(m), smk_width(m), sh, smk_palette(m), iw, ih);
    int parts, k, r = 0;
    if (n < 0) return -1;
    st.v = v; st.sh = sh;
    for (st.stage = 0; st.stage < n; st.stage++) run_parts(stage_job, &st, band_count(sh));
    parts = band_count(yb - ya);
    b.v = v; b.rgb = rgb; b.iw = iw; b.out = out; b.pitch = pitch; b.ya = ya; b.yb = yb;
    run_parts(band_job, &b, parts);
    for (k = 0; k < parts; k++) if (b.r[k]) r = -1;
    return r;
}

/* a look's frame (the MW2 port's movie_present, less the present): -1 when it can't be drawn (the plain picture then) */
static int draw_look(movie_view *mv, SDL_Renderer *ren, const smk *m, int look, int fit, int w, int h)
{
    const int sw = smk_width(m), sh = smk_height(m);
    int iw, ih, ya, yb, pitch, r;
    vidfx_rect d;
    void *px;
    if (vidfx_geometry(fit, w, h, sw, sh, mv->sc, &d, &iw, &ih, &ya, &yb) != 0) return -1;
    if (!mv->v && !(mv->v = vidfx_new())) return -1;
    if (mv->rgb_size < (size_t)iw * (size_t)(yb - ya) * 3) {
        free(mv->rgb);
        mv->rgb_size = (size_t)iw * (size_t)(yb - ya) * 3;
        if (!(mv->rgb = malloc(mv->rgb_size))) { mv->rgb_size = 0; return -1; }
    }
    if (mv->mtx && (mv->mtx->w != iw || mv->mtx->h != yb - ya)) { SDL_DestroyTexture(mv->mtx); mv->mtx = NULL; }
    if (!mv->mtx) {
        if (!(mv->mtx = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, iw, yb - ya))) return -1;
        SDL_SetTextureScaleMode(mv->mtx, iw == d.w && ih == d.h ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);   /* 1:1, or scaled up */
        SDL_SetTextureBlendMode(mv->mtx, SDL_BLENDMODE_NONE);
    }
    if (!SDL_LockTexture(mv->mtx, NULL, &px, &pitch)) return -1;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    r = movie_rows(mv->v, m, look, iw, ih, mv->rgb, px, pitch, ya, yb);
    const double ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
    SDL_UnlockTexture(mv->mtx);
    if (r != 0) return -1;
    mv->last_ms = ms;
    if (getenv("I76_MOVIE_LOG"))   /* TEST ONLY */
        fprintf(stderr, "movie: look %s fit %s output %dx%d picture %d,%d %dx%d drawn %dx%d rows %d-%d: %.1f ms\n", VIDFX_NAME[look],
                VIDFX_FIT_NAME[fit], w, h, d.x, d.y, d.w, d.h, iw, ih, ya, yb, ms);
    /* slow: drawn smaller for the rest of the movie (the MW2 port's movie_pace) */
    if (ms > 0.6 * smk_frame_ms(m) && mv->sc > 0.5) { if (++mv->slow >= 2) { mv->sc = mv->sc * 0.75 < 0.5 ? 0.5 : mv->sc * 0.75; mv->slow = 0; } }
    else mv->slow = 0;
    const SDL_FRect dst = { (float)d.x, (float)d.y + (float)ya * (float)d.h / (float)ih, (float)d.w, (float)(yb - ya) * (float)d.h / (float)ih };
    SDL_RenderTexture(ren, mv->mtx, NULL, &dst);
    return 0;
}

/* the V / F label: SDL's built-in 8 x 8 font, scaled with the output, top left */
static void draw_label(SDL_Renderer *ren, int h)
{
    int fit, look = win_movie_look(&fit);
    char text[96];
    float k = (float)(h / 360 > 1 ? h / 360 : 1);
    snprintf(text, sizeof text, "%s  %s  (port option: V look, F fit)", VIDFX_LABEL[look], VIDFX_FIT_LABEL[fit]);
    SDL_SetRenderScale(ren, k, k);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderDebugText(ren, 9, 9, text);
    SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
    SDL_RenderDebugText(ren, 8, 8, text);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_SetRenderScale(ren, 1, 1);
}

void movie_view_draw(movie_view *mv, SDL_Renderer *ren, SDL_Texture *tex, const smk *m)
{
    int fit, look = win_movie_look(&fit), w = 0, h = 0, lw = 0, lh = 0;
    SDL_RendererLogicalPresentation lm = SDL_LOGICAL_PRESENTATION_DISABLED;
    const int label = mv && SDL_GetTicks() < mv->label_until;
    if (look == VIDFX_ORIGINAL && fit == VIDFX_FIT_43 && !label) {   /* the default: exactly as before */
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        return;
    }
    SDL_GetRenderLogicalPresentation(ren, &lw, &lh, &lm);
    SDL_SetRenderLogicalPresentation(ren, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_GetCurrentRenderOutputSize(ren, &w, &h);   /* (after: with the presentation on it is the 4:3 part's size) */
    SDL_RenderClear(ren);
    if (!mv || w <= 0 || h <= 0 || look == VIDFX_ORIGINAL || draw_look(mv, ren, m, look, fit, w, h) != 0) {
        if (fit == VIDFX_FIT_43) {   /* the plain picture as before (through the window's presentation) */
            SDL_SetRenderLogicalPresentation(ren, lw, lh, lm);
            SDL_RenderTexture(ren, tex, NULL, NULL);
            SDL_SetRenderLogicalPresentation(ren, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
        } else {   /* the movie's own texture in the fitted rectangle */
            const vidfx_rect d = vidfx_fit_rect(fit, w, h);
            const SDL_FRect dst = { (float)d.x, (float)d.y, (float)d.w, (float)d.h };
            SDL_RenderTexture(ren, tex, NULL, &dst);
        }
    }
    if (label) draw_label(ren, h);
    SDL_SetRenderLogicalPresentation(ren, lw, lh, lm);
}

int movie_view_key(movie_view *mv, SDL_Scancode sc)
{
    int fit, look;
    if (sc != SDL_SCANCODE_V && sc != SDL_SCANCODE_F) return 0;
    win_movie_next(sc == SDL_SCANCODE_F);
    look = win_movie_look(&fit);
    printf("cutscene: %s, %s (videos=%s video_fit=%s)\n", VIDFX_LABEL[look], VIDFX_FIT_LABEL[fit], VIDFX_NAME[look], VIDFX_FIT_NAME[fit]);
    if (mv) { mv->label_until = SDL_GetTicks() + 2000; mv->sc = 1.0; mv->slow = 0; }
    return 1;
}

int movie_test_frame(void)
{
    const char *f = getenv("I76_MOVIE_FRAME");
    return getenv("I76_MOVIE_SHOT") ? (f ? atoi(f) : 0) : -1;
}

int movie_test_shot(movie_view *mv, SDL_Renderer *ren, SDL_Texture *tex, const smk *m)
{
    const char *spec = getenv("I76_MOVIE_SHOT");
    char path[512] = "";
    int w = 0, h = 0, n = 1, fit, look, ok = 0;
    /* I76_MOVIE_KEYS: the V / F keys pressed first ("vvf": two looks on, one fit on) - the label then shows */
    for (const char *k = getenv("I76_MOVIE_KEYS"); k && *k; k++)
        movie_view_key(mv, *k == 'v' || *k == 'V' ? SDL_SCANCODE_V : *k == 'f' || *k == 'F' ? SDL_SCANCODE_F : SDL_SCANCODE_UNKNOWN);
    look = win_movie_look(&fit);
    if (!spec || sscanf(spec, "%dx%d:%511[^:]:%d", &w, &h, path, &n) < 3 || w <= 0 || h <= 0 || w > 8192 || h > 8192) return 0;
    int lw = 0, lh = 0;
    SDL_RendererLogicalPresentation lm = SDL_LOGICAL_PRESENTATION_DISABLED;
    SDL_GetRenderLogicalPresentation(ren, &lw, &lh, &lm);   /* the window's 4:3 presentation, on the target as well */
    SDL_Texture *target = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (target && SDL_SetRenderTarget(ren, target)) {
        double sum = 0, best = 1e9;
        SDL_SetRenderLogicalPresentation(ren, lw, lh, lm);
        double all = 0, best_all = 1e9;
        movie_view_draw(mv, ren, tex, m);   /* once first: the texture made and the tables built, not timed */
        for (int i = 0; i < (n < 1 ? 1 : n); i++) {
            mv->last_ms = 0;
            mv->sc = 1.0;
            const Uint64 t0 = SDL_GetPerformanceCounter();
            movie_view_draw(mv, ren, tex, m);
            const double one = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
            all += one;
            if (one < best_all) best_all = one;
            sum += mv->last_ms;
            if (mv->last_ms < best) best = mv->last_ms;
        }
        SDL_SetRenderLogicalPresentation(ren, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);   /* (else only the 4:3 viewport is read) */
        SDL_Surface *s = SDL_RenderReadPixels(ren, NULL), *c = s ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGB24) : NULL;
        swr_target *t = c && c->w == w && c->h == h ? swr_new(w, h) : NULL;
        if (t) {
            for (int y = 0; y < h; y++) memcpy(t->rgb + (size_t)y * (size_t)w * 3, (const uint8_t *)c->pixels + (size_t)y * (size_t)c->pitch, (size_t)w * 3);
            ok = swr_write_png(t, path) == 0;
            swr_free(t);
        }
        SDL_DestroySurface(c);
        SDL_DestroySurface(s);
        SDL_SetRenderTarget(ren, NULL);
        printf("movie shot %s: %s %s at %dx%d, look drawn in %.1f ms (best %.1f of %d), the whole frame %.1f ms (best %.1f)%s\n", path, VIDFX_NAME[look], VIDFX_FIT_NAME[fit], w, h,
               sum / (n < 1 ? 1 : n), best > 1e8 ? 0.0 : best, n < 1 ? 1 : n, all / (n < 1 ? 1 : n), best_all > 1e8 ? 0.0 : best_all, ok ? "" : " - NOT WRITTEN");
    } else printf("movie shot: no %dx%d target (%s)\n", w, h, SDL_GetError());
    if (target) SDL_DestroyTexture(target);
    return 1;
}

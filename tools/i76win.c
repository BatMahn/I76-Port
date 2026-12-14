/*
 * i76win.c - the game's window for players (i76win.h says what and why; all of it is the port's own).
 */
#include "i76win.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/bookmark.h"
#include "../src/vidfx.h"

static struct {
    char path[1100];
    int w, h, x, y, have_pos, fullscreen, integer_scale;
    int pic_w, pic_h;
    int videos, video_fit;   /* vidfx: the cutscenes' look and fit (VIDFX_*, VIDFX_FIT_*; 0 0 the default) */
    SDL_Window *win;
    SDL_Renderer *ren;
} cfg;

const char *win_cfg_path(void) { return cfg.path; }

/* vidfx: "videos=<look>" or "video_fit=<fit>" (vidfx.h's names; an unknown value is ignored); 1 if it was one */
static int movie_setting(const char *kv)
{
    int k;
    if (!strncmp(kv, "videos=", 7)) {
        if ((k = vidfx_look_named(kv + 7)) >= 0) cfg.videos = k;
        else fprintf(stderr, "videos=%s: not original, smooth, scanlines, crt or crt_curved - ignored\n", kv + 7);
        return 1;
    }
    if (!strncmp(kv, "video_fit=", 10)) {
        if ((k = vidfx_fit_named(kv + 10)) >= 0) cfg.video_fit = k;
        else fprintf(stderr, "video_fit=%s: not 4:3, fill or stretch - ignored\n", kv + 10);
        return 1;
    }
    return 0;
}

void win_load(const char *folder)
{
    if (!folder || !*folder) return;
    bm_path(folder, "I76PORT.CFG", cfg.path, sizeof cfg.path);
    FILE *f = fopen(cfg.path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        int a = 0, b = 0;
        if (line[0] == '#') continue;
        if (sscanf(line, "window=%dx%d", &a, &b) == 2 && a > 0 && b > 0 && a < 65536 && b < 65536) { cfg.w = a; cfg.h = b; }
        else if (sscanf(line, "position=%d,%d", &a, &b) == 2 && a > -65536 && b > -65536 && a < 65536 && b < 65536) { cfg.x = a; cfg.y = b; cfg.have_pos = 1; }
        else if (sscanf(line, "fullscreen=%d", &a) == 1) cfg.fullscreen = a != 0;
        else if (sscanf(line, "integer_scale=%d", &a) == 1) cfg.integer_scale = a != 0;
        else { line[strcspn(line, "\r\n \t")] = 0; movie_setting(line); }   /* vidfx: videos=, video_fit= */
    }
    fclose(f);
}

int win_option(const char *arg)
{
    if (!strcmp(arg, "-fullscreen")) cfg.fullscreen = 1;
    else if (!strcmp(arg, "-windowed")) cfg.fullscreen = 0;
    else if (!strcmp(arg, "-integer")) cfg.integer_scale = 1;
    else if (!strcmp(arg, "-smooth")) cfg.integer_scale = 0;
    else if (!strncmp(arg, "-video", 6) && movie_setting(arg + 1)) return 1;   /* vidfx: -videos=<look>, -video_fit=<fit> */
    else return 0;
    return 1;
}

static void save(void)
{
    if (!cfg.path[0]) return;
    char keep[4096] = "";   /* splash: the launcher's launcher_* lines (tools/i76splash.c) kept when it is the same file */
    FILE *f = fopen(cfg.path, "r");
    if (f) {
        char line[1200];
        while (fgets(line, sizeof line, f))
            if (!strncmp(line, "launcher_", 9) && strlen(keep) + strlen(line) + 2 < sizeof keep) {
                strcat(keep, line);
                if (line[strlen(line) - 1] != '\n') strcat(keep, "\n");
            }
        fclose(f);
    }
    f = fopen(cfg.path, "w");
    if (!f) return;
    fprintf(f, "# Interstate '76 port: the game window (the port's own file - the original has none). Delete it for the defaults.\n");
    if (cfg.w > 0 && cfg.h > 0) fprintf(f, "window=%dx%d\n", cfg.w, cfg.h);
    if (cfg.have_pos) fprintf(f, "position=%d,%d\n", cfg.x, cfg.y);
    fprintf(f, "fullscreen=%d\ninteger_scale=%d\n", cfg.fullscreen, cfg.integer_scale);
    fprintf(f, "videos=%s\nvideo_fit=%s\n", VIDFX_NAME[cfg.videos], VIDFX_FIT_NAME[cfg.video_fit]);   /* vidfx */
    fputs(keep, f);   /* splash */
    fclose(f);
}

/* the picture's scaling for the renderer's present output size */
static void present_mode(void)
{
    int ow = 0, oh = 0;
    if (!cfg.ren) return;
    SDL_GetRenderOutputSize(cfg.ren, &ow, &oh);
    int whole = cfg.integer_scale && ow >= cfg.pic_w && oh >= cfg.pic_h;
    SDL_SetRenderLogicalPresentation(cfg.ren, cfg.pic_w, cfg.pic_h,
                                     whole ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE : SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

/* is (x, y) - a window's top-left - on a display still (a monitor unplugged since)? */
static SDL_DisplayID display_at(int x, int y, int w)
{
    int n = 0;
    SDL_DisplayID *ids = SDL_GetDisplays(&n), found = 0;
    const SDL_Point p = { x + (w < 200 ? w / 2 : 100), y + 16 };   /* a piece of the title bar */
    for (int i = 0; ids && i < n && !found; i++) {
        SDL_Rect r;
        if (SDL_GetDisplayBounds(ids[i], &r) && SDL_PointInRect(&p, &r)) found = ids[i];
    }
    SDL_free(ids);
    return found;
}

SDL_Window *win_open(const char *title, int w, int h, SDL_Renderer **ren)
{
    cfg.pic_w = w;
    cfg.pic_h = h;
    SDL_DisplayID d = cfg.have_pos ? display_at(cfg.x, cfg.y, cfg.w > 0 ? cfg.w : w) : 0;
    if (!d) { cfg.have_pos = 0; d = SDL_GetPrimaryDisplay(); }
    SDL_Rect ub = { 0, 0, 2 * w, 2 * h };
    if (!d || !SDL_GetDisplayUsableBounds(d, &ub) || ub.w < 1 || ub.h < 1) { ub.w = 2 * w; ub.h = 2 * h; }
    if (cfg.w <= 0 || cfg.h <= 0) {
        if (cfg.integer_scale) {
            int k = 1;
            while (w * (k + 1) <= ub.w * 92 / 100 && h * (k + 1) <= ub.h * 92 / 100) k++;
            cfg.w = w * k;
            cfg.h = h * k;
        } else {
            cfg.h = ub.h * 85 / 100;
            cfg.w = cfg.h * w / h;
            if (cfg.w > ub.w * 95 / 100) { cfg.w = ub.w * 95 / 100; cfg.h = cfg.w * h / w; }
        }
    }
    /* never bigger than the display (a size kept from a bigger one), never tiny */
    if (cfg.w > ub.w) cfg.w = ub.w;
    if (cfg.h > ub.h) cfg.h = ub.h;
    if (cfg.w < w / 2) cfg.w = w / 2;
    if (cfg.h < h / 2) cfg.h = h / 2;
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, cfg.have_pos ? cfg.x : (int)SDL_WINDOWPOS_CENTERED_DISPLAY(d));
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, cfg.have_pos ? cfg.y : (int)SDL_WINDOWPOS_CENTERED_DISPLAY(d));
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, cfg.w);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, cfg.h);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true);
    SDL_SetBooleanProperty(p, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, cfg.fullscreen != 0);
    cfg.win = SDL_CreateWindowWithProperties(p);
    SDL_DestroyProperties(p);
    if (!cfg.win) return NULL;
    SDL_SetWindowMinimumSize(cfg.win, w / 2, h / 2);
    cfg.ren = SDL_CreateRenderer(cfg.win, NULL);
    if (!cfg.ren) { SDL_DestroyWindow(cfg.win); cfg.win = NULL; return NULL; }
    present_mode();
    {
        int pw = 0, ph = 0, ww = 0, wh = 0;
        SDL_GetWindowSizeInPixels(cfg.win, &pw, &ph);
        SDL_GetWindowSize(cfg.win, &ww, &wh);
        printf("window: %d x %d (%d x %d pixels)%s%s, settings %s\n", ww, wh, pw, ph, cfg.fullscreen ? ", full screen" : "",
               cfg.integer_scale ? ", whole-multiple scaling" : "", cfg.path[0] ? cfg.path : "not kept");
    }
    *ren = cfg.ren;
    return cfg.win;
}

static void toggle(void)
{
    if (!cfg.win) return;
    int on = (SDL_GetWindowFlags(cfg.win) & SDL_WINDOW_FULLSCREEN) == 0;
    SDL_SetWindowFullscreen(cfg.win, on);   /* the desktop's own mode (no fullscreen mode set): nothing changes resolution */
    cfg.fullscreen = on;
    printf("window: full screen %s\n", on ? "on" : "off");
    save();
}

int win_event(const SDL_Event *e)
{
    if (!cfg.win) return 0;
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN: {
        int alt_enter = (e->key.scancode == SDL_SCANCODE_RETURN || e->key.scancode == SDL_SCANCODE_KP_ENTER) &&
                        (e->key.mod & SDL_KMOD_ALT) && !(e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT));
        int cmd_f = 0;
#ifdef __APPLE__
        cmd_f = e->key.scancode == SDL_SCANCODE_F && (e->key.mod & SDL_KMOD_GUI);
#endif
        if (!alt_enter && !cmd_f) return 0;
        if (!e->key.repeat) toggle();
        return 1;
    }
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_MOVED:
        if (e->window.windowID == SDL_GetWindowID(cfg.win) &&
            !(SDL_GetWindowFlags(cfg.win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
            if (e->type == SDL_EVENT_WINDOW_RESIZED) { cfg.w = e->window.data1; cfg.h = e->window.data2; }
            else { cfg.x = e->window.data1; cfg.y = e->window.data2; cfg.have_pos = 1; }
        }
        return 0;
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: cfg.fullscreen = 1; return 0;   /* macOS's green button too */
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: cfg.fullscreen = 0; return 0;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        present_mode();
        return 0;
    default:
        return 0;
    }
}

int win_picture_point(float wx, float wy, float *x, float *y)
{
    float px = wx, py = wy;
    if (cfg.ren) SDL_RenderCoordinatesFromWindow(cfg.ren, wx, wy, &px, &py);
    int in = px >= 0 && py >= 0 && px < cfg.pic_w && py < cfg.pic_h;
    *x = px < 0 ? 0 : px > cfg.pic_w - 1 ? (float)(cfg.pic_w - 1) : px;
    *y = py < 0 ? 0 : py > cfg.pic_h - 1 ? (float)(cfg.pic_h - 1) : py;
    return in;
}

void win_mission_cursor(int in_mission)
{
    if (in_mission) SDL_HideCursor();
    else SDL_ShowCursor();
}

void win_close(void)
{
    if (cfg.win) {
        SDL_WindowFlags fl = SDL_GetWindowFlags(cfg.win);
        cfg.fullscreen = (fl & SDL_WINDOW_FULLSCREEN) != 0;
        if (!(fl & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
            int w = 0, h = 0, x = 0, y = 0;
            if (SDL_GetWindowSize(cfg.win, &w, &h) && w > 0 && h > 0) { cfg.w = w; cfg.h = h; }
            if (SDL_GetWindowPosition(cfg.win, &x, &y)) { cfg.x = x; cfg.y = y; cfg.have_pos = 1; }
        }
    }
    save();
    cfg.win = NULL;
    cfg.ren = NULL;
}

/* vidfx: the cutscenes' look and fit (i76win.h) */
int win_movie_look(int *fit)
{
    if (fit) *fit = cfg.video_fit;
    return cfg.videos;
}
void win_movie_next(int which)
{
    if (which) cfg.video_fit = (cfg.video_fit + 1) % VIDFX_FIT_COUNT;
    else cfg.videos = (cfg.videos + 1) % VIDFX_COUNT;
    save();
}

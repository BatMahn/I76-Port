/*
 * wintest - i76win.c's check, headless (SDL's offscreen driver): the settings file read and written, the default
 * size, the 4:3 picture with black bars in a wide and a tall window, whole-multiple scaling, the mouse through the bars
 * and the full-screen key. Not built by "all":
 *   cc -std=c99 -Wall -Wextra $(pkg-config --cflags sdl3) -o build/wintest tools/wintest.c tools/i76win.c src/bookmark.c src/vidfx.c $(pkg-config --libs sdl3) -lm
 *   SDL_VIDEO_DRIVER=offscreen build/wintest /tmp/somefolder
 */
#include "i76win.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* draw a frame and the picture's box in output pixels (where SDL's logical presentation puts the 640 x 480) */
static void white_box(SDL_Renderer *ren, SDL_Texture *tex, int *x0, int *y0, int *x1, int *y1, int *ow, int *oh)
{
    SDL_FRect r = { 0, 0, 0, 0 };
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderTexture(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
    SDL_GetRenderOutputSize(ren, ow, oh);
    SDL_GetRenderLogicalPresentationRect(ren, &r);
    *x0 = (int)(r.x + 0.5f);
    *y0 = (int)(r.y + 0.5f);
    *x1 = (int)(r.x + r.w + 0.5f) - 1;
    *y1 = (int)(r.y + r.h + 0.5f) - 1;
}

static void pump(void)
{
    SDL_Event e;
    SDL_PumpEvents();
    while (SDL_PollEvent(&e)) win_event(&e);
}

int main(int argc, char **argv)
{
    const char *folder = argc > 1 ? argv[1] : "/tmp";
    char path[1100];
    snprintf(path, sizeof path, "%s/I76PORT.CFG", folder);
    remove(path);
    if (!SDL_Init(SDL_INIT_VIDEO)) { printf("SDL: %s\n", SDL_GetError()); return 1; }
    SDL_Rect ub;
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &ub);
    printf("display usable %d x %d\n", ub.w, ub.h);

    /* 1: no file - the default size, 4:3 at 85 % of the height */
    win_load(folder);
    SDL_Renderer *ren = NULL;
    SDL_Window *win = win_open("wintest", 640, 480, &ren);
    CHECK(win && ren, "window: %s", SDL_GetError());
    if (!win) return 1;
    int w = 0, h = 0;
    SDL_GetWindowSize(win, &w, &h);
    CHECK(h == ub.h * 85 / 100 && w == h * 4 / 3, "default size %d x %d", w, h);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 640, 480);
    static Uint32 white[640 * 480];
    for (int i = 0; i < 640 * 480; i++) white[i] = 0xffffffffu;
    SDL_UpdateTexture(tex, NULL, white, 640 * 4);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);

    /* 2: a wide window - bars left and right, the picture 4:3 and centred */
    SDL_SetWindowSize(win, 1000, 500);
    SDL_SyncWindow(win);
    pump();
    int x0, y0, x1, y1, ow, oh;
    white_box(ren, tex, &x0, &y0, &x1, &y1, &ow, &oh);
    int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    printf("wide %d x %d: picture %d,%d %d x %d\n", ow, oh, x0, y0, bw, bh);
    CHECK(bh == oh && abs(bw * 3 - bh * 4) <= 4 && abs(x0 - (ow - x1 - 1)) <= 1, "wide window letterbox");
    float px, py;
    CHECK(!win_picture_point(10, 250, &px, &py) && px == 0, "a point on the left bar is off the picture (%g)", px);
    CHECK(win_picture_point(500, 250, &px, &py) && (int)px == 320 && (int)py == 240, "the centre is 320,240 (%g, %g)", px, py);

    /* 3: a tall window - bars above and below */
    SDL_SetWindowSize(win, 600, 700);
    SDL_SyncWindow(win);
    pump();
    white_box(ren, tex, &x0, &y0, &x1, &y1, &ow, &oh);
    bw = x1 - x0 + 1;
    bh = y1 - y0 + 1;
    printf("tall %d x %d: picture %d,%d %d x %d\n", ow, oh, x0, y0, bw, bh);
    CHECK(bw == ow && abs(bw * 3 - bh * 4) <= 4 && abs(y0 - (oh - y1 - 1)) <= 1, "tall window letterbox");

    /* 4: whole-multiple scaling: 1000 x 700 shows 640 x 480 at 1x (2x needs a display over 960 high: not offscreen's) */
    win_option("-integer");
    SDL_SetWindowSize(win, 1000, 700);
    SDL_SyncWindow(win);
    pump();
    { SDL_Event e; memset(&e, 0, sizeof e); e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED; win_event(&e); }
    white_box(ren, tex, &x0, &y0, &x1, &y1, &ow, &oh);
    printf("integer %d x %d: picture %d x %d\n", ow, oh, x1 - x0 + 1, y1 - y0 + 1);
    CHECK(x1 - x0 + 1 == 640 && y1 - y0 + 1 == 480, "integer scaling at 1x");
    /* smaller than 1x: letterboxed instead of cut */
    SDL_SetWindowSize(win, 400, 300);
    SDL_SyncWindow(win);
    pump();
    { SDL_Event e; memset(&e, 0, sizeof e); e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED; win_event(&e); }
    white_box(ren, tex, &x0, &y0, &x1, &y1, &ow, &oh);
    printf("integer %d x %d: picture %d x %d\n", ow, oh, x1 - x0 + 1, y1 - y0 + 1);
    CHECK(x1 - x0 + 1 == ow && y1 - y0 + 1 == oh, "below 1x the picture fits the window");

    /* 5: the full-screen keys: Alt+Enter toggles and is kept from the game; Enter alone and Ctrl+Alt+Enter are not it */
    SDL_SetWindowSize(win, 800, 600);
    SDL_SyncWindow(win);
    pump();
    SDL_Event k;
    memset(&k, 0, sizeof k);
    k.type = SDL_EVENT_KEY_DOWN;
    k.key.scancode = SDL_SCANCODE_RETURN;
    CHECK(!win_event(&k), "Enter alone goes to the game");
    k.key.mod = SDL_KMOD_LALT | SDL_KMOD_LCTRL;
    CHECK(!win_event(&k), "Ctrl+Alt+Enter goes to the game");
    k.key.mod = SDL_KMOD_LALT;
    CHECK(win_event(&k), "Alt+Enter is the window's");
    SDL_SyncWindow(win);
    pump();
    CHECK((SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) != 0, "Alt+Enter: full screen");
    k.key.scancode = SDL_SCANCODE_F11;
    k.key.mod = 0;
    CHECK(!win_event(&k), "F11 (PRESET_VIEW_5) goes to the game");
    win_close();

    /* 6: the file as written, then read back */
    FILE *f = fopen(path, "r");
    char text[512] = "";
    if (f) { size_t n = fread(text, 1, sizeof text - 1, f); text[n] = 0; fclose(f); }
    printf("--- %s\n%s---\n", path, text);
    CHECK(strstr(text, "window=800x600") && strstr(text, "fullscreen=1") && strstr(text, "integer_scale=1"), "the file");
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    win_load(folder);
    win_option("-windowed");
    win = win_open("wintest 2", 640, 480, &ren);
    SDL_GetWindowSize(win, &w, &h);
    CHECK(w == 800 && h == 600 && !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN), "read back: %d x %d", w, h);
    win_close();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf("%s (%d failed)\n", fails ? "FAILED" : "all passed", fails);
    return fails != 0;
}

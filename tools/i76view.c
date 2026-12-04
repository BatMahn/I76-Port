/*
 * i76view - fly around an Interstate '76 mission. The first interactive build of the port: the world, the objects
 * and the roads as the loaders read them, drawn by the reference software rasteriser (src/swr.c) into an SDL3
 * window. No simulation yet.
 *
 *   i76view <gamedir> [mission]          (default t01)
 *
 * W A S D move, mouse looks (click to capture, Esc releases), Space / C up and down, Shift faster, G drops the
 * camera to driving height, [ ] previous / next mission object, P prints the camera, F12 saves a PNG, Q quits.
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/scene.h"

#define PI 3.14159265f

int main(int argc, char **argv)
{
    char err[300] = "";
    if (argc < 2) { fprintf(stderr, "usage: i76view <gamedir> [mission]\n"); return 2; }
    i76fs *fs = i76fs_open(argv[1], err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 1; }
    msn_mission *m = msn_load(fs, argc > 2 ? argv[2] : "t01", err, sizeof err);
    if (!m) { fprintf(stderr, "%s\n", err); return 1; }
    scene *sc = scene_new(fs, m);
    int failed = scene_add_mission_objects(sc);
    printf("%s: %d objects, %d models, %d definitions failed\n", m->name, m->nobject, scene_models(sc), failed);

    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    const int W = 640, H = 400;   /* the picture; the window scales it */
    SDL_Window *win = SDL_CreateWindow("Interstate '76 port - world viewer", W * 2, H * 2, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, NULL) : NULL;
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    swr_target *t = swr_new(W, H);
    swr_camera cam = { .focal = 1.2f, .znear = 0.2f };

    int object = -1;
    float pos[3] = { 0, 0, 0 }, yaw = 0, pitch = -0.1f;
    for (int i = 0; i < m->nobject && object < 0; i++)
        if (msn_is_vehicle(m->object[i].cls) && strcmp(m->object[i].name, "spawn") && strcmp(m->object[i].name, "regen")) object = i;
    if (object < 0 && m->nobject) object = 0;
#define GO_TO_OBJECT() do { if (object >= 0) { const msn_object *o = &m->object[object]; yaw = atan2f(o->fwd[0], o->fwd[2]); \
        pos[0] = o->pos[0] - sinf(yaw) * 14; pos[2] = o->pos[2] - cosf(yaw) * 14; pos[1] = msn_height(m, pos[0], pos[2]) + 4; \
        printf("object %d: %s (class %u)\n", object, o->name, o->cls); } } while (0)
    GO_TO_OBJECT();

    int running = 1, captured = 0, shot = 0;
    Uint64 last = SDL_GetTicksNS();
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = 0;
            else if (e.type == SDL_EVENT_KEY_DOWN) {
                const SDL_Keycode k = e.key.key;
                if (k == SDLK_Q) running = 0;
                else if (k == SDLK_ESCAPE) { captured = 0; SDL_SetWindowRelativeMouseMode(win, false); }
                else if (k == SDLK_G) pos[1] = msn_height(m, pos[0], pos[2]) + 1.2f;
                else if (k == SDLK_P) printf("camera %.1f %.1f %.1f yaw %.1f pitch %.1f\n", pos[0], pos[1], pos[2], yaw * 180 / PI, pitch * 180 / PI);
                else if (k == SDLK_F12) shot = 1;
                else if ((k == SDLK_LEFTBRACKET || k == SDLK_RIGHTBRACKET) && m->nobject) {
                    object = (object + (k == SDLK_RIGHTBRACKET ? 1 : m->nobject - 1)) % m->nobject;
                    GO_TO_OBJECT();
                }
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                captured = 1;
                SDL_SetWindowRelativeMouseMode(win, true);
            } else if (e.type == SDL_EVENT_MOUSE_MOTION && captured) {
                yaw += e.motion.xrel * 0.003f;
                pitch -= e.motion.yrel * 0.003f;
                if (pitch > 1.5f) pitch = 1.5f;
                if (pitch < -1.5f) pitch = -1.5f;
            }
        }
        const Uint64 now = SDL_GetTicksNS();
        float dt = (float)(now - last) / 1e9f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        const bool *ks = SDL_GetKeyboardState(NULL);
        float speed = (ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT] ? 200.0f : 30.0f) * dt;
        float fwd = (float)(ks[SDL_SCANCODE_W] - ks[SDL_SCANCODE_S]), side = (float)(ks[SDL_SCANCODE_D] - ks[SDL_SCANCODE_A]);
        pos[0] += (sinf(yaw) * fwd + cosf(yaw) * side) * speed;
        pos[2] += (cosf(yaw) * fwd - sinf(yaw) * side) * speed;
        pos[1] += (float)(ks[SDL_SCANCODE_SPACE] - ks[SDL_SCANCODE_C]) * speed;
        float ground = msn_height(m, pos[0], pos[2]) + 0.5f;
        if (pos[1] < ground) pos[1] = ground;

        static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
        {
            uint8_t haze[3];
            if (!scene_sky_colour(sc, haze)) swr_clear(t, haze, haze);
            else swr_clear(t, sky_top, sky_low);
        }
        swr_look(&cam, pos, yaw, pitch);
        scene_draw(sc, t, &cam, 700.0f);
        if (shot) { shot = 0; printf("i76view.png %s\n", swr_write_png(t, "i76view.png") ? "not written" : "written"); }
        SDL_UpdateTexture(tex, NULL, t->rgb, W * 3);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
    }
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    swr_free(t);
    scene_free(sc);
    msn_free(m);
    i76fs_close(fs);
    return 0;
}

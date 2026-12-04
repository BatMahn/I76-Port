/*
 * i76 - the port's game executable, as far as it goes: a mission loads, its script runs, and the player's car
 * drives through the world on stand-in physics (src/game.h says what is and is not from the original).
 *
 *   i76 [gamedir] [mission] [-nomovies]     (default t01; the mission's intro cutscene plays first if its file is
 *                                           in the game folder's CUTSCENE or SMK folder - any key skips it)
 *   i76 [gamedir] -movie introf01.smk       just play a cutscene
 *
 * Without a game folder argument it looks for I76_DIR, then a folder called I76-game (find_game; FOLDER_SETUP.md).
 *
 * Keys are the original INPUT.MAP's defaults where the port has the function: Up / Down throttle and brake-reverse,
 * Left / Right steer, Z emergency brake, . and , shift the gear selector up and down, Tab reverses direction,
 * N notepad, M map (INPUT.MAP's show_notepad / show_map; the game waits while either is up, as the original's
 * 0x41e950 / 0x44f7f0 change its state). Also F12 saves a PNG and Esc quits. The gauges are the original's (hud.h);
 * the script's messages also go to the console.
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"
#include "../src/hud.h"
#include "../src/smk.h"

/* the port's fixed game tick (ASSUMPTIONS.md: the original has none; 30 Hz is the rate its weapons and AI were
 * checked against in the harness) */
#define SIM_STEP (1.0f / 30.0f)
#ifndef I76_VERSION
#define I76_VERSION "dev"
#endif

static void notepad(const game *g)
{
    printf("--- notepad ---\n");
    for (int i = 0; i < g->nobjective; i++) {
        int st = g->objective_state[i];
        if (st & OBJ_HIDDEN) continue;
        printf(" [%c] %s\n", st & OBJ_SUCCEEDED ? 'x' : st & OBJ_FAILED ? '!' : ' ', g->objective[i]);
    }
}

/* a Smacker cutscene, full window, with its sound; any key or click skips it. Returns 0 if the window was closed */
static int play_movie(i76fs *fs, const char *name, SDL_Renderer *ren, SDL_AudioStream *audio)
{
    size_t len = 0;
    uint8_t *d = i76fs_read(fs, name, &len);
    smk *m = d ? smk_open_owned(d, len) : NULL;
    if (!m) return 1;
    int w = smk_width(m), h = smk_height(m), frames = smk_frames(m), alive = 1, skip = 0;
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, w, h);
    uint8_t *rgb = malloc((size_t)w * (size_t)h * 3);
    int16_t *pcm = NULL;
    size_t samples = 0;
    int rate = 0, chans = 0;
    SDL_AudioStream *track = NULL;
    if (audio && !smk_audio(m, &pcm, &samples, &rate, &chans) && samples) {
        const SDL_AudioSpec spec = { SDL_AUDIO_S16, chans, rate };
        track = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
        if (track) {
            SDL_PutAudioStreamData(track, pcm, (int)(samples * sizeof *pcm));
            SDL_ResumeAudioStreamDevice(track);
        }
    }
    const Uint64 start = SDL_GetTicksNS();
    for (int f = 0; tex && rgb && f < frames && alive && !skip; f++) {
        if (smk_next(m) < 0) break;
        const uint8_t *p = smk_pixels(m);
        const uint8_t (*pal)[3] = smk_palette(m);
        for (int i = 0; i < w * h; i++) memcpy(rgb + (size_t)i * 3, pal[p[i]], 3);
        SDL_UpdateTexture(tex, NULL, rgb, w * 3);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        /* hold the frame until its time, watching for a skip */
        const Uint64 due = start + (Uint64)((double)(f + 1) * smk_frame_ms(m) * 1e6);
        do {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT) alive = 0;
                else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) skip = 1;
            }
            if (SDL_GetTicksNS() < due) SDL_Delay(1);
        } while (alive && !skip && SDL_GetTicksNS() < due);
    }
    if (track) SDL_DestroyAudioStream(track);
    if (tex) SDL_DestroyTexture(tex);
    free(pcm);
    free(rgb);
    smk_close(m);
    return alive;
}

/* the game folder: the first argument when it is one, else I76_DIR, else a folder called I76-game in the current
 * folder, beside the program, beside the macOS app bundle, in the home folder or in Documents */
static i76fs *find_game(const char *arg, char *used, size_t usedn, char *err, size_t errn)
{
    char cand[8][1024];
    int n = 0;
    if (arg) snprintf(cand[n++], sizeof cand[0], "%s", arg);
    if (getenv("I76_DIR")) snprintf(cand[n++], sizeof cand[0], "%s", getenv("I76_DIR"));
    snprintf(cand[n++], sizeof cand[0], "I76-game");
    const char *base = SDL_GetBasePath();   /* ends with a separator; a .app's Contents/Resources/ */
    if (base) {
        snprintf(cand[n++], sizeof cand[0], "%sI76-game", base);
        snprintf(cand[n++], sizeof cand[0], "%s../../../I76-game", base);
    }
    const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME), *docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    if (home) snprintf(cand[n++], sizeof cand[0], "%sI76-game", home);
    if (docs) snprintf(cand[n++], sizeof cand[0], "%sI76-game", docs);
    for (int i = 0; i < n; i++) {
        i76fs *fs = i76fs_open(cand[i], err, errn);
        if (fs) { snprintf(used, usedn, "%.1000s", cand[i]); return fs; }
        if (i == 0 && arg) fprintf(stderr, "%s: %s\n", arg, err);
    }
    snprintf(err, errn, "The Interstate '76 game folder was not found.\n\nPut your copy of the game (the folder holding "
             "I76.ZFS - see FOLDER_SETUP.md) in a folder called I76-game beside the program or in your home folder, "
             "set I76_DIR to it, or give its path as the first argument.");
    return NULL;
}

int main(int argc, char **argv)
{
    char err[600] = "", used[1024];
    int movies = 1, first = 1;
    const char *mission = "t01", *movie = NULL;
    if (argc > 1 && !strcmp(argv[1], "-h")) {
        fprintf(stderr, "usage: i76 [gamedir] [mission] [-nomovies]\n       i76 [gamedir] -movie <file.smk>\n");
        return 2;
    }
    /* the first argument is the game folder when it is not an option and opens as one */
    const char *arg = argc > 1 && argv[1][0] != '-' ? argv[1] : NULL;
    i76fs *fs = NULL;
    if (arg) {
        fs = i76fs_open(arg, err, sizeof err);
        if (fs) { snprintf(used, sizeof used, "%s", arg); first = 2; }
        else if (strchr(arg, '/') || strchr(arg, '\\')) { fprintf(stderr, "%s: %s\n", arg, err); }
    }
    if (!fs) fs = find_game(NULL, used, sizeof used, err, sizeof err);
    if (!fs) {
        fprintf(stderr, "%s\n", err);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Interstate '76 port", err, NULL);
        return 1;
    }
    printf("Interstate '76 port %s - game folder: %s\n", I76_VERSION, used);
    for (int i = first; i < argc; i++) {
        if (!strncmp(argv[i], "-psn", 4)) continue;   /* macOS Finder's process serial number */
        if (!strcmp(argv[i], "-nomovies")) movies = 0;
        else if (!strcmp(argv[i], "-movie") && i + 1 < argc) movie = argv[++i];
        else mission = argv[i];
    }
    game *g = game_new(fs, mission, err, sizeof err);
    if (!g) { fprintf(stderr, "%s\n", err); return 1; }
    if (g->player < 0) printf("%s has no player vehicle: nothing to drive\n", g->msn->name);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    const int W = 640, H = 480;   /* the original's 640 x 480 layout (hud.c) */
    SDL_Window *win = SDL_CreateWindow("Interstate '76 port", W * 2, H * 2, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, NULL) : NULL;
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    swr_target *t = swr_new(W, H);
    /* sound: 22,050 Hz 16-bit stereo, pushed a little ahead of the picture; the game goes on without it if it fails */
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 22050 };
    SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (audio) SDL_ResumeAudioStreamDevice(audio);
    else fprintf(stderr, "no sound: %s\n", SDL_GetError());

    int running = 1, shot = 0, pressed[3] = { 0, 0, 0 }, show_notepad = 0, any_key = 0, screen = HUD_DRIVING;
    hud *hd = hud_new(g);
    /* -movie: just that file. Otherwise the mission's own intro (WRLD names it), when the file is there */
    if (movie) {
        play_movie(fs, movie, ren, audio);
        running = 0;
    } else if (movies && g->msn->intro[0] && strcmp(g->msn->intro, "null")) {
        running = play_movie(fs, g->msn->intro, ren, audio);
    }
    unsigned seen = 0;
    Uint64 last = SDL_GetTicksNS();
    float acc = 0.0f;
    int shown_q = -1;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = 0;
            else if (e.type == SDL_EVENT_KEY_DOWN) {
                any_key = 1;
                if (e.key.key == SDLK_ESCAPE) running = 0;
                else if (e.key.key == SDLK_N) { show_notepad = !show_notepad; if (show_notepad) notepad(g); screen = show_notepad ? HUD_NOTEPAD : HUD_DRIVING; }
                else if (e.key.key == 'm') {   /* SDLK_M */ screen = screen == HUD_MAP ? HUD_DRIVING : HUD_MAP; show_notepad = 0; }
                else if (e.key.key == SDLK_F12) shot = 1;
                else if (e.key.key == SDLK_PERIOD) pressed[0] = 1;
                else if (e.key.key == SDLK_COMMA) pressed[1] = 1;
                else if (e.key.key == SDLK_TAB) pressed[2] = 1;
            }
        }
        const Uint64 now = SDL_GetTicksNS();
        float dt = (float)(now - last) / 1e9f;
        last = now;
        /* the original steps its logic once per drawn frame with dt from GetTickCount (0x450fa0) and has no frame
         * limiter, so its game speed drifts with the CPU (many behaviours are per frame, not per second - see
         * docs/DECOMP.md "frame timing"). The port runs the game in fixed SIM_STEP ticks instead, as many as the
         * real time calls for, and draws as fast as the display goes. */
        if (dt > 0.25f) dt = 0.25f;
        if (screen == HUD_DRIVING) acc += dt;
        else any_key = pressed[0] = pressed[1] = pressed[2] = 0;   /* keys on the map / notepad are theirs */
        const bool *ks = SDL_GetKeyboardState(NULL);
        game_input in = { 0 };
        in.up = ks[SDL_SCANCODE_UP];
        in.down = ks[SDL_SCANCODE_DOWN];
        in.right = ks[SDL_SCANCODE_RIGHT];
        in.left = ks[SDL_SCANCODE_LEFT];
        in.ebrake = ks[SDL_SCANCODE_Z];
        /* the port's fire keys (the original's INPUT.MAP weapon groups are not rebuilt): 1 - 5 one weapon each,
         * space all of them */
        in.fire = 0;
        for (int k = 0; k < 5; k++)
            if (ks[SDL_SCANCODE_1 + k]) in.fire |= 1u << k;
        if (ks[SDL_SCANCODE_SPACE]) in.fire = ~0u;
        in.shift_up = pressed[0];
        in.shift_down = pressed[1];
        in.reverse = pressed[2];
        in.any_key = any_key;
        while (screen == HUD_DRIVING && acc >= SIM_STEP) {
            game_tick(g, &in, SIM_STEP);
            hud_tick(hd, g);
            acc -= SIM_STEP;
            /* one-shot keys go to the first tick only; a frame with no tick keeps them for the next one */
            in.shift_up = in.shift_down = in.reverse = 0;
            in.any_key = 0;
            any_key = 0;
            pressed[0] = pressed[1] = pressed[2] = 0;
        }
        if (audio) {
            /* keep about a tenth of a second queued */
            int queued = SDL_GetAudioStreamQueued(audio) / 4, want = 2205 - queued;
            int16_t pcm[2205 * 2];
            if (want > 0) {
                snd_mix(g->sound, pcm, want);
                SDL_PutAudioStreamData(audio, pcm, want * 4);
            }
        }

        int fresh = seen != g->log_total;
        for (; seen < g->log_total; seen++) {
            unsigned back = g->log_total - seen;
            if (back <= (unsigned)g->nlog) printf("[%6.1f] %s\n", g->time, g->log[g->nlog - (int)back]);
        }
        if (fresh || (int)(g->time * 4) != shown_q) {
            shown_q = (int)(g->time * 4);
            char title[200];
            snprintf(title, sizeof title, "Interstate '76 port - %s - %3.0f mph - %s", g->msn->name,
                     g->player >= 0 ? g->ent[g->player].car.engine.mph : 0.0f, g->nlog ? g->log[g->nlog - 1] : "");
            SDL_SetWindowTitle(win, title);
        }

        static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
        swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
        {
            uint8_t haze[3];
            if (!scene_sky_colour(g->scn, haze)) swr_clear(t, haze, haze);
            else swr_clear(t, sky_top, sky_low);
        }
        game_camera(g, &cam, 11.0f, 3.5f);
        scene_draw(g->scn, t, &cam, 700.0f);
        hud_draw(hd, g, t, screen);   /* game_hud when the art is missing */
        if (shot) { shot = 0; printf("i76.png %s\n", swr_write_png(t, "i76.png") ? "not written" : "written"); }
        SDL_UpdateTexture(tex, NULL, t->rgb, W * 3);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        if (g->ended) { SDL_Delay(3000); running = 0; }
    }
    notepad(g);
    if (audio) SDL_DestroyAudioStream(audio);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    swr_free(t);
    hud_free(hd);
    game_free(g);
    i76fs_close(fs);
    return 0;
}

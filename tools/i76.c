/*
 * i76 - the port's game executable, as far as it goes: a mission loads, its script runs, and the player's car
 * drives through the world on stand-in physics (src/game.h says what is and is not from the original).
 *
 *   i76 [gamedir] [mission] [-nomovies]     (default t01; the mission's intro cutscene plays first if its file is
 *                                           in the game folder's CUTSCENE or SMK folder - any key skips it)
 *   i76 [gamedir] -movie introf01.smk       just play a cutscene
 *   i76 [gamedir] [-missionselect]          no mission named: the original's menu shell first (src/shell.h) - its
 *                                           main menu, the mission chosen there, back to the menu when it ends;
 *                                           -missionselect: NEW TRIP opens the developers' mission list
 *
 * Without a game folder argument it looks for I76_DIR, then a folder called I76-game (find_game; FOLDER_SETUP.md).
 *
 * The controls are the game folder's INPUT.MAP, read and run as the original does (src/input.h): the keyboard,
 * the mouse and up to four joysticks / gamepads are reported in the original's channel terms and the map's
 * functions drive the game - throttle_up / throttle_down / steer_right / steer_left / e_brake, shift_up /
 * shift_down / reverse_direction, the weapons (weapon_fire, weapon_cycle, weapon_link, hardpoint1_fire ..
 * hardpoint5_fire: src/wgroup.h), show_notepad and show_map (the game waits while either is up, as the original's
 * 0x41e950 / 0x44f7f0 change its state), and the analog throttle and steer. GAMEKEY.MAP's game keys: MAIN_MENU
 * (Esc) quits, PAUSE_GAME (Pause) pauses, SAVE_SCREEN (Ctrl+P) and F12 save a PNG; the others are named on the
 * console. The gauges are the original's (hud.h); the script's messages also go to the console.
 *
 * NOTE: in the original's key names "UpArrow", "Home" ... are the KEYPAD's keys and "GreyUpArrow" ... the separate
 * arrow block's (0x4810e0 with the scan-code table 0x4e9090), so the shipped INPUT.MAP drives on the keypad and
 * looks around on the arrow block. The port swaps the two blocks by default (driving on the arrow keys, for
 * keyboards without a keypad); -keypad keeps the original's layout.
 *
 * Gamepads (SDL3's gamepad API) are the original's joysticks: left stick Y / X = "Down/Up" / "Left/Right", right
 * stick Y / X = "Throttle" / "Rudder", the triggers "5thAxis" / "6thAxis", South / East / West / North =
 * "Button1" - "Button4", the shoulders "Button5" / "Button6", Back / Start "Button7" / "Button8", the stick clicks
 * "Button9" / "Button10", the d-pad the hat. Other joysticks: axis 0 "Left/Right", 1 "Down/Up", 2 - 5 the rest,
 * button k "Button<k+1>", hat 0. The shipped INPUT.MAP's joystick entries then give throttle and steer on the
 * left stick, weapon_fire on South and weapon_cycle on East.
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"
#include "../src/melee.h"
#include "../src/dash.h"
#include "../src/hud.h"
#include "../src/input.h"
#include "../src/shell.h"
#include "../src/radar.h"
#include "../src/special.h"
#include "../src/smk.h"
#include "../src/bookmark.h"
#include "../src/scene.h"
#include "../src/sfx.h"

/* the port's fixed game tick (ASSUMPTIONS.md: the original has none; 30 Hz is the rate its weapons and AI were
 * checked against in the harness) */
#define SIM_STEP (1.0f / 30.0f)
/* perf: at most this many ticks between two drawn frames - a machine too slow for real time plays slower instead of
 * falling further behind (the time it could not catch up is let go) */
#define MAX_TICKS 4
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

/* perf: a 640 x 480 RGB picture onto the window's texture (ARGB8888, which every SDL renderer takes as it is: an RGB24
 * texture is converted by SDL into a copy first), then shown */
static void show_rgb(SDL_Renderer *ren, SDL_Texture *tex, const uint8_t *rgb, int w, int h)
{
    void *pixels = NULL;
    int pitch = 0;
    if (SDL_LockTexture(tex, NULL, &pixels, &pitch)) {
        for (int y = 0; y < h; y++) {
            Uint32 *o = (Uint32 *)((Uint8 *)pixels + (size_t)y * (size_t)pitch);
            const uint8_t *p = rgb + (size_t)y * (size_t)w * 3;
            for (int x = 0; x < w; x++, p += 3) o[x] = 0xff000000u | (Uint32)p[0] << 16 | (Uint32)p[1] << 8 | p[2];
        }
        SDL_UnlockTexture(tex);
    }
    SDL_RenderClear(ren);
    SDL_RenderTexture(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
}

/* perf: scene_draw's drawing (swr.h's batch) shared out over the processor's cores - every pixel gets the same
 * operations in the same order whatever the number of threads, so the picture is the one a single thread draws.
 * I76_THREADS=n sets the number of threads (1: none besides the game's own) */
static struct {
    SDL_Thread *th[15];
    int n, gen, busy, next, parts, quit;
    SDL_Mutex *mu;
    SDL_Condition *go, *done;
    swr_job job;
    void *arg;
} pool;
static void pool_parts(void)
{
    for (;;) {
        SDL_LockMutex(pool.mu);
        int k = pool.next < pool.parts ? pool.next++ : -1;
        SDL_UnlockMutex(pool.mu);
        if (k < 0) return;
        pool.job(pool.arg, k, pool.parts);
    }
}
static int SDLCALL pool_main(void *unused)
{
    (void)unused;
    int seen = 0;
    for (;;) {
        SDL_LockMutex(pool.mu);
        while (pool.gen == seen && !pool.quit) SDL_WaitCondition(pool.go, pool.mu);
        int quit = pool.quit;
        seen = pool.gen;
        SDL_UnlockMutex(pool.mu);
        if (quit) return 0;
        pool_parts();
        SDL_LockMutex(pool.mu);
        if (--pool.busy == 0) SDL_SignalCondition(pool.done);
        SDL_UnlockMutex(pool.mu);
    }
}
static void pool_run(void *ctx, swr_job job, void *arg, int parts)
{
    (void)ctx;
    SDL_LockMutex(pool.mu);
    pool.job = job;
    pool.arg = arg;
    pool.parts = parts;
    pool.next = 0;
    pool.busy = pool.n;
    pool.gen++;
    SDL_BroadcastCondition(pool.go);
    SDL_UnlockMutex(pool.mu);
    pool_parts();   /* this thread takes parts too */
    SDL_LockMutex(pool.mu);
    while (pool.busy) SDL_WaitCondition(pool.done, pool.mu);
    SDL_UnlockMutex(pool.mu);
}
static void pool_start(void)
{
    int n = SDL_GetNumLogicalCPUCores();
    if (getenv("I76_THREADS")) n = atoi(getenv("I76_THREADS"));
    n = n > 8 ? 8 : n;   /* the picture is small: more threads gain little */
    if (n < 2 || !(pool.mu = SDL_CreateMutex()) || !(pool.go = SDL_CreateCondition()) || !(pool.done = SDL_CreateCondition())) return;
    for (int i = 0; i < n - 1; i++) {
        pool.th[pool.n] = SDL_CreateThread(pool_main, "i76 draw", NULL);
        if (pool.th[pool.n]) pool.n++;
    }
    if (pool.n) swr_set_runner(pool_run, NULL, 4 * (pool.n + 1));   /* more parts than threads: the slower cores take fewer */
}
static void pool_stop(void)
{
    swr_set_runner(NULL, NULL, 1);
    if (!pool.n) return;
    SDL_LockMutex(pool.mu);
    pool.quit = 1;
    SDL_BroadcastCondition(pool.go);
    SDL_UnlockMutex(pool.mu);
    for (int i = 0; i < pool.n; i++) SDL_WaitThread(pool.th[i], NULL);
    pool.n = 0;
}

/* ---- the controls: SDL's devices in the original's channel terms (src/input.h) ---- */

/* an SDL scan code -> the original's keyboard channel (0x4e8ac0's names: the Windows scan code less 1, the extended
 * keys through 0x4e9090), -1 for keys the original has no channel for. swap: -arrows */
static int kb_channel(SDL_Scancode sc, int swap)
{
    static const struct { SDL_Scancode sc; int ch; } t[] = {
        { SDL_SCANCODE_ESCAPE, KB_ESC }, { SDL_SCANCODE_1, 1 }, { SDL_SCANCODE_2, 2 }, { SDL_SCANCODE_3, 3 },
        { SDL_SCANCODE_4, 4 }, { SDL_SCANCODE_5, 5 }, { SDL_SCANCODE_6, 6 }, { SDL_SCANCODE_7, 7 }, { SDL_SCANCODE_8, 8 },
        { SDL_SCANCODE_9, 9 }, { SDL_SCANCODE_0, KB_ZERO }, { SDL_SCANCODE_MINUS, KB_MINUS }, { SDL_SCANCODE_EQUALS, KB_EQUAL },
        { SDL_SCANCODE_BACKSPACE, KB_BACKSPACE }, { SDL_SCANCODE_TAB, KB_TAB }, { SDL_SCANCODE_Q, KB_Q }, { SDL_SCANCODE_W, KB_W },
        { SDL_SCANCODE_E, KB_E }, { SDL_SCANCODE_R, KB_R }, { SDL_SCANCODE_T, KB_T }, { SDL_SCANCODE_Y, KB_Y },
        { SDL_SCANCODE_U, KB_U }, { SDL_SCANCODE_I, KB_I }, { SDL_SCANCODE_O, KB_O }, { SDL_SCANCODE_P, KB_P },
        { SDL_SCANCODE_LEFTBRACKET, KB_LEFTBRACKET }, { SDL_SCANCODE_RIGHTBRACKET, KB_RIGHTBRACKET },
        { SDL_SCANCODE_RETURN, KB_ENTER }, { SDL_SCANCODE_LCTRL, KB_LEFTCONTROL }, { SDL_SCANCODE_A, KB_A },
        { SDL_SCANCODE_S, KB_S }, { SDL_SCANCODE_D, KB_D }, { SDL_SCANCODE_F, KB_F }, { SDL_SCANCODE_G, KB_G },
        { SDL_SCANCODE_H, KB_H }, { SDL_SCANCODE_J, KB_J }, { SDL_SCANCODE_K, KB_K }, { SDL_SCANCODE_L, KB_L },
        { SDL_SCANCODE_SEMICOLON, KB_SEMICOLON }, { SDL_SCANCODE_APOSTROPHE, KB_QUOTE }, { SDL_SCANCODE_GRAVE, KB_BACKQUOTE },
        { SDL_SCANCODE_LSHIFT, KB_LEFTSHIFT }, { SDL_SCANCODE_BACKSLASH, KB_BACKSLASH }, { SDL_SCANCODE_Z, KB_Z },
        { SDL_SCANCODE_X, KB_X }, { SDL_SCANCODE_C, KB_C }, { SDL_SCANCODE_V, KB_V }, { SDL_SCANCODE_B, KB_B },
        { SDL_SCANCODE_N, KB_N }, { SDL_SCANCODE_M, KB_M }, { SDL_SCANCODE_COMMA, KB_COMMA }, { SDL_SCANCODE_PERIOD, KB_PERIOD },
        { SDL_SCANCODE_SLASH, KB_SLASH }, { SDL_SCANCODE_RSHIFT, KB_RIGHTSHIFT }, { SDL_SCANCODE_KP_MULTIPLY, KB_GREYSTAR },
        { SDL_SCANCODE_LALT, KB_LEFTALT }, { SDL_SCANCODE_SPACE, KB_SPACE }, { SDL_SCANCODE_CAPSLOCK, KB_CAPSLOCK },
        { SDL_SCANCODE_F1, KB_F1 }, { SDL_SCANCODE_F2, KB_F1 + 1 }, { SDL_SCANCODE_F3, KB_F1 + 2 }, { SDL_SCANCODE_F4, KB_F1 + 3 },
        { SDL_SCANCODE_F5, KB_F1 + 4 }, { SDL_SCANCODE_F6, KB_F1 + 5 }, { SDL_SCANCODE_F7, KB_F1 + 6 }, { SDL_SCANCODE_F8, KB_F1 + 7 },
        { SDL_SCANCODE_F9, KB_F1 + 8 }, { SDL_SCANCODE_F10, KB_F10 }, { SDL_SCANCODE_NUMLOCKCLEAR, KB_NUMLOCK },
        { SDL_SCANCODE_SCROLLLOCK, KB_SCROLLLOCK }, { SDL_SCANCODE_KP_7, KB_HOME }, { SDL_SCANCODE_KP_8, KB_UPARROW },
        { SDL_SCANCODE_KP_9, KB_PAGEUP }, { SDL_SCANCODE_KP_MINUS, KB_GREYMINUS }, { SDL_SCANCODE_KP_4, KB_LEFTARROW },
        { SDL_SCANCODE_KP_5, KB_KEYPAD5 }, { SDL_SCANCODE_KP_6, KB_RIGHTARROW }, { SDL_SCANCODE_KP_PLUS, KB_GREYPLUS },
        { SDL_SCANCODE_KP_1, KB_END }, { SDL_SCANCODE_KP_2, KB_DOWNARROW }, { SDL_SCANCODE_KP_3, KB_PAGEDOWN },
        { SDL_SCANCODE_KP_0, KB_INSERT }, { SDL_SCANCODE_KP_PERIOD, KB_DELETE }, { SDL_SCANCODE_SYSREQ, KB_SYSREQ },
        { SDL_SCANCODE_KP_ENTER, KB_KEYPADENTER }, { SDL_SCANCODE_NONUSBACKSLASH, KB_LEFTBACKSLASH },
        { SDL_SCANCODE_F11, KB_F11 }, { SDL_SCANCODE_F12, KB_F12 }, { SDL_SCANCODE_KP_DIVIDE, KB_GREYSLASH },
        { SDL_SCANCODE_F13, KB_F13 }, { SDL_SCANCODE_F14, KB_F14 }, { SDL_SCANCODE_F15, KB_F15 },
        { SDL_SCANCODE_HOME, KB_GREYHOME }, { SDL_SCANCODE_UP, KB_GREYUPARROW }, { SDL_SCANCODE_PAGEUP, KB_GREYPAGEUP },
        { SDL_SCANCODE_LEFT, KB_GREYLEFTARROW }, { SDL_SCANCODE_RIGHT, KB_GREYRIGHTARROW }, { SDL_SCANCODE_END, KB_GREYEND },
        { SDL_SCANCODE_DOWN, KB_GREYDOWNARROW }, { SDL_SCANCODE_PAGEDOWN, KB_GREYPAGEDOWN }, { SDL_SCANCODE_INSERT, KB_GREYINSERT },
        { SDL_SCANCODE_DELETE, KB_GREYDELETE }, { SDL_SCANCODE_RCTRL, KB_RIGHTCTRL }, { SDL_SCANCODE_RALT, KB_RIGHTALT },
    };
    int ch = -1;
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (t[i].sc == sc) { ch = t[i].ch; break; }
    if (swap) {
        static const int pair[10][2] = { { KB_HOME, KB_GREYHOME }, { KB_UPARROW, KB_GREYUPARROW }, { KB_PAGEUP, KB_GREYPAGEUP },
                                         { KB_LEFTARROW, KB_GREYLEFTARROW }, { KB_RIGHTARROW, KB_GREYRIGHTARROW },
                                         { KB_END, KB_GREYEND }, { KB_DOWNARROW, KB_GREYDOWNARROW }, { KB_PAGEDOWN, KB_GREYPAGEDOWN },
                                         { KB_INSERT, KB_GREYINSERT }, { KB_DELETE, KB_GREYDELETE } };
        for (int i = 0; i < 10; i++) {
            if (ch == pair[i][0]) return pair[i][1];
            if (ch == pair[i][1]) return pair[i][0];
        }
    }
    return ch;
}

/* 0x481030: a key's game-key code - the special code from 0x4e8e90 by virtual key, else the key's unshifted
 * character in lower case (MapVirtualKey(vk, 2), 0x498370); plus 0x100 Control, 0x200 Shift, 0x400 Alt. 0: none */
static int gamekey_code(SDL_Scancode sc, SDL_Keymod mod)
{
    static const struct { SDL_Scancode sc; int code; } t[] = {
        { SDL_SCANCODE_BACKSPACE, 0x08 }, { SDL_SCANCODE_TAB, 0x09 }, { SDL_SCANCODE_RETURN, 0x0d }, { SDL_SCANCODE_KP_ENTER, 0x0d },
        { SDL_SCANCODE_PAUSE, 0x1ff }, { SDL_SCANCODE_ESCAPE, 0x1b }, { SDL_SCANCODE_SPACE, 0x20 },
        { SDL_SCANCODE_PAGEUP, 0xc4 }, { SDL_SCANCODE_PAGEDOWN, 0xc5 }, { SDL_SCANCODE_END, 0xc3 }, { SDL_SCANCODE_HOME, 0xc2 },
        { SDL_SCANCODE_LEFT, 0xc9 }, { SDL_SCANCODE_UP, 0xc6 }, { SDL_SCANCODE_RIGHT, 0xc8 }, { SDL_SCANCODE_DOWN, 0xc7 },
        { SDL_SCANCODE_INSERT, 0xc0 }, { SDL_SCANCODE_DELETE, 0xc1 },
        { SDL_SCANCODE_KP_0, 0xc0 }, { SDL_SCANCODE_KP_1, 0xc3 }, { SDL_SCANCODE_KP_2, 0xc7 }, { SDL_SCANCODE_KP_3, 0xc5 },
        { SDL_SCANCODE_KP_4, 0xc9 }, { SDL_SCANCODE_KP_5, 0x35 }, { SDL_SCANCODE_KP_6, 0xc8 }, { SDL_SCANCODE_KP_7, 0xc2 },
        { SDL_SCANCODE_KP_8, 0xc6 }, { SDL_SCANCODE_KP_9, 0xc4 }, { SDL_SCANCODE_KP_MULTIPLY, 0xcb }, { SDL_SCANCODE_KP_PLUS, 0xcd },
        { SDL_SCANCODE_KP_MINUS, 0xcc }, { SDL_SCANCODE_KP_PERIOD, 0x2e }, { SDL_SCANCODE_KP_DIVIDE, 0xca },
        { SDL_SCANCODE_F1, 0xb1 }, { SDL_SCANCODE_F2, 0xb2 }, { SDL_SCANCODE_F3, 0xb3 }, { SDL_SCANCODE_F4, 0xb4 },
        { SDL_SCANCODE_F5, 0xb5 }, { SDL_SCANCODE_F6, 0xb6 }, { SDL_SCANCODE_F7, 0xb7 }, { SDL_SCANCODE_F8, 0xb8 },
        { SDL_SCANCODE_F9, 0xb9 }, { SDL_SCANCODE_F10, 0xba }, { SDL_SCANCODE_F11, 0xbb }, { SDL_SCANCODE_F12, 0xbc },
    };
    int code = 0;
    for (size_t i = 0; i < sizeof t / sizeof t[0] && !code; i++)
        if (t[i].sc == sc) code = t[i].code;
    if (!code) {
        SDL_Keycode k = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
        if (k >= 0x20 && k < 0x7f) code = k >= 'A' && k <= 'Z' ? (int)k + 32 : (int)k;
    }
    if (!code) return 0;
    if (mod & SDL_KMOD_CTRL) code |= 0x100;
    if (mod & SDL_KMOD_ALT) code |= 0x400;
    if (mod & SDL_KMOD_SHIFT) code |= 0x200;
    return code;
}

/* up to four joysticks: a gamepad through SDL's gamepad mapping, anything else as a raw joystick */
typedef struct { SDL_JoystickID id; SDL_Gamepad *pad; SDL_Joystick *joy; } stick;
static void sticks_poll(input *in, const stick *st)
{
    for (int j = 0; j < 4; j++) {
        int kind = INPUT_JOYSTICK1 + j;
        if (!st[j].id) continue;
        if (st[j].pad) {
            static const SDL_GamepadAxis ax[6] = { SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_RIGHTY,
                                                   SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER };
            static const SDL_GamepadButton bt[11] = { SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
                                                      SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
                                                      SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK,
                                                      SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_LEFT_STICK,
                                                      SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_GUIDE };
            static const SDL_GamepadButton hat[4] = { SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
                                                      SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT };
            for (int a = 0; a < 6; a++)   /* 0x483bb0's curve over SDL's -32768 .. 32767 (the triggers' 0 .. 32767 too) */
                input_axis(in, kind, a, input_axis_curve(SDL_GetGamepadAxis(st[j].pad, ax[a]), -32768, 32767));
            for (int b = 0; b < 11; b++) input_key(in, kind, b, SDL_GetGamepadButton(st[j].pad, bt[b]));
            for (int h = 0; h < 4; h++) input_key(in, kind, INPUT_JOY_HAT + h, SDL_GetGamepadButton(st[j].pad, hat[h]));
        } else if (st[j].joy) {
            static const int axis_ch[6] = { 1, 0, 2, 3, 4, 5 };   /* SDL's axis 0 is X ("Left/Right") */
            int na = SDL_GetNumJoystickAxes(st[j].joy), nb = SDL_GetNumJoystickButtons(st[j].joy);
            for (int a = 0; a < na && a < 6; a++)
                input_axis(in, kind, axis_ch[a], input_axis_curve(SDL_GetJoystickAxis(st[j].joy, a), -32768, 32767));
            for (int b = 0; b < nb && b < 32; b++) input_key(in, kind, b, SDL_GetJoystickButton(st[j].joy, b));
            Uint8 h = SDL_GetNumJoystickHats(st[j].joy) > 0 ? SDL_GetJoystickHat(st[j].joy, 0) : 0;
            input_key(in, kind, INPUT_JOY_HAT, (h & SDL_HAT_UP) != 0);
            input_key(in, kind, INPUT_JOY_HAT + 1, (h & SDL_HAT_RIGHT) != 0);
            input_key(in, kind, INPUT_JOY_HAT + 2, (h & SDL_HAT_DOWN) != 0);
            input_key(in, kind, INPUT_JOY_HAT + 3, (h & SDL_HAT_LEFT) != 0);
        }
    }
}

static uint8_t *game_reader(void *ctx, const char *name, size_t *len) { return i76fs_read((i76fs *)ctx, name, len); }

/* the menu shell (src/shell.h) in the window until it launches a mission (SHELL_LAUNCH) or quits (SHELL_QUIT). The
 * mouse in the 640 x 480 picture's terms; a press between two frames counts as held for the next one (the original
 * samples the button once a frame, 0x1001f380); the arrows, Enter and Esc are the port's keyboard */
static int shell_loop(shell *sh, SDL_Window *win, SDL_Renderer *ren, SDL_Texture *tex, uint8_t *rgb)
{
    int pressed = 0;
    SDL_SetWindowTitle(win, "Interstate '76 port");
    /* test hook: I76_SHELL_SCRIPT="events|events|..." - the n-th visit to the shell first runs the n-th part
     * (shell_script's events, e.g. "c:217,311 c:185,351" = TRIP, NEW TRIP) */
    static int visit = 0;
    SDL_StartTextInput(win);   /* shell3: a bookmark's name is typed (shell_char) */
    const char *script = getenv("I76_SHELL_SCRIPT");
    for (int v = 0; script && v < visit; v++) script = strchr(script, '|') ? strchr(script, '|') + 1 : NULL;
    visit++;
    if (script && *script && *script != '|') {
        char part[512];
        snprintf(part, sizeof part, "%.*s", (int)(strchr(script, '|') ? strchr(script, '|') - script : (long)strlen(script)), script);
        int r = shell_script(sh, part, NULL, NULL);
        if (r != SHELL_RUN) { SDL_StopTextInput(win); return r; }
    }
    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) { SDL_StopTextInput(win); return SHELL_QUIT; }
            if (e.type == SDL_EVENT_TEXT_INPUT)   /* shell3: the characters typed (ASCII; 0x10038d60 takes 0x20 - 0x7f) */
                for (const char *c = e.text.text; c && *c; c++) if ((unsigned char)*c < 0x80) shell_char(sh, *c);
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_BACKSPACE) shell_key(sh, SHELL_KEY_BACK);
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) pressed = 1;
            if (e.type == SDL_EVENT_KEY_DOWN) {
                static const SDL_Scancode k[6] = { SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
                                                   SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE };
                for (int i = 0; i < 6; i++)
                    if (e.key.scancode == k[i] || (i == SHELL_KEY_ENTER && e.key.scancode == SDL_SCANCODE_KP_ENTER)) shell_key(sh, i);
            }
        }
        float mx = 0, my = 0;
        int ww = 1, wh = 1;
        SDL_MouseButtonFlags b = SDL_GetMouseState(&mx, &my);
        SDL_GetWindowSize(win, &ww, &wh);
        if (ww < 1) ww = 1;
        if (wh < 1) wh = 1;
        shell_pointer(sh, (int)(mx * SHELL_W / ww), (int)(my * SHELL_H / wh), pressed || (b & SDL_BUTTON_LMASK) != 0);
        pressed = 0;
        int r = shell_frame(sh);
        const char *note = shell_note(sh);
        if (note[0]) printf("shell: %s\n", note);
        if (r != SHELL_RUN) { SDL_StopTextInput(win); return r; }
        shell_rgb(sh, rgb);
        show_rgb(ren, tex, rgb, SHELL_W, SHELL_H);
        SDL_Delay(15);
    }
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
    int movies = 1, first = 1, swap_arrows = 1, use_shell = 1, dev_list = 0, quit_app = 0, outcome = -1, exit_rc = 0;
    const char *mission = "t01", *movie = NULL;
    if (argc > 1 && !strcmp(argv[1], "-h")) {
        fprintf(stderr, "usage: i76 [gamedir] [mission] [-nomovies] [-keypad]\n       i76 [gamedir] -movie <file.smk>\n");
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
        else if (!strcmp(argv[i], "-arrows")) swap_arrows = 1;
        else if (!strcmp(argv[i], "-keypad")) swap_arrows = 0;
        else if (!strcmp(argv[i], "-movie") && i + 1 < argc) movie = argv[++i];
        else if (!strcmp(argv[i], "-missionselect")) dev_list = 1;
        else { mission = argv[i]; use_shell = 0; }
    }
    /* the controls (0x480250): the game folder's INPUT.MAP (and any <device>.std), GAMEKEY.MAP */
    input *inp = input_new();
    if (!input_load(inp, game_reader, fs)) {
        /* the port's fallback when the folder has no INPUT.MAP: the shell's keyboard defaults */
        size_t l = 0;
        uint8_t *d = i76fs_read(fs, "keyboard.map", &l);
        if (d) { input_parse_map(inp, (const char *)d, l); free(d); printf("no INPUT.MAP: using KEYBOARD.MAP\n"); }
    }
    {
        size_t l = 0;
        uint8_t *d = i76fs_read(fs, "gamekey.map", &l);
        input_parse_gamekeys(inp, (const char *)d, l);
        free(d);
    }
    if (input_errors(inp)[0]) printf("controls:\n%s", input_errors(inp));
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    const int W = 640, H = 480;   /* the original's 640 x 480 layout (hud.c) */
    SDL_Window *win = SDL_CreateWindow("Interstate '76 port", W * 2, H * 2, SDL_WINDOW_RESIZABLE);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, NULL) : NULL;
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, W, H) : NULL;
    if (!tex) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
    swr_target *t = swr_new(W, H);
    uint8_t bright[256];   /* detail: the display's brightness table (scene_brightness) */
    for (int i = 0; i < 256; i++) bright[i] = (uint8_t)i;
    pool_start();
    /* sound: 22,050 Hz 16-bit stereo, pushed a little ahead of the picture; the game goes on without it if it fails */
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 22050 };
    SDL_AudioStream *audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (audio) SDL_ResumeAudioStreamDevice(audio);
    else fprintf(stderr, "no sound: %s\n", SDL_GetError());

    int running = 1, shot = 0, any_key = 0, screen = HUD_DRIVING, paused = 0;
    stick sticks[4];
    memset(sticks, 0, sizeof sticks);
    /* the shell (0x401000 calls ShellMain before every mission and after it, 0x4017af / 0x402b54) */
    shell *sh = use_shell && !movie ? shell_new(fs, dev_list, err, sizeof err) : NULL;
    if (use_shell && !movie && !sh) printf("no menu shell (%s): playing %s\n", err, mission);
    game *g = NULL;
    hud *hd = NULL;
    dash *dsh = NULL;
next_mission:
    if (sh) {
        int r = outcome < 0 ? SHELL_RUN : shell_mission_ended(sh, outcome);
        const char *note = shell_note(sh);
        if (note[0]) printf("shell: %s\n", note);
        if (r == SHELL_RUN) { SDL_SetRenderVSync(ren, 0); r = shell_loop(sh, win, ren, tex, t->rgb); }   /* its own pace, as before */
        if (r != SHELL_LAUNCH) goto shell_quit;
        mission = shell_mission(sh);
        printf("shell: playing %s with the car %s\n", mission, shell_vehicle(sh));
        {
            /* a melee map: the set-up's cars and driver (shell3: multicar.def's), else vehscn.vcf (melee.h) */
            char player[16], opp[7][16];
            const char *o[7], *drv = NULL;
            unsigned seed = (unsigned)SDL_GetTicks();
            int n = shell_melee_cars(sh, player, opp, &seed, &drv);
            for (int i = 0; i < n && i < 7; i++) o[i] = opp[i];
            if (n >= 0) { melee_choose(player, o, n, seed); melee_driver(drv); }
            else melee_choose(shell_vehicle(sh), NULL, 0, (unsigned)SDL_GetTicks());
        }
        running = 1; shot = 0; any_key = 0; screen = HUD_DRIVING; paused = 0;
    }
    g = game_new_car(fs, mission, sh ? shell_vehicle(sh) : NULL, err, sizeof err);   /* the shell's car (0x485030) */
    if (!g) {
        fprintf(stderr, "%s\n", err);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Interstate '76 port", err, win);   /* sweep: not only on the console */
        if (sh) { outcome = SHELL_QUIT_MISSION; goto next_mission; }
        exit_rc = 1;
        goto shell_quit;   /* sweep: everything freed (it leaked) */
    }
    if (g->player < 0) printf("%s has no player vehicle: nothing to drive\n", g->msn->name);
    hd = hud_new(g);
    {
        /* shell3: I76PLYR.DEF (I76.EXE 0x44d660): the 3D dashboard 0x5e14d8, arcade physics (0x5e14e4 & 1 -> the
         * player's car's 0x10000, 0x472293) */
        uint8_t detail[14] = { 0 };
        uint32_t fl = 0;
        detail[8] = 1;
        /* detail: the other options too - preset 3, then I76PLYR.DEF (the shell's, else the save folder's) */
        bm_plyr plyr;
        bm_plyr_defaults(&plyr);
        if (sh) { shell_options(sh, detail, &fl); shell_audio(sh, plyr.audio); }
        else {
            char folder[1024];
            if (bm_folder(i76fs_dir(fs), folder, sizeof folder) >= 0) bm_plyr_read(folder, &plyr);
            memcpy(detail, plyr.detail, 14);
            fl = plyr.flags;
        }
        if ((fl & 1) && g->player >= 0) g->ent[g->player].car.flags |= DYN_ASSIST;
        dsh = dash_new(g, detail[8]);   /* the camera views and the 3D dashboard (dash.h); NULL without a player car */
        dash_mirror_option(dsh, detail[13]);            /* detail: Rear Mirror */
        if (g->scn) scene_set_detail(g->scn, detail);   /* detail: clouds, scatter, shadows, terrain, object levels, far view */
        sfx_set_levels(g, plyr.audio);                  /* detail: the sound levels and channels */
        scene_brightness(detail[12], bright);           /* detail: Monitor Brightness (0x43c2d0) */
    }
    /* -movie: just that file. Otherwise the mission's own intro (WRLD names it), when the file is there */
    if (movie) {
        play_movie(fs, movie, ren, audio);
        running = 0;
    } else if (movies && g->msn->intro[0] && strcmp(g->msn->intro, "null")) {
        running = play_movie(fs, g->msn->intro, ren, audio);
    }
    /* perf: in the mission, frames shown on the display's beat (no tearing); ignored where not offered */
    SDL_SetRenderVSync(ren, 1);
    unsigned seen = 0;
    Uint64 last = SDL_GetTicksNS();
    float acc = 0.0f;
    int shown_q = -1, drawn = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) { running = 0; quit_app = 1; }
            else if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) {
                int ch = kb_channel(e.key.scancode, swap_arrows), down = e.type == SDL_EVENT_KEY_DOWN;
                if (ch >= 0) input_key(inp, INPUT_KEYBOARD, ch, down);
                if (down) any_key = 1;   /* isKeypress (0x480720) */
                if (!down || e.key.repeat) continue;
                if (e.key.scancode == SDL_SCANCODE_F12) shot = 1;   /* the port's own (GAMEKEY.MAP has TOGGLE_VIDEOMODE here) */
                /* GAMEKEY.MAP (0x4809b0 dispatches them; the port has these) */
                int id = input_gamekey(inp, gamekey_code(e.key.scancode, e.key.mod));
                if (dsh && ((id >= 0x0c && id <= 0x19) || id == DASH_TOGGLE_REARVIEW)) dash_key_view(dsh, g, id);   /* PRESET_VIEW_1 - 12, the mirror */
                else if (id == GK_MAIN_MENU) running = 0;
                else if (id == GK_PAUSE_GAME) paused = !paused;
                else if (id == GK_SAVE_SCREEN) shot = 1;
                else if (id == 0x27 && g->melee) {   /* SCORE_TOGGLE: 0x4809b0 -> 0x4635d0, the score window (shell3) */
                    static int shown = 0;
                    char line[96];
                    shown = !shown;
                    melee_score_text(g, line, sizeof line);
                    if (shown) printf("score: %s\n", line);
                }
                /* (0x24 - 0x2b are the network game's - RAISE_DEAD on Space, the chat and invitation keys - not named) */
                else if (id && id != GK_TOGGLE_VIDEOMODE && (id < 0x24 || id > 0x2b))
                    printf("game key %s: not in the port yet\n", input_gamekey_name(id));
            } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                /* 0x47b7d0: bit 0 LeftBtn, 1 MiddleBtn, 2 RightBtn */
                int b = e.button.button == SDL_BUTTON_LEFT ? 0 : e.button.button == SDL_BUTTON_MIDDLE ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : -1;
                if (b >= 0) input_key(inp, INPUT_MOUSE, b, e.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
            } else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                for (int k = 0; k < INPUT_KINDS; k++) input_release(inp, k);
            } else if (e.type == SDL_EVENT_GAMEPAD_ADDED || (e.type == SDL_EVENT_JOYSTICK_ADDED && !SDL_IsGamepad(e.jdevice.which))) {
                SDL_JoystickID id = e.type == SDL_EVENT_GAMEPAD_ADDED ? e.gdevice.which : e.jdevice.which;
                int j = 0, have = 0;
                for (int k = 0; k < 4; k++) have |= sticks[k].id == id;
                while (!have && j < 4 && sticks[j].id) j++;
                if (!have && j < 4) {
                    sticks[j].id = id;
                    if (e.type == SDL_EVENT_GAMEPAD_ADDED) sticks[j].pad = SDL_OpenGamepad(id);
                    else sticks[j].joy = SDL_OpenJoystick(id);
                    if (!sticks[j].pad && !sticks[j].joy) sticks[j].id = 0;
                    else printf("joystick%d: %s\n", j + 1, sticks[j].pad ? SDL_GetGamepadName(sticks[j].pad) : SDL_GetJoystickName(sticks[j].joy));
                }
            } else if (e.type == SDL_EVENT_GAMEPAD_REMOVED || e.type == SDL_EVENT_JOYSTICK_REMOVED) {
                SDL_JoystickID id = e.type == SDL_EVENT_GAMEPAD_REMOVED ? e.gdevice.which : e.jdevice.which;
                for (int j = 0; j < 4; j++)
                    if (sticks[j].id == id) {
                        if (sticks[j].pad) SDL_CloseGamepad(sticks[j].pad);
                        if (sticks[j].joy) SDL_CloseJoystick(sticks[j].joy);
                        memset(&sticks[j], 0, sizeof sticks[j]);
                        input_release(inp, INPUT_JOYSTICK1 + j);
                    }
            }
        }
        sticks_poll(inp, sticks);
        {
            /* 0x47b7d0: the mouse inside the window, -65536 .. 65536 each way */
            float mx = 0, my = 0;
            int ww = 0, wh = 0;
            SDL_GetMouseState(&mx, &my);
            SDL_GetWindowSize(win, &ww, &wh);
            if (ww > 0 && wh > 0 && mx >= 0 && my >= 0 && mx < ww && my < wh) {
                input_axis(inp, INPUT_MOUSE, 0, (int)((2LL * (int)my - wh) * 65536 / wh));   /* sweep: * not << (a negative value) */
                input_axis(inp, INPUT_MOUSE, 1, (int)((2LL * (int)mx - ww) * 65536 / ww));
            }
        }
        const Uint64 now = SDL_GetTicksNS();
        float dt = (float)(now - last) / 1e9f;
        last = now;
        /* the original steps its logic once per drawn frame with dt from GetTickCount (0x450fa0) and has no frame
         * limiter, so its game speed drifts with the CPU (many behaviours are per frame, not per second - see
         * docs/DECOMP.md "frame timing"). The port runs the game in fixed SIM_STEP ticks instead, as many as the
         * real time calls for (at most MAX_TICKS a frame), and draws a frame after each that ran. The controls' frame (0x480290) runs once
         * per tick, or once per drawn frame while the map or the notepad is up */
        if (dt > 0.25f) dt = 0.25f;
        if (screen == HUD_DRIVING && !paused) acc += dt;
        else {
            any_key = 0;
            input_frame(inp, SIM_STEP);
            if (input_on(inp, IN_SHOW_NOTEPAD)) screen = screen == HUD_NOTEPAD ? HUD_DRIVING : HUD_NOTEPAD;
            else if (input_on(inp, IN_SHOW_MAP)) screen = screen == HUD_MAP ? HUD_DRIVING : HUD_MAP;
        }
        int ticks = 0;
        while (screen == HUD_DRIVING && !paused && acc >= SIM_STEP && ticks < MAX_TICKS) {
            ticks++;
            game_input in;
            memset(&in, 0, sizeof in);
            input_frame(inp, SIM_STEP);
            input_game(inp, &in);
            in.any_key = any_key;
            any_key = 0;
            acc -= SIM_STEP;
            /* show_notepad / show_map (0x41e950 / 0x44f7f0 from 0x481d00): the game waits while they are up */
            if (input_on(inp, IN_SHOW_NOTEPAD)) { screen = HUD_NOTEPAD; notepad(g); acc = 0; break; }
            if (input_on(inp, IN_SHOW_MAP)) { screen = HUD_MAP; acc = 0; break; }
            if (dsh && input_on(inp, IN_TOGGLE_CMBT_VIEW)) dash_toggle_combat_view(dsh, g);
            if (dsh && input_on(inp, IN_TOGGLE_BINOCULARS)) dash_key_view(dsh, g, DASH_BINOCULARS);   /* 0x481d00 -> 0x407010(0x0c) */
            dash_input(dsh, inp);   /* the pilot's and the track camera's axes, the glances */
            radar_keys(g, radar_input(inp), SIM_STEP);   /* 0x481d00: the radar's range and target keys */
            special_keys(g, special_input(inp));         /* 0x481d00 -> 0x4821e0: special1 - 3 (special.h) */
            game_tick(g, &in, SIM_STEP);
            hud_tick(hd, g);
            dash_tick(dsh, g, SIM_STEP);
            if (dsh) {
                dash_state ds;
                dash_get_state(dsh, &ds);
                if (ds.controls_off) input_set_game(inp, 0);   /* 0x480680: the car died */
            }
        }
        if (ticks == MAX_TICKS && acc >= SIM_STEP) acc = 0;   /* perf: behind real time - let the backlog go */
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
            char title[256];
            snprintf(title, sizeof title, "Interstate '76 port - %s%s - %3.0f mph - %s", g->msn->name, paused ? " (paused)" : "",
                     g->player >= 0 ? g->ent[g->player].car.engine.mph : 0.0f, g->nlog ? g->log[g->nlog - 1] : "");
            SDL_SetWindowTitle(win, title);
        }

        /* perf: while driving the picture changes only with a tick (as i76sim draws it, once a tick), so a frame
         * with none draws nothing and sleeps until the next tick is due instead of drawing the same picture again */
        if (screen == HUD_DRIVING && !paused && !ticks && drawn && !shot && !g->ended) {
            float wait = SIM_STEP - acc;
            if (wait > 0.0005f) SDL_DelayPrecise((Uint64)((wait - 0.0005f) * 1e9f));
            continue;
        }
        drawn = 1;
        static const uint8_t sky_top[3] = { 96, 140, 200 }, sky_low[3] = { 214, 200, 170 };
        swr_camera cam = { .focal = 1.2f, .znear = 0.2f };
        {
            uint8_t haze[3];
            if (!scene_sky_colour(g->scn, haze)) swr_clear(t, haze, haze);
            else swr_clear(t, sky_top, sky_low);
        }
        if (!dsh || dash_camera(dsh, g, &cam)) game_camera(g, &cam, 11.0f, 3.5f);
        scene_draw(g->scn, t, &cam, 700.0f);
        if (dsh) dash_draw(dsh, g, t, &cam, hd);
        hud_draw(hd, g, t, dsh ? dash_hud_screen(dsh, g, screen) : screen);   /* game_hud when the art is missing */
        for (size_t px = 0; px < (size_t)t->w * (size_t)t->h * 3; px++) t->rgb[px] = bright[t->rgb[px]];   /* detail */
        if (shot) { shot = 0; printf("i76.png %s\n", swr_write_png(t, "i76.png") ? "not written" : "written"); }
        show_rgb(ren, tex, t->rgb, W, H);
        if (g->ended) { SDL_Delay(3000); running = 0; }
    }
    notepad(g);
    if (sh && !quit_app) {
        /* back to the shell with the outcome as 0x4a80f4 holds it: 1 won, 0 lost, 2 left (Esc) */
        outcome = g->ended ? (g->end_success ? SHELL_WON : SHELL_LOST) : SHELL_QUIT_MISSION;
        {   /* shell3: after a melee I76.EXE's 0x463670 writes NSCR.DAT for the STANDINGS (0xc025) */
            long sc = 0;
            int kl = 0;
            if (melee_score(g, &sc, &kl)) shell_melee_result(sh, g->player >= 0 && (g->ent[g->player].dead || (g->ent[g->player].car.flags & 0x8020)), kl, sc);
        }
        if (dsh) {   /* shell3: I76.EXE 0x402562 -> 0x44d7b0 writes I76PLYR.DEF with the dashboard as left */
            dash_state ds;
            dash_get_state(dsh, &ds);
            shell_set_dash3d(sh, ds.dash3d);
        }
        dash_free(dsh);
        hud_free(hd);
        game_free(g);
        dsh = NULL; hd = NULL; g = NULL;
        for (int k = 0; k < INPUT_KINDS; k++) input_release(inp, k);
        goto next_mission;
    }
shell_quit:
    pool_stop();
    shell_free(sh);
    for (int j = 0; j < 4; j++) {
        if (sticks[j].pad) SDL_CloseGamepad(sticks[j].pad);
        if (sticks[j].joy) SDL_CloseJoystick(sticks[j].joy);
    }
    input_free(inp);
    if (audio) SDL_DestroyAudioStream(audio);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    swr_free(t);
    dash_free(dsh);
    hud_free(hd);
    game_free(g);
    i76fs_close(fs);
    return exit_rc;
}

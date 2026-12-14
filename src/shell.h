/*
 * shell.h - the start of the menu shell, rebuilt from the retail I76SHELL.DLL (image base 0x10000000, exports
 * ShellMain 0x100264c0 and ShellWindowProc 0x10025bf0; docs/DECOMP.md "The shell" has every address).
 *
 * How the original runs it: I76.EXE's 0x401000 loads I76SHELL.DLL, calls ShellMain (13 arguments; among them the
 * T.R.I.P. mission number 0x4a80dc, the last mission's outcome 0x4a80f4 and the hand-off block whose +0x5d is the
 * mission file the game then opens with 0x484410) and plays the mission ShellMain chose when it returns 3; 0xff
 * quits. After the mission the EXE calls ShellMain again (0x402b54) with the outcome (0x4a80f4: 1 won, 0 lost,
 * 2 quit; 5 on the first call).
 *
 * The shell's art is DATABASE.MW2 (the game folder's root): u32 count, count u32 offsets, entries addressed from 1
 * (0x1001a510, 0x1001a7d0); pictures are LZSS-packed 640 x 480 PCX files (0x1001a8b0, 0x10031b44) drawn with the
 * palette in their last 768 bytes (0x1003d3b0); buttons and their captions are frames of "1.10" shape files
 * (0x1002df28). Screens are window messages (0xc00e the main menu, ...) whose handler runs once a frame with
 * 0xc004 (ShellMain's loop) and reads the mouse (0x1001f380: left button 1 = just pressed, 2 = held, 0 = up).
 *
 * What is rebuilt: the DATABASE reader, the PCX and shape drawing, the button object (0x1003b8f0 / 0x1003b950 /
 * 0x1003b9c0 / 0x1003ba20), the main menu (0x100236d0, 0x10024c20, 0x100237b0) with all its buttons, captions and
 * sub-menus, NEW TRIP (0x100017b0) and TRAINING (0x10001680) up to the launch, the developers' mission list the
 * retail shell has but never shows (0x10040ed0 / 0x10040f90, reached from NEW TRIP when 0x100637a0 is set; the
 * port's -missionselect sets it), the launch's mission name (0x100264c0: "t%2.2d.msn" for the T.R.I.P.) and the
 * way back after a mission. Between T.R.I.P. missions (the "shell2" work): ShellMain's dispatch after a won mission
 * and 0xc01e (0x10020d30), the field salvage screen 0xc017 (0x10034eb0 / 0x100352c0: the car's parts in the
 * inventory lists in font 69, moving parts to and from field salvage, ACCEPT SALVAGE with its dialogs), the notice
 * 0xc015 (0x10033c60 / 0x10034460: "YOU ARE UNCONCIOUS" before mission 13, NEXT MISSION), the build and repair
 * form 0xc00f (0x10003fe0: its picture, the PARTS and SPCL. boxes, the vehicle's name; DONE and FIELD SALVAGE of
 * 0x100043d0) and the car handed to the game: the T.R.I.P.'s car (vppt01.vcf from NEW TRIP, vppa01.vcf for
 * TRAINING, then the car as it was after each mission) is written as addon\vehscn.vcf (0x1001d6a0) into the file
 * system's memory (i76fs_put) and shell_vehicle names it - game_new_car loads the player's car from it (I76.EXE
 * 0x485030). The "shell3" work: SAVE BOOKMARK (state 1, 0x1001ad30), LOAD BOOKMARK (state 11, 0x100029c0) and a
 * bookmark loaded (0xc01d, 0x10002d80), OPTIONS (state 0, 0x1000cc40) with Play Options (state 4, 0x10021860) and the
 * exit question (state 2, 0x100334b0), I76PLYR.DEF read and written (0x10039e20 / 0x10039f30), "trip4.spc" as a file,
 * the melee set-up (0x10013040 states 0 / 1: the map or scenario, - / + opponents, ENTER AREA, CANCEL) and the
 * STANDINGS after a melee (0xc025, 0x1003bb50, NSCR.DAT) - the files are bookmark.h's. Not here: choosing and
 * repairing parts on the form (carry: in part), the van (carry), Modem Setup and Credits (Control Configuration, state 7, is the "igmenu" work's:
 * ctlcfg.h) (OPTIONS' Graphic Detail and Audio
 * Control pages are the "detail" work's: states 5 and 6), the melee set-up's car / variant /
 * chassis / name, the car choice before mission 17, multiplayer, the ending; ASSUMPTIONS.md lists what the port does
 * instead. The keyboard is the port's: the original's screens are mouse only (but for a bookmark's name).
 *
 * Portable C, no SDL: the caller feeds the pointer (in 640 x 480 picture coordinates), the left button and keys,
 * calls shell_frame once a frame and shows shell_rgb.
 */
#ifndef I76_SHELL_H
#define I76_SHELL_H
#include <stddef.h>
#include <stdint.h>

#include "i76fs.h"

#define SHELL_W 640   /* 0x1011141c / 0x10111418, set by ShellMain */
#define SHELL_H 480

typedef struct shell shell;

/* shell_frame's answer */
enum { SHELL_RUN = 0, SHELL_LAUNCH = 1, SHELL_QUIT = 2 };
/* the port's keys (the original's main menu has none) */
enum { SHELL_KEY_UP, SHELL_KEY_DOWN, SHELL_KEY_LEFT, SHELL_KEY_RIGHT, SHELL_KEY_ENTER, SHELL_KEY_ESC,
       SHELL_KEY_BACK /* shell3: Backspace in a name being typed (0x10038d60) */ };
/* the screens */
enum { SHELL_MAIN_MENU = 0xc00e, SHELL_MISSION_LIST = 0xc020,
       SHELL_REPAIR = 0xc00f, SHELL_NOTICE = 0xc015, SHELL_SALVAGE = 0xc017,   /* between T.R.I.P. missions */
       SHELL_CAR_CHOICE = 0xc00d,   /* carry: the car before mission 17 (0x100337c0) */
       /* shell3: the states of 0x10026420 that are screens over another (0x100 + the state) and the melee set-up */
       SHELL_OPTIONS = 0x100, SHELL_SAVE_BOOKMARK = 0x101, SHELL_EXIT_ASK = 0x102, SHELL_PLAY_OPTIONS = 0x104,
       SHELL_LOAD_BOOKMARK = 0x10b, SHELL_MELEE_SETUP = 0xc021, SHELL_STANDINGS = 0xc025,
       SHELL_GRAPHIC_DETAIL = 0x105, SHELL_AUDIO = 0x106 /* detail: OPTIONS' states 5 and 6 */,
       SHELL_CONTROLS = 0x107 /* igmenu: OPTIONS' state 7, Control Configuration (ctlcfg.h) */ };
/* a mission's outcome as I76.EXE leaves it in 0x4a80f4 */
enum { SHELL_LOST = 0, SHELL_WON = 1, SHELL_QUIT_MISSION = 2 };

/* DATABASE.MW2 from the game folder. dev_list: the developers' mission list (0x100637a0). NULL on failure */
shell *shell_new(i76fs *fs, int dev_list, char *err, size_t errn);
void shell_free(shell *s);
/* the pointer in picture coordinates and the left button, as 0x1001f380 samples them once a frame */
void shell_pointer(shell *s, int x, int y, int left_down);
void shell_key(shell *s, int key);
/* one frame of the current screen (its handler with 0xc004): SHELL_RUN, SHELL_LAUNCH (shell_mission says what) or
 * SHELL_QUIT */
int  shell_frame(shell *s);
int  shell_screen(const shell *s);
/* the mission to play after SHELL_LAUNCH ("t01.msn"), and the car file handed over with it - "vehscn.vcf", which
 * the shell has put in the i76fs given to shell_new (i76fs_put); empty when there is none. Pass it to game_new_car */
const char *shell_mission(const shell *s);
const char *shell_vehicle(const shell *s);
/* back from a mission (outcome SHELL_LOST / SHELL_WON / SHELL_QUIT_MISSION): SHELL_RUN (a screen is up: the main
 * menu, or the forms between T.R.I.P. missions after a won one), SHELL_LAUNCH (straight on: before mission 17, whose
 * car choice is not rebuilt) or SHELL_QUIT (after mission 4 without trip 3's save, as the original) */
int  shell_mission_ended(shell *s, int outcome);
/* the picture, 640 x 480 RGB */
void shell_rgb(const shell *s, uint8_t *rgb);
/* a line saying what the last action did when the port has no screen for it (empty: none); cleared by reading */
const char *shell_note(shell *s);

/* ---- shell3: bookmarks, OPTIONS / I76PLYR.DEF and the melee set-up (bookmark.h has the files) ---- */
/* a character typed (a bookmark's name, 0x10038d60: 0x20 - 0x7f but '~') */
void shell_char(shell *s, int c);
/* the folder bookmarks and I76PLYR.DEF are kept in, and whether it is the game folder (0), a per-user one (1) or
 * I76_SAVE_DIR (2); -1: none */
const char *shell_save_folder(const shell *s, int *kind);
/* I76PLYR.DEF's values as the game reads them (I76.EXE 0x44d660): the 14 detail bytes (0x5e14d0; +8 the 3D
 * dashboard 0x5e14d8) and the option flags (0x5e14e4: 1 arcade physics, 2 no salvage management, ...) */
void shell_options(const shell *s, uint8_t detail[14], uint32_t *flags);
/* detail: I76PLYR.DEF's 6 sound bytes (0x5e14de: music, effects, voice levels, channels, ...) */
void shell_audio(const shell *s, uint8_t audio[6]);
/* the game's side writing I76PLYR.DEF after a mission (I76.EXE 0x402562 -> 0x44d7b0): the dashboard as left */
void shell_set_dash3d(shell *s, int dash3d);
/* after a melee launch (block mode 3 / 4): the cars the set-up chose - the player's car file (no ".vcf"), the
 * opponents' (multicar.def's, 0x10025b30) and the set-up's rand() state; the local driver's name (block +0xe).
 * Returns the opponents' count, -1 when the last launch was no melee */
int  shell_melee_cars(const shell *s, char player[16], char opp[7][16], unsigned *seed, const char **driver);
/* after an instant melee, before shell_mission_ended: the player's result as I76.EXE's 0x463670 writes it to NSCR.DAT
 * (deaths: the player's car dead, kills 0x4ed940, score 0x4ed93c) for the STANDINGS screen (0xc025) */
void shell_melee_result(shell *s, int deaths, int kills, long score);

/* igmenu: Control Configuration (ctlcfg.h). A key, mouse button or joystick button pressed, in input.h's terms -
 * kind INPUT_KEYBOARD and a KB_ channel, INPUT_MOUSE and 0 left / 1 middle / 2 right, INPUT_JOYSTICK1 .. and a button
 * 0 .. 31 or INPUT_JOY_HAT + 0 .. 3 - for the next shell_frame: the page's right click (the right button) and its
 * "Press any key or button..." wait read them. And whether a joystick is plugged in (the device list 0x1000acc0) */
void shell_control(shell *s, int kind, int channel);
void shell_set_joystick(shell *s, int present);

/* the tools' scripted input: space-separated events, each followed by frames of shell_frame until one answers other
 * than SHELL_RUN - "m:x,y" the pointer to x,y (one frame); "c:x,y" a click there (button down a frame, up a frame);
 * "k:up|down|left|right|enter|esc|back" a key (two frames); "t:text" characters typed ('~' types a space); "f:n" n frames; "p" calls shot(ctx, s);
 * carry: "v:path" the file put in as vehscn.vsf (as the game
 * leaves it after a won mission); igmenu: "r:x,y" a right click there, "kc:n" the key of input.h channel n pressed (one frame each); "o:n"
 * shell_mission_ended(s, n) - a mission ended with outcome n (also after a launch, which otherwise ends the script). Returns the last
 * answer (SHELL_RUN when the script ran out) */
int  shell_script(shell *s, const char *script, void (*shot)(void *ctx, shell *s), void *ctx);

/* the pieces, for tools: DATABASE entry id (from 1) as stored (packed 0) or unpacked (1); malloc'd, NULL if none */
uint8_t *shell_db_entry(const shell *s, int id, int unpack, size_t *len);
/* a PCX entry onto an 8-bit picture of SHELL_W x SHELL_H and its palette; 0 on success */
int  shell_pcx(const uint8_t *d, size_t len, uint8_t *pix, uint8_t pal[768]);
#endif

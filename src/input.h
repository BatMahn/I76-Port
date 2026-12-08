/*
 * input.h - the original's control layer: INPUT.MAP (and the per-device .std files) bound onto its named control
 * functions, and GAMEKEY.MAP's game keys. Portable C99; the front end (tools/i76.c: SDL3) only reports what its
 * keyboard, mouse and joysticks are doing in the original's channel terms. Read from I76.EXE (docs/DECOMP.md,
 * "Controls"):
 *
 *   0x480250  start: 0x47fc40 (input.map, then "<device without its digits>.std" for every device opened, e.g.
 *             joystick.std), 0x47fe20 (gamekey.map), the keyboard made the focus device (0x4df028)
 *   0x47f880  one map file: "name {" headers, then for an analog function one "+|- device channel" line and its
 *             chord lines up to "}", for a discrete one only chord lines. Lines are read by 0x47f160 (cut at '#' or
 *             the newline, all-white lines skipped). Names compare without case (0x496c00)
 *   0x47f6c0  a chord: at most 8 "+|- device channel" lines up to a line starting with '}'; '+' = must be held,
 *             '-' = must not be held. The control is dropped when the LAST line's channel is unknown
 *   0x47f550 / 0x47f1f0  the analog sinks (100) and analog function records (100, 0x34 bytes)
 *   0x47eee0 / 0x47ed20  devices by name (at most 5): "keyboard" (0x4e91f8), "mouse" (0x4de060), "joystick<n>"
 *             (0x4e94c0); 0x47ef40 / 0x47f030 channels by name (a leading digit: the number itself)
 *   0x480290  once a frame: reset / set of analog records, every discrete function cleared, the devices polled, each
 *             control's chord tested (functions of type 2 only on the chord's rising edge), each analog sink
 *             (0x4800a0: the keyboard's _plus / _minus ramps; else the device's value when it changed), the outputs
 *   0x47fe20  gamekey.map: "NAME KEY[+KEY...]" -> a 0x1001-entry table from key codes to game-key ids (0x4e6fe8)
 *
 * The function table (0x4e6340, 0x20 bytes each: name, value, type 0 analog / 1 held / 2 pressed, rest value, min,
 * max, ramp shift, output shift) is input.c's fn_table, in the same order (enum input_fn).
 *
 * The port's own: all four joysticks and the mouse always exist (the original drops a binding to a device that is
 * not plugged in when the map is read; here the device just reads as idle until it is plugged in), every joystick
 * has all six axes, 32 buttons and the hat (the original names only what JOYCAPS reports), and the errors the
 * retail build throws away (0x407470 is an empty function) are kept for input_errors().
 */
#ifndef I76_INPUT_H
#define I76_INPUT_H
#include <stddef.h>
#include <stdint.h>

/* the functions, in the order of the original's table at 0x4e6340 */
enum input_fn {
    IN_THROTTLE, IN_THROTTLE_UP, IN_THROTTLE_DOWN, IN_STEER, IN_STEER_RESET, IN_STEER_RIGHT, IN_STEER_LEFT,
    IN_WEAPON_FIRE, IN_WEAPON_CYCLE, IN_WEAPON_LINK, IN_HARDPOINT1_FIRE, IN_HARDPOINT2_FIRE, IN_HARDPOINT3_FIRE,
    IN_HARDPOINT4_FIRE, IN_HARDPOINT5_FIRE, IN_SPECIAL1, IN_SPECIAL2, IN_SPECIAL3, IN_START_ENGINE, IN_TOGGLE_LIGHTS,
    IN_E_BRAKE, IN_SHIFT_UP, IN_SHIFT_DOWN, IN_MENU_ITEM, IN_MENU_ITEM_RESET, IN_MENU_VALUE, IN_MENU_VALUE_RESET,
    IN_MENU_ENTER, IN_MENU_ABORT, IN_PILOT_YAW_DELTA, IN_PILOT_YAW_PLUS, IN_PILOT_YAW_MINUS, IN_PILOT_YAW_RESET,
    IN_PILOT_PITCH, IN_PILOT_PITCH_PLUS, IN_PILOT_PITCH_MINUS, IN_PILOT_PITCH_RESET, IN_PILOT_ROLL, IN_PILOT_ROLL_PLUS,
    IN_PILOT_ROLL_MINUS, IN_PILOT_ROLL_RESET, IN_PILOT_GLANCE_LEFT, IN_PILOT_GLANCE_RIGHT, IN_PILOT_GLANCE_UP,
    IN_PILOT_GLANCE_DOWN, IN_PILOT_GLANCE_TARGET, IN_TRACK_DISTANCE, IN_TRACK_DISTANCE_PLUS, IN_TRACK_DISTANCE_MINUS,
    IN_TRACK_PITCH_DELTA, IN_TRACK_PITCH_PLUS, IN_TRACK_PITCH_MINUS, IN_TRACK_YAW_DELTA, IN_TRACK_YAW_PLUS,
    IN_TRACK_YAW_MINUS, IN_ZOOM_FACTOR, IN_ZOOM_FACTOR_PLUS, IN_ZOOM_FACTOR_MINUS, IN_ZOOM_FACTOR_RESET,
    IN_OVERVIEW_Z_DELTA, IN_OVERVIEW_Z_PLUS, IN_OVERVIEW_Z_MINUS, IN_OVERVIEW_X_DELTA, IN_OVERVIEW_X_PLUS,
    IN_OVERVIEW_X_MINUS, IN_OVERVIEW_ZOOM_DELTA, IN_OVERVIEW_ZOOM_PLUS, IN_OVERVIEW_ZOOM_MINUS, IN_SHOW_MAP,
    IN_SHOW_NOTEPAD, IN_HONK_HORN, IN_POETRY, IN_TOGGLE_BINOCULARS, IN_RADAR_RANGE_TOGGLE, IN_RADAR_RANGE_RESET,
    IN_RADAR_CAMERA_TOGGLE, IN_TARGET_NEAREST_ENEMY, IN_NEXT_TARGET, IN_PREV_TARGET, IN_FRONTAL_TARGET,
    IN_RESET_TARGET, IN_REVERSE_DIRECTION, IN_TOGGLE_CMBT_VIEW,
    IN_FUNCTIONS
};
enum { INPUT_ANALOG = 0, INPUT_HELD = 1, INPUT_PRESSED = 2 };   /* the table's type (+8) */

/* the devices the port knows (the original's three drivers, with up to 4 joysticks) */
enum { INPUT_KEYBOARD, INPUT_MOUSE, INPUT_JOYSTICK1, INPUT_JOYSTICK2, INPUT_JOYSTICK3, INPUT_JOYSTICK4, INPUT_KINDS };
#define INPUT_ANALOG_CHANNELS 16          /* per device: 16 analog values then 128 discrete bits (0x581d18, 0x50 each) */
#define INPUT_DISCRETE_CHANNELS 128

/* keyboard channels: 0x4e8ac0's names; the number is the Windows scan code less 1, the extended keys moved by
 * 0x4e9090 (0x4810e0). The plain arrows / Home / End / PageUp / PageDown / Insert / Delete are the KEYPAD's keys;
 * the separate block's are the "Grey" ones */
enum {
    KB_ESC = 0, KB_ONE = 1, KB_ZERO = 10, KB_MINUS, KB_EQUAL, KB_BACKSPACE, KB_TAB, KB_Q, KB_W, KB_E, KB_R, KB_T,
    KB_Y, KB_U, KB_I, KB_O, KB_P, KB_LEFTBRACKET, KB_RIGHTBRACKET, KB_ENTER, KB_LEFTCONTROL, KB_A, KB_S, KB_D, KB_F,
    KB_G, KB_H, KB_J, KB_K, KB_L, KB_SEMICOLON, KB_QUOTE, KB_BACKQUOTE, KB_LEFTSHIFT, KB_BACKSLASH, KB_Z, KB_X, KB_C,
    KB_V, KB_B, KB_N, KB_M, KB_COMMA, KB_PERIOD, KB_SLASH, KB_RIGHTSHIFT, KB_GREYSTAR, KB_LEFTALT, KB_SPACE,
    KB_CAPSLOCK, KB_F1, KB_F10 = 67, KB_NUMLOCK, KB_SCROLLLOCK, KB_HOME, KB_UPARROW, KB_PAGEUP, KB_GREYMINUS,
    KB_LEFTARROW, KB_KEYPAD5, KB_RIGHTARROW, KB_GREYPLUS, KB_END, KB_DOWNARROW, KB_PAGEDOWN, KB_INSERT, KB_DELETE,
    KB_SYSREQ, KB_KEYPADENTER, KB_LEFTBACKSLASH, KB_F11, KB_F12, KB_GREYSLASH, KB_PA1, KB_F13, KB_F14, KB_F15,
    KB_GREYHOME, KB_GREYUPARROW, KB_GREYPAGEUP, KB_GREYLEFTARROW, KB_GREYRIGHTARROW, KB_GREYEND, KB_GREYDOWNARROW,
    KB_GREYPAGEDOWN, KB_GREYINSERT, KB_GREYDELETE, KB_RIGHTCTRL = 111, KB_RIGHTALT = 112,
    KB_ANY_SHIFT = 118, KB_ANY_CONTROL = 119, KB_ANY_ALT = 120, KB_CHANNELS = 121
};
/* mouse: analog 0 "Down/Up", 1 "Left/Right" (-65536 .. 65536 across the window, 0x47b7d0); bits 0 LeftBtn,
 * 1 MiddleBtn, 2 RightBtn */
/* joystick: analog 0 "Down/Up" (Y), 1 "Left/Right" (X), 2 "Throttle" (Z), 3 "Rudder" (R), 4 "5thAxis" (U),
 * 5 "6thAxis" (V) in -65536 .. 65536 (0x483880 -> 0x483bb0: input_axis_curve); bits 0 .. 31 "Button1" ..
 * "Button32", 32 .. 35 "HatUp" "HatRight" "HatDown" "HatLeft" (the original puts the hat after the last button) */
#define INPUT_JOY_HAT 32

typedef struct input input;

input *input_new(void);
void   input_free(input *in);

/* 0x47f880: one INPUT.MAP-style text (input.map, keyboard.map, joystick.map, input.def, *.std). Adds to the
 * bindings already there; returns 1, or 0 where the original stops reading (what was read before stays) */
int  input_parse_map(input *in, const char *text, size_t len);
/* 0x47fc40: input.map, then each opened device's .std, through a reader (the game folder's files; NULL: absent).
 * Returns 0 if input.map cannot be read */
typedef uint8_t *(*input_reader)(void *ctx, const char *name, size_t *len);
int  input_load(input *in, input_reader rd, void *ctx);
/* 0x47fe20: GAMEKEY.MAP. Always returns 1 (its errors skip the line) unless text is NULL */
int  input_parse_gamekeys(input *in, const char *text, size_t len);
/* what went wrong while reading, one message per line ("" if nothing) - the retail build discards them */
const char *input_errors(const input *in);

/* the device table (0x47eee0): index of the named device, opening it when it is one the port knows, else -1 */
int  input_device(input *in, const char *name);
/* the device index of a kind (INPUT_KEYBOARD ..), opening it; -1 when the table (5) is full */
int  input_device_of(input *in, int kind);

/* the front end's reports, in the original's channel numbers. Keyboard keys latch as 0x4810e0 has them (a key
 * pressed and let go between two frames still shows for one frame; Shift / Control / Alt also set the "any"
 * channels 118 - 120); other devices report what they hold at the next frame */
void input_key(input *in, int kind, int channel, int down);
void input_axis(input *in, int kind, int channel, int value);
/* all of a device's channels let go (focus lost, joystick unplugged) */
void input_release(input *in, int kind);
/* 0x4834a0 + 0x483bb0: a raw axis reading between min and max to the original's -65536 .. 65536: centre min +
 * ftol(range / 2), d = raw - centre, ftol((d x 2 / range)^2 x 65536) with d's sign, clamped (no dead zone is applied:
 * the 1/16 the driver works out is never read) */
int  input_axis_curve(int raw, int min, int max);

/* 0x480290: once a game frame, dt the frame's time (0x450f30) */
void input_frame(input *in, float dt);
/* 0x4df024: 1 the game's controls (the default), 0 only the "menu_" ones */
void input_set_game(input *in, int on);

/* this frame's values: a discrete function 0 / 1; an analog one the original's integer (throttle and steer are
 * 16.16: -65536 .. 65536) */
int  input_on(const input *in, int fn);
int  input_value(const input *in, int fn);
/* 1 if INPUT.MAP gave the analog function a record (0x480290 writes its value only then) */
int  input_analog_bound(const input *in, int fn);
/* the table, for tools: name, type; -1 if no such function */
const char *input_fn_name(int fn);
int  input_fn_type(int fn);
int  input_fn_find(const char *name);
/* bindings read: discrete controls, analog sinks, analog records; and a control's description for tools */
void input_counts(const input *in, int *controls, int *sinks, int *records);
int  input_describe(const input *in, int k, char *out, size_t n);    /* controls then sinks; 0 past the end */
const char *input_channel_name(int kind, int analog, int channel);   /* NULL if none */
/* the '+' channels of the first control bound to fn that uses only that device kind (for harnesses that press a
 * function by name): how many were written to chans, 0 if there is no such control */
int  input_binding(const input *in, int fn, int kind, int *chans, int max);

/* game keys (0x4e6da0's names and ids; 0x4e7fe8's key names and codes). A key code: the key's character in lower
 * case or the special code (0x4e8e90: F1 0xb1 .. F12 0xbc, Insert 0xc0, Delete 0xc1, Home 0xc2, End 0xc3, PageUp
 * 0xc4, PageDown 0xc5, Up 0xc6, Down 0xc7, Right 0xc8, Left 0xc9, Pause 0x1ff ...), plus 0x100 Control, 0x200 Shift,
 * 0x400 Alt (0x481030) */
enum { GK_COCKPIT_VIEW = 1, GK_FREEEYE_VIEW, GK_CHASE_VIEW, GK_OVER_VIEW, GK_TRACK_VIEW, GK_NEXT_VEHICLE,
       GK_PREV_VEHICLE, GK_NEXT_STRUCTURE, GK_PREV_STRUCTURE, GK_SAVE_SCREEN, GK_TOGGLE_REARVIEW,
       GK_PRESET_VIEW_1 = 0x0d, GK_MAIN_MENU = 0x20, GK_SELF_DESTRUCT = 0x23, GK_PAUSE_GAME = 0x2c,
       GK_EXIT_SIM_FAIL = 0x2d, GK_EXIT_SIM_SUCCEED = 0x2e, GK_TOGGLE_VIDEOMODE = 0x55 };
int  input_gamekey(const input *in, int code);          /* the id bound to a key code, 0 none */
const char *input_gamekey_name(int id);                 /* NULL if no such id */
int  input_gamekey_count(const input *in);              /* table entries set */

/* the functions the game uses this frame into its input record (game.h): the driving keys, the analog throttle and
 * steer, and the weapon functions */
struct game_input;
void input_game(const input *in, struct game_input *g);
#endif

/*
 * input.c - INPUT.MAP / GAMEKEY.MAP and the control frame, rebuilt from I76.EXE 0x47ed20 .. 0x4812b0 (input.h, and
 * docs/DECOMP.md "Controls", say what is from where).
 */
#include "input.h"
#include "game.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEVICES  5      /* 0x47ed51: "Too many input devices specified" from the sixth */
#define MAX_CONTROLS 100    /* 0x47fa17 */
#define MAX_SINKS    100    /* 0x47f5fd */
#define MAX_RECORDS  100    /* 0x47f244 */
#define MAX_CHORD    8      /* 0x47f733 */

/* 0x4e6340: name, type (+8), rest value (+0xc), min (+0x10), max (+0x14), ramp shift (+0x18), output shift (+0x1c) */
static const struct { const char *name; int type, rest, min, max, ramp, shift; } fn_table[IN_FUNCTIONS] = {
    { "throttle", 0, 0, -1, 1, 6, 0 },
    { "throttle_up", 1, 0, 0, 0, 0, 0 },
    { "throttle_down", 1, 0, 0, 0, 0, 0 },
    { "steer", 0, 0, -1, 1, 6, 0 },
    { "steer_reset", 1, 0, 0, 0, 0, 0 },
    { "steer_right", 1, 0, 0, 0, 0, 0 },
    { "steer_left", 1, 0, 0, 0, 0, 0 },
    { "weapon_fire", 1, 0, 0, 0, 0, 0 },
    { "weapon_cycle", 2, 0, 0, 0, 0, 0 },
    { "weapon_link", 2, 0, 0, 0, 0, 0 },
    { "hardpoint1_fire", 1, 0, 0, 0, 0, 0 },
    { "hardpoint2_fire", 1, 0, 0, 0, 0, 0 },
    { "hardpoint3_fire", 1, 0, 0, 0, 0, 0 },
    { "hardpoint4_fire", 1, 0, 0, 0, 0, 0 },
    { "hardpoint5_fire", 1, 0, 0, 0, 0, 0 },
    { "special1", 2, 0, 0, 0, 0, 0 },
    { "special2", 2, 0, 0, 0, 0, 0 },
    { "special3", 2, 0, 0, 0, 0, 0 },
    { "start_engine", 2, 0, 0, 0, 0, 0 },
    { "toggle_lights", 2, 0, 0, 0, 0, 0 },
    { "e_brake", 1, 0, 0, 0, 0, 0 },
    { "shift_up", 2, 0, 0, 0, 0, 0 },
    { "shift_down", 2, 0, 0, 0, 0, 0 },
    { "menu_item", 0, 0, -1, 1, 4, 0 },
    { "menu_item_reset", 1, 0, 0, 0, 0, 0 },
    { "menu_value", 0, 0, -1, 1, 4, 0 },
    { "menu_value_reset", 1, 0, 0, 0, 0, 0 },
    { "menu_enter", 2, 0, 0, 0, 0, 0 },
    { "menu_abort", 2, 0, 0, 0, 0, 0 },
    { "pilot_yaw_delta", 0, 0, -90, 170, 4, 0 },
    { "pilot_yaw_plus", 1, 0, 0, 0, 0, 0 },
    { "pilot_yaw_minus", 1, 0, 0, 0, 0, 0 },
    { "pilot_yaw_reset", 1, 0, 0, 0, 0, 0 },
    { "pilot_pitch", 0, 0, -10, 0, 4, 0 },
    { "pilot_pitch_plus", 1, 0, 0, 0, 0, 0 },
    { "pilot_pitch_minus", 1, 0, 0, 0, 0, 0 },
    { "pilot_pitch_reset", 1, 0, 0, 0, 0, 0 },
    { "pilot_roll", 0, 0, -30, 30, 0, 0 },
    { "pilot_roll_plus", 1, 0, 0, 0, 0, 0 },
    { "pilot_roll_minus", 1, 0, 0, 0, 0, 0 },
    { "pilot_roll_reset", 1, 0, 0, 0, 0, 0 },
    { "pilot_glance_left", 1, 0, 0, 0, 0, 0 },
    { "pilot_glance_right", 1, 0, 0, 0, 0, 0 },
    { "pilot_glance_up", 1, 0, 0, 0, 0, 0 },
    { "pilot_glance_down", 1, 0, 0, 0, 0, 0 },
    { "pilot_glance_target", 1, 0, 0, 0, 0, 0 },
    { "track_distance", 0, 4, 1, 10, 4, 16 },
    { "track_distance_plus", 1, 0, -2, 2, 0, 0 },
    { "track_distance_minus", 1, 0, -2, 2, 0, 0 },
    { "track_pitch_delta", 0, 0, -10, 10, 3, 16 },
    { "track_pitch_plus", 1, 0, 0, 0, 0, 0 },
    { "track_pitch_minus", 1, 0, 0, 0, 0, 0 },
    { "track_yaw_delta", 0, 0, -10, 10, 3, 16 },
    { "track_yaw_plus", 1, 0, -10, 10, 0, 0 },
    { "track_yaw_minus", 1, 0, -10, 10, 0, 0 },
    { "zoom_factor", 0, 8, 8, 10, 6, 0 },
    { "zoom_factor_plus", 1, 0, 0, 0, 0, 0 },
    { "zoom_factor_minus", 1, 0, 0, 0, 0, 0 },
    { "zoom_factor_reset", 1, 0, 0, 0, 0, 0 },
    { "overview_z_delta", 0, 0, -32, 32, 4, 16 },
    { "overview_z_plus", 1, 0, 0, 0, 0, 0 },
    { "overview_z_minus", 1, 0, 0, 0, 0, 0 },
    { "overview_x_delta", 0, 0, -32, 32, 4, 16 },
    { "overview_x_plus", 1, 0, 0, 0, 0, 0 },
    { "overview_x_minus", 1, 0, 0, 0, 0, 0 },
    { "overview_zoom_delta", 0, 0, -32, 32, 4, 16 },
    { "overview_zoom_plus", 1, 0, 0, 0, 0, 0 },
    { "overview_zoom_minus", 1, 0, 0, 0, 0, 0 },
    { "show_map", 2, 0, 0, 0, 0, 0 },
    { "show_notepad", 2, 0, 0, 0, 0, 0 },
    { "honk_horn", 1, 0, 0, 0, 0, 0 },
    { "poetry", 2, 0, 0, 0, 0, 0 },
    { "toggle_binoculars", 2, 0, 0, 0, 0, 0 },
    { "radar_range_toggle", 2, 0, 0, 0, 0, 0 },
    { "radar_range_reset", 2, 0, 0, 0, 0, 0 },
    { "radar_camera_toggle", 2, 0, 0, 0, 0, 0 },
    { "target_nearest_enemy", 2, 0, 0, 0, 0, 0 },
    { "next_target", 2, 0, 0, 0, 0, 0 },
    { "prev_target", 2, 0, 0, 0, 0, 0 },
    { "frontal_target", 2, 0, 0, 0, 0, 0 },
    { "reset_target", 2, 0, 0, 0, 0, 0 },
    { "reverse_direction", 2, 0, 0, 0, 0, 0 },
    { "toggle_cmbt_view", 2, 0, 0, 0, 0, 0 },
};

/* the keyboard's channel names (0x4e8ac0, 121 entries; NULL where the original has none: the Alt keys) */
static const char *const kb_names[KB_CHANNELS] = {
    "*Esc", "One", "Two", "Three", "Four", "Five", "Six", "Seven",
    "Eight", "Nine", "Zero", "Minus", "Equal", "Backspace", "Tab", "Q",
    "W", "E", "R", "T", "Y", "U", "I", "O",
    "P", "LeftBracket", "RightBracket", "Enter", "LeftControl", "A", "S", "D",
    "F", "G", "H", "J", "K", "L", "Semicolon", "Quote",
    "BackQuote", "LeftShift", "BackSlash", "Z", "X", "C", "V", "B",
    "N", "M", "Comma", "Period", "Slash", "RightShift", "GreyStar", NULL,
    "Space", "CAPSLock", "F1", "F2", "F3", "F4", "F5", "F6",
    "F7", "F8", "F9", "F10", "NUMLock", "ScrollLock", "Home", "UpArrow",
    "PageUp", "GreyMinus", "LeftArrow", "Keypad5", "RightArrow", "GreyPlus", "End", "DownArrow",
    "PageDown", "Insert", "Delete", "SYSREQ", "KeypadEnter", "LeftBackSlash", "F11", "F12",
    "GreySlash", "PA1", "F13", "F14", "F15", "GreyHome", "GreyUpArrow", "GreyPageUp",
    "GreyLeftArrow", "GreyRightArrow", "GreyEnd", "GreyDownArrow", "GreyPageDown", "GreyInsert", "GreyDelete", "F21",
    "F22", "F23", "F24", "UNNAMED_1", "EraseEOF", NULL, "CopyPlay", "RightCtrl",
    NULL, "CRSel", NULL, "EXSel", "UNAMED_2", "Clear", "Shift", "Control",
    NULL,
};
/* the mouse (0x47b670: 0x4de030, 0x4de048) and a joystick (0x4831a0: 0x4e93f8 .., "Button%d" 0x4e94e0, 0x4e9498 ..) */
static const char *const mouse_analog[2] = { "Down/Up", "Left/Right" };
static const char *const mouse_buttons[3] = { "LeftBtn", "MiddleBtn", "RightBtn" };
static const char *const joy_analog[6] = { "Down/Up", "Left/Right", "Throttle", "Rudder", "5thAxis", "6thAxis" };
static const char *const joy_hat[4] = { "HatUp", "HatRight", "HatDown", "HatLeft" };

/* game keys: 0x4e6da0 (73 x { name, id }) and the key names 0x4e7fe8 (80 x { name, code }) */
static const struct { const char *name; int id; } gk_table[] = {
    { "COCKPIT_VIEW", 0x01 }, { "FREEEYE_VIEW", 0x02 }, { "CHASE_VIEW", 0x03 }, { "OVER_VIEW", 0x04 },
    { "TRACK_VIEW", 0x05 }, { "NEXT_VEHICLE", 0x06 }, { "PREV_VEHICLE", 0x07 }, { "NEXT_STRUCTURE", 0x08 },
    { "PREV_STRUCTURE", 0x09 }, { "SAVE_SCREEN", 0x0a }, { "PRESET_VIEW_1", 0x0d }, { "PRESET_VIEW_2", 0x0e },
    { "PRESET_VIEW_3", 0x0f }, { "PRESET_VIEW_4", 0x10 }, { "PRESET_VIEW_5", 0x11 }, { "PRESET_VIEW_6", 0x12 },
    { "PRESET_VIEW_7", 0x13 }, { "PRESET_VIEW_8", 0x14 }, { "PRESET_VIEW_9", 0x15 }, { "PRESET_VIEW_10", 0x16 },
    { "PRESET_VIEW_11", 0x17 }, { "PRESET_VIEW_12", 0x18 }, { "FSM_DEBUGGER", 0x1f }, { "MAIN_MENU", 0x20 },
    { "TOGGLE_REARVIEW", 0x0b }, { "SELF_DESTRUCT", 0x23 }, { "RAISE_DEAD", 0x24 }, { "CHAT_TOGGLE", 0x25 },
    { "CHAT_SENDTOALL", 0x26 }, { "SCORE_TOGGLE", 0x27 }, { "TOGGLE_ALL_NAMES", 0x28 }, { "INVITE_ACCEPT", 0x29 },
    { "INVITE_DECLINE", 0x2a }, { "INVITE_SKIP", 0x2b }, { "PAUSE_GAME", 0x2c }, { "EXIT_SIM_FAIL", 0x2d },
    { "EXIT_SIM_SUCCEED", 0x2e }, { "MONO_DEBUG_TOGGLE", 0x2f }, { "MONO_DEBUG_NEXT_SCREEN", 0x30 },
    { "MONO_DEBUG_PREV_SCREEN", 0x31 }, { "MONO_DEBUG_PAGE_UP", 0x32 }, { "MONO_DEBUG_PAGE_DOWN", 0x33 },
    { "DAMAGE_DEBUG_NEXT_TARGET", 0x34 }, { "DAMAGE_DEBUG_PREV_TARGET", 0x35 }, { "DAMAGE_DEBUG_FIRE", 0x36 },
    { "HASH_DEBUG_NEXT", 0x37 }, { "HASH_DEBUG_PREV", 0x38 }, { "ALTREP_DEBUG_NEXTREP", 0x39 },
    { "ALTREP_DEBUG_PREVREP", 0x3a }, { "NETWORK_POSLOG_TOGGLE", 0x3b }, { "SET_SPEED_OFF", 0x3c },
    { "SET_SPEED_SLOW", 0x3d }, { "SET_SPEED_MED", 0x3e }, { "SET_SPEED_FAST", 0x3f }, { "KILL_TARGET", 0x40 },
    { "DEBUG_CRITICAL_HITS_1", 0x41 }, { "DEBUG_CRITICAL_HITS_2", 0x42 }, { "DEBUG_CRITICAL_HITS_3", 0x43 },
    { "DEBUG_CRITICAL_HITS_4", 0x44 }, { "DEBUG_CRITICAL_HITS_5", 0x45 }, { "DEBUG_CRITICAL_HITS_6", 0x46 },
    { "DEBUG_CRITICAL_HITS_7", 0x47 }, { "DEBUG_CRITICAL_HITS_8", 0x48 }, { "DEBUG_CRITICAL_HITS_9", 0x49 },
    { "DEBUG_CRITICAL_HITS_0", 0x4a }, { "TOGGLE_TEXT_MAPS", 0x4b }, { "TOGGLE_TERRAIN_TEXT_MAPS", 0x4c },
    { "TOGGLE_FRAMERATE", 0x4d }, { "TOGGLE_NETDEBUG", 0x4e }, { "TOGGLE_ARCADE_MODE", 0x53 },
    { "TOGGLE_USER_DAMAGE", 0x54 }, { "TOGGLE_VIDEOMODE", 0x55 }, { "WIGGLE", 0x56 },
};
#define GK_NAMES ((int)(sizeof gk_table / sizeof gk_table[0]))
static const struct { const char *name; int code; } gk_keys[80] = {
    { "Esc", 0x1b }, { "Escape", 0x1b }, { "One", 0x31 }, { "Two", 0x32 }, { "Three", 0x33 },
    { "Four", 0x34 }, { "Five", 0x35 }, { "Six", 0x36 }, { "Seven", 0x37 }, { "Eight", 0x38 },
    { "Nine", 0x39 }, { "Zero", 0x30 }, { "Minus", 0x2d }, { "Equal", 0x3d }, { "Backspace", 0x8 },
    { "BSP", 0x8 }, { "Tab", 0x9 }, { "LeftBracket", 0x5b }, { "RightBracket", 0x5d }, { "Enter", 0xd },
    { "Semicolon", 0x3b }, { "Quote", 0x22 }, { "BackQuote", 0x27 }, { "BackSlash", 0x5c }, { "Comma", 0x2c },
    { "Period", 0x2e }, { "Slash", 0x2f }, { "GreyStar", 0xcb }, { "Space", 0x20 }, { "CAPSLock", 0x800 },
    { "CAPS", 0x800 }, { "F1", 0xb1 }, { "F2", 0xb2 }, { "F3", 0xb3 }, { "F4", 0xb4 },
    { "F5", 0xb5 }, { "F6", 0xb6 }, { "F7", 0xb7 }, { "F8", 0xb8 }, { "F9", 0xb9 },
    { "F10", 0xba }, { "Home", 0xc2 }, { "UpArrow", 0xc6 }, { "PageUp", 0xc4 }, { "PGUP", 0xc4 },
    { "GreyMinus", 0xcc }, { "LeftArrow", 0xc9 }, { "Keypad5", 0x35 }, { "RightArrow", 0xc8 }, { "GreyPlus", 0xcd },
    { "End", 0xc3 }, { "DownArrow", 0xc7 }, { "PageDown", 0xc5 }, { "PGDN", 0xc5 }, { "Insert", 0xc0 },
    { "Delete", 0xc1 }, { "DEL", 0xc1 }, { "KeypadEnter", 0xd }, { "LeftBackSlash", 0x5c }, { "F11", 0xbb },
    { "F12", 0xbc }, { "GreySlash", 0xca }, { "GreyHome", 0xc2 }, { "GreyUpArrow", 0xc6 }, { "GreyPageUp", 0xc4 },
    { "GreyLeftArrow", 0xc9 }, { "GreyRightArrow", 0xc8 }, { "GreyEnd", 0xc3 }, { "GreyDownArrow", 0xc7 }, { "GreyPageDown", 0xc5 },
    { "GreyInsert", 0xc0 }, { "GreyDelete", 0xc1 }, { "Clear", 0xc }, { "Shift", 0x200 }, { "Control", 0x100 },
    { "CTRL", 0x100 }, { "Alt", 0x400 }, { "Pause", 0x1ff }, { "Pound", 0x23 }, { "Plus", 0x2b },
};
#define GK_MAP 0x1001

typedef struct { int kind, bit, neg; } chord_entry;          /* 0x47f6c0: the bits' word, the mask, '-' */
typedef struct {                                             /* 0x4e3688, 0x70 bytes */
    int fn;                  /* +0 the function's value */
    int edge;                /* +4 byte: 1 for type 2 (pressed) */
    int prev;                /* +5 byte: the chord's result last frame */
    int n;                   /* +8 */
    int menu;                /* +0xc: the function's name starts "menu_" */
    chord_entry c[MAX_CHORD];/* +0x10 */
} control;
typedef struct {                                             /* 0x4e2238, 0x34 bytes */
    int fn;                  /* +0 */
    int delta;               /* +4: points at +0x1c (names with "_delta"), else at +0x18 */
    int range, minfp, rest;  /* +8 max - min, +0xc min << 16, +0x10 the rest value in -65536 .. 65536 */
    int shift;               /* +0x14 byte: output shift (table +0x1c) */
    int processed;           /* +0x15 byte: the keys have had this record this frame */
    int vel, cur;            /* +0x18, +0x1c */
    int ramp;                /* +0x20 (table +0x18) */
    int plus, minus, reset, set;   /* +0x24 .. +0x30: "<base>_plus" ... functions, -1 none */
} arecord;
typedef struct {                                             /* 0x4df038, 0x80 bytes */
    int kind, chan;          /* +0 device (here its kind; -1 none), +4 channel */
    int has_dev;             /* +8 the device's analog value (non-null) */
    int last;                /* +0xc */
    int sign;                /* +0x10: -1 for '-', 1 for '+' */
    int rec;                 /* +0x14: the analog record, -1 none */
    int n;                   /* +0x18 */
    chord_entry c[MAX_CHORD];/* +0x1c */
    int menu;                /* +0x7c */
} sink;
typedef struct { char name[40]; int connected, kind; } device;   /* 0x4e6268 (0x28 each), 0x4e6250 */
typedef struct {
    int analog[INPUT_ANALOG_CHANNELS];       /* what the last poll reported (0x581d18 + 0x50 d) */
    uint32_t bits[4];
    int now[INPUT_ANALOG_CHANNELS];          /* what the front end says the device is doing */
    uint32_t down[4], released[4];           /* the keyboard's latches (0x5e2fb0, 0x5e2fc0) */
} dstate;

struct input {
    device   dev[MAX_DEVICES];
    int      ndev;
    control  ctl[MAX_CONTROLS + 1];
    int      nctl;
    sink     snk[MAX_SINKS + 1];
    int      nsnk;
    arecord  rec[MAX_RECORDS + 1];
    int      nrec;
    int      val[IN_FUNCTIONS];              /* 0x4def70 .. 0x4df00f */
    int      game_on;                        /* 0x4df024 */
    int      line;                           /* 0x4df030 */
    dstate   st[INPUT_KINDS];
    uint8_t  gk[GK_MAP];                     /* 0x4e6fe8 */
    char     err[4096];
};

/* ---- small helpers: the C library as the original's (MSVC) has it ---- */

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }     /* 0x498370 */
static int stricmp_(const char *a, const char *b)                             /* 0x496c00 */
{
    for (;; a++, b++) {
        int x = lower((unsigned char)*a), y = lower((unsigned char)*b);
        if (x != y) return x < y ? -1 : 1;
        if (!x) return 0;
    }
}
static int is_space(int c) { return c == ' ' || (c >= 9 && c <= 13); }      /* _SPACE: 0x4ebfb8 flag 8 */
static int is_digit(int c) { return c >= '0' && c <= '9'; }                 /* flag 4 */
static int asr(int x, int s) { return x >= 0 ? x >> s : ~(~x >> s); }      /* sar */
static int ftol_(double x) { return (int)x; }                               /* 0x496690: truncation */

static void error(input *in, const char *fmt, ...)
{
    size_t l = strlen(in->err);
    if (l + 2 >= sizeof in->err) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(in->err + l, sizeof in->err - l - 1, fmt, ap);
    va_end(ap);
    l = strlen(in->err);
    in->err[l] = '\n';
    in->err[l + 1] = 0;
}

/* a text file as fopen(.., "r") reads it: CR LF becomes LF, a Ctrl-Z ends it */
typedef struct { const char *p, *end; } src;
static int src_getc(src *s)
{
    if (s->p >= s->end) return -1;
    int c = (unsigned char)*s->p++;
    if (c == 0x1a) { s->p = s->end; return -1; }
    if (c == '\r' && s->p < s->end && *s->p == '\n') { s->p++; return '\n'; }
    return c;
}
/* fgets(buf, 255, f) */
static int src_gets(src *s, char *buf)
{
    int n = 0, c = 0;
    while (n < 254 && (c = src_getc(s)) >= 0) {
        buf[n++] = (char)c;
        if (c == '\n') break;
    }
    buf[n] = 0;
    return n > 0;
}
/* 0x47f160: the next line that is not blank, cut at the newline or a '#'; 0 at the end */
static int next_line(input *in, src *s, char *buf)
{
    for (;;) {
        if (!src_gets(s, buf)) return 0;
        in->line++;
        int any = 0;
        for (char *p = buf; *p; p++) {
            if (*p == '\n' || *p == '#') { *p = 0; break; }
            if (!is_space((unsigned char)*p)) any = 1;
        }
        if (any) return 1;
    }
}
/* sscanf's %s: skip white space, copy the run that follows */
static const char *scan_word(const char *p, char *out, size_t n)
{
    while (*p && is_space((unsigned char)*p)) p++;
    if (!*p) return NULL;
    size_t k = 0;
    while (*p && !is_space((unsigned char)*p)) {
        if (k + 1 < n) out[k++] = *p;
        p++;
    }
    out[k] = 0;
    return p;
}
/* sscanf(line, " %1[+-] %s %s", sign, device, channel): how many were filled */
static int scan_binding(const char *p, char *sign, char *dev, size_t dn, char *ch, size_t cn)
{
    while (*p && is_space((unsigned char)*p)) p++;
    if (*p != '+' && *p != '-') return 0;
    *sign = *p++;
    if (!(p = scan_word(p, dev, dn))) return 1;
    if (!scan_word(p, ch, cn)) return 2;
    return 3;
}

/* ---- devices ---- */

static int kind_of(const char *name)
{
    if (!stricmp_(name, "keyboard")) return INPUT_KEYBOARD;   /* 0x480dc0: 0x4e8630 */
    if (!stricmp_(name, "mouse")) return INPUT_MOUSE;         /* 0x47b670: 0x4de088 */
    for (int j = 0; j < 4; j++) {                             /* 0x4831a0: "joystick%d", the driver's index + 1 */
        char nm[24];
        snprintf(nm, sizeof nm, "joystick%d", j + 1);
        if (!stricmp_(name, nm)) return INPUT_JOYSTICK1 + j;
    }
    return -1;
}

/* 0x47ed20: open a device the drivers have; else note it as missing */
static int device_open(input *in, const char *name)
{
    int kind = kind_of(name);
    if (in->ndev >= MAX_DEVICES) { error(in, "Too many input devices specified"); return -1; }
    device *d = &in->dev[in->ndev];
    snprintf(d->name, sizeof d->name, "%s", name);
    d->kind = kind;
    d->connected = kind >= 0;
    if (kind < 0) error(in, "The input device \"%s\" does not exist or is not configured properly.", name);
    return d->connected ? in->ndev++ : (in->ndev++, -1);
}

int input_device(input *in, const char *name)                   /* 0x47eee0 */
{
    for (int i = 0; i < in->ndev; i++)
        if (!stricmp_(in->dev[i].name, name)) return in->dev[i].connected ? i : -1;
    return device_open(in, name);
}

int input_device_of(input *in, int kind)
{
    for (int i = 0; i < in->ndev; i++)
        if (in->dev[i].kind == kind) return i;
    static const char *const nm[INPUT_KINDS] = { "keyboard", "mouse", "joystick1", "joystick2", "joystick3", "joystick4" };
    return kind >= 0 && kind < INPUT_KINDS ? device_open(in, nm[kind]) : -1;
}

const char *input_channel_name(int kind, int analog, int ch)
{
    if (ch < 0) return NULL;
    if (kind == INPUT_KEYBOARD) return analog || ch >= KB_CHANNELS ? NULL : kb_names[ch];
    if (kind == INPUT_MOUSE) return analog ? (ch < 2 ? mouse_analog[ch] : NULL) : (ch < 3 ? mouse_buttons[ch] : NULL);
    if (kind >= INPUT_JOYSTICK1 && kind < INPUT_KINDS) {
        if (analog) return ch < 6 ? joy_analog[ch] : NULL;
        static char buttons[32][12];
        if (ch < 32) { snprintf(buttons[ch], sizeof buttons[ch], "Button%d", ch + 1); return buttons[ch]; }
        return ch < INPUT_JOY_HAT + 4 ? joy_hat[ch - INPUT_JOY_HAT] : NULL;
    }
    return NULL;
}
static int channel_count(int kind, int analog)
{
    if (kind == INPUT_KEYBOARD) return analog ? 0 : KB_CHANNELS;
    if (kind == INPUT_MOUSE) return analog ? 2 : 3;
    return analog ? 6 : INPUT_JOY_HAT + 4;
}

/* 0x47ef40 (analog) / 0x47f030 (discrete): a channel by name; a leading digit is the number itself */
static int channel(input *in, int devi, const char *name, int analog)
{
    if (is_digit((unsigned char)name[0])) return atoi(name);
    if (devi < 0) return -1;
    int kind = in->dev[devi].kind, n = channel_count(kind, analog);
    if (!n) {
        error(in, analog ? "No analog input channel named \"%s\". Line %d of input.map." : "No discrete input channel named \"%s\". Line %d",
              name, in->line);
        return -1;
    }
    for (int k = 0; k < n; k++) {
        const char *c = input_channel_name(kind, analog, k);
        if (c && !stricmp_(c, name)) return k;
    }
    error(in, "The input channel \"%s\" on device \"%s\" does not exist.", name, in->dev[devi].name);
    return -1;
}

/* ---- the map file ---- */

int input_fn_find(const char *name)                             /* 0x47f120 */
{
    for (int i = 0; i < IN_FUNCTIONS; i++)
        if (!stricmp_(fn_table[i].name, name)) return i;
    return -1;
}
const char *input_fn_name(int fn) { return fn >= 0 && fn < IN_FUNCTIONS ? fn_table[fn].name : NULL; }
int input_fn_type(int fn) { return fn >= 0 && fn < IN_FUNCTIONS ? fn_table[fn].type : -1; }
static int is_menu(int fn) { return !strncmp(fn_table[fn].name, "menu_", 5); }   /* 0x497f30(name, "menu_", 5) */

/* 0x47f1f0: the analog record of a function, made the first time */
static int record_of(input *in, int fn)
{
    for (int i = 0; i < in->nrec; i++)
        if (in->rec[i].fn == fn) return i;
    if (++in->nrec > MAX_RECORDS) { in->nrec = MAX_RECORDS; error(in, "Too many analog sinks: line %d", in->line); return -1; }
    arecord *r = &in->rec[in->nrec - 1];
    memset(r, 0, sizeof *r);
    r->fn = fn;
    r->delta = strstr(fn_table[fn].name, "_delta") != NULL;
    r->range = fn_table[fn].max - fn_table[fn].min;
    r->minfp = (int)((unsigned)fn_table[fn].min << 16);
    r->shift = fn_table[fn].shift;
    r->rest = (int)((unsigned)fn_table[fn].rest << 16) - r->minfp;
    r->rest = r->rest * 2 / r->range - 0x10000;
    r->ramp = fn_table[fn].ramp;
    r->cur = r->rest;
    /* "<name less _delta>_plus", "_minus", "_set", "_reset" */
    char base[64], nm[80];
    snprintf(base, sizeof base, "%s", fn_table[fn].name);
    char *d = strstr(base, "_delta");
    if (d) *d = 0;
    snprintf(nm, sizeof nm, "%s_plus", base);  r->plus = input_fn_find(nm);
    snprintf(nm, sizeof nm, "%s_minus", base); r->minus = input_fn_find(nm);
    snprintf(nm, sizeof nm, "%s_set", base);   r->set = input_fn_find(nm);
    snprintf(nm, sizeof nm, "%s_reset", base); r->reset = input_fn_find(nm);
    return in->nrec - 1;
}

/* 0x47f550: the sink for a function on a device channel (devname NULL: one for the keyboard's ramps) */
static int sink_of(input *in, int fn, const char *devname, int ch)
{
    for (int i = 0; i < in->nsnk; i++) {
        sink *s = &in->snk[i];
        if (s->rec < 0 || in->rec[s->rec].fn != fn) continue;
        if (!devname) return i;
        if (!s->has_dev) {                         /* a ramps-only sink takes the device */
            int devi = input_device(in, devname);
            s->kind = devi >= 0 ? in->dev[devi].kind : -1;
            s->chan = ch;
            s->has_dev = devi >= 0;
            return i;
        }
    }
    if (in->nsnk + 1 > MAX_SINKS) { error(in, "Too many"); return -1; }
    sink *s = &in->snk[in->nsnk];
    memset(s, 0, sizeof *s);
    int devi = devname ? input_device(in, devname) : -1;
    s->kind = devi >= 0 ? in->dev[devi].kind : -1;
    s->chan = ch;
    s->rec = record_of(in, fn);
    s->has_dev = devi >= 0;
    s->menu = is_menu(fn);
    return in->nsnk++;
}

/* 0x47f6c0: the chord lines up to the '}' */
static int read_chord(input *in, src *f, char *line, int *n, chord_entry *c)
{
    int last = 0;
    *n = 0;
    if (!next_line(in, f, line)) return 1;
    while (line[0] != '}') {
        char sign = 0, dev[100], ch[100];
        if (scan_binding(line, &sign, dev, sizeof dev, ch, sizeof ch) != 3) {
            error(in, "input.map error: line %d, read error - \"%s\".", in->line, line);
            return 0;
        }
        if (*n >= MAX_CHORD) { error(in, "input.map error: line %d, chord too big - \"%s\"", in->line, line); return 0; }
        int devi = input_device(in, dev);
        last = channel(in, devi, ch, 0);
        if (last != -1) {
            c[*n].kind = devi >= 0 ? in->dev[devi].kind : -1;   /* (the original points into device -1's memory) */
            c[*n].bit = last;
            c[*n].neg = sign == '-';
            (*n)++;
        }
        if (!next_line(in, f, line)) break;
    }
    return last != -1;
}

int input_parse_map(input *in, const char *text, size_t len)   /* 0x47f880 */
{
    if (!text) return 0;
    src f = { text, text + len };
    char line[256], name[100];
    if (!next_line(in, &f, line)) return 1;
    for (;;) {
        if (!scan_word(line, name, sizeof name)) { error(in, "input.map error: line %d, read error.", in->line); return 0; }
        int fn = input_fn_find(name);
        if (fn < 0) { error(in, "input.map error: line %d, bad field \"%s\".", in->line, name); return 0; }
        if (fn_table[fn].type == INPUT_ANALOG) {
            if (!next_line(in, &f, line)) { error(in, "input.map error: line %d, unexpected EOF.", in->line); return 0; }
            char sign = 0, dev[100], ch[100];
            if (scan_binding(line, &sign, dev, sizeof dev, ch, sizeof ch) != 3) {
                error(in, "input.map error: line %d, read error - \"%s\".", in->line, name);
                return 0;
            }
            int c = channel(in, input_device(in, dev), ch, 1);
            if (c == -1) {
                /* skip to the '}' */
                while (next_line(in, &f, line) && line[0] != '}') {}
            } else {
                int k = sink_of(in, fn, dev, c);
                if (k < 0) return 0;
                in->snk[k].sign = sign == '-' ? -1 : 1;
                if (!read_chord(in, &f, line, &in->snk[k].n, in->snk[k].c)) return 0;
            }
        } else {
            control *ct = &in->ctl[in->nctl];
            memset(ct, 0, sizeof *ct);
            if (read_chord(in, &f, line, &ct->n, ct->c)) {
                if (fn_table[fn].type == INPUT_HELD) {
                    if (++in->nctl > MAX_CONTROLS) {
                        in->nctl = MAX_CONTROLS;
                        error(in, "input.map error: too many discrete controls: line %d.", in->line);
                        return 0;
                    }
                    ct->fn = fn;
                    ct->edge = 0;
                    ct->menu = is_menu(fn);
                    /* a "<base>_plus" / "_minus" key ramps the analog "<base>" (or "<base>_delta") through a sink of
                     * its own. The name is cut where the file has it: strstr finds "_plus" first, then "_minus" */
                    char base[100];
                    snprintf(base, sizeof base, "%s", name);
                    char *cut = strstr(base, "_plus");
                    if (!cut) cut = strstr(base, "_minus");
                    if (cut) {
                        *cut = 0;
                        int b = input_fn_find(base);
                        if (b < 0) {
                            strncat(base, "_delta", sizeof base - strlen(base) - 1);
                            b = input_fn_find(base);
                        }
                        if (b >= 0 && sink_of(in, b, NULL, 0) < 0) return 0;
                    }
                } else {
                    in->nctl++;   /* (the original makes no count check here) */
                    if (in->nctl > MAX_CONTROLS) { in->nctl = MAX_CONTROLS; error(in, "input.map error: too many discrete controls: line %d.", in->line); return 0; }
                    ct->fn = fn;
                    ct->edge = 1;
                    ct->menu = is_menu(fn);
                }
            }
        }
        if (!next_line(in, &f, line)) return 1;
    }
}

int input_load(input *in, input_reader rd, void *ctx)           /* 0x47fc40 */
{
    size_t len = 0;
    uint8_t *d = rd(ctx, "input.map", &len);
    if (!d) { error(in, "input.map error: can't open file."); return 0; }
    input_parse_map(in, (const char *)d, len);
    free(d);
    /* each device opened: "<name less its trailing digits>.std" (the count is read again every time round) */
    for (int i = 0; i < in->ndev; i++) {
        if (!in->dev[i].connected) continue;
        char nm[48];
        snprintf(nm, sizeof nm, "%s", in->dev[i].name);
        for (size_t l = strlen(nm); l > 0 && is_digit((unsigned char)nm[l - 1]); l--) nm[l - 1] = 0;
        strncat(nm, ".std", sizeof nm - strlen(nm) - 1);
        if ((d = rd(ctx, nm, &len)) != NULL) {
            input_parse_map(in, (const char *)d, len);
            free(d);
        }
    }
    return 1;
}

/* ---- the frame ---- */

static int held(const input *in, int kind, int bit)
{
    if (kind < 0 || bit < 0 || bit >= INPUT_DISCRETE_CHANNELS) return 0;
    return (in->st[kind].bits[bit >> 5] >> (bit & 31)) & 1;
}
static int chord(const input *in, int n, const chord_entry *c)  /* 0x47f830 */
{
    for (int k = 0; k < n; k++)
        if (held(in, c[k].kind, c[k].bit) == c[k].neg) return 0;
    return 1;
}

/* 0x480e50 (keyboard), 0x47b7d0 (mouse), 0x483880 (joystick) */
static void poll(input *in, int kind)
{
    dstate *s = &in->st[kind];
    if (kind == INPUT_KEYBOARD) {
        const uint32_t alt = 1u << (KB_ANY_ALT & 31);
        if ((s->down[3] & alt) && (s->released[3] & alt)) { s->down[3] &= ~alt; s->released[3] &= ~alt; }
        if (s->down[3] & alt) return;          /* while Alt is held the keyboard reports nothing new */
        for (int i = 0; i < 4; i++) {
            s->bits[i] = s->down[i];
            s->down[i] &= ~s->released[i];
            s->released[i] = 0;
        }
        return;
    }
    memcpy(s->bits, s->down, sizeof s->bits);
    memcpy(s->analog, s->now, sizeof s->analog);
}

/* 0x4800a0: the keyboard's ramps and resets for one sink's record; 1 if the keys moved it this frame */
static int ramps(input *in, sink *s, float dt)
{
    arecord *r = &in->rec[s->rec];
    int *v = r->delta ? &r->cur : &r->vel;
    int moved = r->processed;
    if (r->reset >= 0 && in->val[r->reset]) {
        *v = 0;
        r->cur = r->rest;
        in->val[r->reset] = 0;
        moved = 1;
    } else if (r->set >= 0 && in->val[r->set]) {
        int x = (int)((unsigned)in->val[r->fn] << r->shift);
        *v = 0;
        r->cur = ftol_(((double)x - r->minfp) * 2.0 / r->range - 65536.0);
        in->val[r->set] = 0;
        moved = 1;
    }
    if (!r->processed) {
        float step = dt * 182.0f;               /* 0x450f30 x 0x4a6980, kept as a float */
        if (r->plus >= 0 && in->val[r->plus]) {
            if (*v < 0) *v = 0;
            *v += (int)((unsigned)(ftol_(step) * 3) << r->ramp);
            if (*v > 0x5555) *v = 0x5555;
            r->cur += *v;
            if (r->cur > 0x10000) r->cur = 0x10000;
            moved = 1;
            in->val[r->plus] = 0;
        }
        if (r->minus >= 0 && in->val[r->minus]) {
            if (*v > 0) *v = 0;
            *v -= (int)((unsigned)(ftol_(step) * 3) << r->ramp);
            if (*v < -0x5555) *v = -0x5555;
            r->cur += *v;
            if (r->cur < -0x10000) r->cur = -0x10000;
            moved = 1;
            in->val[r->minus] = 0;
        }
        if (!moved) *v = 0;
    }
    r->processed = moved;
    return moved;
}

void input_frame(input *in, float dt)                           /* 0x480290 */
{
    /* the records' resets and sets left from last frame */
    for (int i = 0; i < in->nsnk; i++) {
        sink *s = &in->snk[i];
        if (s->rec < 0) continue;
        arecord *r = &in->rec[s->rec];
        if (r->reset >= 0 && in->val[r->reset]) {
            /* (a device sink also has the driver re-centre it: slot +0x10, not rebuilt) */
            r->cur = r->rest;
            *(r->delta ? &r->cur : &r->vel) = 0;
            s->last = 0;
        } else if (r->set >= 0 && in->val[r->set]) {
            int x = (int)((unsigned)in->val[r->fn] << r->shift);
            *(r->delta ? &r->cur : &r->vel) = 0;
            r->cur = ftol_(((double)x - r->minfp) * 2.0 / r->range - 65536.0);
        }
        r->processed = 0;
    }
    for (int f = 0; f < IN_FUNCTIONS; f++)
        if (fn_table[f].type != INPUT_ANALOG) in->val[f] = 0;
    for (int k = 0; k < INPUT_KINDS; k++) poll(in, k);
    for (int i = 0; i < in->nctl; i++) {
        control *c = &in->ctl[i];
        if (!in->game_on && !c->menu) continue;
        int r = chord(in, c->n, c->c);
        if (!c->edge || !c->prev) in->val[c->fn] |= r;
        c->prev = r;
    }
    for (int i = 0; i < in->nsnk; i++) {
        sink *s = &in->snk[i];
        if ((!in->game_on && !s->menu) || s->rec < 0) continue;
        arecord *r = &in->rec[s->rec];
        if (!ramps(in, s, dt) && s->has_dev && chord(in, s->n, s->c)) {
            int v = s->chan >= 0 && s->chan < INPUT_ANALOG_CHANNELS ? s->sign * in->st[s->kind].analog[s->chan] : 0;
            if (s->last != v || r->delta) r->cur = v;
            s->last = v;
        }
        int c = r->cur;
        if (c > 0x10000) c = 0x10000;
        if (c < -0x10000) c = -0x10000;
        int x = r->range * (c + 0x10000);
        in->val[r->fn] = asr(r->minfp + x / 2, r->shift);
    }
}

void input_set_game(input *in, int on) { in->game_on = on; }
int input_on(const input *in, int fn) { return fn >= 0 && fn < IN_FUNCTIONS && in->val[fn] != 0; }
int input_value(const input *in, int fn) { return fn >= 0 && fn < IN_FUNCTIONS ? in->val[fn] : 0; }

/* ---- the front end's reports ---- */

static void latch(dstate *s, int bit, int down)                 /* 0x4810e0 */
{
    uint32_t m = 1u << (bit & 31);
    int w = bit >> 5;
    if (down) {
        if (s->released[w] & m) s->released[w] &= ~m;
        s->down[w] |= m;
    } else {
        s->released[w] |= m;
    }
}

void input_key(input *in, int kind, int ch, int down)
{
    if (kind < 0 || kind >= INPUT_KINDS || ch < 0 || ch >= INPUT_DISCRETE_CHANNELS) return;
    dstate *s = &in->st[kind];
    if (kind != INPUT_KEYBOARD) {
        if (down) s->down[ch >> 5] |= 1u << (ch & 31);
        else s->down[ch >> 5] &= ~(1u << (ch & 31));
        return;
    }
    latch(s, ch, down);
    /* 0x481178's table: the Control, Shift and Alt keys also work the "any" channels */
    if (ch == KB_LEFTCONTROL || ch == KB_RIGHTCTRL) latch(s, KB_ANY_CONTROL, down);
    if (ch == KB_LEFTSHIFT || ch == KB_RIGHTSHIFT) latch(s, KB_ANY_SHIFT, down);
    if (ch == KB_LEFTALT || ch == KB_RIGHTALT) latch(s, KB_ANY_ALT, down);
}

void input_axis(input *in, int kind, int ch, int value)
{
    if (kind < 0 || kind >= INPUT_KINDS || ch < 0 || ch >= INPUT_ANALOG_CHANNELS) return;
    in->st[kind].now[ch] = value;
}

void input_release(input *in, int kind)
{
    if (kind < 0 || kind >= INPUT_KINDS) return;
    dstate *s = &in->st[kind];
    if (kind == INPUT_KEYBOARD) {
        for (int i = 0; i < 4; i++) s->released[i] |= s->down[i];
        return;
    }
    memset(s->down, 0, sizeof s->down);
    memset(s->now, 0, sizeof s->now);
}

int input_axis_curve(int raw, int min, int max)                 /* 0x4834a0, 0x483bb0 */
{
    long long range = (long long)max - min + 1;
    if (range <= 0) return 0;
    int centre = min + ftol_((double)range * 0.5);
    double scale = 2.0 / (double)range;
    int d = raw - centre;
    double v = (double)d * scale;
    v = v * v * 65536.0;
    int r;
    if (d < 0) { r = ftol_(-v); if (r < -0x10000) r = -0x10000; }
    else { r = ftol_(v); if (r > 0x10000) r = 0x10000; }
    return r;
}

/* ---- game keys ---- */

int input_parse_gamekeys(input *in, const char *text, size_t len)   /* 0x47fe20 */
{
    if (!text) { error(in, "gamekey.map error: can't open file."); return 0; }
    /* the keys the code assigns before reading the file */
    in->gk[0x1b] = 0x20; in->gk[0x171] = 0x2d; in->gk[0x179] = 0x29; in->gk[0x16e] = 0x2a; in->gk[0x178] = 0x2b;
    in->gk[0x173] = 0x27; in->gk[0x163] = 0x25; in->gk[0x8] = 0x26; in->gk[0x174] = 0x28; in->gk[0x20] = 0x24;
    in->line = 0;
    src f = { text, text + len };
    char line[256];
    while (next_line(in, &f, line)) {
        char name[100], seq[100];
        const char *p = scan_word(line, name, sizeof name);
        if (!p || !scan_word(p, seq, sizeof seq)) { error(in, "gamekey.map error: line %d, read error.", in->line); continue; }
        /* strtok(seq, "+"): each part a key name, or one character */
        int code = 0, parts = 0;
        for (char *t = strtok(seq, "+"); t; t = strtok(NULL, "+")) {
            int v = 0;
            parts++;
            for (int k = 0; k < 80; k++)
                if (!stricmp_(gk_keys[k].name, t)) { v = gk_keys[k].code; break; }
            if (v) code = (int16_t)(code + v);
            else if (strlen(t) <= 1) code = (int16_t)(code + lower((unsigned char)t[0]));
            else error(in, "gamekey.map error: line %d, not a valid key name.", in->line);
        }
        if (!parts) { error(in, "gamekey.map error: line %d, bad sequence.", in->line); continue; }
        int id = -1;
        for (int k = 0; k < GK_NAMES; k++)
            if (!stricmp_(gk_table[k].name, name)) { id = gk_table[k].id; break; }
        if (id < 0) { error(in, "gamekey.map error: line %d, no gamekey %s.", in->line, name); continue; }
        if (code < 0 || code >= GK_MAP) continue;   /* (the original reads past its table here) */
        if (in->gk[code] && in->gk[code] != id) { error(in, "gamekey.map error: line %d, multiple defines \"%s\".", in->line, line); continue; }
        if (code <= 0x1000) in->gk[code] = (uint8_t)id;
    }
    return 1;
}

int input_gamekey(const input *in, int code) { return code >= 0 && code < GK_MAP ? in->gk[code] : 0; }
const char *input_gamekey_name(int id)
{
    for (int k = 0; k < GK_NAMES; k++)
        if (gk_table[k].id == id) return gk_table[k].name;
    return NULL;
}
int input_gamekey_count(const input *in)
{
    int n = 0;
    for (int k = 0; k < GK_MAP - 1; k++) n += in->gk[k] != 0;
    return n;
}

int input_binding(const input *in, int fn, int kind, int *chans, int max)
{
    for (int i = 0; i < in->nctl; i++) {
        const control *c = &in->ctl[i];
        if (c->fn != fn) continue;
        int n = 0, mine = 1;
        for (int k = 0; k < c->n; k++) mine &= c->c[k].kind == kind;
        if (!mine) continue;
        for (int k = 0; k < c->n && n < max; k++)
            if (!c->c[k].neg) chans[n++] = c->c[k].bit;
        if (n) return n;
    }
    return 0;
}

int input_analog_bound(const input *in, int fn)
{
    for (int i = 0; i < in->nrec; i++)
        if (in->rec[i].fn == fn) return 1;
    return 0;
}

/* ---- the rest ---- */

input *input_new(void)                                           /* 0x480520 */
{
    input *in = calloc(1, sizeof *in);
    if (!in) return NULL;
    in->game_on = 1;
    in->gk[0x1000] = 0xfc;   /* the table's last entry in the image */
    return in;
}
void input_free(input *in) { free(in); }
const char *input_errors(const input *in) { return in->err; }

void input_counts(const input *in, int *controls, int *sinks, int *records)
{
    if (controls) *controls = in->nctl;
    if (sinks) *sinks = in->nsnk;
    if (records) *records = in->nrec;
}

static void describe_chord(const input *in, int n, const chord_entry *c, char *out, size_t sz)
{
    for (int k = 0; k < n; k++) {
        const char *cn = input_channel_name(c[k].kind, 0, c[k].bit);
        size_t l = strlen(out);
        snprintf(out + l, sz - l, " %c%s:%s", c[k].neg ? '-' : '+', c[k].kind < 0 ? "?" : c[k].kind == INPUT_KEYBOARD ? "keyboard" :
                 c[k].kind == INPUT_MOUSE ? "mouse" : "joystick", cn ? cn : "?");
        if (c[k].kind >= INPUT_JOYSTICK1) { l = strlen(out); snprintf(out + l, sz - l, "(%d)", c[k].kind - INPUT_JOYSTICK1 + 1); }
    }
    (void)in;
}

int input_describe(const input *in, int k, char *out, size_t n)
{
    out[0] = 0;
    if (k < in->nctl) {
        const control *c = &in->ctl[k];
        snprintf(out, n, "%-20s %s:", fn_table[c->fn].name, c->edge ? "pressed" : "held");
        describe_chord(in, c->n, c->c, out, n);
        return 1;
    }
    k -= in->nctl;
    if (k < in->nsnk) {
        const sink *s = &in->snk[k];
        const char *fn = s->rec >= 0 ? fn_table[in->rec[s->rec].fn].name : "?";
        if (!s->has_dev) snprintf(out, n, "%-20s analog: keys only (_plus / _minus)", fn);
        else {
            const char *cn = input_channel_name(s->kind, 1, s->chan);
            snprintf(out, n, "%-20s analog: %c%s:%s", fn, s->sign < 0 ? '-' : '+', s->kind == INPUT_MOUSE ? "mouse" : "joystick", cn ? cn : "?");
            describe_chord(in, s->n, s->c, out, n);
        }
        return 1;
    }
    return 0;
}

void input_game(const input *in, struct game_input *g)
{
    g->up = input_on(in, IN_THROTTLE_UP);
    g->down = input_on(in, IN_THROTTLE_DOWN);
    g->right = input_on(in, IN_STEER_RIGHT);
    g->left = input_on(in, IN_STEER_LEFT);
    g->ebrake = input_on(in, IN_E_BRAKE);
    g->shift_up = input_on(in, IN_SHIFT_UP);
    g->shift_down = input_on(in, IN_SHIFT_DOWN);
    g->reverse = input_on(in, IN_REVERSE_DIRECTION);
    g->throttle_axis = input_value(in, IN_THROTTLE);
    g->steer_axis = input_value(in, IN_STEER);
    g->weapon_fire = input_on(in, IN_WEAPON_FIRE);
    g->weapon_cycle = input_on(in, IN_WEAPON_CYCLE);
    g->weapon_link = input_on(in, IN_WEAPON_LINK);
    for (int k = 0; k < 5; k++) g->hardpoint_fire[k] = input_on(in, IN_HARDPOINT1_FIRE + k);
    g->horn = input_on(in, IN_HONK_HORN);
    g->start_engine = input_on(in, IN_START_ENGINE);
}

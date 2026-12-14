/*
 * ctlcfg.c - Control Configuration's model (I76SHELL.DLL 0x100093a0 .. 0x1000c160; ctlcfg.h).
 */
#include "ctlcfg.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"

#include <dirent.h>

/* the lines' functions (0x1005d3e8 + 0x58 x i) */
static const char *const cc_names[CC_LINES] = {
    "throttle", "throttle_up", "throttle_down", "steer", "steer_left", "steer_right", "shift_down", "shift_up",
    "frontal_target", "NEXT_TARGET", "TARGET_NEAREST_ENEMY", "RESET_TARGET", "RADAR_RANGE_TOGGLE",
    "RADAR_CAMERA_TOGGLE", "start_engine", "SHOW_MAP", "SHOW_NOTEPAD", "TOGGLE_BINOCULARS", "HONK_HORN", "e_brake",
    "toggle_lights", "pilot_glance_down", "pilot_glance_left", "pilot_glance_right", "pilot_glance_up",
    "pilot_glance_target", "weapon_fire", "weapon_cycle", "weapon_link", "hardpoint1_fire", "hardpoint2_fire",
    "hardpoint3_fire", "hardpoint4_fire", "hardpoint5_fire", "special1", "special2", "special3", "POETRY",
    "toggle_cmbt_view", "reverse_direction",
};

/* the key names by scan code (0x10061c14; 0 and 122 have none). '*' names cannot be bound */
static const char *const cc_keys[122] = {
    NULL, "*Esc", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine", "Zero", "Minus", "Equal",
    "*Backspace", "Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "LeftBracket", "RightBracket", "Enter",
    "*LeftControl", "A", "S", "D", "F", "G", "H", "J", "K", "L", "Semicolon", "*Quote", "*BackQuote", "*LeftShift",
    "BackSlash", "Z", "X", "C", "V", "B", "N", "M", "Comma", "Period", "Slash", "*RightShift", "GreyStar", "", "Space",
    "CAPSLock", "*F1", "*F2", "*F3", "*F4", "*F5", "*F6", "*F7", "*F8", "*F9", "*F10", "NUMLock", "ScrollLock", "Home",
    "UpArrow", "PageUp", "GreyMinus", "LeftArrow", "Keypad5", "RightArrow", "GreyPlus", "End", "DownArrow", "PageDown",
    "Insert", "Delete", "*SYSREQ", "Keypad Enter", "*LeftBackSlash", "*F11", "*F12", "GreySlash", "*PA1", "*F13",
    "*F14", "*F15", "GreyHome", "GreyUpArrow", "*GreyPageUp", "GreyLeftArrow", "GreyRightArrow", "GreyEnd",
    "GreyDownArrow", "*GreyPageDown", "GreyInsert", "GreyDelete", "*F21", "*F22", "*F23", "*F24", "*UNNAMED_1",
    "*EraseEOF", "", "*CopyPlay", "*RightCtrl", "", "*CRSel", "", "*EXSel", "*UNAMED_2", "*Clear", "Shift", "Control",
    "",
};

/* the DLL's _stricmp (0x10046950) and _strnicmp (0x100469e0) */
static int ci_cmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b);
        if (x != y || !x) return x - y;
    }
}
static int ci_ncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b);
        if (x != y || !x) return x - y;
    }
    return 0;
}

void ctlcfg_reset(ctlcfg *c, int joystick)
{
    memset(c, 0, sizeof *c);
    for (int i = 0; i < CC_LINES; i++) {
        snprintf(c->line[i].name, sizeof c->line[i].name, "%s", cc_names[i]);
        snprintf(c->line[i].text, sizeof c->line[i].text, "-----");   /* 0x1005e5a0 */
    }
    /* 0x1005e5e4 .. ec as stored ("keyboard", "Joystick", "Mouse" padded to 16), then 0x1000acc0: each of the game's
     * devices by its first letter (k 0x8000, j 0x4000, m 0x2000) with its name copied over */
    snprintf(c->dev[0], sizeof c->dev[0], "%s", "");
    snprintf(c->dev[1], sizeof c->dev[1], "%s", "keyboard");
    snprintf(c->dev[2], sizeof c->dev[2], "%s", joystick ? "joystick1" : "Joystick        ");
    snprintf(c->dev[3], sizeof c->dev[3], "%s", "mouse");
    c->devices = 0x8000 | 0x2000 | (joystick ? 0x4000u : 0);
    c->cur = -1;
}

/* ---- reading (0x10009cb0) ---- */

/* fgets with a 0xff limit, cut at '\n' or '#', and whether anything but white space is left */
static int next_line(const char *t, size_t len, size_t *at, char *out, size_t outn)
{
    for (;;) {
        if (*at >= len) return 0;
        size_t n = 0;
        while (*at < len && n + 1 < outn && n < 0xfe) {
            char ch = t[(*at)++];
            out[n++] = ch;
            if (ch == '\n') break;
        }
        out[n] = 0;
        int any = 0;
        for (char *p = out; *p; p++) {
            if (*p == '\n' || *p == '#') { *p = 0; break; }
            if (!isspace((unsigned char)*p)) any = 1;
        }
        if (any) return 1;
    }
}

static void append(char *dst, size_t n, const char *s)
{
    size_t l = strlen(dst);
    if (l < n) snprintf(dst + l, n - l, "%s", s);
}

/* the analog function's pair (throttle -> 1, 2; steer -> 4, 5) */
static void analog_pair(ctlcfg *c, int a, const char *dev, const char *chan, int kind)
{
    cc_line *p = &c->line[a + 1], *q = &c->line[a + 2];
    if (kind == CC_JOYSTICK || (c->cur >= 0 && c->line[c->cur].kind == CC_MOUSE)) {
        /* (the mouse case reads the chosen line's kind, 0x1005e6a0, not this one's - as the DLL has it) */
        p->kind = q->kind = 0;
        snprintf(p->text, sizeof p->text, "%.30s ", dev);
        snprintf(q->text, sizeof q->text, "%.30s ", dev);
    }
    if (!ci_ncmp(chan, "left", 4)) { append(p->text, sizeof p->text, "Left"); append(q->text, sizeof q->text, "Right"); }
    else if (!ci_ncmp(chan, "down", 4)) { append(p->text, sizeof p->text, "Up"); append(q->text, sizeof q->text, "Down"); }
    else if (!ci_ncmp(chan, "thro", 4)) { append(p->text, sizeof p->text, "Throttle"); append(q->text, sizeof q->text, "Throttle"); }
    else if (!ci_ncmp(chan, "rudd", 4)) { append(p->text, sizeof p->text, "Rudder"); append(q->text, sizeof q->text, "Rudder"); }
}

int ctlcfg_read(ctlcfg *c, const char *t, size_t len)
{
    char line[0x100];
    size_t at = 0;
    c->err[0] = 0;
    for (;;) {
        if (!next_line(t, len, &at, line, sizeof line)) return 1;
        c->lineno++;
        char name[0x100];
        if (sscanf(line, "%255s {", name) != 1) {
            snprintf(c->err, sizeof c->err, "input mapping error: line %d, read error", c->lineno);
            return 0;
        }
        int r = -1;
        for (int i = 0; i < CC_LINES && r < 0; i++)
            if (!ci_cmp(c->line[i].name, name)) r = i;
        if (r >= 0) {
            if (!next_line(t, len, &at, line, sizeof line)) {
                snprintf(c->err, sizeof c->err, "input mapping error: line %d, unexpected EOF", c->lineno);
                return 0;
            }
            c->lineno++;
            char sign[2], dev[0x100], chan[0x100];
            if (sscanf(line, " %1[+-] %255s %255s", sign, dev, chan) != 3) {
                snprintf(c->err, sizeof c->err, "input.map error: line %d, read error - \"%.80s\".", c->lineno, name);
                return 0;
            }
            cc_line *l = &c->line[r];
            l->kind = !ci_ncmp(dev, "m", 1) ? CC_MOUSE : !ci_ncmp(dev, "j", 1) ? CC_JOYSTICK : CC_KEYBOARD;
            if ((l->kind == CC_KEYBOARD && !(c->devices & 0x8000)) || (l->kind == CC_JOYSTICK && !(c->devices & 0x4000)) ||
                (l->kind == CC_MOUSE && !(c->devices & 0x2000)))
                snprintf(c->err, sizeof c->err, "The device you chosen is not configured properly. Please reconfigure the device");
            snprintf(l->text, sizeof l->text, "%.31s", chan);   /* (strcpy into 0x20 bytes in the DLL) */
            if (!ci_cmp(name, "throttle")) analog_pair(c, 0, dev, chan, l->kind);
            else if (!ci_cmp(name, "steer")) analog_pair(c, 3, dev, chan, l->kind);
        }
        /* the rest of the block: up to a line starting with '}' */
        for (;;) {
            if (!next_line(t, len, &at, line, sizeof line)) return 1;
            c->lineno++;
            if (line[0] == '}') break;
        }
    }
}

/* ---- writing (0x1000a6c0) ---- */

typedef struct { char *d; size_t n, cap; } sbuf;
static void put(sbuf *b, const char *fmt, ...)
{
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= sizeof tmp) n = (int)sizeof tmp - 1;
    if (b->n + (size_t)n + 1 > b->cap) {
        size_t cap = (b->cap + (size_t)n + 1) * 2;
        char *nd = realloc(b->d, cap);
        if (!nd) return;
        b->d = nd;
        b->cap = cap;
    }
    memcpy(b->d + b->n, tmp, (size_t)n);
    b->n += (size_t)n;
    b->d[b->n] = 0;
}

char *ctlcfg_write(const ctlcfg *c, const char *def, size_t deflen, size_t *len)
{
    sbuf b = { 0 };
    put(&b, "# Interstate '76 Input mapping file\n");
    /* the glances also drive the track and overview cameras */
    static const char *const glance[4][4] = {
        { "pilot_glance_left", "pilot_glance_left", "track_yaw_minus", "overview_x_minus" },
        { "pilot_glance_right", "pilot_glance_right", "track_yaw_plus", "overview_x_plus" },
        { "pilot_glance_down", "pilot_glance_down", "track_pitch_minus", "overview_z_minus" },
        { "pilot_glance_up", "pilot_glance_up", "track_pitch_plus", "overview_z_plus" },
    };
    for (int i = 0; i < CC_LINES; i++) {
        const cc_line *l = &c->line[i];
        if (l->hold || !l->kind) continue;
        const char *dev = c->dev[l->kind & 3];
        int g = -1;
        for (int k = 0; k < 4; k++) if (!ci_cmp(l->name, glance[k][0])) g = k;
        if (g >= 0) {
            for (int k = 1; k < 4; k++) put(&b, "%s {\n   + %-10s %s\n}\n", glance[g][k], dev, l->text);
            continue;
        }
        if (l->kind == CC_JOYSTICK || l->kind == CC_MOUSE) {
            const char *head = !ci_ncmp(l->name, "th", 2) ? "throttle" : !ci_ncmp(l->name, "st", 2) ? "steer" : NULL;
            if (!head) { put(&b, "%s {\n   + %-10s %s\n}\n", l->name, dev, l->text); continue; }
            /* an analog pair: one block for both lines (the next one is passed over) */
            put(&b, "%s {\n", head);
            if (!ci_ncmp(l->text, "up", 2) || !ci_ncmp(l->text, "down", 4)) put(&b, "   - %-10s Down/Up\n", dev);
            else if (!ci_ncmp(l->text, "left", 4) || !ci_ncmp(l->text, "righ", 4)) put(&b, "   - %-10s Left/Right\n", dev);
            else put(&b, "\t- %-10s %s\n", dev, l->text);
            put(&b, "}\n");
            i++;
            continue;
        }
        put(&b, "%s {\n   + %-10s %s\n", l->name, dev, l->text);
        if (l->kind == CC_KEYBOARD) {
            if (ci_cmp(l->text, "Control") && ci_cmp(l->text, "Shift")) put(&b, "\t- Keyboard\tShift\n\t- Keyboard\tControl\n");
        }
        put(&b, "}\n");
    }
    /* input.def, line by line (fgets 0x100 / fputs) */
    for (size_t at = 0; def && at < deflen;) {
        char ln[0x100];
        size_t n = 0;
        while (at < deflen && n < 0xff) { ln[n++] = def[at]; if (def[at++] == '\n') break; }
        ln[n] = 0;
        put(&b, "%s", ln);
    }
    if (!b.d) put(&b, "%s", "");
    *len = b.n;
    return b.d;
}

/* ---- the page's layout (0x100093a0) ---- */

int ctlcfg_shown(int i) { return i == 1 || i == 2 || (i >= 4 && i < CC_LINES); }
int ctlcfg_text_x(int i) { return i <= 20 ? 0xbe : 0x1e6; }

void ctlcfg_layout(ctlcfg *c, int line_h)
{
    int y = 0x2f;
    for (int i = 0; i < CC_LINES; i++) {
        if (!ctlcfg_shown(i)) continue;
        if (i == 21) y = 0x2f;
        cc_line *l = &c->line[i];
        l->x0 = i <= 20 ? 0xb1 : 0x1db;
        l->x1 = i <= 20 ? 0x138 : 0x264;
        l->y0 = y;
        l->y1 = y + 0x10;
        y += line_h;
    }
}

int ctlcfg_hit(const ctlcfg *c, int x, int y)
{
    /* 0x10009697: every line, the analog ones' empty rectangles too; the first with x0 < x < x1, y0 < y < y1 */
    for (int i = 0; i < CC_LINES; i++) {
        const cc_line *l = &c->line[i];
        if (l->x0 < x && x < l->x1 && l->y0 < y && y < l->y1) return i;
    }
    return -1;
}

/* ---- a press (0x1000c160) ---- */

/* the keyboard: the virtual key Windows gives for the key, through 0x1005e1a0 to a scan code, the name 0x10061c14;
 * an extended key's name has "Grey" (or "*Grey") in front (the jump on 0x1006b45c - 0x55). In the port's channel terms
 * (input.h), what that comes to: */
static const char *key_name(int ch)
{
    switch (ch) {
    case KB_LEFTSHIFT: case KB_RIGHTSHIFT: return cc_keys[119];      /* VK_SHIFT -> 119 "Shift" */
    case KB_LEFTCONTROL: case KB_RIGHTCTRL: return cc_keys[120];     /* VK_CONTROL -> 120 "Control" */
    case KB_LEFTALT: case KB_RIGHTALT: return cc_keys[121];          /* VK_MENU -> 121 "" */
    case KB_KEYPADENTER: return "GreyEnter";                         /* VK_RETURN, extended: "Grey" + "Enter" */
    case KB_MINUS: case KB_EQUAL: return NULL;                       /* VK_OEM_MINUS / VK_OEM_PLUS: not in the table */
    default: break;
    }
    if (ch >= KB_GREYHOME && ch <= KB_GREYDELETE) return cc_keys[ch + 1];   /* "Grey" / "*Grey" + the keypad key's name */
    /* the scan codes the table has (0x1005e1a0 as stored, with 0x100093a0's ; , . / ` [ \ ] ') */
    static const unsigned char have[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
        25, 26, 27, 28, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 55,
        57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 85,
        87, 88, 89 };
    for (size_t i = 0; i < sizeof have; i++)
        if (have[i] == ch + 1) return cc_keys[ch + 1];
    return NULL;
}

const char *ctlcfg_press_name(const ctlcfg *c, int kind, int channel, int *line_kind, char buf[16])
{
    if (kind == INPUT_KEYBOARD) {
        *line_kind = CC_KEYBOARD;
        return channel >= 0 && channel < KB_CHANNELS ? key_name(channel) : NULL;
    }
    if (kind == INPUT_MOUSE) {
        if (!(c->devices & 0x2000)) return NULL;
        *line_kind = CC_MOUSE;
        return channel == 0 ? "LeftBtn" : channel == 2 ? "RightBtn" : channel == 1 ? "MiddleBtn" : NULL;
    }
    if (kind >= INPUT_JOYSTICK1 && kind <= INPUT_JOYSTICK4) {
        /* joyGetPosEx of joystick 0 (the port: the first one): the hat, else the first button held */
        if (!(c->devices & 0x4000) || kind != INPUT_JOYSTICK1) return NULL;
        *line_kind = CC_JOYSTICK;
        static const char *const hat[4] = { "HatUp", "HatRight", "HatDown", "HatLeft" };
        if (channel >= INPUT_JOY_HAT && channel < INPUT_JOY_HAT + 4) return hat[channel - INPUT_JOY_HAT];
        if (channel >= 0 && channel < 32) { snprintf(buf, 16, "Button%d", channel + 1); return buf; }
    }
    return NULL;
}

void ctlcfg_bind(ctlcfg *c, const char *name, int line_kind)
{
    if (c->cur < 0 || !name) return;
    cc_line *cur = &c->line[c->cur];
    cur->kind = line_kind;   /* (0x1000c160 sets it before the name is looked at) */
    if (name[0] == '*') return;
    /* the first line already showing that name loses it (0x1000b1a8, _stricmp) */
    for (int i = 0; i < CC_LINES; i++)
        if (!ci_cmp(c->line[i].text, name)) {
            snprintf(c->line[i].text, sizeof c->line[i].text, "-----");
            c->line[i].kind = 0;
            break;
        }
    /* an analog pair's line: the analog function's line off, and the other half too unless it is a keyboard one */
    if (!ci_ncmp(cur->name, "throttle", 8) || !ci_ncmp(cur->name, "steer", 5)) {
        int a = !ci_ncmp(cur->name, "throttle", 8) ? 0 : 3;
        c->line[a].kind = 0;
        int other = c->cur == a + 1 ? a + 2 : c->cur == a + 2 ? a + 1 : -1;
        if (other >= 0 && c->line[other].kind != CC_KEYBOARD) {
            snprintf(c->line[other].text, sizeof c->line[other].text, "-----");
            c->line[other].kind = 0;
        }
    }
    snprintf(cur->text, sizeof cur->text, "%.31s", name);
}

/* ---- the files: input.map is the game folder's in the original (the current directory); the port keeps the one it
 * writes in bookmark.h's save folder - the game folder when it can be written to ---- */
void ctlcfg_path(const char *folder, const char *name, char *out, size_t n)
{
    snprintf(out, n, "%s/%s", folder, name);
    DIR *d = opendir(folder);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL)
        if (!ci_cmp(e->d_name, name)) { snprintf(out, n, "%s/%s", folder, e->d_name); break; }   /* the spelling there */
    closedir(d);
}

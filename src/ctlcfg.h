/*
 * ctlcfg.h - the shell's Control Configuration page (I76SHELL.DLL OPTIONS state 7, 0x100093a0): the bindings it shows,
 * how it reads INPUT.MAP into them, how a key, mouse button or joystick button pressed after a right click becomes a
 * binding, and the INPUT.MAP it writes. The screen itself (DATABASE 16, the texts, the buttons) is shell.c's; this is
 * the page's model. docs/DECOMP.md "Control Configuration (the igmenu work)" has every address.
 *
 *   0x100093a0  open: the 40 lines (0x1005d3e0, 0x58 bytes: +0 device kind - 0 none, 1 keyboard, 2 joystick,
 *               3 mouse; +8 the function's name; +0x28 the binding's text, "-----" when none; +0x48 its rectangle)
 *               reset, input.map read (0x10009cb0), lines 1, 2, 4 .. 20 drawn in column 1 (text at x 0xbe), 21 .. 39 in
 *               column 2 (x 0x1e6), from y 0x2f, DATABASE 68's height + 5 apart
 *   0x10009cb0  read: "name {" then the first "+|- device channel" line of the block; the line's kind by the device's
 *               first letter (m mouse, j joystick, else keyboard), its text the channel; throttle / steer (analog)
 *               write their pair's texts ("<device> Up" / "<device> Down", Left / Right, Throttle, Rudder) for a
 *               joystick or mouse; unknown functions are skipped. No input.map: keyboard.map (joystick.map with a
 *               joystick) is copied to it first (CopyFileA)
 *   0x1000b180 / 0x1000c160  a binding pressed ("Press any key or button..."): a key through the virtual-key ->
 *               scan code table 0x1005e1a0 and the names 0x10061c14 (a name starting '*' cannot be bound), the mouse's
 *               LeftBtn / RightBtn / MiddleBtn, a joystick's HatUp .. / Button<n>; the same text on another line is
 *               taken off it; the analog pairs' other half too unless it is a keyboard binding
 *   0x1000a6c0  write: input.map - each line with a device, keyboard lines with "- Keyboard Shift / Control" unless
 *               the key is one of those, the glances also as the track and overview cameras' keys, a joystick's or
 *               mouse's throttle / steer as an analog block - then input.def appended
 *   0x1000a510  RESTORE: keyboard.map (joystick.map with a joystick) read instead
 */
#ifndef I76_CTLCFG_H
#define I76_CTLCFG_H
#include <stddef.h>

#define CC_LINES 40
enum { CC_NONE, CC_KEYBOARD, CC_JOYSTICK, CC_MOUSE };

typedef struct {
    int  kind;          /* +0 */
    int  hold;          /* +4: a line with it set is not written (no writer found in the DLL: always 0) */
    char name[32];      /* +8 */
    char text[32];      /* +0x28 */
    int  x0, x1, y0, y1;   /* +0x48: x0 < x < x1, y0 < y < y1 (0x10009630) */
} cc_line;

typedef struct {
    cc_line line[CC_LINES];
    char dev[4][17];    /* 0x1005e5e0: the device names written (0x1000acc0 copies the game's device names over) */
    unsigned devices;   /* 0x1006b430: 0x8000 keyboard, 0x4000 joystick, 0x2000 mouse */
    int  cur;           /* 0x1005e6a0: the line the pointer chose (-1 none) */
    int  lineno;        /* 0x1006b448 */
    char err[160];      /* the message box's text (0x10009c30) */
} ctlcfg;

/* the lines' names and kinds reset ("-----", 0x100094d6), with the devices the port has: keyboard, mouse and (with
 * joystick) "joystick1" */
void ctlcfg_reset(ctlcfg *c, int joystick);
/* 0x10009cb0 over the text of a map file; 1 read, 0 an error (c->err says which, as the original's message box) */
int  ctlcfg_read(ctlcfg *c, const char *text, size_t len);
/* 0x1000a6c0: the new input.map (malloc'd, *len its size) with input.def's text appended (NULL: none) */
char *ctlcfg_write(const ctlcfg *c, const char *def, size_t deflen, size_t *len);
/* the column layout (0x100093a0): each shown line's rectangle; line_h = DATABASE 68's height + 5. The texts go at
 * (cc_text_x(i), line.y0) */
void ctlcfg_layout(ctlcfg *c, int line_h);
int  ctlcfg_shown(int i);                   /* 1 for the lines the page shows (1, 2, 4 .. 39) */
int  ctlcfg_text_x(int i);                  /* 0xbe or 0x1e6 */
int  ctlcfg_hit(const ctlcfg *c, int x, int y);   /* the line under the pointer, -1 none */
/* 0x1000c160: the name a press gives - kind as input.h (0 keyboard: a KB_ channel; 1 mouse: 0 left, 1 middle, 2 right;
 * 2 .. 5 a joystick: button 0 .. 31, or 32 .. 35 the hat up / right / down / left) - with the line kind it gives;
 * NULL when that press gives no binding (a key the table does not have, a device not configured) */
const char *ctlcfg_press_name(const ctlcfg *c, int kind, int channel, int *line_kind, char buf[16]);
/* 0x1000b180: the name bound to line c->cur (one starting '*' changes nothing) */
void ctlcfg_bind(ctlcfg *c, const char *name, int line_kind);
/* folder/name with the spelling of a file already there whose name differs only in case (so the game folder's
 * INPUT.MAP is the one written over, as on the original's file system) */
void ctlcfg_path(const char *folder, const char *name, char *out, size_t n);
#endif

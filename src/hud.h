/*
 * hud.h - the original's in-car display, its notepad and its map screen, drawn over the picture.
 *
 * What I76.EXE draws (docs/DECOMP.md "The dashboard, radar, notepad and map" has every address):
 *
 * - The gauges are bitmaps that the game paints into as the car's state changes, then copies to the screen at
 *   fixed places per screen mode (0x4279c0, table 0x4d4b80): the radar (0x4208f0, 0x4202d0), the weapons panel
 *   (zbk_.map: 0x4561f0, 0x456c10, 0x456cf0), the damage diagram (zsy_.map: 0x427090, 0x4274d0), the compass
 *   (zcm_.map: 0x4819f0 from 0x426b60), the speedometer and tachometer (frames of zsped101.tmt / zrpms101.tmt:
 *   0x426eb0, 0x426b60), the gear selector (zgear101.map: 0x426b60) and the specials panel (zbks_.map: 0x42dfc0).
 *   Where each piece goes inside its bitmap comes from the player's .VDF: its ETBL chunks (0x487530 -> 0x481320)
 *   name rectangles in the source art and places in the panels; 0x481420 / 0x481800 / 0x4819f0 copy between them.
 * - The notepad (0x41e950, 0x41ef60): zhpd6 (zhpd3 at 320 x 200) with the visible objectives written on it,
 *   succeeded ones struck through.
 * - The map (0x44f7f0, 0x41e8c0): the mission's overview picture (WRLD +121), the whole screen.
 *
 * The art and the rules are the original's; the port's own parts (listed in ASSUMPTIONS.md) are the notepad's
 * typeface (the original's is the Windows TrueType "Lee"; here BASE6X7.FNT at twice its size), the script's message
 * lines and the mission-end banner (game_hud's), and the things the port does not have: the damage diagram's
 * internal components (cockpit: now drawn, 0x4274d0) and the 3D dashboard and rear-view mirror (dash.c). The weapons' diodes
 * follow their hit points (0x456c10) and the specials panel shows the car's add-ons (0x42dfc0 / 0x42d9d0: diode,
 * label, uses).
 */
#ifndef I76_HUD_H
#define I76_HUD_H
#include "game.h"

typedef struct hud hud;

enum { HUD_DRIVING = 0, HUD_NOTEPAD = 1, HUD_MAP = 2,
       HUD_TEXT = 3 };   /* dash.c: no gauges, only the port's message lines - the 3D dashboard or an outside view (0x407550
                          * calls 0x4279c0 only in a cockpit view, and with 0x5e14d8 set that draws the 3D dashboard) */

/* the player's display; NULL when the mission has no player car or the art is missing (draw game_hud instead) */
hud *hud_new(game *g);
void hud_free(hud *h);
/* once a game frame, after game_tick: what the original updates every frame - the radar's contacts and sweep
 * (0x4202d0, 0x4208f0), the gauges' bitmaps (0x426b60), the ammunition counters rolling (0x455d90) */
void hud_tick(hud *h, const game *g);
/* draw one of the screens over t (any size: the layout is the original's for that width, 0x438db0) */
void hud_draw(hud *h, const game *g, swr_target *t, int screen);
/* what the gauges showed at the last hud_tick, for testing: speedometer and tachometer frames, the gear selector,
 * the compass's column in its strip, the radar's sweep frame and how many contacts it drew */
typedef struct {
    int   speed_frame, rpm_frame, gear, compass_x, radar_frame, radar_range, radar_drawn;
    float mph, rpm, heading_deg;
    int   ncontact, contact_ent[16], contact_px[16], contact_py[16], contact_age[16];   /* px, py: in the radar picture, -1 outside */
} hud_state;
void hud_get_state(const hud *h, hud_state *out);
/* dash.c: the live picture of a panel a 3D dashboard face names - "zsy_", "zcm_", "zgear101", "zbk_", "zbks_" (or their
 * "_320" names) and "zradf000" (the radar) - upright, rows top first. In the original these bitmaps are the faces'
 * textures themselves (0x426410 finds the parts by them, 0x4819f0 / 0x481420 paint into them). NULL if the hud does
 * not paint that one at its present resolution */
const uint8_t *hud_panel(const hud *h, const char *tex, int *w, int *hgt);
/* cockpit: dash.c's rear-view mirror picture for the 2D gauges' ninth piece (0x471040 -> 0x4279c0: 0x5e2a80 while the
 * mirror is on), as the mirror part's texture holds it (rows bottom first, w x hgt); NULL: none this frame */
void hud_mirror(hud *h, const uint8_t *pix, int w, int hgt);
#endif

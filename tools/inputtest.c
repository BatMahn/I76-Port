/*
 * inputtest - input.c's test bench: reads the original's control files with the rebuilt parsers and checks what
 * the bindings do.
 *
 *   inputtest <file>...       each file read alone: GAMEKEY.* with the game-key parser (0x47fe20), every other one
 *                             with the INPUT.MAP parser (0x47f880); prints what it bound, the errors the retail
 *                             build would have thrown away, and the parser's result
 *   inputtest -v <file>...    the same with every binding listed
 *   inputtest -check <gamedir> the game folder's INPUT.MAP and GAMEKEY.MAP as the game reads them, then key presses
 *                             through input_frame and the functions they give (exit status 1 on a failed check)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/game.h"
#include "../src/i76fs.h"
#include "../src/input.h"

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *d = malloc((size_t)n + 1);
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    if (d) { d[n] = 0; *len = (size_t)n; }
    return d;
}

static int contains(const char *hay, const char *needle)
{
    for (; *hay; hay++) {
        size_t k = 0;
        while (needle[k] && hay[k] && (hay[k] | 32) == (needle[k] | 32)) k++;
        if (!needle[k]) return 1;
    }
    return 0;
}

static int fails;
static void expect(const char *what, int got, int want)
{
    printf("  %-58s %6d  %s\n", what, got, got == want ? "ok" : "FAILED");
    if (got != want) { fails++; printf("    (wanted %d)\n", want); }
}

static uint8_t *fs_reader(void *ctx, const char *name, size_t *len) { return i76fs_read((i76fs *)ctx, name, len); }

/* the keyboard's latch (0x4810e0 / 0x480e50) reports a key let go for one more frame: let everything go, run two
 * frames, then hold these keys for one frame */
static void frame_keys(input *in, const int *keys, int n)
{
    for (int c = 0; c < KB_CHANNELS; c++) input_key(in, INPUT_KEYBOARD, c, 0);
    input_frame(in, 1.0f / 30.0f);
    input_frame(in, 1.0f / 30.0f);
    for (int k = 0; k < n; k++) input_key(in, INPUT_KEYBOARD, keys[k], 1);
    input_frame(in, 1.0f / 30.0f);
}

/* wgroup.c on two of the shipped cars' layouts (VCF WEPN mounts, VDF HLOC a / b and the GDFs' GDFC +0x10 family as
 * the files have them; which way each gun points is the test's: the a = 2 hardpoints back, as the port's gun matrices
 * give for the player's car in T01) */
static int all_usable(void *ctx, int k) { (void)ctx; (void)k; return 1; }
static unsigned group_frame(wgroup_set *s, int fire, int cyc, int link, int hp1)
{
    int hp[5] = { hp1, 0, 0, 0, 0 }, snd = 0;
    return wgroup_frame(s, fire, cyc, link, hp, all_usable, NULL, &snd);
}
static void groups(void)
{
    printf("weapon groups (wgroup.c):\n");
    /* s02vjs01.vcf: WEPN m0, m1, m2 gmheavy on HLOC (a 1, b 5), m3 gmheavy on (1, 1); gmheavy.gdf family 2 */
    wgroup_set s;
    wgroup_init(&s);
    for (int k = 0; k < 4; k++) wgroup_add(&s, k, k, 1, k < 3 ? 5 : 1, 2, wgroup_facing(k < 3 ? 5 : 1, 1, 1.0f));
    wgroup_select_first(&s);
    expect("s02vjs01: group order (weapons 0 1 2 3 = 0123)", s.g[0].weapon * 1000 + s.g[1].weapon * 100 + s.g[2].weapon * 10 + s.g[3].weapon, 123);
    expect("s02vjs01: weapon_fire fires group 0 only (mask)", (int)group_frame(&s, 1, 0, 0, 0), 1);
    expect("s02vjs01: weapon_link + fire, same frame: group 0 (fire goes first)", (int)group_frame(&s, 1, 0, 1, 0), 1);
    expect("s02vjs01: fire the next frame: all four linked (mask)", (int)group_frame(&s, 1, 0, 0, 0), 15);
    group_frame(&s, 0, 1, 0, 0);
    expect("s02vjs01: weapon_cycle while all are linked: stays on group 0", s.sel[0], 0);
    group_frame(&s, 0, 0, 1, 0);
    expect("s02vjs01: weapon_link again: links dropped (sel[1])", s.sel[1], -1);
    group_frame(&s, 0, 1, 0, 0);
    expect("s02vjs01: weapon_cycle: group 1", s.sel[0], 1);
    expect("s02vjs01: hardpoint1_fire fires group 0's weapon", (int)group_frame(&s, 0, 0, 0, 1), 1);
    /* s05vfd01.vcf: m0 glandmin (2, 4), m1 gdumb (2, 5), m2 gcheavy (1, 5), m3 tmheavy (1, 1) - a turret gun (GDFC
     * index 12) so b 3 -, m4 gsheat (1, 1). Families 6, 4, 2, 2, 4 */
    static const int a[5] = { 2, 2, 1, 1, 1 }, b[5] = { 4, 5, 5, 3, 1 }, fam[5] = { 6, 4, 2, 2, 4 };
    static const float dot[5] = { -1, -1, 1, 1, 1 };
    wgroup_init(&s);
    for (int k = 0; k < 5; k++) wgroup_add(&s, k, k, a[k], b[k], fam[k], wgroup_facing(b[k], a[k], dot[k]));
    wgroup_select_first(&s);
    expect("s05vfd01: group order by priority (1, 2, 2, 3, 4) = 23410",
           s.g[0].weapon * 10000 + s.g[1].weapon * 1000 + s.g[2].weapon * 100 + s.g[3].weapon * 10 + s.g[4].weapon, 23410);
    group_frame(&s, 0, 0, 1, 0);
    expect("s05vfd01: cannon linked: the turret MG (same family, facing 4) stays out", s.sel[1], -1);
    group_frame(&s, 0, 0, 1, 0);
    group_frame(&s, 0, 1, 0, 0);
    group_frame(&s, 0, 1, 0, 0);
    group_frame(&s, 0, 0, 1, 0);
    expect("s05vfd01: heat seeker linked: the rear rocket (family 4, back) stays out", s.sel[0] * 10 + (s.sel[1] + 1), 20);
    group_frame(&s, 0, 0, 1, 0);
    for (int c = 0; c < 5; c++) group_frame(&s, 0, 1, 0, 0);
    expect("s05vfd01: five cycles come round to the same group (2)", s.sel[0], 2);
}

static int check(const char *dir)
{
    char err[300];
    i76fs *fs = i76fs_open(dir, err, sizeof err);
    if (!fs) { fprintf(stderr, "%s\n", err); return 2; }
    input *in = input_new();
    expect("input_load (input.map + .std files)", input_load(in, fs_reader, fs), 1);
    size_t len = 0;
    uint8_t *gk = i76fs_read(fs, "gamekey.map", &len);
    expect("gamekey.map read", input_parse_gamekeys(in, (const char *)gk, len), 1);
    free(gk);
    int nc, ns, nr;
    input_counts(in, &nc, &ns, &nr);
    printf("  INPUT.MAP: %d discrete controls, %d analog sinks, %d analog records\n", nc, ns, nr);
    printf("  messages:\n%s", input_errors(in)[0] ? input_errors(in) : "    (none)\n");

    printf("keyboard (the shipped INPUT.MAP):\n");
    int k1[] = { KB_SPACE };
    frame_keys(in, k1, 1);
    expect("Space: weapon_fire", input_on(in, IN_WEAPON_FIRE), 1);
    int k2[] = { KB_SPACE, KB_LEFTSHIFT };
    frame_keys(in, k2, 2);
    expect("Shift+Space: weapon_fire (the chord's \"- keyboard Shift\")", input_on(in, IN_WEAPON_FIRE), 0);
    frame_keys(in, NULL, 0);
    int k3[] = { KB_ENTER };
    frame_keys(in, k3, 1);
    expect("Enter down: weapon_cycle (type 2)", input_on(in, IN_WEAPON_CYCLE), 1);
    input_frame(in, 1.0f / 30.0f);
    expect("Enter still down next frame: weapon_cycle", input_on(in, IN_WEAPON_CYCLE), 0);
    frame_keys(in, k3, 1);
    expect("Enter again: weapon_cycle", input_on(in, IN_WEAPON_CYCLE), 1);
    int k4[] = { KB_L };
    frame_keys(in, k4, 1);
    expect("L: weapon_link", input_on(in, IN_WEAPON_LINK), 1);
    static const int hp[5] = { KB_ONE, KB_ONE + 1, KB_ONE + 2, KB_ONE + 3, KB_ONE + 4 };
    for (int k = 0; k < 5; k++) {
        char what[64];
        frame_keys(in, &hp[k], 1);
        snprintf(what, sizeof what, "%d: hardpoint%d_fire (others off)", k + 1, k + 1);
        int ok = input_on(in, IN_HARDPOINT1_FIRE + k);
        for (int j = 0; j < 5; j++) if (j != k && input_on(in, IN_HARDPOINT1_FIRE + j)) ok = 0;
        expect(what, ok, 1);
    }
    int k5[] = { KB_UPARROW };
    frame_keys(in, k5, 1);
    expect("UpArrow (the keypad's 8): throttle_up", input_on(in, IN_THROTTLE_UP), 1);
    int k6[] = { KB_GREYUPARROW };
    frame_keys(in, k6, 1);
    expect("GreyUpArrow (the arrow block): throttle_up", input_on(in, IN_THROTTLE_UP), 0);
    expect("GreyUpArrow: pilot_glance_down", input_on(in, IN_PILOT_GLANCE_DOWN), 1);
    expect("GreyUpArrow: track_pitch_plus (taken by the ramp: 0x4801c7)", input_on(in, IN_TRACK_PITCH_PLUS), 0);
    for (int f = 0; f < 8; f++) input_frame(in, 1.0f / 30.0f);
    /* track_pitch_delta (-10 .. 10, ramp 3, shift 16, a "_delta": the ramp's speed is the value) - 144 a frame added
     * and the sum doubled, up to 0x5555 x 2: (-655360 + 20 x (43690 + 65536) / 2) >> 16 */
    expect("GreyUpArrow held 9 frames: track_pitch_delta", input_value(in, IN_TRACK_PITCH_DELTA), 6);
    int k7[] = { KB_Z };
    frame_keys(in, k7, 1);
    expect("Z: e_brake", input_on(in, IN_E_BRAKE), 1);
    frame_keys(in, NULL, 0);
    /* a tap between two frames still shows (0x4810e0's latch) */
    frame_keys(in, NULL, 0);
    input_key(in, INPUT_KEYBOARD, KB_SPACE, 1);
    input_key(in, INPUT_KEYBOARD, KB_SPACE, 0);
    input_frame(in, 1.0f / 30.0f);
    expect("Space pressed and let go between frames: weapon_fire", input_on(in, IN_WEAPON_FIRE), 1);
    input_frame(in, 1.0f / 30.0f);
    expect("... and the frame after", input_on(in, IN_WEAPON_FIRE), 0);
    /* the zoom keys' ramp: zoom_factor 8 .. 10, rest 8, output shift 0 -> 16.16 */
    frame_keys(in, NULL, 0);
    expect("zoom_factor at rest (8 << 16)", input_value(in, IN_ZOOM_FACTOR), 8 << 16);
    int k8[] = { KB_GREYPAGEDOWN };
    frame_keys(in, k8, 1);
    input_frame(in, 1.0f / 30.0f);
    input_frame(in, 1.0f / 30.0f);
    /* step ftol(dt x 182) x 3 << 6 = 6 x 3 x 64 = 1152 a frame, accumulated: 1152, 2304, 3456 -> cur -65536 + 6912 */
    expect("zoom_factor after 3 frames of GreyPageDown", input_value(in, IN_ZOOM_FACTOR), (8 << 16) + 6912);
    int k9[] = { KB_GREYEND };
    frame_keys(in, k9, 1);
    expect("GreyEnd: zoom_factor_reset -> 8 << 16 again", input_value(in, IN_ZOOM_FACTOR), 8 << 16);

    /* a key let go is still reported the frame after (the latch) */
    int k10[] = { KB_SPACE };
    frame_keys(in, k10, 1);
    input_key(in, INPUT_KEYBOARD, KB_SPACE, 0);
    input_frame(in, 1.0f / 30.0f);
    expect("Space let go: weapon_fire the frame after", input_on(in, IN_WEAPON_FIRE), 1);
    input_frame(in, 1.0f / 30.0f);
    expect("Space let go: weapon_fire two frames after", input_on(in, IN_WEAPON_FIRE), 0);
    printf("joystick 1 (INPUT.MAP's 2-button entries):\n");
    frame_keys(in, NULL, 0);
    input_key(in, INPUT_JOYSTICK1, 0, 1);
    input_frame(in, 1.0f / 30.0f);
    expect("Button1: weapon_fire", input_on(in, IN_WEAPON_FIRE), 1);
    input_key(in, INPUT_JOYSTICK1, 1, 1);
    input_frame(in, 1.0f / 30.0f);
    expect("Button1+Button2: weapon_fire", input_on(in, IN_WEAPON_FIRE), 0);
    expect("Button1+Button2: weapon_cycle", input_on(in, IN_WEAPON_CYCLE), 0);
    input_key(in, INPUT_JOYSTICK1, 0, 0);
    input_frame(in, 1.0f / 30.0f);
    expect("Button2 alone (held from before): weapon_cycle", input_on(in, IN_WEAPON_CYCLE), 1);
    input_key(in, INPUT_JOYSTICK1, 1, 0);
    expect("axis curve: centre", input_axis_curve(0, -32768, 32767), 0);
    expect("axis curve: full up (-32768)", input_axis_curve(-32768, -32768, 32767), -65536);
    expect("axis curve: half up (-16384)", input_axis_curve(-16384, -32768, 32767), -16384);
    expect("axis curve: full right (32767)", input_axis_curve(32767, -32768, 32767), 65532);
    input_axis(in, INPUT_JOYSTICK1, 0, input_axis_curve(-32768, -32768, 32767));
    input_axis(in, INPUT_JOYSTICK1, 1, input_axis_curve(16384, -32768, 32767));
    input_frame(in, 1.0f / 30.0f);
    expect("stick full up: throttle (\"- joystick1 Down/Up\")", input_value(in, IN_THROTTLE), 65536);
    expect("stick half right: steer (\"- joystick1 Left/Right\")", input_value(in, IN_STEER), -16384);
    game_input gi;
    memset(&gi, 0, sizeof gi);
    input_game(in, &gi);
    expect("game_input.throttle_axis", gi.throttle_axis, 65536);
    input_free(in);
    i76fs_close(fs);
    groups();
    printf("%s\n", fails ? "SOME CHECKS FAILED" : "all checks passed");
    return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: inputtest [-v] <file>... | -check <gamedir>\n"); return 2; }
    if (!strcmp(argv[1], "-check") && argc > 2) return check(argv[2]);
    int verbose = 0, bad = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) { verbose = 1; continue; }
        size_t len = 0;
        char *d = slurp(argv[i], &len);
        if (!d) { printf("%s: cannot read\n", argv[i]); bad++; continue; }
        input *in = input_new();
        if (contains(argv[i], "gamekey")) {
            int r = input_parse_gamekeys(in, d, len);
            printf("%s: game keys, result %d, %d key codes bound\n", argv[i], r, input_gamekey_count(in));
            if (verbose)
                for (int c = 0; c < 0x1000; c++)
                    if (input_gamekey(in, c)) printf("    %#05x -> %s\n", c, input_gamekey_name(input_gamekey(in, c)));
        } else {
            int r = input_parse_map(in, d, len), nc, ns, nr;
            input_counts(in, &nc, &ns, &nr);
            printf("%s: input map, result %d, %d discrete controls, %d analog sinks, %d analog records\n", argv[i], r, nc, ns, nr);
            if (!r) bad++;
            char line[400];
            for (int k = 0; verbose && input_describe(in, k, line, sizeof line); k++) printf("    %s\n", line);
        }
        if (input_errors(in)[0]) {
            printf("  messages:\n");
            for (const char *p = input_errors(in); *p;) {
                const char *e = strchr(p, '\n');
                printf("    %.*s\n", (int)(e ? e - p : (long)strlen(p)), p);
                p = e ? e + 1 : p + strlen(p);
            }
        }
        input_free(in);
        free(d);
    }
    return bad ? 1 : 0;
}

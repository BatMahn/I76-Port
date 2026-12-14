/*
 * sfx.h - placed sounds: samples played at an object, heard from the camera (I76.EXE 0x467260 and the sound
 * objects behind it, 0x466b70 once a frame).
 *
 * Read from the original:
 *   0x468580(name, ent, 0)  a sound at an object (no object: the player's car, 0x423fc0 -> 0x4d3b64)
 *   0x4685d0(name, ent, 0)  the same as a shared loop (type 2): it keeps playing while it is asked for again every
 *                           frame (0x467260 counts the asks in obj +0x74; 0x466b70 stops it when a frame had none)
 *   0x4683c0(kind, ent, x)  the vehicle events: 1 engine on (0x476240), 2 engine off (0x4763b0), 3 horn (0x476440),
 *                           4 landing "vland.wav" (player only), 5 / 6 / 7 "vvcoll" / "vbcoll" / "vexplode" loud
 *                           and fixed where they started (0x468640: flag 0x200), 8 "vmgun", 9 "vmissile", 10 / 11
 *                           "vskid" on / off (player only), 16 "vcsign"
 *   0x4763e0(ent, on)       setSiren (script case 82): "aps2.wav" at the object, or off
 *   0x467260 -> 0x477690 -> 0x467d80   starting: the sample's GAS0 header (priority, instances, type, volume, random
 *                           pitch, rate; defaults 50, 1, 0, 100, 0: 0x467510) merged with the caller's (0x467580:
 *                           its priority is added), +20 priority when the object is the player's car; then the
 *                           checks - out of 600 units of the player's car (0x4681b0), as many of the same sample
 *                           playing as the header allows (it takes over one of lower priority, else it is not
 *                           played), no free voice (8: the options' default, 0x44d660 -> 0x467100; it takes over the
 *                           lowest-priority one playing if that is lower than its own, else it waits)
 *   0x466b70 per frame: waiting loops retried (0x468010), objects beyond 600 units silenced and brought back
 *                           (0x4680d0), the listener (0x467a60), then each sound: started (0x467610), finished, its
 *                           frequency (+ the engine's 0x4761d0), volume and 3D position (0x466ea0, 0x466fa0)
 *   volume: 0x467170's table, 400 x log2(v / 100) hundredths of a dB, at index volume x 0.1 x the options' level
 *           (sound effects 5 of 10, the default 0x44d660 sets; the radio's category 10)
 *   3D: DirectSound3D (0x467f70, 0x466fa0, 0x467a60): the listener at the camera, turned with it, moving with the
 *       player's car; distance factor 1, rolloff 1, Doppler 0.8; a sound at its object's position and velocity,
 *       full volume out to 10 units (100 for flag 0x200), quieter beyond, no quieter past 400. How DirectSound turns
 *       that into two channels and a frequency is not in the EXE: sfx.c uses DirectSound's documented distance law
 *       and its own pan and Doppler (ASSUMPTIONS.md).
 *
 * What the port calls: sfx_play / sfx_play_shared / sfx_event from the game code, sfx_frame at the end of every
 * game tick (it also starts and stops every car's engine and makes the player's landing thump).
 */
#ifndef I76_SFX_H
#define I76_SFX_H
#include <stdint.h>

#include "vsnd.h"

struct game;
typedef struct sfx_sys sfx_sys;

sfx_sys *sfx_new(void);
void sfx_free(sfx_sys *s);

/* 0x468580: ent -1 = the player's car. Returns 1 if the sound is playing or waiting for a voice */
int sfx_play(struct game *g, const char *name, int ent);
/* 0x4685d0: a shared loop, kept alive by being asked for every frame */
int sfx_play_shared(struct game *g, const char *name, int ent);
/* 0x4683c0 */
enum { SFX_ENGINE_ON = 1, SFX_ENGINE_OFF, SFX_HORN, SFX_LAND, SFX_VVCOLL, SFX_VBCOLL, SFX_EXPLODE, SFX_MGUN,
       SFX_MISSILE, SFX_SKID_ON, SFX_SKID_OFF, SFX_SIGN = 16 };
int sfx_event(struct game *g, int kind, int ent);
/* 0x4763e0: the script's setSiren */
void sfx_siren(struct game *g, int ent, int on);
/* 0x466b70: once a frame, after the game has moved */
void sfx_frame(struct game *g, float dt);
/* 0x467260 with parameters of type 1: looped until stopped */
int sfx_play_loop(struct game *g, const char *name, int ent);
/* 0x468640 at a place: an effect's sound (0x45c950), loud and left where it started */
int sfx_play_at(struct game *g, const char *name, const float at[3]);
/* 0x4765d0(name, part, 0): a sound of the dashboard's (a part of the player's car: the damage diagram 0x427090 /
 * 0x4274d0, the radar 0x4208f0): played (0x467260) only when the part's root (0x42e6b0) is the player's car (entity
 * flag 0x10) - the port plays it at the player's car. Takes the game const, as hud.c does: only the sound objects change */
int sfx_dashboard(const struct game *g, const char *name);
/* 0x467770 + 0x467480: the active sound of that name at the object let go */
void sfx_stop(struct game *g, const char *name, int ent);
/* vsnd.c's state, and whether I76_SFX tracing is on */
struct vsnd *sfx_vehicles(struct game *g);
/* detail: the options' sound bytes (I76PLYR.DEF +0x4e: music, effects, voice levels 0 .. 10, channels; 0x44b9c0 /
 * 0x4671d0 / 0x467100); and the music level they gave (-1: none given) for music.c when it opens the CD's tracks */
void sfx_set_levels(struct game *g, const uint8_t audio[6]);
int  sfx_music_level(const struct game *g);
int sfx_trace(const struct game *g);
/* fixes: the in-game menu opening (on: 0x44b8f0 -> 0x4679a0, the sounds stopped - the engines play on) and closing
 * with the mission going on (off: 0x44b9c0 -> 0x467a20, the held ones played again) */
void sfx_menu(struct game *g, int on);
#endif

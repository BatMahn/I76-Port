/*
 * music.h - the music: the original plays its CD's audio tracks through MCI (WINMM's mciSendCommandA, the "cdaudio"
 * device); the port plays the player's own rip of them from a folder, mixed by snd.c.
 *
 * Read from I76.EXE:
 *   0x4782b0  open: MCI_SYSINFO (0x810) for the cdaudio devices, MCI_OPEN (0x803), MCI_SET (0x80d) the time format
 *             10 (MCI_FORMAT_TMSF); 0x478200 finds the aux device to set the volume through (AUXCAPS technology 1,
 *             the CD's line, else 2)
 *   0x478900  the table of contents (0x5773c0): first track 1, last = MCI_STATUS_NUMBER_OF_TRACKS (at most 50), the
 *             start of every track (MCI_STATUS_POSITION of track t: t in TMSF), and after the last the position
 *             "track last + 1" - the end of the disc
 *   0x478590  the mode (MCI_STATUS_MODE, 0x814 item 4) as 1 door open, 2 stopped, 3 playing, 4 paused, 5 anything
 *             else or no device
 *   0x4787f0  play track t (when first <= t <= last): MCI_PLAY (0x806) MCI_FROM | MCI_TO from the start of t to the
 *             start of max(t + 1, 15) - so a track before 15 plays on through the tracks after it up to the end of
 *             14; 15 and later play alone. Stopped first when it was playing (0x478450, MCI_STOP)
 *   0x478a90  the volume: auxSetVolume(level x 3276, at most 0xffff, both channels; level 1 is 0) - the level is the
 *             options' music byte 0x5e14de, 3 by default (0x44d660)
 *   0x4686c0  a mission's music (from 0x401290 once the mission is loaded): the track is WRLD +0 (0x492fd0 ->
 *             0x4686b0 -> 0x4dc7a0); the device opened again (0x478560, 0x4784b0); if there is a disc, the track is
 *             on it and the level is above 1 (or the caller forces it), 0x4787f0(track); if it is not playing then,
 *             the track is forgotten (-1) - no music this mission. Playing: 0x4dc7a8 = 1, 0x4dc7ac = (game state 6)
 *   0x468830  from the sound frame (0x466b70): while music is on, at most every 60 s (5 s in game state 6) by
 *             timeGetTime: door open or no device - music off; otherwise, if the level is above 1 and the mode has
 *             changed since it was last looked at (0x478770) and there is a track: in state 6 the track again, else
 *             track 2 (so after the mission's own run of tracks ends, the whole of 2 .. 14 plays over and over, after
 *             up to a minute of silence)
 *   0x468800  music off: MCI_STOP until stopped
 *
 * The WRLD tracks of the retail missions: T01 - T12 are 2 - 13, T13 3, T14 5, T15 2, T16 14, T17 4; A01 7; S01, S02,
 * S06 1 (the data track - no music), S03 3, S04 4, S05 5, S07 7; the melee maps 1 - 15.
 *
 * The port's folder (FOLDER_SETUP.md): "music" in the game folder, TrackNN.wav, .flac, .ogg or .mp3 (NN = the CD's
 * track number, 02 the first song; any case; "Track2.wav" too; a track found in several takes WAV, then FLAC, OGG,
 * MP3). The disc's last track is the highest number found; a number with no file (the data track 01, or one not
 * ripped) cannot be started (as MCI cannot play the data track) and is skipped when a run of tracks reaches it. A WAV
 * of PCM 8, 16, 24 or 32 bits is read here; FLAC, OGG Vorbis, MP3 and any other WAV (float, ADPCM, ...) are decoded by
 * miniaudio (musicdec.h) to 16 bits. Mono or stereo (more channels: the first two), any rate up to 384,000 (a CD rip
 * is 16-bit stereo at 44,100 Hz), resampled to the mix's rate by resamp.c's windowed sinc (audioqa; it averaged before:
 * 31 dB THD+N for a 1 kHz tone from 48,000, and a 15 kHz tone in a 44,100 rip came out at -6 dB folded to 7 kHz in the
 * 22,050 mix - now 88 dB and -90 dB). A run of tracks passing to one at another rate restarts the filter (about 4 ms
 * at the joint fade through silence; tracks on a CD start and end in silence).
 */
#ifndef I76_MUSIC_H
#define I76_MUSIC_H
#include <stdint.h>

#define MUSIC_TRACKS 50          /* 0x478900: at most 50 */
enum { MUSIC_OPEN = 1, MUSIC_STOPPED, MUSIC_PLAYING, MUSIC_PAUSED, MUSIC_NONE };   /* 0x478590 */

typedef struct music music;

/* the folder of tracks (opened by the folder's path); NULL when it does not exist or holds no TrackNN.wav, .flac, .ogg or .mp3 */
music *music_open(const char *dir);
/* the "music" folder inside the game folder, found whatever its case */
music *music_open_game(const char *gamedir);
void music_close(music *m);
int  music_last(const music *m);                 /* the highest track number found (the first is always 1) */
int  music_has(const music *m, int track);       /* a file for that track */
int  music_mode(const music *m);                 /* 0x478590 */
/* 0x478470 with MCI_FROM | MCI_TO: from the start of track from to the start of track to (to = last + 1: the end);
 * 0 if it started */
int  music_play_range(music *m, int from, int to);
int  music_play(music *m, int track);            /* 0x4787f0 */
void music_stop(music *m);                       /* 0x478450 */
void music_set_level(music *m, int level);       /* 0x478a90 */
int  music_track(const music *m);                /* the track playing now, 0 none */
double music_seconds(const music *m);            /* seconds into it */
/* the next frames of the music, added into a stereo accumulator (frames x 2, 16-bit units) at rate */
void music_mix(music *m, int32_t *acc, int frames, int rate);

/* the game's side: 0x4686c0 at a mission's start, 0x468830 every frame (sfx_frame calls it) */
struct game;
void music_frame(struct game *g, float dt);
#endif

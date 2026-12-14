# Game folder setup - what it should look like

This is a working game folder (the one the port is tested with: the retail Interstate '76 CD, disc 1, version 1.0 of
16 March 1997), listed from top to bottom. If yours looks like this, the port will find everything.

**Nothing in it comes from this repository.** Every file is from your own copy of the game.

```
I76-game/
├── I76.ZFS                  REQUIRED - the game's archive: models, textures, sounds, vehicles, fonts (61 MB)
│
├── MISSIONS/                REQUIRED - the missions and their terrain (80 files, 33 MB)
│   ├── A01.MSN  A01.TER      training
│   ├── M01.MSN  M01.TER  ...  M15.MSN  M15.TER     multiplayer melee maps
│   ├── S01.MSN  S01.TER  ...  S07.MSN  S07.TER     scenarios
│   └── T01.MSN  T01.TER  ...  T17.MSN  T17.TER     the T.R.I.P. story
│
├── CUTSCENE/                optional - Smacker cutscenes; without them the missions start without their intros
│   ├── CREDF01.SMK
│   └── INTROF01.SMK
│
├── ADDON/                   optional - loose files that replace the archive's (empty on the CD but for DUMMY.TXT)
│   └── DUMMY.TXT
│
├── music/                   optional - your rip of the CD's music tracks (not on the CD as files; see "Music" below)
│   ├── Track02.wav           the first song (track 01 is the data track: there is no Track01.wav)
│   ├── Track03.wav
│   └── ...  Track15.wav ...  one file per audio track, named by its track number on the disc
│
└── (the rest of the disc: AVI/, BUILDER/, DEMO/, DIRECTX/, DLL/, SP256/, I76.EXE, SETUP.EXE, *.HLP, *.DLL, ...
     - not used by the port, harmless to keep)
```

## How to make it

Copy the **whole CD** into a new folder called `I76-game` - in Explorer, Finder or a file manager, select everything
on the disc and copy it; or from a disc image (`.iso`), mount it and copy its contents. Keeping every file is the
simplest; only the four entries above are read. Names are matched whatever their case (`I76.ZFS`, `i76.zfs`, `Missions`
all work), so a copy made on Linux from a disc mounted in lower case is fine.

An installed copy of the game (the folder `SETUP.EXE` made, for example `C:\Program Files\Activision\Interstate 76`)
also works when it holds `I76.ZFS` and `MISSIONS\`. If it doesn't have them (smaller installs may read them from the
disc), copy the CD instead.

If your edition came with a second disc, or you have the Nitro Pack or Arsenal, those have not been tried with the
port yet (KNOWN_ISSUES.md).

## Music

The original game plays its music as **audio tracks on the CD** (CD audio - they are not files you can copy). Each
mission names the track it starts with; the music then plays on through the tracks after it up to track 14, and when
that run ends the game starts again from track 2 (within a minute). The port does the same with a rip of those tracks:

1. Rip the CD's audio tracks with any CD ripper (Windows Media Player, iTunes / Music, EAC, `cdparanoia`, ...) as
   **WAV, FLAC, MP3 or Ogg Vorbis** files.
2. Make a folder called `music` inside `I76-game` (any case: `Music`, `MUSIC` work).
3. Name each file after its **track number on the disc**: `Track02.wav`, `Track03.flac`, `Track04.mp3`,
   `Track05.ogg`, ... (`Track2.wav`, `TRACK02.FLAC` work too; formats can be mixed). Track 01 is the game's data, not
   music - there is no `Track01`. Rippers that name files `01 - Title.flac` or `Track 02.mp3`: rename them to
   `TrackNN.<ext>` with the disc's track number and the file's own extension.

The formats: **WAV** (PCM of 8, 16, 24 or 32 bits, or 32-bit float), **FLAC** (any bit depth), **MP3** and **Ogg
Vorbis** (`.ogg`; not Opus) - mono or stereo, at any sample rate up to 384,000 Hz. A plain CD rip (16-bit stereo,
44,100 Hz) is what they normally are; a lossless rip (WAV, FLAC) holds exactly the CD's samples. If one track is there in more
than one format, the port takes the WAV, then the FLAC, the Ogg, the MP3. A file that does not decode is skipped as
a missing track is. FLAC, MP3 and Ogg are decoded with miniaudio and stb_vorbis (THIRD_PARTY.md).

Without a `music` folder the game simply plays without music. The music's volume is the original's default music
level (3 of its scale, quieter than the effects); set the environment variable `I76_MUSIC_LEVEL` (0 - 20, 1 = off) for
another (when the game's player settings, I76PLYR.DEF, hold a music level - the in-game menu's Audio page - that
level is used instead). The game's console (and `i76sim`) prints a `music:` line saying which track a mission
started, or why not.

Which track each mission starts with (from the missions' files): T01 - T12 tracks 2 - 13, T13 3, T14 5, T15 2, T16 14,
T17 4; training A01 7; scenarios S03 3, S04 4, S05 5, S07 7 (S01, S02 and S06 name the data track and have no music in
the original either).

## Where the game looks for it

In this order, the first that holds `I76.ZFS` wins:

1. the first command-line argument (`i76 /path/to/I76-game t01`)
2. the `I76_DIR` environment variable
3. `I76-game` in the current folder
4. `I76-game` beside the program (`i76`, `i76game.exe` and `I76.exe` in the Windows zip)
5. on macOS, `I76-game` beside `I76-Port.app`
6. `I76-game` in your home folder (`~/I76-game`, `C:\Users\<you>\I76-game`)
7. `I76-game` in your Documents folder

So the simplest setups are: on Windows, unzip the release and put `I76-game` next to `I76.exe`; on macOS, put
`I76-game` in the same folder as `I76-Port.app`; on Linux with the `.deb` or `.rpm`, `~/I76-game`. When no folder
is found the game shows a message saying so and quits.

The launcher (`i76splash`, `I76.exe` on Windows, what `I76-Port.app` opens) looks in the same places, after the
first argument, `I76_DIR` and the folder chosen last time; when it finds none it asks with a folder chooser and
remembers the answer. It passes the folder to the game. Its start screen comes from the CD's `SP256` folder,
`MUSIC.WAV`, `AVI` and `SPLASH.EXE` - keep them in the copy (without `SP256` it shows a plain screen instead).

The command-line tools (`i76tool`, `i76sim`, `i76shot`, `i76view`) always take the folder as their first argument.

## Common mistakes

- **Copying an installed game that has no `I76.ZFS`.** The archive is what matters; copy the CD.
- **A folder one level too deep** (`I76-game/I76/I76.ZFS`). `I76.ZFS` must sit directly inside `I76-game/`.
- **Pointing at the disc image file** instead of its contents. Mount the `.iso` and copy what is in it.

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

## Where the game looks for it

In this order, the first that holds `I76.ZFS` wins:

1. the first command-line argument (`i76 /path/to/I76-game t01`)
2. the `I76_DIR` environment variable
3. `I76-game` in the current folder
4. `I76-game` beside the program (`i76`, `i76.exe`)
5. on macOS, `I76-game` beside `I76-Port.app`
6. `I76-game` in your home folder (`~/I76-game`, `C:\Users\<you>\I76-game`)
7. `I76-game` in your Documents folder

So the simplest setups are: on Windows, unzip the release and put `I76-game` next to `i76.exe`; on macOS, put
`I76-game` in the same folder as `I76-Port.app`; on Linux with the `.deb` or `.rpm`, `~/I76-game`. When no folder
is found the game shows a message saying so and quits.

The command-line tools (`i76tool`, `i76sim`, `i76shot`, `i76view`) always take the folder as their first argument.

## Common mistakes

- **Copying an installed game that has no `I76.ZFS`.** The archive is what matters; copy the CD.
- **A folder one level too deep** (`I76-game/I76/I76.ZFS`). `I76.ZFS` must sit directly inside `I76-game/`.
- **Pointing at the disc image file** instead of its contents. Mount the `.iso` and copy what is in it.

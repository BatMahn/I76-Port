# Interstate '76 port. "make" builds the command-line tools (no dependencies); "make i76" builds the game and the
# world viewer (SDL3). WINDOWS=1 (with a MinGW-w64 CC and SDL3_DIR = the SDL3 MinGW package's x86_64-w64-mingw32
# folder) cross-compiles for Windows; "make install" (PREFIX, DESTDIR) is what the Linux packages use.
CC      ?= cc
CFLAGS  ?= -std=c99 -D_DEFAULT_SOURCE -O2 -Wall -Wextra
LDLIBS   = -lm
I76_VERSION ?= dev
CFLAGS  += -DI76_VERSION='"$(I76_VERSION)"'
PREFIX  ?= /usr/local
PKG_CONFIG ?= pkg-config
ifdef SDL3_DIR
  SDL3_PKG = PKG_CONFIG_LIBDIR="$(SDL3_DIR)/lib/pkgconfig" PKG_CONFIG_PATH= $(PKG_CONFIG)
else
  SDL3_PKG = $(PKG_CONFIG)
endif
ifdef WINDOWS
  EXE = .exe
  SDL3_CFLAGS ?= -I$(SDL3_DIR)/include
  SDL3_LIBS   ?= -L$(SDL3_DIR)/lib -lSDL3
else
  EXE =
  SDL3_CFLAGS ?= $(shell $(SDL3_PKG) --cflags sdl3 2>/dev/null)
  SDL3_LIBS   ?= $(shell $(SDL3_PKG) --libs sdl3 2>/dev/null)
endif

CORE = src/i76fs.c src/bwd2.c src/geo.c src/tex.c src/defs.c src/msn.c src/fsm.c src/bookmark.c src/vsffile.c
DRAW = src/swr.c src/scene.c src/light.c src/bucket.c src/shadow.c src/facetree.c src/scatter.c src/ctlcfg.c
GAME = src/resamp.c src/game.c src/ai.c src/route.c src/ai_combat.c src/ai_aim.c src/col.c src/dyn.c src/fnt.c src/snd.c src/combat.c src/ground.c src/hud.c src/sfx.c src/wreck.c src/proj.c src/wgroup.c src/input.c src/fx.c src/light_game.c src/turret.c src/dash.c src/missions.c src/music.c src/vsnd.c src/radar.c src/debris.c src/flame.c src/hands.c src/melee.c src/sact.c src/handgun.c src/special.c src/radarcam.c src/stab.c src/heli.c src/igmenu.c src/ttf.c src/vsf.c src/gunmodel.c
HDRS = $(wildcard src/*.h)
# miniaudio's decoders for the music (src/musicdec.c is the one file that includes third_party/): one object, built once
MUSICDEC = build/musicdec$(if $(WINDOWS),-win,).o
GAME += src/far.c
GAME += $(MUSICDEC)

all: build/i76tool$(EXE) build/i76shot$(EXE) build/i76sim$(EXE)

$(MUSICDEC): src/musicdec.c src/musicdec.h third_party/miniaudio/miniaudio.h third_party/stb_vorbis/stb_vorbis.c
	@mkdir -p build
	$(CC) $(CFLAGS) -isystem third_party/miniaudio -isystem third_party/stb_vorbis -c -o $@ src/musicdec.c

build/i76tool$(EXE): tools/i76tool.c $(CORE) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/i76tool.c $(CORE) $(LDLIBS)

build/i76shot$(EXE): tools/i76shot.c $(CORE) $(DRAW) src/shell.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/i76shot.c $(CORE) $(DRAW) src/shell.c $(LDLIBS)

build/i76sim$(EXE): tools/i76sim.c src/shell.c $(CORE) $(DRAW) $(GAME) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/i76sim.c src/shell.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)

# proj.c's test bench (not built by "all")
build/projtest$(EXE): tools/projtest.c $(CORE) $(DRAW) $(GAME) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/projtest.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)

	@mkdir -p build

# audioqa: the sound's test benches (not built by "all"; tools/thdn.py measures what they write)
build/musictest$(EXE): tools/musictest.c $(CORE) $(DRAW) $(GAME) src/shell.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/musictest.c src/shell.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)
build/sndtest$(EXE): tools/sndtest.c $(CORE) $(DRAW) $(GAME) src/shell.c $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/sndtest.c src/shell.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)

# route.c's test bench (not built by "all"): build/routetest <gamedir> <mission> <x> <z> <yaw> <path> <speed> <seconds>
build/routetest$(EXE): tools/routetest.c $(CORE) $(DRAW) $(GAME) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/routetest.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)

# the timing bench (not built by "all"): tools/i76sim.c with its drawing and ticks timed (tools/perfbench.c)
build/perfbench$(EXE): tools/perfbench.c tools/i76sim.c src/shell.c $(CORE) $(DRAW) $(GAME) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -pthread -o $@ tools/perfbench.c src/shell.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)

# input.c's test bench (not built by "all"): build/inputtest ../../iso/*.MAP ../../iso/*.DEF; build/inputtest -check <gamedir>
build/inputtest$(EXE): tools/inputtest.c $(CORE) $(DRAW) $(GAME) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/inputtest.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)

# turret.c's test bench (not built by "all")
build/turrettest$(EXE): tools/turrettest.c $(CORE) $(DRAW) $(GAME) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/turrettest.c $(CORE) $(DRAW) $(GAME) $(LDLIBS)

# the game and the viewer: SDL3 3.2.0 or newer (macOS: brew install sdl3)
ifdef WINDOWS
SDL3_CHECK = @test -f "$(SDL3_DIR)/include/SDL3/SDL.h" || { echo "set SDL3_DIR to the SDL3 MinGW package's x86_64-w64-mingw32 folder" >&2; exit 1; }
else
SDL3_CHECK = @$(SDL3_PKG) --exists 'sdl3 >= 3.2.0' 2>/dev/null || { echo "SDL3 >= 3.2.0 not found by $(PKG_CONFIG): install SDL3's development files or set SDL3_DIR=<prefix>" >&2; exit 1; }
endif
i76: build/i76$(EXE) build/i76view$(EXE) build/i76splash$(EXE)
build/i76$(EXE): tools/i76.c tools/i76win.c tools/i76win.h tools/i76movie.c tools/i76movie.h tools/i76audio.c tools/i76audio.h src/vidfx.c src/shell.c $(CORE) $(DRAW) $(GAME) $(HDRS)
	$(SDL3_CHECK)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) -o $@ tools/i76.c tools/i76win.c tools/i76movie.c tools/i76audio.c src/vidfx.c src/smk.c src/shell.c $(CORE) $(DRAW) $(GAME) $(SDL3_LIBS) $(LDLIBS)
# splash: the launcher, the CD's SPLASH.EXE rebuilt (tools/i76splash.c; README "The launcher"); a GUI program on Windows
SPLASH = tools/i76splash.c tools/i76avi.c src/bookmark.c src/vidfx.c
build/i76splash$(EXE): $(SPLASH) tools/i76avi.h src/bookmark.h src/vidfx.h
	$(SDL3_CHECK)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) -o $@ $(SPLASH) $(SDL3_LIBS) $(LDLIBS) $(if $(WINDOWS),-mwindows,)
build/i76view$(EXE): tools/i76view.c $(CORE) $(DRAW) $(HDRS)
	$(SDL3_CHECK)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL3_CFLAGS) -o $@ tools/i76view.c $(CORE) $(DRAW) $(SDL3_LIBS) $(LDLIBS)

# make check I76_DIR=/path/to/the/game (the folder with I76.ZFS and MISSIONS): loads every model, texture, definition
# and mission, and runs every mission script's machines through the interpreter
check: build/i76tool$(EXE) build/i76sim$(EXE)
	@test -n "$(I76_DIR)" || { echo "set I76_DIR to the game folder (the one holding I76.ZFS)" >&2; exit 1; }
	build/i76tool "$(I76_DIR)" check
	@for m in a01 m01 m05 m10 m15 s01 s04 t01 t05 t09 t13 t17; do build/i76sim "$(I76_DIR)" $$m 120 | grep -E "^[a-z0-9]+:|interpreter errors" | tr '\n' ' '; echo; done

# the game, the viewer and the tools under $(DESTDIR)$(PREFIX)/bin, the documents under share/doc/i76-port
install: all i76
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/doc/i76-port
	install -m 755 build/i76 build/i76splash build/i76view build/i76tool build/i76sim build/i76shot $(DESTDIR)$(PREFIX)/bin/
	install -m 644 README.md FOLDER_SETUP.md KNOWN_ISSUES.md CHANGELOG.md ASSUMPTIONS.md THIRD_PARTY.md LICENSE \
	        $(DESTDIR)$(PREFIX)/share/doc/i76-port/

clean:
	rm -rf build

.PHONY: all i76 check install clean

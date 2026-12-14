#!/bin/sh
# Linux release packages: dist/I76-Port-<version>-linux-<arch>.zip and dist/i76-port_<version>_<debarch>.deb.
# Run after "make all i76" built against an SDL3 whose libSDL3.so.0 is in $SDL3_DIR/lib (the programs' RUNPATH is
# $ORIGIN, so the library travels beside them). The .deb installs to /opt/i76-port with links in /usr/bin.
#   sh scripts/package_linux.sh <version> <arch: x86_64 | aarch64>
set -eu
VERSION=$1
ARCH=$2
case $ARCH in x86_64) DEBARCH=amd64 ;; aarch64) DEBARCH=arm64 ;; *) echo "unknown arch $ARCH" >&2; exit 1 ;; esac
: "${SDL3_DIR:?set SDL3_DIR to the SDL3 prefix}"
BINS="i76splash i76 i76view i76tool i76sim i76shot"   # splash: i76splash, the launcher, is what the menu entry starts
DOCS="README.md FOLDER_SETUP.md KNOWN_ISSUES.md CHANGELOG.md ASSUMPTIONS.md THIRD_PARTY.md LICENSE"
rm -rf dist && mkdir -p dist

# the zip
Z=dist/I76-Port
mkdir -p $Z
for b in $BINS; do cp build/$b $Z/; strip --strip-unneeded $Z/$b; done
cp -L "$SDL3_DIR/lib/libSDL3.so.0" $Z/
strip --strip-unneeded $Z/libSDL3.so.0
cp "$SDL3_SRC/LICENSE.txt" $Z/LICENSE-SDL3.txt
cp $DOCS $Z/
readelf -d $Z/i76 | grep -q 'RUNPATH.*\$ORIGIN'
(cd dist && zip -qr I76-Port-$VERSION-linux-$ARCH.zip I76-Port)

# the .deb
D=dist/deb
mkdir -p $D/DEBIAN $D/opt/i76-port $D/usr/bin $D/usr/share/doc/i76-port $D/usr/share/applications
cp $Z/libSDL3.so.0 $D/opt/i76-port/
for b in $BINS; do cp $Z/$b $D/opt/i76-port/; ln -s /opt/i76-port/$b $D/usr/bin/$b; done
cp $DOCS $Z/LICENSE-SDL3.txt $D/usr/share/doc/i76-port/
cat > $D/usr/share/applications/i76-port.desktop <<DESKTOP
[Desktop Entry]
Type=Application
Name=Interstate '76 port
Comment=Native port of Interstate '76 (needs your own copy of the game: the launcher asks for its folder)
Exec=i76splash
Terminal=false
Categories=Game;
DESKTOP
SIZE=$(du -sk $D/opt $D/usr | awk '{s += $1} END {print s}')
cat > $D/DEBIAN/control <<CONTROL
Package: i76-port
Version: $VERSION
Architecture: $DEBARCH
Maintainer: I76-Port <https://github.com/BatMahn/I76-Port>
Installed-Size: $SIZE
Depends: libc6 (>= 2.35)
Section: games
Priority: optional
Homepage: https://github.com/BatMahn/I76-Port
Description: native port of Interstate '76 (early work in progress)
 A reimplementation of Interstate '76 (1997) rebuilt from the original I76.EXE.
 Very early stage. The menu entry starts the launcher (the CD's SPLASH.EXE rebuilt),
 which starts the game. Needs your own copy of the game (~/I76-game, or the folder
 the launcher asks for; /usr/share/doc/i76-port/FOLDER_SETUP.md). SDL3 is included.
CONTROL
dpkg-deb --root-owner-group --build $D dist/i76-port_${VERSION}_$DEBARCH.deb
rm -rf $D $Z
ls -l dist

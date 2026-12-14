#!/bin/sh
# The macOS release: dist/I76-Port-<version>-macos-arm64.zip holding I76-Port.app (the launcher - the CD's SPLASH.EXE
# rebuilt, tools/i76splash.c - as the app's program, with the game i76 and the viewer beside it in Contents/MacOS and
# SDL3's dylib in Contents/Frameworks) and the command-line tools beside it. Run after "make all i76" on macOS.
#   sh scripts/macos_app.sh <version>
set -eu
VERSION=$1
rm -rf dist && mkdir -p dist/I76-Port
APP=dist/I76-Port/I76-Port.app
mkdir -p $APP/Contents/MacOS $APP/Contents/Frameworks $APP/Contents/Resources
cp build/i76splash build/i76 build/i76view $APP/Contents/MacOS/   # splash: the launcher opens the app

# SDL3: the dylib the programs were linked with, copied in and pointed at
SDL=$(otool -L build/i76 | awk '/libSDL3/ {print $1; exit}')
case $SDL in
  @rpath/*) SDLFILE=$(PKG_CONFIG_PATH="${SDL3_DIR:-}/lib/pkgconfig" pkg-config --variable=libdir sdl3)/$(basename "$SDL") ;;
  *) SDLFILE=$SDL ;;
esac
cp -L "$SDLFILE" $APP/Contents/Frameworks/libSDL3.0.dylib
chmod u+w $APP/Contents/Frameworks/libSDL3.0.dylib
install_name_tool -id @rpath/libSDL3.0.dylib $APP/Contents/Frameworks/libSDL3.0.dylib
for b in i76splash i76 i76view; do
  install_name_tool -change "$SDL" @rpath/libSDL3.0.dylib $APP/Contents/MacOS/$b
  install_name_tool -add_rpath @executable_path/../Frameworks $APP/Contents/MacOS/$b
done
for b in i76splash i76; do
  if otool -L $APP/Contents/MacOS/$b | grep -q /opt/homebrew; then echo "$b still links Homebrew" >&2; exit 1; fi
done

cat > $APP/Contents/Info.plist <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>I76-Port</string>
  <key>CFBundleDisplayName</key><string>Interstate '76 port</string>
  <key>CFBundleIdentifier</key><string>io.github.batmahn.i76port</string>
  <key>CFBundleExecutable</key><string>i76splash</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$VERSION</string>
  <key>CFBundleVersion</key><string>$VERSION</string>
  <key>LSMinimumSystemVersion</key><string>14.0</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.games</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST

# ad-hoc signatures (Apple Silicon will not run a modified binary without one); not notarised
codesign --force -s - $APP/Contents/Frameworks/libSDL3.0.dylib
codesign --force -s - $APP/Contents/MacOS/i76view
codesign --force -s - $APP/Contents/MacOS/i76
codesign --force -s - $APP

mkdir -p dist/I76-Port/tools
cp build/i76tool build/i76sim build/i76shot dist/I76-Port/tools/
cp README.md FOLDER_SETUP.md KNOWN_ISSUES.md CHANGELOG.md ASSUMPTIONS.md THIRD_PARTY.md LICENSE dist/I76-Port/
if [ -n "${SDL3_LICENSE:-}" ]; then cp "$SDL3_LICENSE" dist/I76-Port/LICENSE-SDL3.txt; fi
(cd dist && ditto -c -k --keepParent I76-Port I76-Port-$VERSION-macos-arm64.zip)
ls -l dist

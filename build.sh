#!/bin/bash
# Run on Mac OS X 10.6 with Xcode. Builds build/Opus.component, then the disk image with the installer.
set -e
cd "$(dirname "$0")"
VER=0.1; OPUS=opus-1.3.1; R="$PWD"; B="$R/build"
export MACOSX_DEPLOYMENT_TARGET=10.6
[ -d third_party/$OPUS ] || { echo "Missing third_party/$OPUS (https://downloads.xiph.org/releases/opus/$OPUS.tar.gz)"; exit 1; }
mkdir -p "$B"
for A in i386 x86_64; do
    D="$B/opus-$A"
    if [ ! -f "$D/.libs/libopus.a" ]; then
        mkdir -p "$D"
        (cd "$D" && "../../third_party/$OPUS/configure" --host=$A-apple-darwin10 --disable-shared --disable-doc --disable-extra-programs \
            CC="gcc -arch $A" CFLAGS="-O3 -fvisibility=hidden" && make -j4)
    fi
    gcc -arch $A -isysroot /Developer/SDKs/MacOSX10.6.sdk -mmacosx-version-min=10.6 -std=gnu99 -O2 -Wall -Wno-multichar -Wno-deprecated-declarations -fvisibility=hidden -I"third_party/$OPUS/include" \
        -bundle -o "$B/module-$A" src/oggopus.c src/decoder.c src/importer.c "$D/.libs/libopus.a" \
        -framework CoreServices -framework AudioUnit -framework AudioToolbox $([ $A = i386 ] && echo -framework QuickTime -framework Carbon)
done
C="$B/Opus.component/Contents"
rm -rf "$B/Opus.component"; mkdir -p "$C/MacOS" "$C/Resources"
lipo -create "$B/module-i386" "$B/module-x86_64" -output "$C/MacOS/Opus"
strip -S -x "$C/MacOS/Opus"
cp src/Info.plist "$C/"; printf 'thngOpQT' > "$C/PkgInfo"
/Developer/Tools/Rez -d SystemSevenOrLater=1 -useDF -isysroot /Developer/SDKs/MacOSX10.6.sdk -o "$C/Resources/Opus.rsrc" src/opus.r

# "Add to iTunes" application
N="$B/Add to iTunes.app"; rm -rf "$N"
osacompile -o "$N" app/add.applescript
gcc -arch i386 -arch x86_64 -isysroot /Developer/SDKs/MacOSX10.6.sdk -mmacosx-version-min=10.5 -std=gnu99 -Os -Wall -Wno-multichar \
    -o "$N/Contents/Resources/mark" app/mark.c -framework CoreServices
strip -S -x "$N/Contents/Resources/mark"
PB=/usr/libexec/PlistBuddy; I="$N/Contents/Info.plist"
$PB -c "Delete :CFBundleDocumentTypes" "$I" 2>/dev/null || true
for L in "Add :CFBundleIdentifier string io.github.jeremielud.add-to-itunes" "Add :CFBundleShortVersionString string $VER" \
    "Add :CFBundleDocumentTypes array" "Add :CFBundleDocumentTypes:0 dict" "Add :CFBundleDocumentTypes:0:CFBundleTypeName string Opus Audio" \
    "Add :CFBundleDocumentTypes:0:CFBundleTypeRole string Viewer" "Add :CFBundleDocumentTypes:0:CFBundleTypeExtensions array" \
    "Add :CFBundleDocumentTypes:0:CFBundleTypeExtensions:0 string opus" \
    "Add :CFBundleDocumentTypes:1 dict" "Add :CFBundleDocumentTypes:1:CFBundleTypeName string Folder" \
    "Add :CFBundleDocumentTypes:1:CFBundleTypeRole string Viewer" "Add :CFBundleDocumentTypes:1:CFBundleTypeOSTypes array" \
    "Add :CFBundleDocumentTypes:1:CFBundleTypeOSTypes:0 string fold"; do $PB -c "$L" "$I"; done

# installer
P="$B/root"; rm -rf "$P" "$B/dmg"; mkdir -p "$P/Library/QuickTime" "$P/Applications" "$B/dmg"
cp -R "$B/Opus.component" "$P/Library/QuickTime/"
cp -R "$N" "$P/Applications/"
/Developer/usr/bin/packagemaker --root "$P" --id io.github.jeremielud.opus-quicktime --version $VER \
    --title "Opus for QuickTime and iTunes" --target 10.5 --out "$B/dmg/Install Opus.pkg" --no-relocate
cp "app/Read Me.txt" "$B/dmg/"; cp LICENSE "$B/dmg/License.txt"; cp uninstall.command "$B/dmg/Uninstall.command"
hdiutil create -ov -volname "Opus for QuickTime" -srcfolder "$B/dmg" -format UDZO "$B/Opus-QuickTime-$VER.dmg"

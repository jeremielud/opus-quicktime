#!/bin/bash
# Build on Mac OS X 10.6. PPC_TOOLS: directory holding gcc-4.0 for PowerPC and the 10.4u SDK (Xcode 3.2 packages).
# Result: build/Xiph-QuickTime-VERSION.dmg
set -e
cd "$(dirname "$0")"; B=$PWD/build; T=${PPC_TOOLS:-$HOME/ppc}; mkdir -p "$B"
SDK=$T/SDKs/MacOSX10.4u.sdk; V="-fvisibility=hidden -O3 -w"
PPC="$T/usr/bin/gcc-4.0 -B$T/usr/libexec/gcc/powerpc-apple-darwin10/4.0.1/ -B$T/usr/bin/ -B$T/usr/libexec/gcc/darwin/ppc/ -arch ppc -mcpu=G3 -force_cpusubtype_ALL -isysroot $SDK -mmacosx-version-min=10.2"
X86="$T/usr/bin/gcc-4.0 -B$T/usr/libexec/gcc/i686-apple-darwin10/4.0.1/ -B$T/usr/bin/ -arch i386 -isysroot $SDK -mmacosx-version-min=10.4"
# gcc 4.0 crashes on PowerPC with -ffast-math: only the harmless parts of it are used there
for A in ppc i386; do
    [ $A = ppc ] && CC=$PPC D="-DWORDS_BIGENDIAN=1 -DCPU_IS_BIG_ENDIAN=1 -fno-math-errno -fno-trapping-math" || { CC=$X86; D="-DCPU_IS_BIG_ENDIAN=0 -ffast-math -fno-finite-math-only"; }
    bash codecs.sh "$B/$A" "$CC $V -std=gnu99" "$D" 2>&1 | grep -vE 'mlong-branch' || true
    $CC -std=gnu99 -O2 -Wall -Wno-multichar -fvisibility=hidden -bundle -static-libgcc -o "$B/module-$A" src/reader.c src/importer.c "$B/$A"/*.o \
        -framework QuickTime -framework Carbon 2>&1 | grep -v mlong-branch || true
    $CC -std=gnu99 -Os -Wall -Wno-multichar -static-libgcc -o "$B/app-$A" app/main.c -framework QuickTime -framework Carbon 2>&1 | grep -v mlong-branch || true
    nm -u "$B/module-$A" | sort > "$B/undefined-$A"
done
C="$B/Xiph.component/Contents"; rm -rf "$B/Xiph.component"; mkdir -p "$C/MacOS" "$C/Resources"
lipo -create "$B/module-ppc" "$B/module-i386" -output "$C/MacOS/Xiph"
/Developer/Tools/Rez -d SystemSevenOrLater=1 -useDF -isysroot "$SDK" -o "$C/Resources/Xiph.rsrc" src/xiph.r
cp src/Info.plist "$C/"; printf 'thngOpQT' > "$C/PkgInfo"

# helper application
N="$B/Add to iTunes.app"; rm -rf "$N"; mkdir -p "$N/Contents/MacOS" "$N/Contents/Resources"
lipo -create "$B/app-ppc" "$B/app-i386" -output "$N/Contents/MacOS/Add to iTunes"; cp app/Info.plist "$N/Contents/"; printf APPLXiAd > "$N/Contents/PkgInfo"
cp -R app/*.lproj "$N/Contents/Resources/"
strip -S -x "$C/MacOS/Xiph" "$N/Contents/MacOS/Add to iTunes"

# installer: a bundle package written by hand, because flat packages need Mac OS X 10.5
export COPYFILE_DISABLE=1 COPY_EXTENDED_ATTRIBUTES_DISABLE=1
R="$B/root"; K="$B/dmg/Install Opus Vorbis FLAC.pkg/Contents"; rm -rf "$R" "$B/dmg"; mkdir -p "$R/Library/QuickTime" "$R/Applications" "$K/Resources/English.lproj"
cp -R "$B/Xiph.component" "$R/Library/QuickTime/"; cp -R "$N" "$R/Applications/"; chmod -R u=rwX,go=rX "$R"; chmod 775 "$R" "$R/Applications" "$R/Library" "$R/Library/QuickTime"
(cd "$R" && pax -w -x cpio .) | python pkg/rootown.py | gzip -9 > "$K/Archive.pax.gz"
mkbom "$R" "$B/own.bom"; lsbom "$B/own.bom" | awk -F '\t' -v OFS='\t' '{ $3 = "0/80"; if ($1 == "." || $1 == "./Library") $2 = "41775"; print }' > "$B/own.txt"; mkbom -i "$B/own.txt" "$K/Archive.bom"
sed "s/@SIZE@/$(du -sk "$R" | cut -f1)/" pkg/Info.plist > "$K/Info.plist"; printf 'pmkrpkg1' > "$K/PkgInfo"
cp pkg/Resources/*flight "$K/Resources/"; cp pkg/Resources/Welcome.txt pkg/Description.plist "$K/Resources/English.lproj/"; cp LICENSE "$K/Resources/English.lproj/License.txt"

# disk image, in a format that Mac OS X 10.2 can open
V=$(sed -n 's/.*CFBundleShortVersionString<.key><string>\(.*\)<.string>.*/\1/p' src/Info.plist)
cp "pkg/Read Me.txt" "$B/dmg/"; cp LICENSE "$B/dmg/License.txt"; cp pkg/uninstall.command "$B/dmg/Uninstall.command"; chmod 755 "$B/dmg/Uninstall.command"
hdiutil create -ov -volname "Opus Vorbis FLAC" -srcfolder "$B/dmg" -fs HFS+ -layout SPUD -format UDZO "$B/Xiph-QuickTime-$V.dmg"

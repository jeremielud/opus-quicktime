# Runs on 10.6: every test file through QuickTime, as Intel and as PowerPC (Rosetta), then compares.
cd ~/essai2; T=~/ppc; B=~/opus-quicktime/build
$T/usr/bin/gcc-4.0 -B$T/usr/libexec/gcc/powerpc-apple-darwin10/4.0.1/ -B$T/usr/bin/ -B$T/usr/libexec/gcc/darwin/ppc/ -arch ppc -isysroot $T/SDKs/MacOSX10.4u.sdk -mmacosx-version-min=10.4 -static-libgcc -std=gnu99 -w -o $B/qt-ppc ~/opus-quicktime/tests/qt.c -framework QuickTime -framework CoreFoundation -framework AudioToolbox 2>&1 | grep -v long-branch
one() { $1 $2 $2.$5 $3 $4 > $2.$5.txt 2>&1; echo "$5 $2: $(grep -v '^  \[' $2.$5.txt | tr '\n' ' ') tags $(grep -c '^  \[' $2.$5.txt)"; }
all() { while read f r c; do one $1 $f $r $c $2; done <<L
a16.flac 44100 2
a24.flac 96000 2
mono.flac 22050 1
f6.flac 48000 2
v.ogg 44100 2
vm.ogg 22050 1
v6.ogg 48000 2
oggflac.oga 44100 2
o.opus 48000 2
o60.opus 48000 2
L
}
all $B/qt x86 > x86.log & all $B/qt-ppc ppc > ppc.log & wait; cat x86.log ppc.log

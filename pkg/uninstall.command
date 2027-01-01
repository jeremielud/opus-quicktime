#!/bin/sh
# Removes the component and its helper application. Your music and your iTunes library are not touched.
echo "This removes Opus, Vorbis and FLAC support from QuickTime and iTunes."
echo "Your administrator password is needed."
sudo rm -rf /Library/QuickTime/Xiph.component /Library/QuickTime/Opus.component "/Applications/Add to iTunes.app" "/Library/Receipts/Install Opus Vorbis FLAC.pkg" || exit 1
if [ -x /usr/sbin/pkgutil ]; then
    sudo pkgutil --forget io.github.jeremielud.xiph-quicktime.pkg >/dev/null 2>&1
    sudo pkgutil --forget io.github.jeremielud.opus-quicktime >/dev/null 2>&1
fi
echo "Removed. Restart iTunes and QuickTime Player."

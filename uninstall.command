#!/bin/bash
# Removes the Opus component and its helper application.
sudo rm -rf /Library/QuickTime/Opus.component "/Applications/Add to iTunes.app" && echo "Opus component removed. Restart iTunes and QuickTime Player."
sudo pkgutil --forget io.github.jeremielud.opus-quicktime >/dev/null 2>&1

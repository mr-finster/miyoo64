#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p data
export HOME="$PWD" SNAP_CPUCLOCK=0 SDL_AUDIODRIVER=dsp
unset LD_PRELOAD SNAP_SAVE_DIR SNAP_ROM SNAP_DATA
if pgrep audioserver >/dev/null 2>&1; then
    for lib in /mnt/SDCARD/miyoo/lib/libpadsp.so /customer/lib/libpadsp.so; do
        if [ -f "$lib" ]; then export LD_PRELOAD="$lib"; break; fi
    done
fi
exec ./selector >data/launch.log 2>&1

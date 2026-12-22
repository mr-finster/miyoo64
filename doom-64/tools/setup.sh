#!/bin/bash
# Make a build tree: Erick194's DOOM64-RE at the commit this port is based on, with the port's changes (decomp.patch),
# decompals' ultralib (the libultra C pieces: the al* synthesizer, the Controller Pak file system, the VI mode table)
# and this port's hh/ layer.
#   tools/setup.sh <dir>
# Then: make -f hh/Makefile.handheld PLAT=pc (x86 proxy) or PLAT=miyoo (needs /opt/miyoomini-toolchain).
# No ROM is needed to build. The game makes its data from the player's ROM at its first start (hh/hh_d64_data.c).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR=${1:?dir}
D64RE_COMMIT=6931e678a0b2958be1b49598f2fe60712c6596e1
ULTRALIB_COMMIT=e24c836796df4bf520ff8b11a5c9d2cea3a66cbd
git clone -q https://github.com/Erick194/DOOM64-RE "$DIR"
git -C "$DIR" checkout -q $D64RE_COMMIT
git -C "$DIR" apply "$HERE/decomp.patch"
git clone -q https://github.com/decompals/ultralib "$DIR/ultralib"
git -C "$DIR/ultralib" checkout -q $ULTRALIB_COMMIT
cp -r "$HERE/hh" "$DIR/hh"

#!/bin/bash
# tools/setup.sh <dir> <your StarCraft 64 (USA) ROM, any byte order> [StarCraft64-recomp clone] [N64Recomp binary]
# Makes a build tree: N64Recomp's C of the game's code in <dir>/gen, from your ROM. That C stays in <dir> (never in
# git, never in a zip). Then: tools/build_miyoo.sh <dir>.
# Without the last two, StarCraft64-recomp is cloned into <dir> at the commit in ../DECOMP_COMMIT, and its patched
# N64Recomp is built there (git, cmake, a C++20 compiler).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR=$(mkdir -p "${1:?dir}" && cd "$1" && pwd); ROM=$(readlink -f "${2:?rom}")
PIN=$(grep -o -E '[0-9a-f]{40}' "$HERE/DECOMP_COMMIT" | head -1)
S=${3:-$DIR/StarCraft64-recomp}; R=${4:-${N64RECOMP:-}}
if [ ! -d "$S" ]; then
    git clone -q https://github.com/n0madic/StarCraft64-recomp.git "$S"
    git -C "$S" checkout -q "$PIN"
fi
[ "$(git -C "$S" rev-parse HEAD)" = "$PIN" ] || { echo "$S is not at $PIN"; exit 1; }
if [ -z "$R" ]; then
    R="$S/local/build/recompiler/N64Recomp"
    if [ ! -x "$R" ]; then
        T="$S/third_party/N64Recomp"
        if [ ! -f "$T/CMakeLists.txt" ]; then
            git clone -q https://github.com/N64Recomp/N64Recomp.git "$T"
            git -C "$T" checkout -q "$(grep -o -E '[0-9a-f]{40}' "$HERE/DECOMP_COMMIT" | sed -n 2p)"
            git -C "$T" submodule update --init --recursive -q
        fi
        make -C "$S" build-recompiler
    fi
    # where that build leaves it: local/build/recompiler on macOS arm64, local/dist/recompiler/<system> everywhere
    [ -x "$R" ] || R=$(ls -t "$S"/local/dist/recompiler/*/N64Recomp 2>/dev/null | head -1)
fi
[ -x "$R" ] || { echo "no N64Recomp in $S/local"; exit 1; }
python3 "$HERE/tools/sc64_gen.py" "$S/recipe/ntsc-u" "$ROM" "$DIR/gen" "$(readlink -f "$R")"
echo "setup: $DIR/gen ready"

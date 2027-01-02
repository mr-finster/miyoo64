#!/bin/bash
# tools/setup.sh <dir> <your Yoshi's Story (USA) ROM, any byte order> [N64Recomp binary]
# REGION=pal selects Europe rev 0. Use a separate directory for each region.
# Makes a build tree: our analysis of the ROM (tools/ysrecomp: main and overlays) and N64Recomp's C of its code in <dir>/gen. That C is
# made from the ROM: it stays in <dir> (never in git, never in a zip). USA: tools/build_miyoo.sh <dir>. PAL: see README_PAL.md.
# N64Recomp (github.com/N64Recomp/N64Recomp, MIT): the binary given (or $N64RECOMP), else cloned at the commit in
# ../DECOMP_COMMIT into <dir>/N64Recomp and built with cmake (its N64RecompCLI target, a program named N64Recomp).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR=$(mkdir -p "${1:?dir}" && cd "$1" && pwd); ROM=$(readlink -f "${2:?rom}")
REGION=${REGION:-us}
case "$REGION" in us|pal) ;; *) echo "REGION must be us or pal" >&2; exit 1 ;; esac
python3 - "$ROM" "$DIR/rom.z64" "$REGION" <<'PY'
import sys
d = open(sys.argv[1], 'rb').read()
if d[:2] == b'\x37\x80': d = b''.join(d[i:i+2][::-1] for i in range(0, len(d), 2))
elif d[:2] == b'\x40\x12': d = b''.join(d[i:i+4][::-1] for i in range(0, len(d), 4))
import hashlib
region = sys.argv[3]
sha = {'us': 'b13072fef6c6df48c07d8822c01e5bc59036f6da',
       'pal': '5b56ec1da78456f968129baddc1f233e1fb4f4f3'}[region]
if hashlib.sha1(d).hexdigest() != sha:
    sys.exit(f"Wrong Yoshi's Story ROM for {region} (expected SHA-1 {sha})")
from pathlib import Path
dest = Path(sys.argv[2])
for existing in (dest, dest.parent / "gen/rom.z64"):
    if existing.exists() and existing.read_bytes() != d:
        sys.exit("Different ROM already in build tree. Use a separate directory.")
if not dest.exists():
    with dest.open("xb") as f:
        f.write(d)
PY
if [ "$REGION" = pal ]; then
    LZ="$DIR/lz4"
    if [ ! -e "$LZ" ]; then
        git clone -q --depth=1 --branch v1.10.0 https://github.com/lz4/lz4.git "$LZ"
    fi
    [ "$(git -C "$LZ" rev-parse HEAD)" = ebb370ca83af193212df4dcbadcc5d87bc0de2f0 ] || { echo "Expected LZ4 v1.10.0 in $LZ" >&2; exit 1; }
fi
PIN=$(grep -o -E '[0-9a-f]{40}' "$HERE/DECOMP_COMMIT" | head -1)
R=${3:-${N64RECOMP:-}}
if [ -z "$R" ]; then
    S="$DIR/N64Recomp"; R="$S/build/N64Recomp"
    if [ ! -x "$R" ] || [ "$(git -C "$S" rev-parse HEAD 2>/dev/null)" != "$PIN" ]; then
        [ ! -e "$S" ] || { echo "Use a fresh build tree or supply N64Recomp" >&2; exit 1; }
        git clone -q https://github.com/N64Recomp/N64Recomp.git "$S"
        git -C "$S" checkout -q "$PIN"
        git -C "$S" submodule update --init --recursive -q
        cmake -S "$S" -B "$S/build" -DCMAKE_BUILD_TYPE=Release > "$S/cmake.log"
        cmake --build "$S/build" --target N64RecompCLI -j"${JOBS:-$(nproc)}" > "$S/build.log"
    fi
fi
[ -x "$R" ] || { echo "no N64Recomp at $R"; exit 1; }
"$HERE/tools/ysrecomp/run_recomp.sh" "$DIR/rom.z64" "$DIR/gen" "$HERE/tools/ysrecomp/ys_${REGION}_hle.txt" "$R"
echo "setup: $DIR/gen ready"

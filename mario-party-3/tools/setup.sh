#!/bin/bash
# tools/setup.sh <dir> <your Mario Party 3 (USA) ROM, any byte order> [N64Recomp binary]
# Makes a build tree: our analysis of the ROM (tools/mp3recomp: the reset code unscrambled, main and its 130 code
# overlays) and N64Recomp's C of its code in <dir>/gen. That C is
# made from the ROM: it stays in <dir> (never in git, never in a zip). Then: tools/build_miyoo.sh <dir>.
# N64Recomp (github.com/N64Recomp/N64Recomp, MIT): the binary given (or $N64RECOMP), else cloned at the commit in
# ../DECOMP_COMMIT into <dir>/N64Recomp and built with cmake (its N64RecompCLI target, a program named N64Recomp).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR=$(mkdir -p "${1:?dir}" && cd "$1" && pwd); ROM=$(readlink -f "${2:?rom}")
PIN=$(grep -o -E '[0-9a-f]{40}' "$HERE/DECOMP_COMMIT" | head -1)
R=${3:-${N64RECOMP:-}}
if [ -z "$R" ]; then
    S="$DIR/N64Recomp"; R="$S/build/N64Recomp"
    if [ ! -x "$R" ] || [ "$(git -C "$S" rev-parse HEAD 2>/dev/null)" != "$PIN" ]; then
        rm -rf "$S"
        git clone -q https://github.com/N64Recomp/N64Recomp.git "$S"
        git -C "$S" checkout -q "$PIN"
        git -C "$S" submodule update --init --recursive -q
        cmake -S "$S" -B "$S/build" -DCMAKE_BUILD_TYPE=Release > "$S/cmake.log"
        cmake --build "$S/build" --target N64RecompCLI -j"${JOBS:-$(nproc)}" > "$S/build.log"
    fi
fi
[ -x "$R" ] || { echo "no N64Recomp at $R"; exit 1; }
python3 - "$ROM" "$DIR/rom.z64" <<'PY'
import sys
d = open(sys.argv[1], 'rb').read()
if d[:2] == b'\x37\x80': d = b''.join(d[i:i+2][::-1] for i in range(0, len(d), 2))
elif d[:2] == b'\x40\x12': d = b''.join(d[i:i+4][::-1] for i in range(0, len(d), 4))
import hashlib
assert hashlib.sha1(d).hexdigest() == '6beb80ff822b96bcf85dcdb512e8b2b7969d8259', 'not Mario Party 3 (USA)'
open(sys.argv[2], 'wb').write(d)
PY
"$HERE/tools/mp3recomp/run_recomp.sh" "$DIR/rom.z64" "$DIR/gen" "$HERE/tools/mp3recomp/mp3_us_hle.txt" "$R"
echo "setup: $DIR/gen ready"

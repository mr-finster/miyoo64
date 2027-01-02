#!/bin/bash
# tools/setup.sh <dir> <your Mario Party 3 (USA or Europe) ROM, any byte order> [N64Recomp binary]
# Makes a build tree: our analysis of the ROM (tools/mp3recomp: the reset code unscrambled, main and its code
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
from pathlib import Path
out = Path(sys.argv[2])
region = {
    '6beb80ff822b96bcf85dcdb512e8b2b7969d8259': 'us',
    '9e1ddfe872c6d43ae51010a9e8a6fe2d2e634b50': 'eu',
}.get(hashlib.sha1(d).hexdigest())
if not region:
    sys.exit('Expected Mario Party 3 (USA or Europe), revision 0')
if (out.exists() and out.read_bytes() != d) or (
        (out.parent / 'gen/mp3_layout.h').exists() and
        (out.parent / 'gen/mp3_eu.flag').exists() != (region == 'eu')):
    sys.exit('Use a separate build directory for each region')
if not out.exists():
    out.write_bytes(d)
(out.parent / 'region').write_text(region + '\n')
PY
REGION=$(cat "$DIR/region")
"$HERE/tools/mp3recomp/run_recomp.sh" "$DIR/rom.z64" "$DIR/gen" "$HERE/tools/mp3recomp/mp3_${REGION}_hle.txt" "$R"
if [ "$REGION" = eu ]; then touch "$DIR/gen/mp3_eu.flag"; fi
echo "setup: $DIR/gen ready"

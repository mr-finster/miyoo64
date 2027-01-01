#!/bin/bash
# tools/setup.sh <dir> <your San Francisco Rush: Extreme Racing (USA) ROM, any byte order> [N64Recomp binary]
# Makes a build tree: our analysis of the ROM (tools/sfrushrecomp) and N64Recomp's C of its code in <dir>/gen. That C is
# made from the ROM: it stays in <dir> (never in git, never in a zip). Then: tools/build_miyoo.sh <dir>.
# N64Recomp (github.com/N64Recomp/N64Recomp, MIT): the binary given (or $N64RECOMP), else cloned at the commit in
# ../DECOMP_COMMIT into <dir> and built with cmake.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR=$(mkdir -p "${1:?dir}" && cd "$1" && pwd); ROM=$(readlink -f "${2:?rom}")
PINS=($(grep -o -E '\b[0-9a-f]{40}\b' "$HERE/DECOMP_COMMIT"))
R=${3:-${N64RECOMP:-}};
fetch() { # <url> <dir> <commit>
    [ "$(git -C "$2" rev-parse HEAD 2>/dev/null)" = "$3" ] && return
    rm -rf "$2"; git clone -q "$1" "$2"; git -C "$2" checkout -q "$3"
}
if [ -z "$R" ]; then
    S="$DIR/N64Recomp"; R="$S/build/N64Recomp"
    fetch https://github.com/N64Recomp/N64Recomp.git "$S" "${PINS[0]}"
    if [ ! -x "$R" ]; then
        git -C "$S" submodule update --init --recursive -q
        cmake -S "$S" -B "$S/build" -DCMAKE_BUILD_TYPE=Release > "$S/cmake.log"
        cmake --build "$S/build" --target N64RecompCLI -j"${JOBS:-$(nproc)}" > "$S/build.log"
    fi
fi
R=$(readlink -f "$R")
[ -x "$R" ] || { echo "no N64Recomp at $R"; exit 1; }
python3 - "$ROM" "$DIR/rom.z64" <<'PY'
import hashlib, sys
d = open(sys.argv[1], 'rb').read()
if d[:2] == b'\x37\x80': d = b''.join(d[i:i+2][::-1] for i in range(0, len(d), 2))
elif d[:2] == b'\x40\x12': d = b''.join(d[i:i+4][::-1] for i in range(0, len(d), 4))
if hashlib.sha1(d).hexdigest() != 'cc62539cb30b180c3c7e0aa927786ed061d8d9ab': sys.exit("not San Francisco Rush: Extreme Racing (USA)")
open(sys.argv[2], 'wb').write(d)
PY
rm -rf "$DIR/gen/funcs"; mkdir -p "$DIR/gen/funcs"
python3 "$HERE/tools/sfrushrecomp/gen_syms.py" "$DIR/rom.z64" "$HERE/tools/sfrushrecomp/sfrush_us_hle.txt" "$DIR/gen"
cd "$DIR/gen" && "$R" sfrush.recomp.toml > recomp.log
echo "setup: $DIR/gen ready, $(ls funcs/*.c | wc -l) C files"

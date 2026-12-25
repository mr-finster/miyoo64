#!/bin/bash
# tools/setup.sh <dir> <your Kirby 64 (USA) ROM, any byte order> [N64Recomp binary] [HALBERD checkout]
# Makes a build tree: N64Recomp's C of the ROM's code in <dir>/gen. That C is made from the ROM: it stays in <dir> (never
# in git, never in a zip). Then: tools/build_miyoo.sh <dir>.
# N64Recomp (MIT) and HALBERD (GPL-3.0-or-later, only its symbol file is read): the ones given (or $N64RECOMP, $HALBERD),
# else cloned at the commits in ../DECOMP_COMMIT into <dir>; N64Recomp is built with cmake.
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR=$(mkdir -p "${1:?dir}" && cd "$1" && pwd); ROM=$(readlink -f "${2:?rom}")
PINS=($(grep -o -E '\b[0-9a-f]{40}\b' "$HERE/DECOMP_COMMIT"))
R=${3:-${N64RECOMP:-}}; H=${4:-${HALBERD:-}}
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
if [ -z "$H" ]; then
    H="$DIR/HALBERD"
    fetch https://github.com/JR3DFUL/HALBERD.git "$H" "${PINS[1]}"
fi
R=$(readlink -f "$R"); SYMS=$(readlink -f "$H/recomp/symbols/kirby.us.syms.toml")
[ -x "$R" ] || { echo "no N64Recomp at $R"; exit 1; }
python3 - "$ROM" "$DIR/rom.z64" <<'PY'
import hashlib, sys
d = open(sys.argv[1], 'rb').read()
if d[:2] == b'\x37\x80': d = b''.join(d[i:i+2][::-1] for i in range(0, len(d), 2))
elif d[:2] == b'\x40\x12': d = b''.join(d[i:i+4][::-1] for i in range(0, len(d), 4))
if hashlib.sha1(d).hexdigest() != '6cea2d46b929a3bb347b060a77fccc83526fb855': sys.exit('not Kirby 64 - The Crystal Shards (USA)')
open(sys.argv[2], 'wb').write(d)
PY
rm -rf "$DIR/gen/funcs"; mkdir -p "$DIR/gen/funcs"
python3 "$HERE/tools/k64recomp/gen_syms.py" "$DIR/rom.z64" "$SYMS" "$HERE/hh/hh_recomp.c" "$DIR/gen"
cd "$DIR/gen" && "$R" k64.recomp.toml > recomp.log
echo "setup: $DIR/gen ready, $(ls funcs/*.c | wc -l) C files"

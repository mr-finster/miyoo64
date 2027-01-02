#!/usr/bin/env bash
# tools/build_miyoo.sh <build tree> [zip]: the Miyoo zip from the tree tools/setup.sh made.
#   ZIP default: MarioParty3-miyoo.zip here. HH_RELEASE=<name> (default the Makefile's), JOBS=<n>.
# Gates (all fatal) on the files that ship:
#   V. the executable carries this commit and the release name;
#   2. leak scan (tools/leak_scan.py): every 32-byte block of the ROM and of every raw-deflate stream in it inflated, in
#      N64 order and with 16/32-bit units swapped, against every byte offset of every shipped file: none at all;
#   M. no authoring metadata or host paths;
#   5. no co-author or generated-with lines in any commit message of the repository this is built from;
#   3. exactly the files miyoo/game.json lists, and the zip's listing (the app folder's own files, no ROM, no data,
#      no text).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TREE=$(cd "${1:?build tree}" && pwd)
OUT=$(readlink -f "${2:-$HERE/MarioParty3-miyoo.zip}")
TC="${MIYOO_TOOLCHAIN:-/opt/miyoomini-toolchain}/usr/bin/arm-linux-gnueabihf-"
GAME="$HERE/miyoo/game.json"
LAYOUTS=()
if [ -f "$TREE/gen/mp3_eu.flag" ]; then
    GAME="$HERE/miyoo/game_eu.json"
    LAYOUTS=(--layouts app)
    HH_RELEASE=${HH_RELEASE:-PAL}
    OUT=$(readlink -f "${2:-$HERE/MarioParty3PAL-miyoo.zip}")
fi
VER=$(git -C "$HERE" rev-parse --short HEAD)
REL=${HH_RELEASE:-$(sed -n 's/^HH_RELEASE ?= *//p' "$HERE/hh/Makefile.handheld")}
echo "build $REL ($VER)"
make -C "$TREE" -f "$HERE/hh/Makefile.handheld" GEN=gen PLAT=miyoo BUILD_DIR=build/miyoo HH_VERSION="$VER" HH_RELEASE="$REL" \
  -j"${JOBS:-$(nproc)}" | tail -1
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
mkdir "$STAGE/build"
"${TC}strip" -o "$STAGE/build/marioparty3" "$TREE/build/miyoo/marioparty3"
EXE="$STAGE/build/marioparty3"
echo "gate V: the version line"
grep -a -q "Mario Party 3 $REL" "$EXE" && grep -a -q -x -F "$VER" <(strings -n 7 "$EXE") ||
    { echo "FAIL: the executable does not carry Mario Party 3 $REL / $VER"; exit 1; }
echo "  Mario Party 3 $REL, version $VER"
ICON="$HERE/miyoo/icon.png"
SHIPPED=("$EXE" "$ICON" "$HERE"/miyoo/templates/* "$GAME")
echo "gate 2: leak scan against the ROM and its inflated streams"
python3 "$HERE/tools/leak_scan.py" "$TREE/rom.z64" 0 "${SHIPPED[@]}"
echo "gate M: no authoring metadata or host paths"
# (the device's own /tmp paths, e.g. /tmp/deviceModel and launch.sh's /tmp/new_res_available, are not host paths; the
# build tree's path is)
if grep -l -a -E 'xmpmeta|Photoshop|/Users/|/home/|/root/|/dev/shm/' "${SHIPPED[@]}" || grep -l -a -F "$TREE" "${SHIPPED[@]}" ||
    grep -l -a -i -E 'claude|scratchpad' "${SHIPPED[@]}"; then
    echo "FAIL: identifying metadata in the files above"; exit 1
fi
echo "  clean"
echo "gate 5: no co-author or generated-with lines in any commit message"
# miyoo64: contributors' pull requests merged as sent (as star-fox-64's gate 5 lists them)
MERGED_AS_SENT='e44336a05b776693f9552f6fd0ad1c0d7669e576
8f203dbc2ea2c0ced311169e5ee5feb177e6954e
f8ba3af8a467cb2ce64524c01fb5361f9e1f4bdd
6cd169f0783403533e751ec7df2396ee997fd4ff
f760241c258edfcbce182a375e67dafefa385d31
115a7a49a21a4371ab5f03a2cedcfacbf7737c3c
8972942dbc69a10ae2ae44f306a00ad7e359741b'
if git -C "$HERE" rev-list HEAD | grep -vxF "$MERGED_AS_SENT" | git -C "$HERE" log --stdin --no-walk --format=%B |
    grep -i -E 'co-authored-by|generated with'; then
    echo "FAIL: attribution in the commit history (lines above)"; exit 1
fi
echo "  clean ($(git -C "$HERE" rev-list --count HEAD) commits)"
echo "gate 3: only the game's files"
WANT=$(python3 -c 'import json,sys; print(" ".join(sorted(json.load(open(sys.argv[1]))["files"])))' "$GAME")
HAVE=$(cd "$STAGE/build" && ls -A | sort | tr '\n' ' ' | sed 's/ $//')
[ "$HAVE" = "$WANT" ] || { echo "FAIL: staged files '$HAVE' are not exactly '$WANT'"; exit 1; }
echo "  $HAVE"
echo "pack"
python3 "$HERE/miyoo/tools/miyoo_pack.py" "$GAME" --build "$STAGE/build" "${LAYOUTS[@]}" -o "$OUT" | sed 's/^/  /'
python3 - "$OUT" "$GAME" <<'PY'
import sys, zipfile
names = zipfile.ZipFile(sys.argv[1]).namelist()
import json
app = 'App/' + json.load(open(sys.argv[2]))['folder'] + '/'
want = set(app + f for f in ['marioparty3', 'launch.sh', 'config.json', 'icon.png', 'full_resolution'])
have = set(n for n in names if n.startswith(app))
bad = sorted(have ^ want)
if sys.argv[2].endswith("/game_eu.json") and (app != "App/MarioParty3PAL/" or set(names) != want):
    sys.exit("Expected only the MarioParty3PAL app")
bad += [n for n in names if n.lower().endswith(('.md', '.txt', '.z64', '.v64', '.n64', '.bin', '.rom', '.u64'))]
if bad: sys.exit('FAIL: the zip: ' + ', '.join(bad))
print('  %s: %d files, no ROM, no data' % (sys.argv[1].rsplit('/', 1)[-1], len(names)))
PY
ls -l "$OUT"
sha256sum "$OUT"

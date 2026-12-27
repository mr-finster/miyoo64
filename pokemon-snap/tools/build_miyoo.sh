#!/usr/bin/env bash
# The zip, PokemonSnap-miyoo.zip (OUT_NAME=<name.zip> for a test build, e.g. PokemonSnap-miyoo-TEST1.zip): ONE zip that
# unzips onto the SD card's root and works on every Miyoo OS (miyoo/tools/miyoo_pack.py; miyoo/game.json). No ROM and
# nothing made from one: the game reads the player's own ROM, found on the card at the first start (hh/hh_card.c,
# miyoo_romfind.h), and puts its data back from it before it starts (hh/hh_recipes.c, snap.rcp: numbers only).
#   tools/build_miyoo.sh <build tree>          (the tree tools/setup.sh made, with the ROM in it as pokemonsnap.z64)
# OUT_DIR=<dir> puts the zip there (default: this folder, where git ignores it). HH_RELEASE=<x.y.z> overrides the
# release number in the version line (hh/Makefile.handheld's default otherwise). JOBS=<n>: make's jobs (default 2).
#
# The build: make with this repository's commit as the version, so console.log's first line names the build
# ("SESSION snap Pokemon Snap <release> version <commit> build <stamp>", rewritten by every make), from scratch
# (build/hh-miyoo removed first).
# The release gates, all fatal, on the files that ship:
#   P. provenance: the tree is the decompilation at the pinned commit plus exactly decomp.patch, and hh/ is this
#      repository's;
#   V. the executable carries this commit and the release number; snap.rcp belongs to that executable (its stamp);
#   2. leak scan (tools/leak_scan.py): every 32-byte block of the ROM and of every VPK0 stream in it, in N64 order, with
#      16- and 32-bit units swapped and in the recipes' two mixed word shapes, against every byte offset of every
#      shipped file. The launchers, icon, config and snap.rcp: none at all. The executable: at most 2048 windows at
#      8-byte steps (tables the decompilation's own C sources compile to; the game's data comes from the ROM);
#   M. no authoring metadata or host paths in anything that ships, and nothing naming the build machine's session;
#   3. exactly the files miyoo/game.json lists; then the zip's own listing (no ROM, no data, no text).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TREE=$(cd "${1:?build tree}" && pwd)
OUT_DIR="${OUT_DIR:-$HERE}"
OUT="$OUT_DIR/${OUT_NAME:-PokemonSnap-miyoo.zip}"
rm -f "$OUT" # first: a failed gate must not leave an older zip under this build's name
TC="${MIYOO_TOOLCHAIN:-/opt/miyoomini-toolchain}/usr/bin/arm-linux-gnueabihf-"
GAME="$HERE/miyoo/game.json"
ROM="$TREE/pokemonsnap.z64"
SNAP_COMMIT=49e0b808541b180c659584f459e57dbd3d4cb647
PY=$(cat "$TREE/.snap-python" 2>/dev/null || echo python3)
test -f "$ROM" && test -f "$TREE/build/pokemonsnap.elf" || { echo "ERROR: run tools/setup.sh first"; exit 1; }
VER=$(git -C "$HERE" rev-parse --short HEAD)
REL=${HH_RELEASE:-$(sed -n 's/^HH_RELEASE ?= *//p' "$HERE/hh/Makefile.handheld")}

echo "gate P: provenance"
[ "$(git -C "$TREE" rev-parse HEAD)" = "$SNAP_COMMIT" ] || { echo "FAIL: the tree is not at $SNAP_COMMIT"; exit 1; }
if ! cmp -s <(git -C "$TREE" diff "$SNAP_COMMIT") "$HERE/decomp.patch"; then
    echo "FAIL: the tree's changes are not exactly decomp.patch"; exit 1
fi
echo "  ethteck/pokemonsnap $SNAP_COMMIT + decomp.patch"

echo "build $REL ($VER)"
rm -rf "$TREE/hh" "$TREE/build/hh-miyoo" && cp -r "$HERE/hh" "$TREE/hh"
make -C "$TREE" -f hh/Makefile.handheld PLAT=miyoo PYTHON="$PY" HH_VERSION="$VER" HH_RELEASE="$REL" \
    -j"${JOBS:-2}" | tail -3

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
mkdir "$STAGE/build"
"${TC}strip" -o "$STAGE/build/snap" "$TREE/build/hh-miyoo/snap"
cp "$TREE/build/hh-miyoo/snap.rcp" "$STAGE/build/snap.rcp"
EXE="$STAGE/build/snap"

echo "gate V: the version line and the recipe's pairing"
grep -a -q "Pokemon Snap $REL" "$EXE" && grep -a -q -x -F "$VER" <(strings -n 7 "$EXE") ||
    { echo "FAIL: the executable does not carry Pokemon Snap $REL / $VER"; exit 1; }
"$PY" - "$TREE/build/hh-miyoo/snap" "$STAGE/build/snap.rcp" <<'PYEOF'
import struct, sys
from elftools.elf.elffile import ELFFile
with open(sys.argv[1], 'rb') as f:
    e = ELFFile(f)
    s = next(s for s in e.get_section_by_name('.symtab').iter_symbols() if s.name == 'port_build_stamp')
    sec = e.get_section(s['st_shndx'])
    stamp = struct.unpack_from('<I', sec.data(), s['st_value'] - sec['sh_addr'])[0]
hdr = struct.unpack_from('<4sIIIII', open(sys.argv[2], 'rb').read())
if hdr[0] != b'SRCP' or hdr[2] != stamp:
    sys.exit('FAIL: snap.rcp (stamp %08x) is not the executable\'s (%08x)' % (hdr[2], stamp))
print('  stamp %08x: %d spans, %d words from the ROM' % (stamp, hdr[3], hdr[4]))
PYEOF
echo "  Pokemon Snap $REL, version $VER"

ICON="$(dirname "$GAME")/$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["icon"])' "$GAME")"
SHIPPED=("$EXE" "$STAGE/build/snap.rcp" "$ICON" "$HERE"/miyoo/templates/* "$GAME")

echo "gate 2: leak scan against the ROM and its VPK0 streams"
SNAP_TREE="$TREE" "$PY" "$HERE/tools/leak_scan.py" "$ROM" 2048 "${SHIPPED[@]}"

echo "gate M: no authoring metadata or host paths"
if grep -l -a -i -E 'xmpmeta|Photoshop|/Users/|/home/|/root/|/dev/shm/|claude|scratchpad' "${SHIPPED[@]}"; then
    echo "FAIL: identifying metadata in the files above"; exit 1
fi
echo "  clean"

echo "gate 3: only the game's files"
WANT=$(python3 -c 'import json,sys; print(" ".join(sorted(json.load(open(sys.argv[1]))["files"])))' "$GAME")
HAVE=$(cd "$STAGE/build" && ls -A | sort | tr '\n' ' ' | sed 's/ $//')
[ "$HAVE" = "$WANT" ] || { echo "FAIL: staged files '$HAVE' are not exactly '$WANT'"; exit 1; }
echo "  $HAVE"

echo "pack"
mkdir -p "$OUT_DIR"
python3 "$HERE/miyoo/tools/miyoo_pack.py" "$GAME" --build "$STAGE/build" -o "$OUT" | sed 's/^/  /'
python3 - "$OUT" <<'PY'
import re, sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
names = z.namelist()
app = 'App/PokemonSnap/'
want = set(app + f for f in ['snap', 'snap.rcp', 'launch.sh', 'config.json', 'icon.png', 'full_resolution'])
have = set(n for n in names if n.startswith(app))
bad = sorted(have ^ want)
bad += [n for n in names if n.lower().endswith(('.md', '.txt', '.z64', '.v64', '.n64', '.bin', '.rom', '.u64'))]
bad += [n for n in names if re.search(rb'claude|scratchpad', z.read(n), re.I)]
if bad:
    sys.exit('FAIL: the zip: ' + ', '.join(bad))
print('  %s: %d files, no ROM, no data, no session names' % (sys.argv[1].rsplit('/', 1)[-1], len(names)))
PY
ls -l "$OUT"
sha256sum "$OUT"

#!/bin/bash
# setup.sh <dir> <your Pokemon Snap (USA) ROM>: a build tree: the Pokemon Snap decompilation (ethteck/pokemonsnap) at
# the commit this port is based on, with the port's changes (decomp.patch, every change behind SNAP_PORT, the N64 build
# unchanged) and its hh/ layer, extracted from your ROM and built once for the N64 (it must match your ROM: the port's
# relinker reads that build's map and ELF). Everything made from the ROM stays in <dir>; nothing of it ships.
#   then: tools/build_miyoo.sh <dir>  ->  PokemonSnap-miyoo.zip
#
# Needs: git, python3 (3.11+) with uv or venv/pip, ninja, mips-linux-gnu binutils (as, ld, objcopy), pigment64
# (cargo install pigment64), the Miyoo Mini toolchain at /opt/miyoomini-toolchain.
# SNAP_PYTHON=<python>: a Python that already has the decompilation's packages (splat64, spimdisasm, n64img,
# pypng, ninja-syntax, mapfile-parser, gitpython, requests) and pyelftools and numpy; otherwise <dir>/.venv is made.
# The tree's path reaches the executable (source file names): use a short neutral one (/tmp/snapt).
set -euo pipefail
HERE="$(cd "$(dirname "$0")/.." && pwd)"
DIR=${1:?dir}; ROM=$(readlink -f "${2:?rom}")
SNAP_COMMIT=49e0b808541b180c659584f459e57dbd3d4cb647
SHA1=edc7c49cc568c045fe48be0d18011c30f393cbaf
git clone -q https://github.com/ethteck/pokemonsnap "$DIR"
git -C "$DIR" checkout -q "$SNAP_COMMIT"
git -C "$DIR" apply "$HERE/decomp.patch"
cp -r "$HERE/hh" "$DIR/hh"
printf 'hh/\nbuild/\n.venv/\n' >> "$DIR/.git/info/exclude"

# the ROM in z64 order (a .v64 or .n64 dump is reordered), checked against the decomp's checksum
python3 - "$ROM" "$DIR/pokemonsnap.z64" "$SHA1" <<'PY'
import hashlib, sys
d = bytearray(open(sys.argv[1], 'rb').read())
if d[:4] == b'\x37\x80\x40\x12':
    d[0::2], d[1::2] = d[1::2], d[0::2]
elif d[:4] == b'\x40\x12\x37\x80':
    for i in range(0, len(d) - 3, 4):
        d[i:i + 4] = d[i:i + 4][::-1]
h = hashlib.sha1(d).hexdigest()
if h != sys.argv[3]:
    sys.exit('ROM: SHA-1 %s, not Pokemon Snap (USA) %s' % (h, sys.argv[3]))
open(sys.argv[2], 'wb').write(d)
print('ROM: Pokemon Snap (USA), SHA-1 %s' % h)
PY

cd "$DIR"
if [ -n "${SNAP_PYTHON:-}" ]; then
    PY="$SNAP_PYTHON"
else
    if command -v uv > /dev/null; then
        UV_PROJECT_ENVIRONMENT="$DIR/.venv" uv sync -q --frozen
        VIRTUAL_ENV="$DIR/.venv" uv pip install -q pyelftools numpy
    else
        python3 -m venv .venv
        .venv/bin/pip install -q "gitpython>=3.1.59" "mapfile-parser>=2.13.0,<3.0" "n64img==0.3.3" "ninja-syntax>=1.7.2" \
            pypng requests "spimdisasm==1.42.4" "splat64[mips]==0.50.0" pyelftools numpy
    fi
    PY="$DIR/.venv/bin/python"
fi
echo "$PY" > .snap-python
"$PY" configure.py --setup        # IDO 5.3 / 7.1 (static recomp) and asm-processor
"$PY" configure.py                # splat: the extraction from the ROM
ninja -j"${JOBS:-2}"              # the N64 build: build/pokemonsnap.z64, .elf, .map
sha1sum -c checksum.sha1          # the decomp matches the cartridge
echo "tree ready: $DIR"

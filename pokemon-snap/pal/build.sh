#!/usr/bin/env bash
# Run in a new private build directory. Never stage generated C, ROMs or test evidence.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${N64RECOMP:?path to N64Recomp checkout}" "${ROM_DIR:?folder with D/image.z64, F/image.z64, I/image.z64, S/image.z64}"
recomp=$(realpath "$N64RECOMP")
pin=ffb39cdad1da5de07eaaa48bd1db4a89a7986771
test "$(git -C "$recomp" rev-parse HEAD)" = "$pin"
git -C "$recomp" diff --quiet "$pin" --
test -x "$recomp/build/N64Recomp"
version=$(git rev-parse --short HEAD)
tree=$(realpath -m "${1:?new working directory}")
mkdir "$tree"
cp -r ../mario-party-3/hh "$tree/runtime"
cp -r hh/gfx/. "$tree/runtime/gfx/"
cp hh/hh_input.c hh/hh_gfx.c "$tree/runtime/"
patch --batch --fuzz=0 -p1 -d "$tree/runtime" <pal/runtime.patch
mkdir "$tree/stage"
cp pal/app/{launch.sh,config.json} miyoo/icon.png "$tree/stage/"
printf '%s\n' "$version" >"$tree/version"
for d in D F I S; do
    mkdir -p "$tree/$d/funcs"
    ln -s "$(realpath "$ROM_DIR/$d/image.z64")" "$tree/$d/image.z64"
    python3 -B pal/gen.py "$tree/$d/image.z64" "$tree/$d"
    (cd "$tree/$d"; "$recomp/build/N64Recomp" snap.recomp.toml >recomp.log 2>&1)
    python3 -B pal/hooks.py "$tree/$d"
done
docker run --network none --rm -u "$(id -u):$(id -g)" -v "$PWD/..:/src:ro" -v "$tree:/tree" -w /tree \
    -e JOBS="${JOBS:-3}" "${IMAGE:-conker-m53-arm}" bash -euc '
    export LC_ALL=C SOURCE_DATE_EPOCH=946684800
    tc=/opt/miyoomini-toolchain/usr/bin/arm-linux-gnueabihf-
    for d in D F I S; do
        # The rasterizer sees no game ID or localized strings. Build it once per clean tree.
        if [ "$d" != D ]; then
            mkdir -p "build/$d/hh"
            cp build/D/hh/gfx_gfx_soft.o "build/$d/hh/"
        fi
        make -f /src/pokemon-snap/pal/Makefile RUNTIME=/tree/runtime PLAT=miyoo GEN="$d" \
            BUILD_DIR="build/$d" HH_VERSION="$(cat version)" REGION="$(echo -n "$d" | od -An -tu1 | tr -d " ")" -j"$JOBS" all selector
        "${tc}strip" -o "stage/NPF$d" "build/$d/snap"
    done
    "${tc}strip" -o stage/selector selector
'

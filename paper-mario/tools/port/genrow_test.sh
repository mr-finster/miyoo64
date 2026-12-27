#!/bin/bash
# genrow_test.sh [triangles]: PM64_GENROW, PM64_TEXROW and PM64_OWNROWS must draw what the loops before them draw (=0).
# QEMU: the qemu-arm to run it with; TC: the cross compiler's prefix.
cd "$(dirname "$0")/../.." || exit 1
N=${1:-20000}; QEMU=${QEMU:-qemu-arm}; TC=${TC:-/opt/miyoomini-toolchain/usr/bin/arm-linux-gnueabihf-}
O=$(mktemp -d) || exit 1; fail=0
${TC}gcc -march=armv7ve+neon-vfpv4 -mtune=cortex-a7 -mfloat-abi=hard -Ibench/kit -Ikit/platform -Irefs/papermario/include -Igame/port \
    -DTARGET_HANDHELD=1 -DPM64=1 -DF3DEX_GBI_2=1 -D_LANGUAGE_C=1 -DPORT_NO_FPS=1 -DNON_MATCHING=1 -DAVOID_UB=1 -DHANDHELD=1 -DMIYOO=1 \
    -DTARGET_MIYOO=1 -D_GNU_SOURCE=1 -std=gnu11 -O3 -mfpu=neon-vfpv4 -fsigned-char -fno-strict-aliasing -fwrapv -fno-math-errno \
    -ffp-contract=off -fsingle-precision-constant -w -static tools/port/genrow_test.c kit/platform/miyoo_worker.c -o "$O/gt" -lm -lpthread -Wl,--unresolved-symbols=ignore-all || exit 1
for seed in 1 2 3; do
    PM64_GENROW=0 PM64_TEXROW=0 PM64_OWNROWS=0 $QEMU "$O/gt" $seed "$N" > "$O/a"; $QEMU "$O/gt" $seed "$N" > "$O/b"
    tail -1 "$O/b"
    [ -s "$O/a" ] && cmp "$O/a" "$O/b" || { echo "seed $seed: the rows differ"; fail=1; }
done
rm -f "$O/gt" "$O/a" "$O/b"; rmdir "$O"
[ $fail = 0 ] && echo "genrow_test: PASS" || { echo "genrow_test: FAIL"; exit 1; }

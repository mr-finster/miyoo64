#!/bin/sh
# SSB64_MAGNEON (tools/magneon_test.c): the harness built with the Miyoo toolchain's gcc and run under qemu-arm; then with
# one constant of the new loops broken, which must fail.
#   sh tools/magneon_test.sh [frames]    MIYOO_TOOLCHAIN=<dir> (default /opt/miyoomini-toolchain), MAG_OUT=<dir> (default /tmp/magneon_test)
set -e
R=$(cd "$(dirname "$0")/.." && pwd); P=$R/port; N=${1:-2000}; O=${MAG_OUT:-/tmp/magneon_test}; mkdir -p "$O"
SDK=${MIYOO_TOOLCHAIN:-/opt/miyoomini-toolchain}/usr; SR=$SDK/arm-linux-gnueabihf/sysroot
F="-O2 -march=armv7ve+neon-vfpv4 -mtune=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -marm -fno-PIC -DHANDHELD=1 \
 -std=gnu11 -fsigned-char -fno-strict-aliasing -fwrapv -fno-common -fno-math-errno -ffp-contract=off -w \
 -DPORT=1 -DNON_MATCHING=1 -DNON_EQUIVALENT=1 -DAVOID_UB=1 -DREGION_US=1 -DVERSION_US=1 -DF3DEX_GBI_2=1 -D_LANGUAGE_C \
 -DN_MICRO=1 -DHANDHELD_PORT=1 -DTARGET_HANDHELD=1 -I$P/hh -I$P/kit/platform -I$P/hh/include -idirafter $P/decomp/include -idirafter $P/decomp/src"
"$SDK/bin/arm-linux-gnueabihf-gcc" $F -I"$P/hh/gfx" -o "$O/mag" "$R/tools/magneon_test.c" -lm
qemu-arm -L "$SR" "$O/mag" "$N"
mkdir -p "$O/mut"; i=0
for m in 's/vsubq_u16(vdupq_n_u16(256), f)/vsubq_u16(vdupq_n_u16(255), f)/' 's/vsriq_n_u16(o, e, 8)/vsriq_n_u16(o, e, 7)/' \
         's/k &= sMagU1\[i\] == sMagU0\[i\] + 1/k \&= 1/'; do
    i=$((i + 1)); sed "$m" "$P/hh/gfx/gfx_soft.c" > "$O/mut/gfx_soft.c"
    cmp -s "$O/mut/gfx_soft.c" "$P/hh/gfx/gfx_soft.c" && { echo "mutation $i: not applied"; exit 1; }
    "$SDK/bin/arm-linux-gnueabihf-gcc" $F -I"$O/mut" -I"$P/hh/gfx" -o "$O/mut/mag" "$R/tools/magneon_test.c" -lm
    if qemu-arm -L "$SR" "$O/mut/mag" 100 > /dev/null; then echo "mutation $i: NOT caught"; exit 1; else echo "mutation $i: caught"; fi
done

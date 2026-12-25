#!/bin/sh
# FZX_SOA (tools/soa_test.c): the harness built with the Miyoo toolchain's gcc and run under qemu-arm; then with one piece of
# the new loops broken, which must fail. Needs the generated headers of a build (game/build/miyoo/gen).
#   sh tools/soa_test.sh [spans]    MIYOO_TOOLCHAIN=<dir> (default /opt/miyoomini-toolchain), SOA_OUT=<dir> (default /tmp/soa_test)
set -e
R=$(cd "$(dirname "$0")/.." && pwd); N=${1:-3000000}; O=${SOA_OUT:-/tmp/soa_test}; mkdir -p "$O/mut"
SDK=${MIYOO_TOOLCHAIN:-/opt/miyoomini-toolchain}/usr; SR=$SDK/arm-linux-gnueabihf/sysroot; G=$R/game/src/port/gfx/gfx_soft.c; cd "$R/game"
F="-O2 -fno-math-errno -ffp-contract=off -march=armv7ve+neon-vfpv4 -mtune=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -marm -std=gnu99 \
 -fsigned-char -fno-strict-aliasing -fwrapv -fno-common -w -D_LANGUAGE_C -DLANGUAGE_C -D_MIPS_SZLONG=32 -DF3DEX_GBI_2 -DNDEBUG -DVERSION_US=1 \
 -DNON_MATCHING -DAVOID_UB -DHANDHELD=1 -DTARGET_HANDHELD=1 -DPORT_REAL_PTR_MIN=0x10000000u -DHANDHELD_DEVICE=1 -DMIYOO=1 -DTARGET_MIYOO=1 \
 -DMIYOO_REMAP_LOG=port_log -D_OS_LIBC_H_ -include stdint.h -D_REENTRANT -D_FILE_OFFSET_BITS=64"
I="-Iinclude -Ibin/us/rev0 -I. -Isrc/port -Isrc/port/gfx -Isrc/port/ultra -Isrc/port/audio -Isrc/port/sdl -Ibuild/miyoo/gen -Isrc/port/miyoo -I$SR/usr/include"
cc() { "$SDK/bin/arm-linux-gnueabihf-gcc" $F "$@" -o "$O/soa" "$R/tools/soa_test.c" -lm -lpthread -Wl,--unresolved-symbols=ignore-all; }
cc $I; qemu-arm -L "$SR" "$O/soa" "$N"
i=0
for m in 's/vclt_u8(vadd_u8(fu, fv), fu)/vcle_u8(vadd_u8(fu, fv), fu)/' 's/vaddhn_u16(vsraq_n_u16(x, x, 8), vdupq_n_u16(1))/vaddhn_u16(vsraq_n_u16(x, x, 8), vdupq_n_u16(0))/' \
         's/(uint32_t)(mv \* tw4))/0xFFFFFFFFu)/' 's/vcge_u8(fa, vdup_n_u8/vcgt_u8(fa, vdup_n_u8/' 's/vcge_u8(S, k), vadd_u8/vcle_u8(S, k), vadd_u8/' \
         's/vdupq_n_s32(h->th - 1)/vdupq_n_s32(h->th)/' 's/dq4 = vshlq_n_s32(dq, 2)/dq4 = vshlq_n_s32(dq, 1)/' 's/if (needa) ta =/if (0) ta =/'; do
    i=$((i + 1)); sed "$m" "$G" > "$O/mut/gfx_soft.c"
    cmp -s "$O/mut/gfx_soft.c" "$G" && { echo "mutation $i: not applied"; exit 1; }
    cc -I"$O/mut" $I
    if qemu-arm -L "$SR" "$O/soa" 20000 > /dev/null; then echo "mutation $i: NOT caught"; exit 1; else echo "mutation $i: caught"; fi
done

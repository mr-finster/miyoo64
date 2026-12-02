/* The native port's ROM identity is fixed at compile time.  The PAL kit is
 * built with PM64_ROM_REGION_PAL by gen_build.py; the original US build keeps
 * its previous default without any additional flag.  This header is shared by
 * the streaming reader and the asset/ROM-finder path. */
#ifndef PM64_ROM_IDENTITY_H
#define PM64_ROM_IDENTITY_H
#if defined(PM64_ROM_REGION_PAL)
#define PM64_ROM_CODE "NMQP"
#define PM64_ROM_SHA1 "2111d39265a317414d359e35a7d971c4dfa5f9e1"
/* The same cart dumped at its real 48 MB: the 64 MB dump above is these 48 MB followed by a second copy of the last
 * 16 MB (0x2000000-0x3000000 read again at 0x3000000, the chip's mirror; the decomp's ver/pal/splat.yaml). Reads
 * past 48 MB are served from that mirror (PM64_ROM_MIRROR_*). */
#define PM64_ROM_SHA1_48MB "1273275142b79f7443f55bd35679a19670adfe3a"
#define PM64_ROM_MIRROR_FROM 0x3000000u
#define PM64_ROM_MIRROR_BACK 0x1000000u
#define PM64_ROM_NAME "Paper Mario (Europe, PAL)"
#define PM64_ROM_WRONG_VERSION "not the PAL (Europe) version"
#define PM64_ROM_CART_HINT "It must be the European (PAL) cart's dump."
#else
#define PM64_ROM_CODE "NMQE"
#define PM64_ROM_SHA1 "3837f44cda784b466c9a2d99df70d77c322b97a0"
#define PM64_ROM_NAME "Paper Mario (USA)"
#define PM64_ROM_WRONG_VERSION "not the US (NTSC) version"
#define PM64_ROM_CART_HINT "It must be the USA cart's dump."
#endif
#endif

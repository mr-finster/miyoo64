/* hh_doom64.c: what Doom 64's link, ROM and hardware gave the game on the N64.
 *
 * - The four raw segments (spec: doom64_wad, _wmd, _wsd, _wdd): their link symbols are the PI windows of the data
 *   files made at the first start (hh_d64_data.c), so the game's own PI reads find them.
 * - Microcode symbols: tags only (hh_plat.c tells the tasks apart by type; the F3DEX/L3DEX lists run on gfx_pc).
 * - The boot: the N64's I_Start (create the idle thread, which starts the PI manager and the main thread).
 * - WESS's interrupt masking (wessint_s.s): nothing to mask, the audio runs in the ticker thread's turn.
 * - The Controller Pak: libultra's file system (ultralib pfs*.c) on a 32 KB image, <save dir>/controller_pak.mpk, the
 *   format the emulators use. Its SI page reads and writes are the image's in memory (__osContRamRead/__osContRamWrite
 *   here); the file is written whole after each pfs call that changed it, as the other games write their own saves. */
#include <ultra64.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include "hh_os.h"
#include "hh_hw.h"
#include "hh_plat.h"
#include "PRinternal/controller.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE: the pak is the cartridge slot's, not the console's */
#include "handheld_menu.h" /* handheld_menu_notify */
#include "miyoo_sleepsave.h" /* miyoo_sleepsave_write_file: the pak file, safely */
#include <errno.h> /* last: its macro breaks libultra's OSContPad.errno, not used here */

__asm__(".globl _doom64_wadSegmentRomStart\n.set _doom64_wadSegmentRomStart, 0x10000000\n"
        ".globl _doom64_wadSegmentRomEnd\n.set _doom64_wadSegmentRomEnd, 0x1FFFFFFF\n"
        ".globl _doom64_wmdSegmentRomStart\n.set _doom64_wmdSegmentRomStart, 0x20000000\n"
        ".globl _doom64_wmdSegmentRomEnd\n.set _doom64_wmdSegmentRomEnd, 0x2FFFFFFF\n"
        ".globl _doom64_wsdSegmentRomStart\n.set _doom64_wsdSegmentRomStart, 0x30000000\n"
        ".globl _doom64_wsdSegmentRomEnd\n.set _doom64_wsdSegmentRomEnd, 0x3FFFFFFF\n"
        ".globl _doom64_wddSegmentRomStart\n.set _doom64_wddSegmentRomStart, 0x40000000\n"
        ".globl _doom64_wddSegmentRomEnd\n.set _doom64_wddSegmentRomEnd, 0x4FFFFFFF\n"
        ".globl _ftext\n.set _ftext, 0\n.globl _fbss\n.set _fbss, 0\n"
        ".globl __assets_start\n.set __assets_start, 0\n"
        ".globl __assets_end\n.set __assets_end, 0\n");

/* microcode: tags only */
long long int rspbootTextStart[1], rspbootTextEnd[1];
long long int gspF3DEX_NoN_fifoTextStart[1], gspF3DEX_NoN_fifoTextEnd[1], gspF3DEX_NoN_fifoDataStart[1],
    gspF3DEX_NoN_fifoDataEnd[1];
long long int gspL3DEX_fifoTextStart[1], gspL3DEX_fifoTextEnd[1], gspL3DEX_fifoDataStart[1], gspL3DEX_fifoDataEnd[1];
long long int aspMainTextStart[1], aspMainTextEnd[1], aspMainDataStart[1], aspMainDataEnd[1];

int32_t gFramebufferWidth = 320, gFramebufferHeight = 240;

void hh_ovl_init(void) {}
void hh_heap_check(void) {}
s32 hh_bk_map(void)
{
    extern int gamemap;
    return gamemap;
}
void hh_soak_menu_state(int *cur, int *count) { *cur = 0; *count = 0; }

static OSThread sFaulted;
OSThread *__osGetCurrFaultedThread(void) { return &sFaulted; }

/* the N64's boot code jumps to I_Start on the boot stack; here the boot thread runs it and then waits for good */
void bootproc(void *arg)
{
    extern void I_Start(void);
    (void)arg;
    I_Start();
    hh_idle_forever();
}

void hh_idle_forever(void)
{
    static OSMesgQueue q;
    static OSMesg m[1];
    OSMesg x;
    osCreateMesgQueue(&q, m, 1);
    for (;;)
        osRecvMesg(&q, &x, OS_MESG_BLOCK);
}

/* WESS's critical sections (wessint_s.s masks the CPU's interrupts): the synthesizer's voice lists are changed by the
 * game thread (S_StartSound ...) and read by the ticker thread's audio frame (wess_work, at a retrace). Held off as on
 * the N64: no retrace is taken at an OS call inside the section (hh_os.c checkpoints honour the mask). Without it, a
 * paced run (the device; never an unpaced test run) could switch to the ticker mid-change: TEST1's crash, a call
 * through a half-linked aux-bus source (alAuxBusPull) at the title. */
static int wess_mask_on(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("D64_WESSMASK"); on = !(e && e[0] == '0'); } /* 0: TEST1's no-op (tests) */
    return on;
}
unsigned long wesssys_disable_ints(void) { return wess_mask_on() ? (unsigned long)osSetIntMask(OS_IM_NONE) : 0; }
void wesssys_restore_ints(unsigned long state) { if (wess_mask_on()) osSetIntMask((OSIntMask)state); }

u32 osViGetCurrentMode(void) { return OS_VI_NTSC_LPN2; }

/* a test switch read once per name (game code's debug hooks) */
int hh_dbg_env(const char *name)
{
    static const char *names[16];
    static signed char vals[16];
    int i;
    for (i = 0; i < 16 && names[i]; i++)
        if (names[i] == name) return vals[i];
    {
        const char *e = getenv(name);
        int v = e && e[0] && e[0] != '0';
        if (i < 16) { names[i] = name; vals[i] = (signed char)v; }
        return v;
    }
}

void hh_swap16n(void *p, int n)
{
    u16 *q = p;
    while (n-- > 0) { *q = __builtin_bswap16(*q); q++; }
}
void hh_swap32n(void *p, int n)
{
    u32 *q = p;
    while (n-- > 0) { *q = __builtin_bswap32(*q); q++; }
}

/* ------------------------------------------------------------------------------------ */
/* the Controller Pak: 32 KB, 1024 pages of 32 bytes, in a file.
 * Its image lives here, outside the save states (a state load must not take the pak back to an older one; nor does an
 * N64's). The pfs calls change it 32 bytes at a time; after each call that changed it, the whole image goes to the card
 * as the other games' own saves do (miyoo_sleepsave_write_file: .tmp, fsync, rename, the file and its folder synced),
 * so a power cut keeps either the old pak or the new one, never half of a note. Until TEST3 the pages were written in
 * place, each call's last write followed by an fsync. */

#define PAK_SIZE 0x8000
u8 __osContLastCmd;
OSPifRam __osPfsPifRam;
static u8 sPak[PAK_SIZE] SAVESTATE_EXCLUDE;
static char sPakPath[600] SAVESTATE_EXCLUDE;
static int sPakKeep SAVESTATE_EXCLUDE; /* why the file could not be read at the start: nothing replaces it this session; 0: it was */
static int sPakOpen SAVESTATE_EXCLUDE, sPakFresh SAVESTATE_EXCLUDE, sPakDirty SAVESTATE_EXCLUDE;

static void pak_open(void)
{
    FILE *f;
    if (sPakOpen)
        return;
    sPakOpen = 1;
    snprintf(sPakPath, sizeof(sPakPath), "%s/controller_pak.mpk", hh_plat_save_dir());
    miyoo_sleepsave_tmp_fallback(sPakPath, PAK_SIZE); /* a rename the power-off cut in two */
    errno = 0;
    f = fopen(sPakPath, "rb");
    if (f == NULL && errno != ENOENT)
        sPakKeep = errno != 0 ? errno : EIO;
    {
        size_t n = f ? fread(sPak, 1, PAK_SIZE, f) : 0;
        if (f && ferror(f))
            sPakKeep = errno != 0 ? errno : EIO;
        if (f) fclose(f);
        if (sPakKeep != 0) { /* there, but the card would not read it: not a new pak, whose first save would replace it */
            memset(sPak, 0, PAK_SIZE);
            sPakFresh = 1;
            fprintf(stderr, "[pak] %s cannot be read (%s): kept as it is, no game save replaces it this session\n", sPakPath, strerror(sPakKeep));
        } else if (n == 0) {
            memset(sPak, 0, PAK_SIZE);
            sPakFresh = 1;
            printf("[pak] %s: a new Controller Pak (formatted at the game's first look)\n", sPakPath);
        } else {
            if (n < PAK_SIZE) { /* a short file (an emulator's, or cut): zeros after; the whole 32 KB at the next write */
                memset(sPak + n, 0, PAK_SIZE - n);
            }
            printf("[pak] %s (%d bytes)\n", sPakPath, (int)n);
        }
    }
}

s32 __osContRamRead(OSMesgQueue *mq, int channel, u16 address, u8 *buffer)
{
    (void)mq;
    if (channel != 0 || !sPakOpen)
        return PFS_ERR_NOPACK;
    if ((u32)address * 32 + 32 <= PAK_SIZE)
        memcpy(buffer, sPak + address * 32, 32);
    else
        memset(buffer, 0, 32); /* past bank 0: the bank select register and the other banks of a bigger pak */
    return 0;
}

s32 __osContRamWrite(OSMesgQueue *mq, int channel, u16 address, u8 *buffer, int force)
{
    (void)mq; (void)force;
    if (channel != 0 || !sPakOpen)
        return PFS_ERR_NOPACK;
    if ((u32)address * 32 + 32 > PAK_SIZE)
        return 0;
    if (memcmp(sPak + address * 32, buffer, 32) != 0) {
        memcpy(sPak + address * 32, buffer, 32);
        sPakDirty = 1;
    }
    return 0;
}

/* the image to the card if a call changed it; a failed write keeps the old file (and the change, for the next call) */
static void pak_flush(void)
{
    char why[96];
    if (!sPakDirty)
        return;
    if (sPakKeep != 0) {
        sPakDirty = 0;
        fprintf(stderr, "[pak] not saving %s: it could not be read at the start (%s); kept as it is\n", sPakPath, strerror(sPakKeep));
        handheld_menu_notify("GAME SAVE FAILED");
        return;
    }
    if (miyoo_sleepsave_write_file(sPakPath, sPak, PAK_SIZE, why, sizeof why))
        sPakDirty = 0;
    else {
        fprintf(stderr, "[pak] %s not written (%s); the previous pak is kept\n", sPakPath, why);
        handheld_menu_notify("GAME SAVE FAILED");
    }
}

s32 __osPfsGetStatus(OSMesgQueue *queue, int channel)
{
    (void)queue;
    return channel == 0 && sPakOpen ? 0 : PFS_ERR_NOPACK;
}

void __osSiGetAccess(void) {}
void __osSiRelAccess(void) {}
s32 __osSiRawStartDma(s32 direction, void *dramAddr) { (void)direction; (void)dramAddr; return 0; }

/* a pak in controller 1; a new image is formatted first, as a new pak out of the box is */
s32 osPfsIsPlug(OSMesgQueue *mq, u8 *pattern)
{
    if (hh_dbg_env("D64_NOPAK")) { /* tests: no pak, as the N64 reference (mupen64plus) runs */
        *pattern = 0;
        return 0;
    }
    pak_open();
    *pattern = 1;
    if (sPakFresh) {
        OSPfs pfs;
        s32 ret;
        sPakFresh = 0;
        memset(&pfs, 0, sizeof(pfs));
        ret = osPfsReFormat(&pfs, mq, 0);
        sPakDirty = 1; /* a new pak's file is made even if the format wrote nothing */
        pak_flush();
        printf("[pak] formatted (%d)\n", (int)ret);
    }
    return 0;
}

/* the game's pfs calls that can write (i_main.c; the linker's --wrap): each one's changes on the card before the next */
s32 __real_osPfsInit(OSMesgQueue *mq, OSPfs *pfs, int channel);
s32 __wrap_osPfsInit(OSMesgQueue *mq, OSPfs *pfs, int channel)
{
    s32 r = __real_osPfsInit(mq, pfs, channel);
    pak_flush();
    return r;
}
s32 __real_osPfsChecker(OSPfs *pfs);
s32 __wrap_osPfsChecker(OSPfs *pfs)
{
    s32 r = __real_osPfsChecker(pfs);
    pak_flush();
    return r;
}
s32 __real_osPfsAllocateFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name, int file_size_in_bytes, s32 *file_no);
s32 __wrap_osPfsAllocateFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name, int file_size_in_bytes, s32 *file_no)
{
    s32 r = __real_osPfsAllocateFile(pfs, company_code, game_code, game_name, ext_name, file_size_in_bytes, file_no);
    pak_flush();
    return r;
}
s32 __real_osPfsDeleteFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name);
s32 __wrap_osPfsDeleteFile(OSPfs *pfs, u16 company_code, u32 game_code, u8 *game_name, u8 *ext_name)
{
    s32 r = __real_osPfsDeleteFile(pfs, company_code, game_code, game_name, ext_name);
    pak_flush();
    return r;
}
s32 __real_osPfsReadWriteFile(OSPfs *pfs, s32 file_no, u8 flag, int offset, int size_in_bytes, u8 *data_buffer);
s32 __wrap_osPfsReadWriteFile(OSPfs *pfs, s32 file_no, u8 flag, int offset, int size_in_bytes, u8 *data_buffer)
{
    s32 r = __real_osPfsReadWriteFile(pfs, file_no, flag, offset, size_in_bytes, data_buffer);
    pak_flush();
    return r;
}

void hh_yield_vi(void)
{
    hh_os_sleep_until(hh_os_now() + HH_VI_COUNTS);
}

/* I_GetScreenGrab (the screen wipes): the renderer's last picture as the RDP would have left it in cfb, 320x240 RGBA32
 * in N64 byte order (R, G, B, A) */
extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);
void hh_d64_fb_grab(u32 *dst0, u32 *dst1)
{
    int w, h, x, y;
    uint32_t *fb = gfx_soft_get_framebuffer(&w, &h);
    if (fb == NULL || w <= 0 || h <= 0)
        return;
    for (y = 0; y < 240; y++) {
        const uint32_t *row = fb + (y * h / 240) * w;
        for (x = 0; x < 320; x++) {
            uint32_t c = row[x * w / 320];
            u8 *d = (u8 *)&dst0[y * 320 + x];
            d[0] = (u8)(c >> 16); d[1] = (u8)(c >> 8); d[2] = (u8)c; d[3] = 0xFF;
            dst1[y * 320 + x] = dst0[y * 320 + x];
        }
    }
    if (getenv("D64_GRABDUMP")) {
        FILE *f = fopen(getenv("D64_GRABDUMP"), "wb");
        if (f) { fprintf(f, "P6\n320 240\n255\n"); for (x = 0; x < 320 * 240; x++) fwrite(&dst0[x], 1, 3, f); fclose(f); }
    }
}

/* I_WIPE_MeltScreen: the next frame starts from this 320x240 RGBA32 picture (N64 byte order), as the RDP draws the melt
 * over the frame two swaps back (gfx_soft_preload_frame) */
extern void gfx_soft_preload_frame(const void *rgba);
void hh_d64_fb_preload(u32 *src)
{
    gfx_soft_preload_frame(src);
}

/* I_WIPE_MeltScreen's strips, as the RDP draws them (1-cycle texture rectangles, G_RM_XLU_SURF, combiner
 * (1 - 0) * TEXEL0 + PRIMITIVE with PRIM 15,0,0 alpha 22, alpha compare against blend alpha 0): for y1 = 0, 2, 4, ...
 * while y1 < 240 - yscroll / 4, three texture rows from row y1 of src onto rows from (4 * y1 + yscroll) / 4 (10.2,
 * rounded up), each pixel min(255, texel + prim) blended into dst with the blender's 5-bit alpha: (in * (22 >> 3) +
 * mem * ((~22 & 0xff) >> 3) + 1)) >> 5. The strips overlap by one row, which takes the blend twice, as on the N64.
 * Pictures in the N64's byte order (R, G, B, A). */
void hh_d64_melt_strips(u32 *dst, const u32 *src, int yscroll)
{
    const int a1 = 22 >> 3, a2 = ((~22) & 0xff) >> 3;
    const int height = 240 - (yscroll >> 2);
    int y1, k, x;
    for (y1 = 0; y1 < height; y1 += 2) {
        const int top = y1 + (yscroll + 3) / 4;
        for (k = 0; k < 3; k++) {
            const int row = top + k, trow = y1 + k;
            if (row >= 240 || trow >= 240)
                break;
            {
                const u8 *in = (const u8 *)&src[trow * 320];
                u8 *mem = (u8 *)&dst[row * 320];
                for (x = 0; x < 320 * 4; x += 4) {
                    const int r = in[x] + 15 > 255 ? 255 : in[x] + 15;
                    mem[x] = (u8)((r * a1 + mem[x] * (a2 + 1)) >> 5);
                    mem[x + 1] = (u8)((in[x + 1] * a1 + mem[x + 1] * (a2 + 1)) >> 5);
                    mem[x + 2] = (u8)((in[x + 2] * a1 + mem[x + 2] * (a2 + 1)) >> 5);
                }
            }
        }
    }
}

/* ------------------------------------------------------------------------------------ */
/* libultra's sinf (gu/sinf.c, the N64's at 8003EC90): R_InitData's sine table is made with it. The same double
 * arithmetic in the same order (this file is built with -ffp-contract=off: no fused multiply-adds, which the VR4300
 * does not have); its constants as bit patterns, since ultralib's du union is the big-endian word order. */
static double ultra_d(u64 bits) { union { u64 u; double d; } v; v.u = bits; return v.d; }
float hh_ultra_sinf(float x)
{
    const double p1 = ultra_d(0xbfc55554bc83656dULL), p2 = ultra_d(0x3f8110ed3804c2a0ULL),
                 p3 = ultra_d(0xbf29f6ffeea56814ULL), p4 = ultra_d(0x3ec5dbdf0e314bfeULL);
    const double rpi = ultra_d(0x3fd45f306dc9c883ULL), pihi = ultra_d(0x400921fb50000000ULL),
                 pilo = ultra_d(0x3e6110b4611a6263ULL);
    union { float f; s32 i; } u;
    double dx, xsq, poly, dn, result;
    int n, xpt;
    u.f = x;
    xpt = (u.i >> 22) & 0x1ff;
    if (xpt < 0xff) { /* |x| < 1.5 */
        dx = x;
        if (xpt >= 0xe6) {
            xsq = dx * dx;
            poly = ((p4 * xsq + p3) * xsq + p2) * xsq + p1;
            result = dx + (dx * xsq) * poly;
            return (float)result;
        }
        return x;
    }
    if (xpt < 0x136) { /* |x| < 2^28 */
        dx = x;
        dn = dx * rpi;
        n = (int)((dn >= 0.0) ? (dn + 0.5) : (dn - 0.5));
        dn = n;
        dx = dx - dn * pihi;
        dx = dx - dn * pilo;
        xsq = dx * dx;
        poly = ((p4 * xsq + p3) * xsq + p2) * xsq + p1;
        result = dx + (dx * xsq) * poly;
        if ((n & 1) == 0)
            return (float)result;
        return -(float)result;
    }
    if (x != x)
        return x;
    return 0.0f;
}

/* The title's intro and the demos in real time (called by MiniLoop once a step, in place of a picture when it returns 1).
 * *late is how many retraces the demo is behind; a step is two. At most two steps in a row go undrawn, and what is
 * more than a second behind (a menu, a load) is dropped. The game's own steps are the same ones, each run once.
 * D64_DEMOSKIP=0: every step drawn, as before. */
int hh_demo_skip(s32 *late)
{
    static int on = -1, run;
    static unsigned skipped, logged;
    if (on < 0) { const char *e = getenv("D64_DEMOSKIP"); on = !(e && e[0] == '0'); }
    if (*late > 60) *late = 60;
    if (!on || *late < 2 || run >= 2) { run = 0; return 0; }
    *late -= 2; run++; skipped++;
    if (skipped >= logged * 2 + 1) { logged = skipped; fprintf(stderr, "[d64] %u demo steps not drawn to keep time with the music\n", skipped); }
    return 1;
}

/* Even pictures (D64_PANEL, gfx/hh_panel.h). The game begins a picture at a retrace (I_SystemTicker's kick), two after the one
 * before, and holds that well; but each went up as soon as it was drawn, at the next refresh or the one after it as its drawing
 * took 14 ms or 18, and stayed up for 1, 2 or 3 refreshes at an average of 30 a second. Now a picture goes up a fixed number of
 * refreshes after its kick: two -- or one, for the shorter input delay, where the drawing leaves room for it: once 120 in a row
 * took under 17 ms, until four take over 19 (each of those stays off the panel a refresh longer). Where that comes within 20 s
 * the next try waits for twice as many, up to 960. A picture that misses its refresh goes up at the next one; the one after it
 * is counted from its own kick, so nothing carries on. */
static unsigned sKickVi SAVESTATE_EXCLUDE, sDrawVi SAVESTATE_EXCLUDE;
static int sAfter SAVESTATE_EXCLUDE = 2, sEarly SAVESTATE_EXCLUDE, sLate SAVESTATE_EXCLUDE, sWait SAVESTATE_EXCLUDE = 120, sSince SAVESTATE_EXCLUDE;
void hh_d64_kick(void) { extern unsigned int hh_vicount; sKickVi = hh_vicount; } /* i_main.c: the next picture may begin */
void hh_d64_draw(void) { sDrawVi = sKickVi; } /* hh_gfx.c: its drawing begins (the kick after it may come before its end) */

/* gfx_sdl12.c, a picture ready: the host time (ns) it is due on the panel; 0 = at once */
uint64_t hh_d64_slot(void)
{
    extern unsigned long long hh_host_ns(void);
    extern uint64_t hh_vi_host_ns(unsigned v);
    const uint64_t now = hh_host_ns(), from = sDrawVi ? hh_vi_host_ns(sDrawVi) : 0;
    if (!from || now < from || now - from > 200000000u) { sEarly = sLate = 0; sAfter = 2; return 0; } /* (a load, a state) */
    if (sSince < 100000) sSince++;
    if (now - from > 19000000u) {
        sEarly = 0;
        if (sAfter == 1 && ++sLate >= 4) { sAfter = 2; sWait = sSince >= 600 ? 120 : sWait < 480 ? sWait * 2 : 960; }
    } else if (now - from < 17000000u && ++sEarly >= sWait) {
        sLate = 0;
        if (sAfter == 2) { sAfter = 1; sSince = 0; }
    }
    return hh_vi_host_ns(sDrawVi + (unsigned)sAfter);
}

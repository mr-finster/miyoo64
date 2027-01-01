/* hh_recomp.c: the recompiled game's runtime side -- the function lookup, the replaced libultra functions (hle_*:
 * arguments from the MIPS registers and stack, results back in v0/v1, into hh_os.c / hh_hw.c), the threads' MIPS
 * contexts, and what the recompiler leaves to a runtime (COP0, breaks, switch errors).
 *
 * N64 RAM: 8 MB at 0x80000000 (KSEG0) and the same pages at 0xA0000000 (KSEG1), in the recompiler's layout: every
 * 32-bit word in host order, so a halfword sits at addr ^ 2 and a byte at addr ^ 3. Game addresses are host pointers.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp.h"
#if defined(MP3)
#include "mp3_hle.h"
#elif defined(MM64)
#include "mm64_hle.h"
#elif defined(DRM)
#include "drm_hle.h"
#else /* Q64 */
#include "ys_hle.h"
#endif
#include "hh_xram.h"
#if defined(Q64) || defined(MP3) || defined(MM64)
#include "hh_ovl.h"
#include "savestate.h"
#endif

/* ---- hh_os.c / hh_hw.c (libultra's types as plain pointers here: this file sees only recomp.h) ---------------- */
typedef void *P;
void osCreateMesgQueue(P mq, P msg, int32_t count);
int32_t osRecvMesg(P mq, P msg, int32_t flag);
int32_t osSendMesg(P mq, P msg, int32_t flag);
int32_t osJamMesg(P mq, P msg, int32_t flag);
void osSetEventMesg(uint32_t e, P mq, P msg);
void hh_os_create_thread(P t, int32_t id, uint32_t entry, uint32_t arg, uint32_t sp, int32_t pri);
void osStartThread(P t);
void osStopThread(P t);
void osDestroyThread(P t);
void osSetThreadPri(P t, int32_t pri);
int32_t osGetThreadPri(P t);
void osYieldThread(void);
uint64_t osGetTime(void);
uint32_t osGetCount(void);
int osSetTimer(P t, uint64_t countdown, uint64_t interval, P mq, P msg);
uint32_t osSetIntMask(uint32_t mask);
void osViSetMode(P mode);
void osViBlack(uint8_t on);
void osViSetSpecialFeatures(uint32_t f);
void osViSetYScale(float v);
void osViSwapBuffer(P fb);
P osViGetCurrentFramebuffer(void);
P osViGetNextFramebuffer(void);
void osViSetEvent(P mq, P msg, uint32_t count);
void osCreateViManager(int32_t pri);
void osSpTaskStartGo(P task);
uint32_t osAiGetLength(void);
int32_t osAiSetFrequency(uint32_t f);
int32_t osAiSetNextBuffer(P buf, uint32_t len);
int32_t hh_pi_dma(P mb, int32_t dir, uint32_t devAddr, uint32_t dram, uint32_t size, P mq);
void hh_cont_status_x(uint32_t status);
void hh_cont_read_x(uint32_t pad);
#if defined(DRM)
int32_t hh_eeprom_rw(int write, uint32_t block, uint32_t buf, int32_t n);
#endif
void hhSpinWait(void);
int hh_os_cur_idle_frame(uint32_t sp);
void hh_fatal(const char *fmt, ...) __attribute__((noreturn));

#define A0 ((uint32_t)ctx->r4)
#define A1 ((uint32_t)ctx->r5)
#define A2 ((uint32_t)ctx->r6)
#define A3 ((uint32_t)ctx->r7)
#define STK(o) ((uint32_t)hh_rd32((uint32_t)ctx->r29 + (o)))
#define PTR(x) ((P)(uintptr_t)(x))
#define RET(v) (ctx->r2 = (gpr)(int64_t)(int32_t)(v))

#if defined(DRM)
/* ---- the function table --------------------------------------------------------------------------------------- */
struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };
extern const struct hh_func_ent hh_func_table[];
extern const unsigned hh_func_count;

#else
/* ---- the function table: the static code, then the live overlay at that address (hh_ovl.c) ---------------- */
#endif
recomp_func_t *get_function(int32_t vram)
{
    uint32_t a = (uint32_t)vram;
    unsigned lo = 0, hi = hh_func_count;
#if defined(Q64) || defined(MP3) || defined(MM64)
    recomp_func_t *f;
#endif
    if (a >= 0xA0000000u && a < 0xC0000000u)
        a -= 0x20000000u;
    while (lo < hi) {
        unsigned m = (lo + hi) / 2;
        if (hh_func_table[m].vram < a) lo = m + 1;
        else hi = m;
    }
    if (lo < hh_func_count && hh_func_table[lo].vram == a)
        return hh_func_table[lo].fn;
#if defined(DRM)
    hh_fatal("call through a pointer to %08X: no function there", (unsigned)vram);
#else /* Q64 MP3 MM64 */
    if ((f = hh_ovl_lookup(a)) != NULL)
        return f;
    hh_fatal("call through a pointer to %08X: no function there (live overlay %d)", (unsigned)vram, hh_ovl_live_at(a));
#endif
}

/* The idle thread's loop calls a function pointer forever (on the N64 interrupts cut in); its call from the thread's
 * outermost frame waits for the next event first, so the other threads and the kernel run. */
recomp_func_t *hh_lookup(uint32_t vram, recomp_context *ctx)
{
    if (hh_os_cur_idle_frame((uint32_t)ctx->r29))
        hhSpinWait();
    return get_function((int32_t)vram);
}

void hh_recomp_stub(uint32_t vram, recomp_context *ctx)
{
    hh_fatal("the game called %08X (a libultra internal the runtime does not provide), ra %08X", (unsigned)vram,
             (unsigned)ctx->r31);
}

void cop0_status_write(recomp_context *ctx, gpr value) { ctx->status_reg = (uint32_t)value; }
gpr cop0_status_read(recomp_context *ctx) { return (gpr)(int32_t)ctx->status_reg; }
void switch_error(const char *func, uint32_t vram, uint32_t jtbl)
{
    hh_fatal("switch out of its table in %s at %08X (table %08X)", func, (unsigned)vram, (unsigned)jtbl);
}
void do_break(uint32_t vram) { hh_fatal("break at %08X", (unsigned)vram); }
void recomp_syscall_handler(uint8_t *rdram, recomp_context *ctx, int32_t vram)
{
    (void)rdram; (void)ctx;
    hh_fatal("syscall at %08X", (unsigned)vram);
}
#if defined(DRM)
void pause_self(uint8_t *rdram) { (void)rdram; hh_fatal("pause_self"); }
#else /* Q64 MP3 MM64 */
/* "b ." (the idle thread's loop once it has started the game: on the N64 the interrupts cut in): wait for the next
 * event, for good; the other threads and the kernel run meanwhile */
void pause_self(uint8_t *rdram)
{
    (void)rdram;
    for (;;)
        hhSpinWait();
}
#endif
int32_t *section_addresses;

/* ---- threads -------------------------------------------------------------------------------------------------- */
/* A game thread's body (hh_os.c calls it on the thread's own host stack): a fresh MIPS context, the N64 stack, the
 * entry with its argument. Returning ends the thread as __osCleanupThread does. */
void hh_recomp_thread(uint32_t entry, uint32_t arg, uint32_t sp)
{
    static recomp_context zero;
    recomp_context c = zero;
    c.r4 = (gpr)(int64_t)(int32_t)arg;
    c.r29 = (gpr)(int64_t)(int32_t)sp;
    c.f_odd = &c.f0.u32h;
    c.mips3_float_mode = 0;
    c.status_reg = 0;
    get_function((int32_t)entry)((uint8_t *)(uintptr_t)HH_RDRAM, &c);
}

/* ---- the replaced libultra functions ------------------------------------------------------------------------- */
void hle_osCreateMesgQueue(uint8_t *rdram, recomp_context *ctx) { osCreateMesgQueue(PTR(A0), PTR(A1), (int32_t)A2); }
#if defined(DRM)
void hle_osRecvMesg(uint8_t *rdram, recomp_context *ctx)
{
    extern void hh_drm_recv(uint32_t q, uint32_t msg);
    const uint32_t q = A0, m = A1;
    const int32_t r = osRecvMesg(PTR(A0), PTR(A1), (int32_t)A2);
    if (r == 0)
        hh_drm_recv(q, m ? hh_rd32(m) : 0); /* the main thread's retrace: the pad's presses (hh_drm.c) */
    RET(r);
}
#else /* Q64 MP3 MM64 */
#if defined(YS) && !defined(HH_RELEASE)
void hle_ys_recv(uint8_t *rdram, recomp_context *ctx);
void hle_osRecvMesg(uint8_t *rdram, recomp_context *ctx) { hle_ys_recv(rdram, ctx); }
#else
void hle_osRecvMesg(uint8_t *rdram, recomp_context *ctx) { RET(osRecvMesg(PTR(A0), PTR(A1), (int32_t)A2)); }
#endif
#endif
#if defined(YS) && !defined(HH_RELEASE)
/* YS_RAMSTEP "<dir>:<n>,<n>,..." (tests): the 4 MB of RDRAM when the game takes the record of its n-th picture */
void hle_ys_recv(uint8_t *rdram, recomp_context *ctx)
{
    static const char *dl SAVESTATE_EXCLUDE = (const char *)1; static char dir[256] SAVESTATE_EXCLUDE; static unsigned n;
    const uint32_t q = A0;
    RET(osRecvMesg(PTR(A0), PTR(A1), (int32_t)A2));
#ifdef YS_PAL
    if (q != 0x8010AD90u) return;
    n++;
#else /* US-only WIN and BOSS debug writes */
    if (q != 0x8010A1D0u) return;
    n++;
    { /* YS_WIN=<n> (tests): n pictures after a level's start the game's own routine for an eaten fruit runs with 29 on
       * the counter: the level is finished as it is by a player */
        static int win SAVESTATE_EXCLUDE = -1; static unsigned on; static uint32_t scene;
        const uint32_t id = hh_rd32(0x800F8438u);
        if (win < 0) { const char *e = getenv(HH_ENV("WIN")); win = e ? atoi(e) : 0; }
        if (id != scene) { scene = id; on = 0; }
        if (win > 0 && (id >> 24) > 0xA && (id >> 24) != 0x4F && hh_rd32(0x800F89D0u) < 30 && hh_rd32(0x80574060u) == 0x3C03800Fu && ++on >= (unsigned)win && (on - (unsigned)win) % 120 == 0) {
            recomp_context c = *ctx;
            const uint32_t o = ((uint32_t)ctx->r29 - 0x200) & ~15u;
            hh_wr32(o + 0xC, 0x40300000u);
            if (hh_rd32(0x800F89D0u) < 29) hh_wr32(0x800F89D0u, 29);
            printf("WIN: scene %08X area %02X step %u\n", (unsigned)id, (unsigned)(hh_rd32((0x800F8438u + hh_rd32(0x800F828Cu)) & ~3u) >> (24 - 8 * (hh_rd32(0x800F828Cu) & 3))) & 255, n);
            c.r4 = (gpr)(int32_t)o; c.r5 = 0x66; c.r29 = (gpr)(int32_t)(o - 0x40);
            get_function((int32_t)0x80574060)(rdram, &c);
        }
    }
    { /* YS_BOSS=<n> (tests): the last boss takes a hit every n pictures, through the game's own routine for it */
        static int bn SAVESTATE_EXCLUDE = -1;
        if (bn < 0) { const char *e = getenv(HH_ENV("BOSS")); bn = e ? atoi(e) : 0; }
        if (bn > 0 && hh_rd32(0x800F8438u) >> 24 == 0x4E && hh_rd32(0x80793284u) == 0x27BDFFD0u && n % (unsigned)bn == 0) {
            uint32_t o;
            for (o = 0x800C0000u; o < 0x800E0000u; o += 4) {
                const uint32_t f = hh_rd32(o + 0x20);
                if (hh_rd32(o + 0xC) >> 16 == 0x41A4 && f >= 0x80790350u && f < 0x80798890u && hh_rd32(o + 0x1F4) >> 24 == 0x80) {
                    recomp_context c = *ctx;
                    printf("BOSS: %08X state %02X hits left %u step %u\n", (unsigned)o, (unsigned)hh_rd32(o + 0x30) >> 24, (unsigned)hh_rd32(o + 0x1E4), n);
                    c.r29 = (gpr)(int32_t)(((uint32_t)ctx->r29 - 0x100) & ~15u);
                    get_function((int32_t)0x8004700C)(rdram, &c);
                    c.r5 = c.r2; c.r4 = (gpr)(int32_t)o;
                    get_function((int32_t)0x80793284)(rdram, &c);
                    break;
                }
            }
        }
    }
#endif
    if (dl == (const char *)1) { dl = getenv(HH_ENV("RAMSTEP")); if (dl) { const char *c = strchr(dl, ':'); snprintf(dir, sizeof(dir), "%.*s", (int)(c - dl), dl); dl = c + 1; } }
    if (dl && *dl && strtoul(dl, NULL, 10) <= n) {
        char f[320]; FILE *o; snprintf(f, sizeof(f), "%s/%06u.ram", dir, n);
        if ((o = fopen(f, "wb")) != NULL) { fwrite((const void *)0x80000000u, 1, 4u << 20, o); fclose(o); }
        dl = strchr(dl, ','); if (dl) dl++;
    }
}
#endif
void hle_osSendMesg(uint8_t *rdram, recomp_context *ctx) { RET(osSendMesg(PTR(A0), PTR(A1), (int32_t)A2)); }
void hle_osJamMesg(uint8_t *rdram, recomp_context *ctx) { RET(osJamMesg(PTR(A0), PTR(A1), (int32_t)A2)); }
void hle_osSetEventMesg(uint8_t *rdram, recomp_context *ctx) { osSetEventMesg(A0, PTR(A1), PTR(A2)); }
void hle_osCreateThread(uint8_t *rdram, recomp_context *ctx)
{
    hh_os_create_thread(PTR(A0), (int32_t)A1, A2, A3, STK(16), (int32_t)STK(20));
}
void hle_osStartThread(uint8_t *rdram, recomp_context *ctx) { osStartThread(PTR(A0)); }
void hle_osStopThread(uint8_t *rdram, recomp_context *ctx) { osStopThread(PTR(A0)); }
void hle_osDestroyThread(uint8_t *rdram, recomp_context *ctx) { osDestroyThread(PTR(A0)); }
void hle_osSetThreadPri(uint8_t *rdram, recomp_context *ctx) { osSetThreadPri(PTR(A0), (int32_t)A1); }
void hle_osGetThreadPri(uint8_t *rdram, recomp_context *ctx) { RET(osGetThreadPri(PTR(A0))); }
void hle_osYieldThread(uint8_t *rdram, recomp_context *ctx) { osYieldThread(); }
void hle_osGetTime(uint8_t *rdram, recomp_context *ctx)
{
    uint64_t t = osGetTime();
    ctx->r2 = (gpr)(int64_t)(int32_t)(uint32_t)(t >> 32);
    ctx->r3 = (gpr)(int64_t)(int32_t)(uint32_t)t;
}
void hle_osSetTime(uint8_t *rdram, recomp_context *ctx) {}
void hle_osSetTimer(uint8_t *rdram, recomp_context *ctx)
{
    uint64_t countdown = ((uint64_t)A2 << 32) | A3, interval = ((uint64_t)STK(16) << 32) | STK(20);
    RET(osSetTimer(PTR(A0), countdown, interval, PTR(STK(24)), PTR(STK(28))));
}
void hle_osGetCount(uint8_t *rdram, recomp_context *ctx) { RET(osGetCount()); }
void hle_osSetIntMask(uint8_t *rdram, recomp_context *ctx) { RET(osSetIntMask(A0)); }
void hle___osDisableInt(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle___osRestoreInt(uint8_t *rdram, recomp_context *ctx) {}
void hle_osInitialize(uint8_t *rdram, recomp_context *ctx) {}

void hle_osViSetMode(uint8_t *rdram, recomp_context *ctx) { osViSetMode(PTR(A0)); }
void hle_osViBlack(uint8_t *rdram, recomp_context *ctx) { osViBlack((uint8_t)A0); }
void hle_osViSetSpecialFeatures(uint8_t *rdram, recomp_context *ctx) { osViSetSpecialFeatures(A0); }
void hle_osViSetYScale(uint8_t *rdram, recomp_context *ctx) { osViSetYScale(ctx->f12.fl); }
#if defined(YS) && !defined(HH_RELEASE)
/* YS_SWAPLOG=1 (tests): the retrace and controller read of every picture the game shows */
void hle_osViSwapBuffer(uint8_t *rdram, recomp_context *ctx) {
    extern unsigned int hh_vicount, hh_pollcount;
    static int on SAVESTATE_EXCLUDE = -1;
    if (on < 0) on = getenv(HH_ENV("SWAPLOG")) != NULL;
    if (on) printf("swap vi %u read %u fb %08X hold %u\n", (unsigned)hh_vicount, (unsigned)hh_pollcount, (unsigned)A0, (unsigned)(hh_rd32((uint32_t)ctx->r17 + 0x14) >> 24));
    osViSwapBuffer(PTR(A0));
}
#else
void hle_osViSwapBuffer(uint8_t *rdram, recomp_context *ctx) { osViSwapBuffer(PTR(A0)); }
#endif
void hle_osViGetCurrentFramebuffer(uint8_t *rdram, recomp_context *ctx) { RET((uint32_t)(uintptr_t)osViGetCurrentFramebuffer()); }
void hle_osViGetNextFramebuffer(uint8_t *rdram, recomp_context *ctx) { RET((uint32_t)(uintptr_t)osViGetNextFramebuffer()); }
void hle_osViSetEvent(uint8_t *rdram, recomp_context *ctx) { osViSetEvent(PTR(A0), PTR(A1), A2); }
void hle_osCreateViManager(uint8_t *rdram, recomp_context *ctx) { osCreateViManager((int32_t)A0); }

void hle_osSpTaskLoad(uint8_t *rdram, recomp_context *ctx) {}
void hle_osSpTaskStartGo(uint8_t *rdram, recomp_context *ctx) { osSpTaskStartGo(PTR(A0)); }
void hle_osSpTaskYield(uint8_t *rdram, recomp_context *ctx) {}
void hle_osSpTaskYielded(uint8_t *rdram, recomp_context *ctx) { RET(0); }

void hle_osInvalDCache(uint8_t *rdram, recomp_context *ctx) {}
void hle_osInvalICache(uint8_t *rdram, recomp_context *ctx) {}
void hle_osWritebackDCache(uint8_t *rdram, recomp_context *ctx) {}
void hle_osWritebackDCacheAll(uint8_t *rdram, recomp_context *ctx) {}
void hle_osVirtualToPhysical(uint8_t *rdram, recomp_context *ctx) { RET(A0 & 0x1FFFFFFFu); }

void hle_osAiGetLength(uint8_t *rdram, recomp_context *ctx) { RET(osAiGetLength()); }
void hle_osAiGetStatus(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle_osAiSetFrequency(uint8_t *rdram, recomp_context *ctx) { RET(osAiSetFrequency(A0)); }
void hle_osAiSetNextBuffer(uint8_t *rdram, recomp_context *ctx) { RET(osAiSetNextBuffer(PTR(A0), A1)); }

/* PI: osPiStartDma(mb, pri, dir, devAddr, dram, size, mq); osEPiStartDma(handle, mb, dir) reads the request from mb
 * (OSIoMesg: hdr 8 bytes with retQueue at 4, dramAddr 8, devAddr 12, size 16) */
void hle_osPiStartDma(uint8_t *rdram, recomp_context *ctx)
{
    RET(hh_pi_dma(PTR(A0), (int32_t)A2, A3, STK(16), STK(20), PTR(STK(24))));
}
#if defined(MM64) || defined(DRM) || defined(YS)
void hle_osEPiStartDma(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t mb = A1;
    RET(hh_pi_dma(PTR(mb), (int32_t)A2, hh_rd32(mb + 12), hh_rd32(mb + 8), hh_rd32(mb + 16), PTR(hh_rd32(mb + 4))));
}
#endif
#define HH_CART_HANDLE 0x80000200u /* low RAM the game never uses: a cartridge OSPiHandle for osCartRomInit */
void hle_osCartRomInit(uint8_t *rdram, recomp_context *ctx)
{
    int i;
    for (i = 0; i < 0x74; i += 4)
        hh_wr32(HH_CART_HANDLE + i, 0);
    hh_wr32(HH_CART_HANDLE + 12, 0xB0000000u); /* baseAddress */
    RET(HH_CART_HANDLE);
}
void hle_osCreatePiManager(uint8_t *rdram, recomp_context *ctx) {}

#if defined(DRM)
/* EEPROM 4 Kbit */
void hle_osEepromProbe(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle_osEepromLongRead(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(0, A1 & 0xFF, A2, (int32_t)A3)); }
void hle_osEepromLongWrite(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(1, A1 & 0xFF, A2, (int32_t)A3)); }

#endif
/* controllers: one standard pad, port 1 */
void hle_osContInit(uint8_t *rdram, recomp_context *ctx)
{
    hh_wr8(A1, 1);
    hh_cont_status_x(A2);
#if defined(DRM)
    RET(0);
}
void hle_osContStartQuery(uint8_t *rdram, recomp_context *ctx)
{
    extern void hh_os_post_event(uint32_t e);
    hh_os_post_event(5 /* OS_EVENT_SI */);
#endif
    RET(0);
}
void hle_osContGetQuery(uint8_t *rdram, recomp_context *ctx) { hh_cont_status_x(A0); }
void hle_osContStartReadData(uint8_t *rdram, recomp_context *ctx)
{
    extern void hh_os_post_event(uint32_t e);
    hh_os_post_event(5 /* OS_EVENT_SI */);
    RET(0);
}
#if defined(DRM)
void hle_osContGetReadData(uint8_t *rdram, recomp_context *ctx) { hh_cont_read_x(A0); }
void hle_osContSetCh(uint8_t *rdram, recomp_context *ctx) { RET(0); }

/* Dr. Mario 64's own pad read (0x8002A700, hh_drm.c): the controller thread's poll, once a retrace */
void hle_drm_pad_read(uint8_t *rdram, recomp_context *ctx)
#else /* Q64 MP3 MM64 */
void hle_osContGetReadData(uint8_t *rdram, recomp_context *ctx)
#endif
{
#if defined(MM64)
    static int log SAVESTATE_EXCLUDE = -1;
    hh_cont_read_x(A0);
    if (log < 0) { const char *e = getenv(HH_ENV("PADLOG")); log = e && e[0] == '1'; }
    if (log) {
        extern unsigned int hh_vicount;
        fprintf(stderr, "pad vi %u ra %08X buttons %04X stick %d %d\n", hh_vicount, (unsigned)ctx->r31, hh_rd16(A0),
                (int)(int8_t)hh_rd8(A0 + 2), (int)(int8_t)hh_rd8(A0 + 3));
    }
}
void hle_osContSetCh(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle_osContStartQuery(uint8_t *rdram, recomp_context *ctx)
{
    extern void hh_os_post_event(uint32_t e);
    hh_os_post_event(5 /* OS_EVENT_SI */);
    RET(0);
#elif defined(DRM)
    extern void hh_drm_pad_read(uint8_t *rdram, recomp_context *ctx);
    hh_drm_pad_read(rdram, ctx);
#else /* Q64 MP3 */
    static int log SAVESTATE_EXCLUDE = -1;
    hh_cont_read_x(A0);
    if (log < 0) { const char *e = getenv(HH_ENV("PADLOG")); log = e && e[0] == '1'; }
    if (log) {
        extern unsigned int hh_vicount;
        fprintf(stderr, "pad vi %u ra %08X buttons %04X\n", hh_vicount, (unsigned)ctx->r31, hh_rd16(A0));
    }
}
void hle_osContSetCh(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle_osContStartQuery(uint8_t *rdram, recomp_context *ctx)
{
    extern void hh_os_post_event(uint32_t e);
    hh_os_post_event(5 /* OS_EVENT_SI */);
    RET(0);
#endif
}

#if defined(DRM)
/* Dr. Mario 64's players' input from the pad (0x8006D150, hh_drm.c): the play tick's use of a read */
void hle_drm_pad_input(uint8_t *rdram, recomp_context *ctx)
{
    extern void hh_drm_pad_input(uint8_t *rdram, recomp_context *ctx);
    hh_drm_pad_input(rdram, ctx);
}
#else /* Q64 MP3 MM64 */
/* the SI's access queue: the runtime's SI calls are not split into requests, so there is nothing to wait for */
void hle___osSiCreateAccessQueue(uint8_t *rdram, recomp_context *ctx) {}
void hle___osSiGetAccess(uint8_t *rdram, recomp_context *ctx) {}
void hle___osSiRelAccess(uint8_t *rdram, recomp_context *ctx) {}
#endif

#if defined(MP3) || defined(MM64)
/* the Controller Pak's 32-byte pages and its status (hh_mp3.c: the pak file) */
int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf);
int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf);
int32_t hh_pak_status(uint32_t channel);
void hle___osContRamRead(uint8_t *rdram, recomp_context *ctx) { RET(hh_pak_read(A1, A2 & 0xFFFF, A3)); }
void hle___osContRamWrite(uint8_t *rdram, recomp_context *ctx) { RET(hh_pak_write(A1, A2 & 0xFFFF, A3)); }
void hle___osPfsGetStatus(uint8_t *rdram, recomp_context *ctx) { RET(hh_pak_status(A1)); }

/* MP3_TRACE_FROM / MP3_TRACE_TO (VIs): the recompiled functions' entries (a0-a3) and returns (v0) in that window, for a
 * build whose code was generated with MP3_TRACE=1 */
#elif defined(DRM)
/* DRM_TRACE_FROM / DRM_TRACE_TO (VIs): the recompiled functions' entries (a0-a3) and returns (v0) in that window, for a
 * build whose code was generated with DRM_TRACE=1 */
#else /* Q64 */
/* the Controller Pak's 32-byte pages and its status (hh_q64.c: the pak file) */
int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf);
int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf);
int32_t hh_pak_status(uint32_t channel);
extern uint32_t hh_pak_sp; /* the caller's sp, for Q64_PAKLOG */
void hle___osContRamRead(uint8_t *rdram, recomp_context *ctx) { hh_pak_sp = (uint32_t)ctx->r29; RET(hh_pak_read(A1, A2 & 0xFFFF, A3)); }
void hle___osContRamWrite(uint8_t *rdram, recomp_context *ctx) { hh_pak_sp = (uint32_t)ctx->r29; RET(hh_pak_write(A1, A2 & 0xFFFF, A3)); }
void hle___osPfsGetStatus(uint8_t *rdram, recomp_context *ctx) { RET(hh_pak_status(A1)); }

/* Q64_TRACE_FROM / Q64_TRACE_TO (VIs): the recompiled functions' entries (a0-a3) and returns (v0) in that window, for a
 * build whose code was generated with Q64_TRACE=1 */
#endif
void hh_trace_entry(const char *name, recomp_context *ctx)
{
    extern unsigned int hh_vicount;
    static long from = -2, to;
    if (from == -2) {
        from = getenv(HH_ENV("TRACE_FROM")) ? atol(getenv(HH_ENV("TRACE_FROM"))) : -1;
        to = getenv(HH_ENV("TRACE_TO")) ? atol(getenv(HH_ENV("TRACE_TO"))) : 0x7FFFFFFF;
    }
    if (from >= 0 && (long)hh_vicount >= from && (long)hh_vicount <= to)
        fprintf(stderr, "> %s %08X %08X %08X %08X\n", name, A0, A1, A2, A3);
}
void hh_trace_return(const char *name, recomp_context *ctx)
{
    extern unsigned int hh_vicount;
    static long from = -2, to;
    if (from == -2) {
        from = getenv(HH_ENV("TRACE_FROM")) ? atol(getenv(HH_ENV("TRACE_FROM"))) : -1;
        to = getenv(HH_ENV("TRACE_TO")) ? atol(getenv(HH_ENV("TRACE_TO"))) : 0x7FFFFFFF;
    }
    if (from >= 0 && (long)hh_vicount >= from && (long)hh_vicount <= to)
        fprintf(stderr, "< %s %08X\n", name, (unsigned)ctx->r2);
}

#if defined(MM64)
/* ---- no TLB, no reset handling ------------------------------------------------------------------------------- */
void hle_osUnmapTLBAll(uint8_t *rdram, recomp_context *ctx) {}
void hle_osAfterPreNMI(uint8_t *rdram, recomp_context *ctx) { RET(0); }

/* ---- the Rumble Pak: none (osMotorInit says no pak; nusys's rumble manager then leaves it alone) ---------------- */
void hle_osMotorInit(uint8_t *rdram, recomp_context *ctx) { RET(1 /* PFS_ERR_NOPACK */); }
void hle___osMotorAccess(uint8_t *rdram, recomp_context *ctx) { RET(1 /* PFS_ERR_NOPACK */); }

/* ---- the FlashRAM (libultra 2.0's osFlash* calls; the image is the game file's, hh_mm64.c) --------------------
 * osFlashInit() returns the chip's OSPiHandle; the DMA calls (WriteBuffer, ReadArray) take an OSIoMesg and a queue and
 * post the message when the transfer is done -- here at once. */
#define HH_FLASH_HANDLE 0x80000280u /* low RAM the game never uses, after the cartridge handle */
void hh_flash_erase(int32_t page), hh_flash_write_buffer(uint32_t dram), hh_flash_write_page(uint32_t page);
void hh_flash_read(uint32_t page, uint32_t dram, uint32_t pages);
static void flash_done(uint32_t mb, uint32_t dram, uint32_t dev, uint32_t size, uint32_t mq)
{
    if (mb != 0) {
        hh_wr16(mb, 0x0B /* OS_MESG_TYPE_DMAREAD */);
        hh_wr32(mb + 4, mq);
        hh_wr32(mb + 8, dram);
        hh_wr32(mb + 12, dev);
        hh_wr32(mb + 16, size);
    }
    if (mq != 0)
        osSendMesg(PTR(mq), PTR(mb), 0 /* OS_MESG_NOBLOCK */);
}
void hle_osFlashInit(uint8_t *rdram, recomp_context *ctx)
{
    int i;
    for (i = 0; i < 0x74; i += 4)
        hh_wr32(HH_FLASH_HANDLE + i, 0);
    hh_wr8(HH_FLASH_HANDLE + 4, 8);            /* type: DEVICE_TYPE_FLASH */
    hh_wr32(HH_FLASH_HANDLE + 12, 0xA8000000u); /* baseAddress */
    RET(HH_FLASH_HANDLE);
}
void hle_osFlashReadStatus(uint8_t *rdram, recomp_context *ctx) { hh_wr8(A0, 0); }
void hle_osFlashReadId(uint8_t *rdram, recomp_context *ctx)
{
    hh_wr32(A0, 0x11118001u); /* FLASH_TYPE_MAGIC */
    hh_wr32(A1, 0x00C2001Eu); /* a Macronix 1 Mbit part */
}
void hle_osFlashClearStatus(uint8_t *rdram, recomp_context *ctx) {}
void hle_osFlashAllErase(uint8_t *rdram, recomp_context *ctx) { hh_flash_erase(-1); RET(0); }
void hle_osFlashSectorErase(uint8_t *rdram, recomp_context *ctx) { hh_flash_erase((int32_t)A0); RET(0); }
/* osFlashWriteBuffer(OSIoMesg *mb, s32 priority, void *dramAddr, OSMesgQueue *mq) */
void hle_osFlashWriteBuffer(uint8_t *rdram, recomp_context *ctx)
{
    hh_flash_write_buffer(A2);
    flash_done(A0, A2, 0, 128, A3);
    RET(0);
}
void hle_osFlashWriteArray(uint8_t *rdram, recomp_context *ctx) { hh_flash_write_page(A0); RET(0); }
/* osFlashReadArray(OSIoMesg *mb, s32 priority, u32 pageNum, void *dramAddr, u32 pageCount, OSMesgQueue *mq) */
void hle_osFlashReadArray(uint8_t *rdram, recomp_context *ctx)
{
    hh_flash_read(A2, A3, STK(16));
    flash_done(A0, A3, A2 * 128, STK(16) * 128, STK(20));
    RET(0);
}

#endif
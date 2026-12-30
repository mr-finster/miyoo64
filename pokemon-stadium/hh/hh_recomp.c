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
#include "pks_hle.h"
#include "hh_xram.h"
#include "hh_ovl.h"
#include "savestate.h"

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

/* ---- the function table: the static code, then the loaded fragments (hh_frag.c) ---------------- */
recomp_func_t *get_function(int32_t vram)
{
    uint32_t a = (uint32_t)vram;
    unsigned lo = 0, hi = hh_func_count;
    recomp_func_t *f;
    if (a >= 0xA0000000u && a < 0xC0000000u)
        a -= 0x20000000u;
    while (lo < hi) {
        unsigned m = (lo + hi) / 2;
        if (hh_func_table[m].vram < a) lo = m + 1;
        else hi = m;
    }
    if (lo < hh_func_count && hh_func_table[lo].vram == a)
        return hh_func_table[lo].fn;
    if ((f = hh_ovl_lookup(a)) != NULL)
        return f;
    hh_fatal("call through a pointer to %08X: no function there (fragment %d)", (unsigned)vram, hh_ovl_live_at(a));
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
/* "b ." (the idle thread's loop once it has started the game: on the N64 the interrupts cut in): wait for the next
 * event, for good; the other threads and the kernel run meanwhile */
void pause_self(uint8_t *rdram)
{
    (void)rdram;
    for (;;)
        hhSpinWait();
}
int32_t *section_addresses;

/* ---- threads -------------------------------------------------------------------------------------------------- */
/* A game thread's body (hh_os.c calls it on the thread's own host stack): a fresh MIPS context, the N64 stack, the
 * entry with its argument. Returning ends the thread as __osCleanupThread does. */
void hh_recomp_thread(uint32_t entry, uint32_t arg, uint32_t sp)
{
    static recomp_context zero;
    recomp_context c = zero;
    c.r4 = (gpr)(int64_t)(int32_t)arg;
    /* as osCreateThread: 16 bytes for the callee's argument slots (the display thread's own stack ends at the pointer
     * to its picture: without them the entry's first store cleared it) */
    c.r29 = (gpr)(int64_t)(int32_t)(sp - 16);
    c.f_odd = &c.f0.u32h;
    c.mips3_float_mode = 0;
    c.status_reg = 0;
    get_function((int32_t)entry)((uint8_t *)(uintptr_t)HH_RDRAM, &c);
}

/* ---- the replaced libultra functions ------------------------------------------------------------------------- */
void hle_osCreateMesgQueue(uint8_t *rdram, recomp_context *ctx) { osCreateMesgQueue(PTR(A0), PTR(A1), (int32_t)A2); }
void hle_osRecvMesg(uint8_t *rdram, recomp_context *ctx) { RET(osRecvMesg(PTR(A0), PTR(A1), (int32_t)A2)); }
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
void hle_osViSwapBuffer(uint8_t *rdram, recomp_context *ctx) { osViSwapBuffer(PTR(A0)); }
void hle_osViGetCurrentFramebuffer(uint8_t *rdram, recomp_context *ctx) { RET((uint32_t)(uintptr_t)osViGetCurrentFramebuffer()); }
void hle_osViGetNextFramebuffer(uint8_t *rdram, recomp_context *ctx) { RET((uint32_t)(uintptr_t)osViGetNextFramebuffer()); }
void hle_osViSetEvent(uint8_t *rdram, recomp_context *ctx) { osViSetEvent(PTR(A0), PTR(A1), A2); }
void hle_osCreateViManager(uint8_t *rdram, recomp_context *ctx) { osCreateViManager((int32_t)A0); }

void hle_osSpTaskLoad(uint8_t *rdram, recomp_context *ctx) {}
void hle_osSpTaskStartGo(uint8_t *rdram, recomp_context *ctx) { osSpTaskStartGo(PTR(A0)); }
void osSpTaskYield(void);
int osSpTaskYielded(P task);
void hle_osSpTaskYield(uint8_t *rdram, recomp_context *ctx) { osSpTaskYield(); }
void hle_osSpTaskYielded(uint8_t *rdram, recomp_context *ctx) { RET(osSpTaskYielded(PTR(A0))); }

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

/* controllers: one standard pad, port 1 */
void hle_osContInit(uint8_t *rdram, recomp_context *ctx)
{
    hh_wr8(A1, 1);
    hh_cont_status_x(A2);
    RET(0);
}
void hle_osContGetQuery(uint8_t *rdram, recomp_context *ctx) { hh_cont_status_x(A0); }
void hle_osContStartReadData(uint8_t *rdram, recomp_context *ctx)
{
    extern void hh_os_post_event(uint32_t e);
    hh_os_post_event(5 /* OS_EVENT_SI */);
    RET(0);
}
void hle_osContGetReadData(uint8_t *rdram, recomp_context *ctx)
{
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
}

/* the SI's access queue: the runtime's SI calls are not split into requests, so there is nothing to wait for */
void hle___osSiCreateAccessQueue(uint8_t *rdram, recomp_context *ctx) {}
void hle___osSiGetAccess(uint8_t *rdram, recomp_context *ctx) {}
void hle___osSiRelAccess(uint8_t *rdram, recomp_context *ctx) {}

/* the Controller Pak's 32-byte pages and its status (hh_mp3.c: the pak file) */
int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf);
int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf);
int32_t hh_pak_status(uint32_t channel);
void hle___osContRamRead(uint8_t *rdram, recomp_context *ctx) { RET(hh_pak_read(A1, A2 & 0xFFFF, A3)); }
void hle___osContRamWrite(uint8_t *rdram, recomp_context *ctx) { RET(hh_pak_write(A1, A2 & 0xFFFF, A3)); }
void hle___osPfsGetStatus(uint8_t *rdram, recomp_context *ctx) { RET(hh_pak_status(A1)); }

/* MP3_TRACE_FROM / MP3_TRACE_TO (VIs): the recompiled functions' entries (a0-a3) and returns (v0) in that window, for a
 * build whose code was generated with MP3_TRACE=1 */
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

/* ---- no TLB, no reset handling, the rest of the machine ------------------------------------------------------- */
void hle_osUnmapTLBAll(uint8_t *rdram, recomp_context *ctx) {}
void hle_osAfterPreNMI(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle_osGetMemSize(uint8_t *rdram, recomp_context *ctx) { RET(0x400000); }
void hle_osViRepeatLine(uint8_t *rdram, recomp_context *ctx) {}
void hle_osViSetXScale(uint8_t *rdram, recomp_context *ctx) {}
void hle_osDpSetStatus(uint8_t *rdram, recomp_context *ctx) {}
void hle_osDpGetCounters(uint8_t *rdram, recomp_context *ctx) { int i; for (i = 0; i < 16; i += 4) hh_wr32(A0 + i, 0); }
void hle_osEepromProbe(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle_pks_set_watch(uint8_t *rdram, recomp_context *ctx) {}
void hle_pks_boot_other(uint8_t *rdram, recomp_context *ctx) { hh_fatal("the game starts another program (64DD): not here"); }
void hle_LeoCJCreateLeoManager(uint8_t *rdram, recomp_context *ctx) { RET(41 /* LEO_ERROR_DEVICE_COMMUNICATION_FAILURE: no drive */); }

/* ---- the controllers' ports: no pak of any kind ---------------------------------------------------------------- */
void hle_osPfsIsPlug(uint8_t *rdram, recomp_context *ctx) { hh_wr8(A1, 0); RET(0); }
void hle_osGbpakInit(uint8_t *rdram, recomp_context *ctx) { RET(1 /* PFS_ERR_NOPACK */); }
void hle_osGbpakCheckConnector(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle_osGbpakPower(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle_osGbpakGetStatus(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle_osGbpakReadId(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle_osGbpakReadWrite(uint8_t *rdram, recomp_context *ctx) { RET(1); }

/* ---- the PI: the cartridge, and the FlashRAM chip the game drives by its commands (hh_pks.c) -------------------- */
uint32_t hh_flash_io_read(void);
void hh_flash_io_write(uint32_t off, uint32_t v);
void hh_flash_dma(int32_t dir, uint32_t off, uint32_t dram, uint32_t size);
uint32_t hh_rom_word(uint32_t off);
#define PHYS(handle, dev) ((hh_rd32((handle) + 12) | (dev)) & 0x1FFFFFFFu)
#define IS_FLASH(p) ((p) >= 0x08000000u && (p) < 0x10000000u)
static uint32_t pi_read(uint32_t p) { return IS_FLASH(p) ? hh_flash_io_read() : p >= 0x10000000u ? hh_rom_word(p - 0x10000000u) : 0; }
static void pi_write(uint32_t p, uint32_t v) { if (IS_FLASH(p)) hh_flash_io_write(p - 0x08000000u, v); }
void hle_osEPiReadIo(uint8_t *rdram, recomp_context *ctx) { hh_wr32(A2, pi_read(PHYS(A0, A1))); RET(0); }
void hle_osEPiWriteIo(uint8_t *rdram, recomp_context *ctx) { pi_write(PHYS(A0, A1), A2); RET(0); }
void hle_osEPiRawReadIo(uint8_t *rdram, recomp_context *ctx) { hle_osEPiReadIo(rdram, ctx); }
void hle_osEPiRawWriteIo(uint8_t *rdram, recomp_context *ctx) { hle_osEPiWriteIo(rdram, ctx); }
/* osEPiRawStartDma(handle, dir, dev, dram, size) */
void hle_osEPiRawStartDma(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t p = PHYS(A0, A2);
    if (IS_FLASH(p)) hh_flash_dma((int32_t)A1, p - 0x08000000u, A3, STK(16));
    else hh_pi_dma(NULL, (int32_t)A1, p, A3, STK(16), NULL);
    RET(0);
}
/* osEPiStartDma(handle, mb, dir): the request is in mb (OSIoMesg: retQueue 4, dramAddr 8, devAddr 12, size 16) */
void hle_osEPiStartDma(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t mb = A1, p = PHYS(A0, hh_rd32(mb + 12)), mq = hh_rd32(mb + 4);
    if (IS_FLASH(p)) {
        hh_flash_dma((int32_t)A2, p - 0x08000000u, hh_rd32(mb + 8), hh_rd32(mb + 16));
        if (mq != 0) osSendMesg(PTR(mq), PTR(mb), 0 /* OS_MESG_NOBLOCK */);
        RET(0);
        return;
    }
    RET(hh_pi_dma(PTR(mb), (int32_t)A2, p, hh_rd32(mb + 8), hh_rd32(mb + 16), PTR(mq)));
}

/* ---- the compiler's 64-bit integer <-> floating point helpers: a 64-bit value is in a0:a1 or v0:v1 --------------- */
#define ARG64 ((uint64_t)A0 << 32 | A1)
static void ret64(recomp_context *ctx, uint64_t v)
{
    ctx->r2 = (gpr)(int64_t)(int32_t)(uint32_t)(v >> 32);
    ctx->r3 = (gpr)(int64_t)(int32_t)(uint32_t)v;
}
static uint64_t to_ull(double v) { return v >= 0.0 && v < 18446744073709551616.0 ? (uint64_t)v : ~(uint64_t)0; }
static uint64_t to_ll(double v)
{
    return v >= -9223372036854775808.0 && v < 9223372036854775808.0 ? (uint64_t)(int64_t)v : 0x7FFFFFFFFFFFFFFFull;
}
void hle_d_to_ll(uint8_t *rdram, recomp_context *ctx) { ret64(ctx, to_ll(ctx->f12.d)); }
void hle_f_to_ll(uint8_t *rdram, recomp_context *ctx) { ret64(ctx, to_ll(ctx->f12.fl)); }
void hle_d_to_ull(uint8_t *rdram, recomp_context *ctx) { ret64(ctx, to_ull(ctx->f12.d)); }
void hle_f_to_ull(uint8_t *rdram, recomp_context *ctx) { ret64(ctx, to_ull(ctx->f12.fl)); }
void hle_ll_to_d(uint8_t *rdram, recomp_context *ctx) { ctx->f0.d = (double)(int64_t)ARG64; }
void hle_ll_to_f(uint8_t *rdram, recomp_context *ctx) { ctx->f0.fl = (float)(int64_t)ARG64; }
void hle_ull_to_d(uint8_t *rdram, recomp_context *ctx) { ctx->f0.d = (double)ARG64; }
void hle_ull_to_f(uint8_t *rdram, recomp_context *ctx) { ctx->f0.fl = (float)ARG64; }

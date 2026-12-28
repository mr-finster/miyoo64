/* hh_sc64.c: what StarCraft 64 asks of the handheld runtime beyond the shared libultra layer in hh_recomp.c:
 *
 *  - the recipe's hooks (StarCraft64-recomp's sc64.toml): the idle loop's and the busy-wait loops' poll points, where a
 *    coroutine thread must hand the CPU over (on the N64 an interrupt cut in), and the desktop UI's observers (mouse and
 *    HUD feedback there; here the HUD's are the button pictures, hh_icons.c, and the rest nothing);
 *  - the libultra calls the shared layer does not have: the save chip through the raw PI calls (hh_flash.c), the
 *    scanline, the memory size, and no Rumble Pak or Controller Pak;
 *  - the shared runtime's game hooks (no static texture region, no stage number, test switches).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp.h"
#include "sc64_hle.h"
#include "hh_xram.h"

#define A0 ((uint32_t)ctx->r4)
#define A1 ((uint32_t)ctx->r5)
#define A2 ((uint32_t)ctx->r6)
#define A3 ((uint32_t)ctx->r7)
#define STK(o) ((uint32_t)hh_rd32((uint32_t)ctx->r29 + (o)))
#define RET(v) (ctx->r2 = (gpr)(int64_t)(int32_t)(v))

void hh_fatal(const char *fmt, ...) __attribute__((noreturn));
void hhSpinWait(void);
uint64_t osGetTime(void);
int32_t hh_pi_dma(void *mb, int32_t dir, uint32_t devAddr, uint32_t dram, uint32_t size, void *mq);
uint32_t hh_flash_pio_read(uint32_t dev);
void hh_flash_pio_write(uint32_t dev, uint32_t v);
void hh_flash_dma(int write, uint32_t dev, uint32_t dram, uint32_t size);
int hh_flash_addr(uint32_t dev);
extern uint8_t *hh_rom;
extern uint32_t hh_rom_size;

/* ---- the shared runtime's game hooks ------------------------------------------------------------------------------ */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1]; /* gfx_pc.c: no texture lives in the executable */
int32_t hh_bk_map(void) { return 0; }
void hh_heap_check(void) {}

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

/* ---- the recipe's hooks ------------------------------------------------------------------------------------------- */
/* the priority-zero idle loop: wait for the next event (a retrace, a task done, a message from the host) */
void sc64_idle_poll(uint8_t *rdram) { (void)rdram; hhSpinWait(); }
/* a loop that polls a device or a counter: let the other threads and the kernel run */
void sc64_guest_poll(uint8_t *rdram) { (void)rdram; hhSpinWait(); }

void sc64_ui_font(uint8_t *r, recomp_context *c, unsigned k) { (void)r; (void)c; (void)k; }
void sc64_ui_blit(uint8_t *r, recomp_context *c) { (void)r; (void)c; }
void sc64_ui_briefing(uint8_t *r, recomp_context *c, unsigned k) { (void)r; (void)c; (void)k; }
void sc64_ui_main(uint8_t *r, recomp_context *c, unsigned k) { (void)r; (void)c; (void)k; }
void sc64_ui_pick(uint8_t *r, recomp_context *c, unsigned k) { (void)r; (void)c; (void)k; }

/* ---- memory, CPU registers, TLB ------------------------------------------------------------------------------------ */
void hle_osGetMemSize(uint8_t *rdram, recomp_context *ctx) { RET(0x800000); } /* 8 MB: the Expansion Pak is in */
void hle___rmonPanic(uint8_t *rdram, recomp_context *ctx) { hh_fatal("the game panicked (__rmonPanic), ra %08X", (unsigned)ctx->r31); }
void hle_osUnmapTLBAll(uint8_t *rdram, recomp_context *ctx) {}
void hle_osMapTLBRdb(uint8_t *rdram, recomp_context *ctx) {}
void hle___osProbeTLB(uint8_t *rdram, recomp_context *ctx) { RET(-1); }
void hle___osGetSR(uint8_t *rdram, recomp_context *ctx) { RET(ctx->status_reg); }
void hle___osSetSR(uint8_t *rdram, recomp_context *ctx) { ctx->status_reg = A0; }
void hle___osGetCause(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle___osSetFpcCsr(uint8_t *rdram, recomp_context *ctx) { RET(0x01000800); }
void hle___osSetCompare(uint8_t *rdram, recomp_context *ctx) {}
void hle___osSetGlobalIntMask(uint8_t *rdram, recomp_context *ctx) {}
void hle___osResetGlobalIntMask(uint8_t *rdram, recomp_context *ctx) {}

/* ---- video: the scanline from the time within the 60 Hz field (525 lines, the parity bit clear) ------------------- */
void hle_osViGetCurrentLine(uint8_t *rdram, recomp_context *ctx)
{
    const uint64_t t = osGetTime(); /* CPU counter ticks: 46.875 MHz */
    const uint64_t field = 46875000ull / 60ull;
    RET((uint32_t)(((t % field) * 525ull / field) & ~1ull));
}

/* ---- RSP: the tasks run on the CPU (osSpTaskStartGo), so the raw SP calls have nothing to do ---------------------- */
void hle___osSpSetStatus(uint8_t *rdram, recomp_context *ctx) {}
void hle___osSpSetPc(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle___osSpRawStartDma(uint8_t *rdram, recomp_context *ctx) { RET(0); }
void hle___osSpDeviceBusy(uint8_t *rdram, recomp_context *ctx) { RET(0); }
/* the AI FIFO: full (bit 31) / busy (bit 30). A poll that finds it full hands the CPU over first (time runs on). */
int hh_ai_fifo_full(void);
int hh_ai_busy(void);
static uint32_t ai_status(void)
{
    if (hh_ai_fifo_full()) {
        hhSpinWait();
        if (hh_ai_fifo_full()) return 0xC0000000u;
    }
    return hh_ai_busy() ? 0x40000000u : 0;
}
uint32_t hh_sc64_ai_status(void) { return ai_status(); }
void hle___osAiDeviceBusy(uint8_t *rdram, recomp_context *ctx) { RET(ai_status() >> 31); }
void hle___osSiDeviceBusy(uint8_t *rdram, recomp_context *ctx) { RET(0); }

/* ---- cartridge: ROM reads and the FlashRAM through the raw PI calls ----------------------------------------------- */
#define HH_PI_CMDQ 0x80000280u /* low RAM nothing uses: the queue osPiGetCmdQueue hands out (DMAs finish at once) */
void hle_osPiGetCmdQueue(uint8_t *rdram, recomp_context *ctx) { RET(HH_PI_CMDQ); }

static uint32_t rom_word(uint32_t dev)
{
    const uint32_t off = dev & 0x0FFFFFFCu;
    const uint8_t *p = hh_rom + off;
    if (off + 4 > hh_rom_size) return 0;
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int32_t pio_read(uint32_t dev, uint32_t dst)
{
    hh_wr32(dst, hh_flash_addr(dev) ? hh_flash_pio_read(dev) : rom_word(dev));
    return 0;
}
static int32_t pio_write(uint32_t dev, uint32_t v)
{
    if (!hh_flash_addr(dev))
        hh_fatal("PI write %08X to the cartridge at %08X", (unsigned)v, (unsigned)dev);
    hh_flash_pio_write(dev, v);
    return 0;
}
/* a raw DMA (direction 0: cartridge -> RAM) */
static int32_t raw_dma(int32_t dir, uint32_t dev, uint32_t dram, uint32_t size)
{
    if (hh_flash_addr(dev)) {
        hh_flash_dma(dir != 0, dev, dram, size);
        return 0;
    }
    if (dir != 0)
        hh_fatal("PI DMA write to the cartridge at %08X", (unsigned)dev);
    return hh_pi_dma(NULL, 0, dev, dram, size, NULL);
}

/* osEPiReadIo(handle, devAddr, *data) / osEPiWriteIo(handle, devAddr, data): devAddr is from the handle's base */
void hle_osEPiReadIo(uint8_t *rdram, recomp_context *ctx) { RET(pio_read(hh_rd32(A0 + 12) | A1, A2)); }
void hle_osEPiWriteIo(uint8_t *rdram, recomp_context *ctx) { RET(pio_write(hh_rd32(A0 + 12) | A1, A2)); }
void hle___osEPiRawReadIo(uint8_t *rdram, recomp_context *ctx) { RET(pio_read(hh_rd32(A0 + 12) | A1, A2)); }
void hle___osEPiRawWriteIo(uint8_t *rdram, recomp_context *ctx) { RET(pio_write(hh_rd32(A0 + 12) | A1, A2)); }
/* __osPiRawStartDma(direction, devAddr, dramAddr, size): devAddr is physical */
void hle___osPiRawStartDma(uint8_t *rdram, recomp_context *ctx) { RET(raw_dma((int32_t)A0, A1, A2, A3)); }
/* __osEPiRawStartDma(handle, direction, devAddr, dramAddr, size) */
void hle___osEPiRawStartDma(uint8_t *rdram, recomp_context *ctx) { RET(raw_dma((int32_t)A1, hh_rd32(A0 + 12) | A2, A3, STK(16))); }

/* ---- no Rumble Pak, no Controller Pak (PFS_ERR_NOPACK = 1) -------------------------------------------------------- */
void hle_osMotorInit(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle___osMotorAccess(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle___osPfsGetStatus(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle___osContRamRead(uint8_t *rdram, recomp_context *ctx) { RET(1); }
void hle___osContRamWrite(uint8_t *rdram, recomp_context *ctx) { RET(1); }

/* hh_k64.c: what the shared runtime asks of the game (Kirby 64): no static texture region (every texture is in N64
 * RAM), the stage number for the log lines, test switches, the AI length the audio thread reads. */
#include <stdint.h>
#include <stdlib.h>
#include "recomp.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE */

/* gfx_pc.c's static-texel test: empty ranges (no texture lives in the executable) */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];

int32_t hh_bk_map(void) { return 0; } /* the "stage" in PERF/STALL/HITCH lines: none yet */
void hh_heap_check(void) {}

/* a test switch read once per name (cached by the literal's address) */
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

/* auThreadMain reads AI_LEN_REG itself (0x80020140, 0x80020808): 18 bits, 8-byte units */
gpr hh_k64_ai_len(void)
{
    extern uint32_t osAiGetLength(void);
    return (gpr)(osAiGetLength() & 0x3FFF8u);
}

/* ---- cartridge SRAM (32 KB at 0x08000000): sram_init's PI handle; kept in <save dir>/sram.bin ------------------- */
#include <stdio.h>
#include <string.h>
#include "hh_xram.h"
#define K64_SRAM_SIZE 0x8000u
/* the save file: never rolled back by a state, as eeprom.bin */
static uint8_t sSram[K64_SRAM_SIZE] SAVESTATE_EXCLUDE;
static int sSramReady SAVESTATE_EXCLUDE;

static void sram_path(char *b, size_t n, const char *suffix)
{
    extern const char *hh_plat_save_dir(void);
    snprintf(b, n, "%s/sram.bin%s", hh_plat_save_dir(), suffix);
}

int32_t hh_k64_sram_dma(uint32_t mb, int32_t dir, uint32_t off, uint32_t dram, uint32_t size, uint32_t mq)
{
    extern int32_t osSendMesg(void *mq, void *msg, int32_t flag);
    char path[600], tmp[600];
    FILE *f;
    if (!sSramReady) {
        sSramReady = 1;
        sram_path(path, sizeof(path), "");
        if ((f = fopen(path, "rb")) != NULL) {
            if (fread(sSram, 1, sizeof(sSram), f) != sizeof(sSram))
                fprintf(stderr, "sram: %s is short\n", path);
            fclose(f);
        }
    }
    if (off <= K64_SRAM_SIZE && size <= K64_SRAM_SIZE - off) {
        if (dir == 0) { /* OS_READ */
            hh_xram_put(dram, sSram + off, size);
        } else {
            hh_xram_get(sSram + off, dram, size);
            sram_path(path, sizeof(path), "");
            sram_path(tmp, sizeof(tmp), ".new");
            f = fopen(tmp, "wb");
            if (f == NULL || fwrite(sSram, 1, sizeof(sSram), f) != sizeof(sSram) || fclose(f) != 0 || rename(tmp, path) != 0)
                fprintf(stderr, "sram: cannot write %s\n", path);
        }
    } else {
        fprintf(stderr, "sram: %06X+%X is past its end\n", (unsigned)off, (unsigned)size);
    }
    if (mq != 0)
        osSendMesg((void *)(uintptr_t)mq, (void *)(uintptr_t)mb, 0);
    return 0;
}

/* fatal_printf(fmt, ...): the game found an error and stops for good (its fault screen): say what it was in the log */
void hh_k64_fatal_printf(recomp_context *ctx)
{
    char fmt[256], str[128];
    uint32_t a = (uint32_t)ctx->r4, s = (uint32_t)ctx->r5;
    int i;
    for (i = 0; i < 255 && (fmt[i] = (char)hh_rd8(a + i)) != 0; i++) {}
    fmt[i] = 0;
    str[0] = 0;
    if (s >= HH_RDRAM && s < HH_RDRAM + HH_RDRAM_SIZE - 128) {
        for (i = 0; i < 127 && (str[i] = (char)hh_rd8(s + i)) != 0; i++) {}
        str[i] = 0;
    }
    fprintf(stderr, "GAME ERROR: \"%s\" (%08X \"%.60s\", %08X, %08X) from %08X\n", fmt, (unsigned)s, str, (unsigned)ctx->r6,
            (unsigned)ctx->r7, (unsigned)ctx->r31);
}

/* scExecuteTask, about to swap to the framebuffer in a0 (-1: the next one): what scHandleDPTaskDone does before its swap */
void hh_k64_post_process(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t fn = *(volatile uint32_t *)(uintptr_t)0x80048CE4u; /* scPostProcessFunc */
    recomp_context c;
    if (fn == 0)
        return;
    c = *ctx; /* the function's own registers: the caller's stay as they are */
    c.f_odd = &c.f0.u32h;
    if ((int32_t)c.r4 == -1)
        c.r4 = (gpr)(int64_t)(int32_t)*(volatile uint32_t *)(uintptr_t)0x80048C5Cu; /* scNextFrameBuffer */
    get_function((int32_t)fn)(rdram, &c);
}

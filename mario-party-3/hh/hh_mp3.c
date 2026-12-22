/* hh_mp3.c: what the shared runtime asks of the game (Mario Party 3): no static texture region (every texture is in N64
 * RAM), the stage number for the log lines, test switches, and the game's own replaced calls: the EEPROM (16 Kbit,
 * <save dir>/eeprom.bin, hh_hw.c), the Rumble Pak (none: the game is told no pak is there), the debugger detection at
 * boot (none), and the PI's EPi requests. The process scheduler's setjmp/longjmp are hh_jmp.c's. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include "hh_xram.h"
#include "savestate.h"

const char *hh_plat_save_dir(void);

/* gfx_pc.c's static-texel test: empty ranges (no texture lives in the executable) */
char _ftext[1], _fbss[1], __assets_start[1], __assets_end[1];

/* the "stage" in PERF/STALL/HITCH lines (the BK port's map): none yet */
int32_t hh_bk_map(void) { return 0; }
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

/* ---- the game's replaced calls ---------------------------------------------------------------------------- */
#include "recomp.h"
#define A0 ((uint32_t)ctx->r4)
#define A1 ((uint32_t)ctx->r5)
#define A2 ((uint32_t)ctx->r6)
#define A3 ((uint32_t)ctx->r7)
#define RET(v) (ctx->r2 = (gpr)(int64_t)(int32_t)(v))
#define PFS_ERR_NOPACK 1
int32_t hh_pi_dma(void *mb, int32_t dir, uint32_t devAddr, uint32_t dram, uint32_t size, void *mq);
int32_t hh_eeprom_rw(int write, uint32_t block, uint32_t buf, int32_t n);

/* no Controller Pak (the shared runtime's pak calls, unused by this game) */
int hh_cont_pak_present = 0;
int32_t hh_pak_status(uint32_t channel) { (void)channel; return PFS_ERR_NOPACK; }
int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf) { (void)channel; (void)page; (void)buf; return PFS_ERR_NOPACK; }
int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf) { (void)channel; (void)page; (void)buf; return PFS_ERR_NOPACK; }

/* osInitialize's look for a development board (the IS-Viewer, KMC, MSP): there is none */
void hle___osInitialize_autodetect(uint8_t *rdram, recomp_context *ctx) { (void)rdram; (void)ctx; }

/* osEPiStartDma(handle, mb, direction): the request is in mb (OSIoMesg: retQueue at 4, dramAddr 8, devAddr 12,
 * size 16) */
void hle_osEPiStartDma(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t mb = A1;
    (void)rdram;
    RET(hh_pi_dma((void *)(uintptr_t)mb, (int32_t)A2, hh_rd32(mb + 12), hh_rd32(mb + 8), hh_rd32(mb + 16),
                  (void *)(uintptr_t)hh_rd32(mb + 4)));
}

/* EEPROM 16 Kbit: osEepromProbe -> EEPROM_TYPE_16K; reads and writes of 8-byte blocks */
void hle_osEepromProbe(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(2); }
void hle_osEepromRead(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(hh_eeprom_rw(0, A1 & 0xFF, A2, 8)); }
void hle_osEepromWrite(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(hh_eeprom_rw(1, A1 & 0xFF, A2, 8)); }
void hle_osEepromLongRead(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(hh_eeprom_rw(0, A1 & 0xFF, A2, (int32_t)A3)); }
void hle_osEepromLongWrite(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(hh_eeprom_rw(1, A1 & 0xFF, A2, (int32_t)A3)); }

/* the Rumble Pak: none in the port (osMotorInit says so; the game then never starts the motor) */
void hle_osMotorInit(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(PFS_ERR_NOPACK); }
void hle___osMotorAccess(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(PFS_ERR_NOPACK); }

/* the graphics task code's __osSpSetPc(0) wrapper: the RSP is the runtime's, nothing to set */
void hle_mp3_sp_set_pc0(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(0); }

/* every retrace (hh_hw.c): the test pokes and watches */
void hh_game_vi(unsigned vicount)
{
    static int nw SAVESTATE_EXCLUDE = -1;
    static uint32_t wa[8] SAVESTATE_EXCLUDE;
    static const char *poke SAVESTATE_EXCLUDE = (const char *)-1;
    if (poke == (const char *)-1)
        poke = getenv(HH_ENV("POKE")); /* MP3_POKE=<vi>:<hex addr>|<hex bits> (OR) or <vi>:<hex addr>=<hex word>,...: tests */
    while (poke != NULL && *poke) {
        char *end;
        unsigned long v = strtoul(poke, &end, 10);
        uint32_t a, bits;
        if (*end != ':' || v > vicount)
            break;
        a = (uint32_t)strtoul(end + 1, &end, 16);
        {
            const char op = *end;
            bits = op == '|' || op == '=' ? (uint32_t)strtoul(end + 1, &end, 16) : 0;
            hh_wr32(a, op == '=' ? bits : hh_rd32(a) | bits);
            printf("poke vi %u: %08X %c= %08X\n", vicount, (unsigned)a, op == '=' ? ' ' : '|', (unsigned)bits);
        }
        poke = *end == ',' ? end + 1 : NULL;
    }
    { /* MP3_MGLIST=<n>,<n>,... (tests, as tools/m64ref_mp3.c's M64REF_MGLIST on mupen64plus): the minigames the game
       * plays, in this order within each kind. The board leaves its pick (1-based, the minigame table at 0x800A6D40,
       * 20 bytes each, the kind in byte 4: 0 4-player, 1 2-vs-2, 2 1-vs-3, 3 battle, 4 duel, 5 item, 6 Game Guy) in the
       * byte at 0x800CD068, and the rules screen (overlay 0x70: the current overlay's word at 0x800CE200) reads it at
       * its start. A new pick is replaced by the list's next minigame of the same kind (another kind's teams crash
       * the minigame), which is used up when the rules screen comes. */
        static int sN SAVESTATE_EXCLUDE = -1;
        static uint8_t sList[64] SAVESTATE_EXCLUDE, sUsed[64] SAVESTATE_EXCLUDE;
        static uint32_t sLast SAVESTATE_EXCLUDE;
        static uint8_t sSeen SAVESTATE_EXCLUDE;
        if (sN < 0) {
            const char *e = getenv(HH_ENV("MGLIST"));
            sN = 0;
            while (e && *e && sN < 64) {
                char *end;
                sList[sN++] = (uint8_t)strtoul(e, &end, 10);
                e = *end == ',' ? end + 1 : "";
            }
        }
        if (sN > 0) {
            const uint32_t cur = hh_rd32(0x800CE200);
            const uint8_t v = hh_rd8(0x800CD068);
#define MG_KIND(n) hh_rd8(0x800A6D44 + ((uint32_t)(n) - 1) * 20)
            if (cur == 0x70 && sLast != 0x70) {
                int i;
                printf("mglist vi %u: minigame %u\n", vicount, (unsigned)v);
                for (i = 0; i < sN; i++)
                    if (!sUsed[i] && sList[i] == v) { sUsed[i] = 1; break; }
            } else if (cur != 0x70 && v >= 1 && v <= 72) {
                /* a pick already played comes back outside a minigame (free play's "again", the board): the next */
                int i, used = 0;
                for (i = 0; i < sN; i++)
                    if (sUsed[i] && sList[i] == v) used = 1;
                if (v == sSeen && !(used && cur >= 0x47 && cur != 0x71))
                    goto mg_done;
                sSeen = v;
                for (i = 0; i < sN; i++)
                    if (!sUsed[i] && sList[i] >= 1 && sList[i] <= 72 && MG_KIND(sList[i]) == MG_KIND(v)) {
                        hh_wr8(0x800CD068, sList[i]);
                        sSeen = sList[i];
                        break;
                    }
            }
mg_done:
#undef MG_KIND
            sLast = cur;
        }
    }
    { /* MP3_FORCE=<hex addr>=<hex byte>@<hex addr>=<hex word>;... (tests, M64REF_FORCE on mupen64plus): that byte of
       * N64 RAM is written each retrace while the word holds the value, e.g. the board the Battle Royal setup picks
       * (0x800CD059, 0-5) while the setup (overlay 0x78) runs: 800CD059=1@800CE200=78 */
        static int nf SAVESTATE_EXCLUDE = -1;
        static uint32_t fa[8] SAVESTATE_EXCLUDE, fv[8] SAVESTATE_EXCLUDE, ca[8] SAVESTATE_EXCLUDE, cv[8] SAVESTATE_EXCLUDE;
        int i;
        if (nf < 0) {
            const char *e = getenv(HH_ENV("FORCE"));
            nf = 0;
            while (e && *e && nf < 8) {
                char *end;
                fa[nf] = (uint32_t)strtoul(e, &end, 16);
                if (*end != '=') break;
                fv[nf] = (uint32_t)strtoul(end + 1, &end, 16);
                if (*end != '@') break;
                ca[nf] = (uint32_t)strtoul(end + 1, &end, 16);
                if (*end != '=') break;
                cv[nf++] = (uint32_t)strtoul(end + 1, &end, 16);
                e = *end == ';' ? end + 1 : "";
            }
        }
        for (i = 0; i < nf; i++)
            if (hh_rd32(ca[i]) == cv[i])
                hh_wr8(fa[i], (uint8_t)fv[i]);
    }
    if (nw < 0) { /* MP3_WATCH=<hex addr>,...: those words of N64 RAM each retrace (tests) */
        const char *e = getenv(HH_ENV("WATCH"));
        nw = 0;
        while (e && *e && nw < 8) {
            char *end;
            wa[nw++] = (uint32_t)strtoul(e, &end, 16);
            e = *end == ',' ? end + 1 : end;
            if (end == e && *e != 0) break;
        }
    }
    if (nw > 0) {
        int i;
        printf("watch vi %u:", vicount);
        for (i = 0; i < nw; i++)
            printf(" %08X", (unsigned)hh_rd32(wa[i]));
        printf("\n");
    }
}

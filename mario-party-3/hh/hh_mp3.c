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

/* The board's camera (gfx_pc.c gfx_board_cam), only read: its magnification, and the sheet's scroll in quarter pixels
 * (x, y), both floats the game moves each picture. The board code is one of two overlays at 0x800D6B70: ROM 0xEA790 the
 * party boards, 0xBE940 the duel boards. 0: no board on the screen, or one made smaller
 * (the whole-board view); 1 a party board, 2 a duel board. */
#include "hh_ovl.h"
int hh_mp3_board_cam(float *z, float *fx, float *fy)
{
    union { uint32_t u; float f; } a, b, c;
    #ifdef MP3_PAL
    const int i = hh_ovl_live_at(0x800D69F0u);
#else
    const int i = hh_ovl_live_at(0x800D6B70u);
#endif
    uint32_t za, sa;
    int kind = 1;
    if (i < 0) return 0;
    switch (hh_ovl_table[i].rom) {
#ifdef MP3_PAL
        case 0x0EA6B0u: za = 0x80101120u; sa = 0x801048C8u; break;
        case 0x0BE710u: za = 0x80100FD0u; sa = 0x80104818u; kind = 2; break;
#else
        case 0x0EA790u: za = 0x80101250u; sa = 0x801049F8u; break;
        case 0x0BE940u: za = 0x80101000u; sa = 0x80104848u; kind = 2; break;
#endif
        default: return 0;
    }
    a.u = hh_rd32(za); b.u = hh_rd32(sa); c.u = hh_rd32(sa + 4);
    if (!(a.f >= 1.0f && a.f < 8.0f) || !(b.f > -30000.0f && b.f < 30000.0f) || !(c.f > -30000.0f && c.f < 30000.0f)) return 0;
    *z = a.f; *fx = b.f; *fy = c.f;
    return kind;
}

/* the graphics task code's __osSpSetPc(0) wrapper: the RSP is the runtime's, nothing to set */
void hle_mp3_sp_set_pc0(uint8_t *rdram, recomp_context *ctx) { (void)rdram; RET(0); }

/* PICS: one line per scene and per ~10 s of it, for the device's console.log. The PERF line counts graphics tasks, and
 * this game draws a picture in two to six of them, so its fps and its ms say nothing about the game's speed. Here a
 * picture is a new buffer shown by the VI. Per picture: "work" = the host time between two pictures that was not slept
 * (drawing, the game's code, sound), with the 95th and the worst; "draw", "game", "sound+vi" its parts; "steps" how many
 * retraces the pictures stayed (2 = 30 a second, the game's rate; 3 and more: late, that is the lag). "ovl" is the
 * game's overlay in hex, "mg" the minigame with that overlay (its number in the ROM's table, STATUS.md has the names). */
#include "hh_os.h"
void __attribute__((noinline)) hh_pic_mark(unsigned vicount, unsigned ovl) { __asm__ volatile("" :: "r"(vicount), "r"(ovl)); } /* tests: qemu's plugin counts from one to the next */
void hh_pic_retrace(unsigned vicount, int new_frame)
{
    enum { NB = 64 };
    static uint32_t a0[HH_ACCT_N] SAVESTATE_EXCLUDE, ovl SAVESTATE_EXCLUDE = ~0u, v0 SAVESTATE_EXCLUDE, vl SAVESTATE_EXCLUDE;
    static uint32_t n SAVESTATE_EXCLUDE, hist[NB] SAVESTATE_EXCLUDE, steps[5] SAVESTATE_EXCLUDE, mx SAVESTATE_EXCLUDE;
    static uint64_t sum[4] SAVESTATE_EXCLUDE;
    static uint32_t p0 SAVESTATE_EXCLUDE;
    static uint64_t r0 SAVESTATE_EXCLUDE;
    extern uint64_t hh_render_us_total;
    extern uint32_t gfx_presents;
    static int log SAVESTATE_EXCLUDE = -1;
    uint32_t cur, d[HH_ACCT_N];
    int i;
    if (!new_frame) return;
    { extern void hh_mp3_flip(unsigned vicount); hh_mp3_flip(vicount); }
    cur = hh_rd32(MP3_OVERLAY);
    hh_pic_mark(vicount, cur);
    if (log < 0) log = getenv(HH_ENV("PICLOG")) ? atoi(getenv(HH_ENV("PICLOG"))) : 1; /* 0 off, 2 also each picture */
    if (log == 2) printf("MARK %u %02X\n", vicount, (unsigned)cur);
    if (!log) return;
    for (i = 0; i < HH_ACCT_N; i++) { d[i] = hh_os_acct_us[i] - a0[i]; a0[i] = hh_os_acct_us[i]; }
    if (vicount < vl || vicount - vl > MP3_HZ) {
        /* State load or pause. Do not mix samples from two timelines. */
        vl = v0 = vicount;
        p0 = gfx_presents;
        r0 = hh_render_us_total;
        n = mx = 0;
        memset(hist, 0, sizeof hist); memset(steps, 0, sizeof steps); memset(sum, 0, sizeof sum);
        return;
    }
    if (cur != ovl || vicount - v0 >= 10 * MP3_HZ) {
        if (n >= 15) {
            uint32_t c = 0;
            for (i = 0; i < NB - 1 && (c += hist[i]) * 100 < n * 95; i++) {}
            printf("PICS ovl %02X mg %u vi %u-%u | %.1f pictures/s | work %.1f ms, 95%% under %d, worst %.1f | draw %.1f game %.1f sound+vi %.1f"
                   " | steps 1:%u 2:%u 3:%u 4:%u 5+:%u | shown %u\n", (unsigned)ovl, ovl <= 0x40 ? (unsigned)ovl : ovl <= 0x46 ? (unsigned)ovl + 1 : 0, (unsigned)v0, (unsigned)vl,
                   (double)MP3_HZ * n / (vl > v0 ? vl - v0 : 1), sum[0] / 1000.0 / n, i + 1, mx / 1000.0, sum[1] / 1000.0 / n, sum[2] / 1000.0 / n,
                   sum[3] / 1000.0 / n, (unsigned)steps[0], (unsigned)steps[1], (unsigned)steps[2], (unsigned)steps[3], (unsigned)steps[4], (unsigned)(gfx_presents - p0));
        }
        p0 = gfx_presents;
        ovl = cur; v0 = vl; n = mx = 0;
        memset(hist, 0, sizeof hist); memset(steps, 0, sizeof steps); memset(sum, 0, sizeof sum);
    }
    {
        const uint32_t st = vicount - vl, draw = (uint32_t)(hh_render_us_total - r0);
        uint32_t game = 0, work, rest;
        r0 = hh_render_us_total;
        for (i = 0; i < 8; i++) game += d[i];
        work = game + d[HH_ACCT_DRAW] + d[HH_ACCT_SERVICE];
        rest = work > game + draw ? work - game - draw : 0;
        if (log == 2) printf("PIC vi %u ovl %02X work %u draw %u game %u svc %u step %u\n", vicount, (unsigned)cur, (unsigned)work, (unsigned)draw, (unsigned)game, (unsigned)rest, (unsigned)st);
        vl = vicount; n++;
        sum[0] += work; sum[1] += draw; sum[2] += game; sum[3] += rest;
        if (work > mx) mx = work;
        hist[work / 1000 < NB - 1 ? work / 1000 : NB - 1]++;
        steps[st <= 1 ? 0 : st >= 5 ? 4 : st - 1]++;
    }
}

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
#ifdef MP3_PAL
    enum { MG_RULES = 0x71, MG_RESULTS = 0x72 };
#else
    enum { MG_RULES = 0x70, MG_RESULTS = 0x71 };
#endif
    { /* MP3_MGLIST=<n>,<n>,... (tests, as tools/m64ref_mp3.c's M64REF_MGLIST on mupen64plus): the minigames the game
       * plays, in this order within each kind. The board leaves its pick (1-based, the minigame table at MP3_MG_KIND - 4,
       * 20 bytes each, the kind in byte 4: 0 4-player, 1 2-vs-2, 2 1-vs-3, 3 battle, 4 duel, 5 item, 6 Game Guy) in the
       * byte at MP3_MG_INDEX, and the rules screen reads it at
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
            const uint32_t cur = hh_rd32(MP3_OVERLAY);
            const uint8_t v = hh_rd8(MP3_MG_INDEX);
#define MG_KIND(n) hh_rd8(MP3_MG_KIND + ((uint32_t)(n) - 1) * 20)
            if (cur == MG_RULES && sLast != MG_RULES) {
                int i;
                printf("mglist vi %u: minigame %u\n", vicount, (unsigned)v);
                for (i = 0; i < sN; i++)
                    if (!sUsed[i] && sList[i] == v) { sUsed[i] = 1; break; }
            } else if (cur != MG_RULES && v >= 1 && v <= 72) {
                /* a pick already played comes back outside a minigame (free play's "again", the board): the next */
                int i, used = 0;
                for (i = 0; i < sN; i++)
                    if (sUsed[i] && sList[i] == v) used = 1;
                if (v == sSeen && !(used && cur >= 0x47 && cur != MG_RESULTS))
                    goto mg_done;
                sSeen = v;
                for (i = 0; i < sN; i++)
                    if (!sUsed[i] && sList[i] >= 1 && sList[i] <= 72 && MG_KIND(sList[i]) == MG_KIND(v)) {
                        hh_wr8(MP3_MG_INDEX, sList[i]);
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
       * (0x800CD059, 0-5) while the setup (overlay 0x78) runs: 800CD059=1@800CE200=78 (US),
       * 800CCED9=1@800CE080=78 (EU) */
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

/* ---- 60 pictures a second (gfx/hh_between.h) ----------------------------------------------------------------
 * The game's graphics thread (0x8000EBEC) begins a frame two retraces (0x800B19A0) after the last, at a retrace R. It takes the
 * frame's lists one by one from a queue as the game's own thread makes them, and has them drawn, all with the one task structure
 * at 0x800B1800. The new buffer is on the screen at R + 2, however soon it is ready. The picture halfway is drawn after the last
 * of the lists and goes up at R + 2, the frame's own at R + 3. */
#include "hh_between.h"
#ifdef MP3_PAL
#define TASK 0x800B1680u
#define TASK_FLAGS (TASK + 0x44u)
#define STUB 0x800CC210u
#define FRAME_STEP 0x800B1820u
#else
#define TASK 0x800B1800u
#define TASK_FLAGS 0x800B1844u /* 1: the frame's last */
#define STUB 0x800CC390u       /* what a task is given: the frame buffer's segment, and a branch to the list */
#define FRAME_STEP 0x800B19A0u
#endif
extern int hh_vi_black_game;
uint64_t hh_vi_host_ns(unsigned v);
uint64_t hh_host_ns(void);
uint32_t hh_mp3_own_us SAVESTATE_EXCLUDE;      /* what the frame's own picture took */
static unsigned sFlip SAVESTATE_EXCLUDE;       /* the retrace the last frame came to the screen, and this one began */
static uint32_t sGameUs SAVESTATE_EXCLUDE;     /* what a frame takes beside its drawing, of late */
static uint32_t sLists[32][2] SAVESTATE_EXCLUDE; /* the frame's lists so far, each with its microcode's data */
static uint32_t seg0 SAVESTATE_EXCLUDE;          /* their frame buffer */
static int sListN SAVESTATE_EXCLUDE = -1;      /* -1: not all of them were seen */

int hh_mp3_last(uint32_t task) { return task == TASK && (hh_rd32(TASK_FLAGS) & 1); }
void hh_mp3_frame_forget(void) { sListN = -1; }
/* A frame's last task: its lists, and the command that sets the frame buffer's segment. 0: not a frame's last; -1: some are not known */
int hh_mp3_frame(uint32_t task, const uint32_t (**list)[2], uint32_t *seg)
{
    int n;
    if (task != TASK) return 0;
    if (sListN >= 32 || (sListN > 0 && hh_rd32(STUB + 4) != seg0)) sListN = -1;
    if (sListN >= 0) { sLists[sListN][0] = hh_rd32(STUB + 12); sLists[sListN++][1] = hh_rd32(TASK + 0x18); }
    seg0 = hh_rd32(STUB + 4);
    if (!hh_mp3_last(task)) return 0;
    n = sListN; sListN = 0;
    *list = (const uint32_t (*)[2])sLists; seg[0] = hh_rd32(STUB); seg[1] = seg0;
    return n;
}
/* a new picture on the screen: the next frame's time begins */
void hh_mp3_flip(unsigned vicount)
{
    static uint32_t g0 SAVESTATE_EXCLUDE;
    uint32_t g = 0, d;
    int i;
    for (i = 0; i < 8; i++) g += hh_os_acct_us[i]; /* (the threads; the retraces and the sound mixed while it draws are not in it) */
    d = g - g0; g0 = g;
    sFlip = vicount;
    if (d < 40000) sGameUs = d > sGameUs ? (d > sGameUs + 1000 ? sGameUs + 1000 : d) : sGameUs - (sGameUs - d) / 8;
}
int hh_between_due(long *since, long *period)
{
    const uint64_t t = hh_vi_host_ns(sFlip);
    if (hh_rd32(FRAME_STEP) != 2 || hh_vi_black_game) return 0; /* 60 pictures of its own or no even step; a black screen */
    *since = t ? (long)((int64_t)(hh_host_ns() - t) / 1000) : -1;
    if (t && *since < (long)(hh_mp3_own_us + sGameUs)) *since = hh_mp3_own_us + sGameUs; /* some of the game's work is still to come */
    *period = MP3_HZ == 50 ? 40000 : 33366;
    return 1;
}
/* A list in the program's own data that only sets a mode, which many models call first, says nothing of which model it is: what
 * follows does. (By such a list a big gear was taken for a shadow that had just gone, and stood beside its place for a picture) */
static int between_fresh(uint32_t a)
{
    int i;
    if (a < 0x80090000u || a >= 0x800D0000u) return 0;
    for (i = 0; i < 32; i++) {
        const uint32_t op = hh_rd32(a + (uint32_t)i * 8) >> 24;
        if (op == 0xDFu) return 1;
        if (op == 0xDEu && between_fresh(hh_rd32(a + (uint32_t)i * 8 + 4))) continue;
        if ((op && op < 0xD7u) || op == 0xDAu || op == 0xDEu) return 0;
    }
    return 0;
}
struct hh_between_game hh_between_game = {
    .fresh = between_fresh,
    .far = 400.0f, .near = 60.0f, .deep = 0.25f, .twins = 0x400, .cut_far = 400.0f, .cut_turn = 0.94f,
    .behind = 0x40, .after = 1,
};

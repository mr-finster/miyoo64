/* hh_ys.c: what the shared runtime asks of the game (Yoshi's Story): no static texture region, no Controller Pak, the
 * EEPROM calls, the relocated overlays and the boot code's leftovers the game checks.
 *
 * The overlays: 304 pieces of code and data, each linked for an address of its own from 0x80400040 up, above the 4 MB
 * the game has. The game takes a block from its heap, reads the piece into it and moves its code there
 * (0x80081744, tools/ysrecomp/overlays.py). Here the piece goes to the address it was linked for (the port's N64 RAM is
 * 8 MB and the game sees 4), so nothing is moved and every overlay function has one address. The heap block is taken
 * all the same, so the heap is the N64's, and handed back when the game releases the piece by its address
 * (hh_ys_heap_ptr, hooked in front of the release). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp.h"
#include "hh_xram.h"
#include "savestate.h"

extern uint8_t *hh_rom;
extern uint32_t hh_rom_size;
extern unsigned int hh_vicount, hh_pollcount;
void hh_fatal(const char *fmt, ...) __attribute__((noreturn));
recomp_func_t *get_function(int32_t vram);
int32_t hh_eeprom_rw(int write, uint32_t block, uint32_t buf, int32_t n);
int32_t osAiSetNextBuffer(void *buf, uint32_t len);

#ifdef YS_PAL
/* The PAL thread calls its own VI mode wrapper before osViBlack. */
#define BOOT_WORD      0x801090E0u
#define HEAP_ALLOC     0x800650ECu
#define PER_PICTURE    0x800A8C90u
#define WAIT_VI        0x80075D88u
#define VI_QUEUE       0x8010AD70u
#define RECV_MSG       0x80082B90u
#define SHOW_QUEUE     0x8010ADB8u
#define SHOW_OFF       0x800A8C50u
#define SET_BLACK      0x80071F74u
#define BLACK_FLAG     0x800A8BE8u
#define SWAP_FB        0x8008B910u
#define SET_FB         0x80071850u
#define GET_FB         0x80091BD0u
#define FREE_RECORD    0x80071E0Cu
#define VI_NS 20000000ll
#else
#define BOOT_WORD      0x80108620u
#define HEAP_ALLOC     0x80064DD0u
#define PER_PICTURE    0x800A8520u
#define WAIT_VI        0x800756A8u
#define VI_QUEUE       0x8010A1B0u
#define RECV_MSG       0x800824B0u
#define SHOW_QUEUE     0x8010A1F8u
#define SHOW_OFF       0x800A84E0u
#define SET_BLACK      0x800867A0u
#define BLACK_FLAG     0x800A8488u
#define SWAP_FB        0x8008B230u
#define SET_FB         0x80071250u
#define GET_FB         0x800914F0u
#define FREE_RECORD    0x8007180Cu
#define VI_NS 16683333ll
#endif

#define A0 ((uint32_t)ctx->r4)
#define A1 ((uint32_t)ctx->r5)
#define A2 ((uint32_t)ctx->r6)
#define A3 ((uint32_t)ctx->r7)
#define RET(v) (ctx->r2 = (gpr)(int64_t)(int32_t)(v))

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

/* ---- no Controller Pak (the game keeps its saves on the cartridge; a pak could only be a Rumble Pak) ----------- */
int hh_cont_pak_present = 0; /* hh_hw.c */
uint32_t hh_pak_sp;
int32_t hh_pak_status(uint32_t channel) { return 1 /* PFS_ERR_NOPACK */; }
int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf) { return 1; }
int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf) { return 1; }

/* ---- EEPROM 16 Kbit ------------------------------------------------------------------------------------------- */
void hle_osEepromProbe(uint8_t *rdram, recomp_context *ctx) { RET(2 /* EEPROM_TYPE_16K */); }
void hle_osEepromRead(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(0, A1 & 0xFF, A2, 8)); }
void hle_osEepromWrite(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(1, A1 & 0xFF, A2, 8)); }

int32_t osGetThreadId(void *t);
void hle_osGetThreadId(uint8_t *rdram, recomp_context *ctx) { RET(osGetThreadId((void *)(uintptr_t)A0)); }

/* ---- the audio driver's own osAiSetNextBuffer (0x8000AD10: the library's, with its registers) ------------------- */
void hle_ys_ai_set_next(uint8_t *rdram, recomp_context *ctx)
{
    static FILE *f SAVESTATE_EXCLUDE; static int tried SAVESTATE_EXCLUDE; /* YS_AIDUMP=<file> (tests): the game's own audio as raw s16 stereo */
    if (!tried) { const char *e = getenv("YS_AIDUMP"); tried = 1; if (e) f = fopen(e, "wb"); }
    if (f) { uint32_t i; for (i = 0; i < A1; i += 4) { uint32_t w = hh_rd32(A0 + i); w = w >> 16 | w << 16; fwrite(&w, 4, 1, f); } }
    RET(osAiSetNextBuffer((void *)(uintptr_t)A0, A1));
}

/* ---- what the boot code leaves ---------------------------------------------------------------------------------
 * The game looks at three things to see that the right boot chip started it: two halfwords of the cartridge's own boot
 * code (0x8006F500 reads them through the PI), and the first words of the RSP's memories (hh_boot.c). */
void hle_ys_boot_word(uint8_t *rdram, recomp_context *ctx)
{
    const uint8_t *r = hh_rom + 0x458;
    hh_wr32(BOOT_WORD, (uint32_t)r[2] << 24 | (uint32_t)r[3] << 16 | (uint32_t)r[6] << 8 | r[7]);
}

/* ---- overlays --------------------------------------------------------------------------------------------------- */
#define OVL_LO 0x80400000u
#define OVL_HI 0x80800000u
#define OVL_N 400
static struct { uint32_t vram, block; } sOvl[OVL_N]; /* game state: part of a save state */
static int sOvlN;

/* 0x80081744(rom0, rom1, vram0, vram1): the piece's address, 0 with no room */
void hle_ys_ovl_load(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t r0 = A0, r1 = A1, v0 = A2, v1 = A3;
    uint32_t block, a;
    int i;
    static int log SAVESTATE_EXCLUDE = -1;
    ctx->r4 = (gpr)(int32_t)(v1 - v0);
    get_function((int32_t)HEAP_ALLOC)(rdram, ctx); /* the heap */
    block = (uint32_t)ctx->r2;
    if (log < 0) { const char *e = getenv(HH_ENV("OVLLOG")); log = e && e[0] == '1'; }
    if (log) printf("[ovl] vi %u rom %06X-%06X -> %08X (heap %08X)\n", hh_vicount, (unsigned)r0, (unsigned)r1, (unsigned)v0, (unsigned)block);
    if (block == 0) { RET(0); return; }
    if (v0 < OVL_LO || v1 > OVL_HI || r1 > hh_rom_size || r1 - r0 > v1 - v0)
        hh_fatal("overlay %06X-%06X for %08X-%08X", (unsigned)r0, (unsigned)r1, (unsigned)v0, (unsigned)v1);
    hh_xram_put(v0, hh_rom + r0, r1 - r0);
    for (a = v0 + (r1 - r0); a < v1; a += 4) hh_wr32(a, 0);
    for (i = 0; i < sOvlN && sOvl[i].vram != v0; i++) {}
    if (i == OVL_N) hh_fatal("too many overlays");
    if (i == sOvlN) sOvlN++;
    sOvl[i].vram = v0;
    sOvl[i].block = block;
    RET(v0);
}

/* the heap block an overlay came with, any other pointer as it is */
uint32_t hh_ys_heap_ptr(uint32_t a)
{
    int i;
    if (a >= OVL_LO && a < OVL_HI)
        for (i = 0; i < sOvlN; i++)
            if (sOvl[i].vram == a) return sOvl[i].block;
    return a;
}

/* every retrace (hh_hw.c): tests only */
void hh_game_vi(unsigned vicount)
{
    static int nw SAVESTATE_EXCLUDE = -1;
    static uint32_t wa[8] SAVESTATE_EXCLUDE;
    if (nw < 0) { /* YS_WATCH=<hex addr>,...: those words of N64 RAM each retrace */
        const char *e = getenv(HH_ENV("WATCH"));
        nw = 0;
        while (e && *e && nw < 8) {
            char *end;
            wa[nw++] = (uint32_t)strtoul(e, &end, 16);
            if (end == e) break;
            e = *end == ',' ? end + 1 : end;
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
/* ---- pictures left out ----------------------------------------------------------------------------------------
 * A step of the game is one picture, and the picture stands for as many retraces as its record says (1 in the levels,
 * 2 on the book's pages): late pictures are slow motion. Here a picture that would come out too late is not drawn; the
 * game makes its list and its step as ever, and the thread that shows the pictures (0x80071974, below in C) does not
 * wait for one that was left out longer than the schedule asks.
 *   FRAME RATE 60 (automatic): every picture; one is left out when it would miss its retrace. When that happens often,
 *     every second one is drawn (an even 30), then every third (20), and back again when the drawing fits (want_skip).
 *   FRAME RATE 30: every second one in the scenes that run at 60. */
uint64_t hh_vi_host_ns(unsigned v);
uint64_t hh_host_ns(void);
uint32_t gfx_ys_fb(void);
/* retraces behind that are made up for: two where our drawing is what takes the time, none elsewhere (a wait for the
 * cartridge: the N64 is late too). YS_LAGMAX=<n> (tests): always n */
static int sLagMax SAVESTATE_EXCLUDE = -1, sBusy SAVESTATE_EXCLUDE;
#define LAG_MAX (sLagMax >= 0 ? sLagMax : sBusy > 0 ? 2 : 0)

static int ys_rate SAVESTATE_EXCLUDE = -1; /* the FRAME RATE row: 60 or 30 */
static unsigned sDue;       /* the retrace the next picture is due at, 0 unknown (part of a save state) */
static int sTaken;          /* retraces of the picture the thread below is putting up: not in sDue yet (part of a save state) */
static uint8_t sFb[3];      /* each frame buffer's last picture: 1 drawn, 2 left out; 0 already shown */
static int sInARow SAVESTATE_EXCLUDE, sEvery SAVESTATE_EXCLUDE = 1;
static uint32_t sAvgUs SAVESTATE_EXCLUDE;  /* a drawn picture's usual time */
static uint64_t sT0 SAVESTATE_EXCLUDE, sHalfAt SAVESTATE_EXCLUDE;
extern uint32_t hh_fence_us; static uint32_t sFence0 SAVESTATE_EXCLUDE; /* hh_gfx.c: waits for the screen */
unsigned ys_n_shown SAVESTATE_EXCLUDE, ys_n_skip SAVESTATE_EXCLUDE, ys_n_late SAVESTATE_EXCLUDE, ys_n_slow SAVESTATE_EXCLUDE;
uint64_t ys_draw_ns SAVESTATE_EXCLUDE;

/* MENU > FRAME RATE, kept in <data>/framerate.cfg; YS_RATE=60/30 (tests) goes before it */
static void rate_path(char *b, size_t n) { const char *d = getenv(HH_ENV("DATA")); snprintf(b, n, "%s/framerate.cfg", d && d[0] ? d : "."); }
int ys_rate_get(void)
{
    if (ys_rate < 0) {
        const char *e = getenv(HH_ENV("RATE"));
        int v = YS_FULL;
        if (e && e[0]) v = atoi(e);
        else {
            char p[512];
            FILE *f;
            rate_path(p, sizeof p);
            f = fopen(p, "r");
            if (f) { if (fscanf(f, "%d", &v) != 1) v = YS_FULL; fclose(f); }
        }
        ys_rate = v == YS_HALF ? YS_HALF : YS_FULL;
    }
    return ys_rate;
}
void ys_rate_set(int fps)
{
    char p[512];
    FILE *f;
    ys_rate = fps == YS_HALF ? YS_HALF : YS_FULL;
    sEvery = 1;
    rate_path(p, sizeof p);
    f = fopen(p, "w");
    if (f) { fprintf(f, "%d\n", ys_rate); fclose(f); }
}

#ifdef YS_PAL
#define FB_PAGE_START 0x80114000u
#define FB_PAGE_END 0x80184000u
#define FB_SIZE (320u * 240u * 2u)
static int fb_index(uint32_t a)
{
    a = (a & 0xFFFFFFu) - 0x113880u;
    return a == 0 ? 0 : a == FB_SIZE ? 1 : a == 2 * FB_SIZE ? 2 : -1;
}
static uint32_t fb_addr(int i) { return 0x80113880u + i * FB_SIZE; }
#else
#define FB_PAGE_START 0x80113000u
#define FB_PAGE_END 0x80183000u
static int fb_index(uint32_t a) { a &= 0xFFFFFFu; return a == 0x112CC0u ? 0 : a == 0x1384C0u ? 1 : a == 0x15DCC0u ? 2 : -1; }
static uint32_t fb_addr(int i) { return i == 0 ? 0x80112CC0u : i == 1 ? 0x801384C0u : 0x8015DCC0u; }
#endif

/* A page turn draws the old scene's last picture from its frame buffer, for 2 seconds. When that one was left out its
 * buffer holds a picture three steps old: it gets the last one drawn instead, a step old, copied when that one's own
 * buffer is about to be drawn over (which is only then: in play the left out buffer is drawn first). */
static int8_t sSrc[3] = { 0, 1, 2 }, sLast; /* whose picture each buffer should show; the one last drawn */
void hh_ys_fb_kept(uint32_t a)
{
    const int t = fb_index(a);
    int i;
    if (t < 0) return;
    for (i = 0; i < 3; i++)
        if (i != t && sSrc[i] == t) { memcpy((void *)(uintptr_t)fb_addr(i), (const void *)(uintptr_t)fb_addr(t), 320 * 240 * 2); sSrc[i] = (int8_t)i; }
    sSrc[t] = (int8_t)t;
    sLast = (int8_t)t;
}

/* Every sEvery-th picture is drawn, an even 60, 30 or 20. One step slower when 7 of 60 pictures came too late (one late
 * picture alone is only left out); one step faster when the usual drawing time fits there again, with room to spare after 2
 * seconds, with little room after 6. Falling back soon doubles the wait, up to 16 s. No step is ever for good. */
static uint64_t sSlot SAVESTATE_EXCLUDE;    /* when this picture is due on the screen (host ns), 0 at once */
uint64_t ys_present_slot(void) { return sSlot; }
static int want_skip(void)
{
    static uint8_t ring[60] SAVESTATE_EXCLUDE; /* the last 60 pictures: too late */
    static int at SAVESTATE_EXCLUDE, sum SAVESTATE_EXCLUDE, wait_s SAVESTATE_EXCLUDE = 2, grace SAVESTATE_EXCLUDE;
    const int hold = (int)(hh_rd32(PER_PICTURE & ~3u) >> 24) > 0 ? (int)(hh_rd32(PER_PICTURE & ~3u) >> 24) : 1;
    const uint64_t now = hh_host_ns();
    const int least = ys_rate_get() == YS_HALF ? 2 : 1;
    int pend = 0, i, skip, over;
    int64_t late;
    uint64_t t;
    sSlot = 0;
    if (sDue == 0) return 0;
    for (i = 0; i < 3; i++) pend += sFb[i] != 0;
    t = hh_vi_host_ns(sDue + (unsigned)(sTaken + pend * hold));
    if (t == 0) return least == 2 && hold == 1 && !sInARow; /* no real time in this run */
    sSlot = t;
    late = (int64_t)(now + sAvgUs * 1000ull - t);
    { static int lg SAVESTATE_EXCLUDE = -1; if (lg < 0) lg = getenv("YS_MARGINLOG") != NULL; /* (tests) the time to spare, ms */
      if (lg) printf("MARGIN %.1f avg %u hold %d pend %d every %d\n", -late / 1e6, sAvgUs, hold, pend, sEvery); }
    if (hold != 1) return late > 0 && (!sInARow || (late > VI_NS * hold && sInARow < 3));
    if (sEvery < least) sEvery = least;
    if (sEvery > least && sAvgUs < (unsigned)(sEvery - 1) * 15300u) {
        const uint64_t el = now - sHalfAt;
        if (el > (uint64_t)(sAvgUs < (unsigned)(sEvery - 1) * 13300u ? wait_s : 3 * wait_s) * 1000000000ull) {
            sEvery--; sHalfAt = now; memset(ring, 0, sizeof ring); sum = 0;
        }
    }
    { /* a load is not slow drawing: more than 120 ms since the last call, and the next 20 pictures (their textures are new
       * too) do not count towards a slower step. A scene is asked for 60 again soon after its load. YS_GRACE=0: as before */
        static uint64_t was SAVESTATE_EXCLUDE; static int on SAVESTATE_EXCLUDE = -1;
        if (on < 0) { const char *e = getenv(HH_ENV("GRACE")); on = !(e && e[0] == '0'); }
        if (on && was && now - was > 120000000u) { grace = 20; memset(ring, 0, sizeof ring); sum = 0; wait_s = 2; }
        was = now;
    }
    skip = sInARow < sEvery - 1;
    over = !skip && late > (sEvery > 1 ? VI_NS : 0) && sInARow < 3;
    if (over && sEvery == 1 && sInARow && late <= VI_NS) over = 0; /* not two in turn for a small lateness */
    sum -= ring[at]; ring[at] = (uint8_t)(over && grace == 0); sum += ring[at];
    if (grace > 0) grace--; at = (at + 1) % 60;
    if (sum > 6 && sEvery < 3) {
        const uint64_t was = now - sHalfAt;
        wait_s = sHalfAt && was < 5000000000ull ? (wait_s < 16 ? wait_s * 2 : 16) : was > 30000000000ull ? 2 : wait_s;
        sEvery++; sHalfAt = now; memset(ring, 0, sizeof ring); sum = 0;
    }
    return skip || over;
}
/* after a picture went to the screen (gfx_sdl12.c's present thread): how long after the one before */
unsigned ys_gap[5] SAVESTATE_EXCLUDE; /* up to 20 ms, 36, 53, longer; [4] the longest, us */
void ys_shown_at(uint64_t now)
{
    static uint64_t was SAVESTATE_EXCLUDE;
    static int log SAVESTATE_EXCLUDE = -1;
    const unsigned us = (unsigned)((now - was) / 1000u);
    if (log < 0) log = getenv(HH_ENV("GAPLOG")) != NULL; /* YS_GAPLOG=1 (tests): each one */
    if (log) printf("GAP %u %.1f\n", hh_pollcount, us / 1000.0);
    if (was) { ys_gap[us <= 20000 ? 0 : us <= 36000 ? 1 : us <= 53000 ? 2 : 3]++; if (us > ys_gap[4]) ys_gap[4] = us; }
    was = now;
}
/* is this task's picture drawn */
int hh_ys_draw(void)
{
    static int pat SAVESTATE_EXCLUDE = -1;
    static unsigned n SAVESTATE_EXCLUDE;
    int skip;
    if (pat < 0) { const char *e = getenv("YS_SKIPPAT"); pat = e ? atoi(e) : 0; } /* YS_SKIPPAT=<n> (tests): one picture of n */
    n++;
    skip = pat > 1 ? n % (unsigned)pat != 0 : want_skip();
    sInARow = skip ? sInARow + 1 : 0;
    if (skip) ys_n_skip++;
    sT0 = hh_host_ns();
    sFence0 = hh_fence_us;
    return !skip;
}
/* the task is done */
void hh_ys_drawn(int drawn)
{
    const int i = fb_index(gfx_ys_fb());
    static int log SAVESTATE_EXCLUDE = -1;
    if (i >= 0) sFb[i] = drawn ? 1 : 2;
    if (i >= 0 && !drawn && i != sLast) sSrc[i] = sLast;
    if (drawn) {
        /* The drawing alone. At 60 it starts with a wait of up to a refresh, until the screen has taken the picture before:
         * counted in, 6 ms pictures looked like 14, too slow for 60, and the levels went back to 30 again and again (the
         * owner's log of 2026-12-24: "a picture 6.2 ms" at 30, 14.2 at 60) */
        const uint64_t all = hh_host_ns() - sT0, held = (uint64_t)(hh_fence_us - sFence0) * 1000u, ns = all > held ? all - held : 0;
        uint32_t us = ns > 60000000u ? 60000u : (uint32_t)(ns / 1000u);
        if (sAvgUs && us > 2 * sAvgUs + 8000u) us = 2 * sAvgUs + 8000u; /* one stall (new textures, the card) is not the usual time */
        ys_draw_ns += ns;
        ys_n_shown++;
        sAvgUs = sAvgUs ? (sAvgUs * 3 + us) / 4 : us;
        if (us > 12000u && hh_vi_host_ns(hh_vicount) != 0) sBusy = 12;
    }
    if (sBusy > 0) sBusy--;
    if (log < 0) log = getenv(HH_ENV("RATELOG")) != NULL; /* YS_RATELOG=1 (tests): every picture */
    if (log) printf("pic vi %u read %u fb %d %s due %u avg %u every %d\n", hh_vicount, hh_pollcount, i, drawn ? "drawn" : "left out", sDue, sAvgUs, sEvery);
}
int ys_rate_now(void) { return sEvery == 3 ? (YS_FULL + 1) / 3 : ys_rate_get() == YS_HALF || sEvery == 2 ? YS_HALF : YS_FULL; }

/* 0x80071974, the thread that shows the pictures, one record of the queue at a time: the same calls in the same order.
 * The original sets the picture, waits until it is the one shown and then until it has stood its retraces, counted from
 * there; here they count from when it was due, up to LAG_MAX behind, and a picture that was left out is not set. */
static void call1(uint8_t *rdram, recomp_context *ctx, uint32_t f, uint32_t a, uint32_t b, uint32_t c)
{
    ctx->r4 = (gpr)(int32_t)a; ctx->r5 = (gpr)(int32_t)b; ctx->r6 = (gpr)(int32_t)c;
    get_function((int32_t)f)(rdram, ctx);
}
#define VI_WAIT1() call1(rdram, ctx, WAIT_VI, VI_QUEUE, 1, 0)
void hle_ys_show_thread(uint8_t *rdram, recomp_context *ctx)
{
    uint32_t prev = 0, rec, fb, w, last = 0;
    int wasleft = 0;
    extern int hh_frame_boundary;
    extern void hh_plat_state_loaded(void);
    if (sLagMax == -1) { const char *e = getenv(HH_ENV("LAGMAX")); sLagMax = e ? atoi(e) : -2; }
    ctx->r29 = (gpr)(int32_t)((uint32_t)ctx->r29 - 0x48);
    for (;;) {
        call1(rdram, ctx, RECV_MSG, SHOW_QUEUE, (uint32_t)ctx->r29 + 0x3C, 1); /* osRecvMesg */
        rec = hh_rd32((uint32_t)ctx->r29 + 0x3C);
        if (rec == 0 || hh_rd32(SHOW_OFF) != 0) {
            if (rec) { const int i = fb_index(hh_rd32(rec)); if (i >= 0) sFb[i] = 0; }
            sDue = 0;
            call1(rdram, ctx, SET_BLACK, 1, 0, 0);
            VI_WAIT1();
        } else {
            int i, hold, left;
            unsigned at, set;
            w = hh_rd32(rec + 0x14);
            hold = (int)(w >> 24) > 0 ? (int)(w >> 24) : 1;
            hh_wr32(rec + 0x14, w & 0xFF00FFFFu);
            call1(rdram, ctx, SET_BLACK, hh_rd32(BLACK_FLAG) != 0, 0, 0);
            fb = hh_rd32(rec);
            i = fb_index(fb);
            left = i >= 0 && sFb[i] == 2;
            if (i >= 0) sFb[i] = 0;
            sTaken = hold;
            set = hh_vicount;
            if (!left) call1(rdram, ctx, SWAP_FB, fb, 0, 0); /* osViSwapBuffer */
            call1(rdram, ctx, SET_FB, fb, hh_rd32(rec + 8) & 0xFFFFu, 0x10);
            if (!left)
                for (;;) {
                    call1(rdram, ctx, GET_FB, 0, 0, 0); /* osViGetCurrentFramebuffer */
                    if ((uint32_t)ctx->r2 == fb && !(wasleft && hh_vicount == set)) break; /* the same buffer again (two in turn, one left out): from the next retrace all the same */
                    VI_WAIT1();
                }
            /* one picture of three drawn (20 a second): always the same buffer of the three, which the retrace code does not
             * take for a new frame: no state save, menu save or exit then. Told here. */
            if (!left && fb == last) { hh_frame_boundary = 1; hh_plat_state_loaded(); }
            if (!left) last = fb;
            wasleft = left;
            at = hh_vicount + (left ? 1 : 0); /* the retrace it is shown from */
            if (sDue == 0 || (int)(sDue - at) > 0) sDue = left && sDue && (int)(sDue - at) <= 4 ? sDue : at;
            if ((int)(at - sDue) > 0) ys_n_late++;
            if ((int)(at - sDue) > LAG_MAX) { ys_n_slow += at - sDue - LAG_MAX; sDue = at - LAG_MAX; }
            sDue += (unsigned)hold;
            sTaken = 0;
            while ((int)(hh_vicount + 1 - sDue) < 0) VI_WAIT1();
            { static int log SAVESTATE_EXCLUDE = -1; if (log < 0) log = getenv(HH_ENV("RATELOG")) != NULL;
              if (log) printf("show vi %u rec %08X fb %d %s hold %d at %u next %u\n", hh_vicount, rec, i, left ? "not set" : "set", hold, at, sDue); }
            hh_wr32(rec + 0x14, (hh_rd32(rec + 0x14) & 0xFF00FFFFu) | (uint32_t)hold << 16);
        }
        if (prev) call1(rdram, ctx, FREE_RECORD, prev, 0, 0);
        prev = rec;
    }
}
/* after a state load: this run's figures start again */
void ys_state_loaded(void) { sInARow = 0; sEvery = 1; sAvgUs = 0; }

#if !defined(TARGET_MIYOO)
/* YS_FBPROT=1 (tests, PC): every function of the game that touches a frame buffer outside a graphics task is named
 * once (its address: addr2line), so a picture left out is known to be safe. */
#include <signal.h>
#include <sys/mman.h>
#include <ucontext.h>
static int sProt;
static uintptr_t sSeen[256];
static int sSeenN;
static void fb_prot(int how) { mprotect((void *)FB_PAGE_START, FB_PAGE_END - FB_PAGE_START, how); }
static void fb_segv(int sig, siginfo_t *si, void *uc)
{
    const uintptr_t a = (uintptr_t)si->si_addr;
#if defined(__i386__)
    const greg_t *g = ((ucontext_t *)uc)->uc_mcontext.gregs;
    const uintptr_t pc = (uintptr_t)g[REG_EIP];
    const int wr = (g[REG_ERR] >> 1) & 1;
#else
    const uintptr_t pc = 0; const int wr = 0;
#endif
    int i;
    if (a < FB_PAGE_START || a >= FB_PAGE_END) { signal(sig, SIG_DFL); return; }
    for (i = 0; i < sSeenN && sSeen[i] != pc; i++) {}
    if (i == sSeenN && i < 256) { sSeen[sSeenN++] = pc; fprintf(stderr, "[fbprot] vi %u %s %08X by %08X\n", hh_vicount, wr ? "write" : "read", (unsigned)a, (unsigned)pc); }
    fb_prot(PROT_READ | PROT_WRITE);
}
void hh_ys_fbprot(int on)
{
    if (sProt == 0) {
        sProt = getenv("YS_FBPROT") ? 1 : -1;
        if (sProt > 0) {
            struct sigaction sa;
            memset(&sa, 0, sizeof sa);
            sa.sa_sigaction = fb_segv; sa.sa_flags = SA_SIGINFO | SA_NODEFER;
            sigaction(SIGSEGV, &sa, NULL);
        }
    }
    if (sProt > 0) fb_prot(on ? PROT_NONE : PROT_READ | PROT_WRITE);
}
#endif

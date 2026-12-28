/* hh_k64.c: what the shared runtime asks of the game (Kirby 64): no static texture region (every texture is in N64 RAM),
 * no Controller Pak (the game reads none; a pak could only be a Rumble Pak), the EEPROM calls, and test switches. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp.h"
#include "hh_xram.h"
#include "savestate.h"
#if defined(HH_BETWEEN)
#include "gfx/hh_between.h"
#endif
#define HH_VI_COUNTS 781250u /* hh_os.h */
void port_log_always(const char *fmt, ...);

extern unsigned int hh_vicount;
void hh_fatal(const char *fmt, ...) __attribute__((noreturn));
int32_t hh_eeprom_rw(int write, uint32_t block, uint32_t buf, int32_t n);

#define A0 ((uint32_t)ctx->r4)
#define A1 ((uint32_t)ctx->r5)
#define A2 ((uint32_t)ctx->r6)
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

/* ---- no Controller Pak ----------------------------------------------------------------------------------------- */
int hh_cont_pak_present = 0; /* hh_hw.c */
int32_t hh_pak_status(uint32_t channel) { return 1 /* PFS_ERR_NOPACK */; }
int32_t hh_pak_read(uint32_t channel, uint32_t page, uint32_t buf) { return 1; }
int32_t hh_pak_write(uint32_t channel, uint32_t page, uint32_t buf) { return 1; }

/* the runtime's FlashRAM calls (its Mega Man 64 branch): this game has none */
void hh_flash_erase(int32_t page) { hh_fatal("FlashRAM"); }
void hh_flash_write_buffer(uint32_t dram) { hh_fatal("FlashRAM"); }
void hh_flash_write_page(uint32_t page) { hh_fatal("FlashRAM"); }
void hh_flash_read(uint32_t page, uint32_t dram, uint32_t pages) { hh_fatal("FlashRAM"); }

/* ---- EEPROM 4 Kbit --------------------------------------------------------------------------------------------- */
void hle_osEepromProbe(uint8_t *rdram, recomp_context *ctx) { RET(1 /* EEPROM_TYPE_4K */); }
/* the queue osEepromLongRead/Write (the ROM's own code) wait on for 12 ms a block: osContInit makes it on the N64
 * (gen_syms.py's hook after its call, 0x800042AC) */
void osCreateMesgQueue(void *mq, void *msg, int32_t n);
void k64_cont_init(uint8_t *rdram, recomp_context *ctx) { osCreateMesgQueue((void *)(uintptr_t)0x80098B18u, (void *)(uintptr_t)0x80098B30u, 1); }
void hle_osEepromRead(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(0, A1 & 0xFF, A2, 8)); }
void hle_osEepromWrite(uint8_t *rdram, recomp_context *ctx) { RET(hh_eeprom_rw(1, A1 & 0xFF, A2, 8)); }

/* the scheduler's tasks that hand the RDP a command list the CPU made: not seen in use */
void hle_osDpSetNextBuffer(uint8_t *rdram, recomp_context *ctx) { hh_fatal("osDpSetNextBuffer(%08X)", (unsigned)A0); }

static void k64_ramsum(unsigned vicount);

/* every retrace (hh_hw.c): tests only */
void hh_game_vi(unsigned vicount)
{
    static int nw SAVESTATE_EXCLUDE = -1;
    static uint32_t wa[8] SAVESTATE_EXCLUDE;
    if (nw < 0) { /* K64_WATCH=<hex addr>,...: those words of N64 RAM each retrace */
        const char *e = getenv(HH_ENV("WATCH"));
        nw = 0;
        while (e && *e && nw < 8) {
            char *end;
            wa[nw++] = (uint32_t)strtoul(e, &end, 16);
            if (end == e) break;
            e = *end == ',' ? end + 1 : end;
        }
    }
    k64_ramsum(vicount);
    if (nw > 0) {
        int i;
        printf("watch vi %u:", vicount);
        for (i = 0; i < nw; i++)
            printf(" %08X", (unsigned)hh_rd32(wa[i]));
        printf("\n");
    }
}

/* the loops at 0x800A74B8 and 0x800A7508 wait for the sound thread by asking these */
void hhSpinWait(void);
void hle_k64_audio_busy(uint8_t *rdram, recomp_context *ctx)
{
    uint32_t v = hh_rd32(0x8003F340u) | hh_rd32(0x8003F330u);
    if (v) hhSpinWait();
    RET(v);
}
void hle_k64_song_busy(uint8_t *rdram, recomp_context *ctx)
{
    uint32_t v = hh_rd32(hh_rd32(0x80096478u + 4 * A0) + 0x34);
    if (v) hhSpinWait();
    RET(v != 0);
}

/* AI_LEN as the sound thread reads it (gen_syms.py's hooks at 0x80020140 and 0x80020808) */
uint32_t osAiGetLength(void);
void k64_ai_len(uint8_t *rdram, recomp_context *ctx) { *(volatile uint32_t *)(uintptr_t)0xA4500004u = osAiGetLength(); }

/* Overlay 19 (0x80300000), called at every start of a level: it unscrambles 48 words of code that hold a cartridge
 * check, two words of the boot code at ROM 0xF10, and leaves the answer at 0x800D6EC8 (0 = right). Code made while the
 * game runs cannot be recompiled; this does the same. */
void hle_k64_boot_check(uint8_t *rdram, recomp_context *ctx)
{
    extern uint8_t *hh_rom;
    static const uint8_t want[8] = { 0x04, 0x08, 0x00, 0x40, 0x02, 0x08, 0x10, 0x40 };
    hh_wr32(0x800D6EC8u, memcmp(hh_rom + 0xF10, want, 8) != 0);
}

/* The scheduler (main segment) keeps a "frame drawn" callback at 0x80048CE4: the game's HUD work (the health pips and
 * the digits, drawn by the CPU into the pictures the next frame uses). It calls it when the RDP finishes a frame whose
 * buffer swap was asked for meanwhile. Here a frame is always drawn before the swap request arrives, and the scheduler
 * then swaps at once without the callback, so gen_syms.py's hook at 0x80001CBC, before that swap, makes the call. */
void k64_drawn(uint8_t *rdram, recomp_context *ctx)
{
    uint32_t f = *(uint32_t *)(uintptr_t)0x80048CE4u;
    int32_t a0 = ctx->r4;
    if (!f) return;
    if (a0 == -1) ctx->r4 = *(int32_t *)(uintptr_t)0x80048C5Cu;
    get_function((int32_t)f)(rdram, ctx);
    ctx->r4 = a0;
}

/* ---- pictures left out when the drawing cannot keep up ---------------------------------------------------------
 * The game makes one step per picture (30 a second; parts of the intro 60) and nothing it computes depends on what was
 * drawn, so a picture can be left out whole: its task reports done at once and the game goes on at full speed. One is
 * left out when the host clock is a whole picture ahead of the game's (hh_os.c, hh_os_lag_us): a single slow picture
 * is absorbed, and in a scene a little too heavy the pictures follow each other as fast as they are drawn, so the time
 * between them stays even. At 60 pictures a second more than 6 of 60 too late switch to every second one, an even 30;
 * back to 60 when the usual drawing time fits there again: after 2 seconds with room to spare, 6 with little; falling back
 * soon doubles the wait, up to 16 s. Neither is ever for good. A picture ready early goes to the screen one picture's time
 * after its step began (k64_present_slot), whatever its own drawing took.
 * Never left out: a picture that draws anywhere but into a frame buffer (a texture made for later), one that reads a
 * frame buffer as a texture, and a change of the VI's blanking. The buffer of a picture left out gets the last one
 * drawn, so that whatever reads or draws over it later finds a whole, recent picture.
 * K64_SKIP=0: never. K64_SKIP=r<n> (tests): one in <n> by a pseudo-random sequence, K64_SKIP=e<n>: every n-th. */
#define K64_RAM(a) ((a) & 0x1FFFFFFFu)
enum { K64_DL_OFFSCREEN = 1, K64_DL_READS_FB = 2 };
#define K64_NFB 4
static uint32_t sFb[K64_NFB] SAVESTATE_EXCLUDE, sFbAt[K64_NFB] SAVESTATE_EXCLUDE; /* the buffers the last pictures were drawn into (two, three in the intro), and when */
static uint32_t sPicNo SAVESTATE_EXCLUDE;
static uint32_t sDlFb SAVESTATE_EXCLUDE;    /* the frame buffer this list draws into */
static int sDlFlags SAVESTATE_EXCLUDE, sDlLeft SAVESTATE_EXCLUDE;
static uint32_t sDlSeg[16] SAVESTATE_EXCLUDE, sDlZ SAVESTATE_EXCLUDE, sDlC[8] SAVESTATE_EXCLUDE; static int sDlNc SAVESTATE_EXCLUDE;
#define K64_FB_BYTES (320u * 230u * 2u)

static uint32_t k64_seg(uint32_t a) { return (a >> 28) == 8 || (a >> 28) == 0xA ? K64_RAM(a) : K64_RAM(sDlSeg[(a >> 24) & 15] + (a & 0xFFFFFFu)); }
static int k64_in_fb(uint32_t a) { int i; for (i = 0; i < K64_NFB; i++) if (sFb[i] && a - sFb[i] < K64_FB_BYTES) return 1; return 0; }

static void k64_dl_walk(uint32_t a, int depth)
{
    while (sDlLeft-- > 0) {
        uint32_t w0, w1;
        if (a >= 0x800000u - 8) return;
        w0 = hh_rd32(0x80000000u | a); w1 = hh_rd32(0x80000000u | (a + 4)); a += 8;
        switch (w0 >> 24) {
        case 0xDF: return;
        case 0xDE:
            if ((w0 >> 16) & 0xFF) { a = k64_seg(w1); break; }
            if (depth < 18) k64_dl_walk(k64_seg(w1), depth + 1);
            break;
        case 0xDB: if (((w0 >> 16) & 0xFF) == 6) sDlSeg[(w0 >> 2) & 15] = K64_RAM(w1); break;
        case 0xFE: sDlZ = k64_seg(w1); break;
        case 0xFF:
            w1 = k64_seg(w1);
            if ((w0 & 0xFFF) + 1 != 320) sDlFlags |= K64_DL_OFFSCREEN;
            else { int i; for (i = 0; i < sDlNc && sDlC[i] != w1; i++) {} if (i == sDlNc && i < 8) sDlC[sDlNc++] = w1; }
            break;
        case 0xFD: if (k64_in_fb(k64_seg(w1))) sDlFlags |= K64_DL_READS_FB; break;
        case 0x09: case 0x0A: { /* S2DEX: a background's picture (F3DEX2 has no such commands) */
            const uint32_t bg = k64_seg(w1);
            if (bg < 0x7FFFE0u && k64_in_fb(k64_seg(hh_rd32(0x80000000u | (bg + 16))))) sDlFlags |= K64_DL_READS_FB;
            break; }
        }
    }
}

static void k64_dl_scan(uint32_t dl)
{
    int i, j, n = 0;
    sPicNo++;
    for (i = 0; i < K64_NFB; i++) if (sPicNo - sFbAt[i] > 8) sFb[i] = 0;
    memset(sDlSeg, 0, sizeof sDlSeg);
    sDlFlags = 0; sDlNc = 0; sDlZ = 0; sDlFb = 0; sDlLeft = 60000;
    k64_dl_walk(K64_RAM(dl), 0);
    if (sDlLeft <= 0) sDlFlags |= K64_DL_OFFSCREEN; /* not understood: always drawn */
    for (i = 0; i < sDlNc; i++) {
        if (sDlC[i] == sDlZ) continue; /* the depth buffer cleared as a picture */
        sDlFb = sDlC[i]; n++;
        for (j = 0; j < K64_NFB && sFb[j] != sDlFb; j++) {}
        if (j == K64_NFB) for (j = 0; j < K64_NFB && sFb[j]; j++) {}
        if (j < K64_NFB) { sFb[j] = sDlFb; sFbAt[j] = sPicNo; } else sDlFlags |= K64_DL_OFFSCREEN;
    }
    if (n != 1) sDlFlags |= K64_DL_OFFSCREEN;
}

static int sRamSum SAVESTATE_EXCLUDE = -1;
/* K64_RAMSUM=<n> (tests): every n-th retrace a sum of the whole N64 RAM but the frame buffers in use */
static void k64_ramsum(unsigned vicount)
{
    if (sRamSum < 0) { const char *e = getenv(HH_ENV("RAMSUM")); sRamSum = e ? atoi(e) : 0; }
    if (sRamSum > 0 && vicount % (unsigned)sRamSum == 0) {
        const uint32_t *m = (const uint32_t *)(uintptr_t)0x80000000u; uint32_t i, n = 0; uint64_t h = 14695981039346656037ull;
        for (i = 0; i < 0x200000u; i++) { if (!(i & 63) && k64_in_fb(i * 4)) { i += 63; n++; continue; } h = (h ^ m[i]) * 1099511628211ull; }
        printf("ramsum %u %016llx less %u\n", vicount, (unsigned long long)h, n * 256);
    }
}

static unsigned sPicGame SAVESTATE_EXCLUDE, sPicSkip SAVESTATE_EXCLUDE; /* since the last PERF line */
static long sLagMax SAVESTATE_EXCLUDE;
static uint32_t sLastFb SAVESTATE_EXCLUDE;  /* the buffer of the last picture drawn */
static int sRun SAVESTATE_EXCLUDE;          /* pictures left out in a row */
static int sHalf SAVESTATE_EXCLUDE, sEven SAVESTATE_EXCLUDE; /* the 60 a second parts */
static uint32_t sAvgUs SAVESTATE_EXCLUDE;   /* a drawn picture's usual time */
static uint64_t sSlot SAVESTATE_EXCLUDE;    /* when this picture is due on the screen (host ns), 0 at once */
static int sPer SAVESTATE_EXCLUDE;          /* retraces since the picture before */
/* the picture halfway (gfx/hh_between.h) goes up a refresh before the frame's own */
uint64_t k64_present_slot(void) { return hh_between_drawing && sSlot ? sSlot - 16666667ull : sSlot; }

/* the part of the game: 0x0F play, 0x1D to 0x1F the mini-games, 0x0B and 0x0C the maps ... */
static uint32_t k64_part(void) { return hh_rd32(0x800BE4F0u); }
/* Between two frames of the 30 a second parts: play, the maps, the minigames (the cutscenes' quickest parts are at 60) */
static int sLeft SAVESTATE_EXCLUDE; /* the picture before was left out */
int hh_between_due(long *since_us, long *period_us)
{
    extern long hh_os_lag_us(void);
    extern int hh_vi_black_game;
    const int left = sLeft;
    sLeft = 0;
    if (sPer != 2 || left || hh_vi_black_game) return 0;
    hh_between_game.far = k64_part() - 0x1Du <= 2u ? 300.0f : 80.0f; /* the mini-games' players hop 150 a frame, in play Kirby goes 20 */
    *since_us = hh_os_lag_us(); *period_us = 33333;
    return 1;
}
/* An object keeps its matrices (an OMMtx of the game's object library) for as long as it lives, and they are written where
 * they are: the address is the name. */
static uint32_t k64_matrix_place(uint32_t a) { return a; }
/* The shadows: laid on the ground, or over an edge, by the game, each in its own 0x128 bytes. All other vertices are the ROM's. */
static int k64_shadow(uint32_t a) { return a - 0x801294B8u < 0x128u * 64; }
struct hh_between_game hh_between_game = { .place = k64_matrix_place, .scene = k64_part, .computed = k64_shadow, .vert = 20.0f,
    .far = 80.0f, .near = 12.0f, .cut_far = 150.0f, .cut_turn = 0.90f, .flat = 1 };

int k64_skip_picture(unsigned dl)
{
    extern long hh_os_lag_us(void);
    extern unsigned long long hh_os_vnow(void);
    extern uint64_t hh_os_host_ns_of(unsigned long long);
    extern int hh_vi_black_game;
    static int mode SAVESTATE_EXCLUDE = -1, every SAVESTATE_EXCLUDE, black SAVESTATE_EXCLUDE; /* 0 off, 1 by the clock, 2 random, 3 every n-th */
    static uint32_t rnd SAVESTATE_EXCLUDE = 12345, count SAVESTATE_EXCLUDE;
    static unsigned long long vlast SAVESTATE_EXCLUDE;
    static int survey SAVESTATE_EXCLUDE = -1;
    long lag;
    int skip = 0;
    if (mode < 0) {
        const char *e = getenv(HH_ENV("SKIP"));
        mode = !e || !e[0] ? 1 : e[0] == 'r' ? 2 : e[0] == 'e' ? 3 : e[0] != '0';
        if (mode > 1) { every = atoi(e + 1); if (every < 2) every = 2; }
        survey = getenv(HH_ENV("SKIPSURVEY")) != NULL;
    }
    sPicGame++;
    sPer = (int)((hh_os_vnow() - vlast + HH_VI_COUNTS / 2) / HH_VI_COUNTS); vlast = hh_os_vnow();
    lag = hh_os_lag_us();
    if (mode == 0 || (mode == 1 && lag < 0 && !survey)) { if (sRamSum > 0) k64_dl_scan(dl); return 0; }
    if (lag > sLagMax) sLagMax = lag;
    k64_dl_scan(dl);
    if (survey) { extern unsigned int hh_vicount; static int was SAVESTATE_EXCLUDE = -1; const int k = sDlFlags | hh_vi_black_game << 4;
        if (k != was) { was = k; printf("skipsurvey vi %u: flags %d black %d fb %06X images %d per %d\n", hh_vicount, sDlFlags, hh_vi_black_game, sDlFb, sDlNc, sPer); } }
    count++;
    if (mode == 2) { rnd = rnd * 1103515245u + 12345u; skip = ((rnd >> 16) % (uint32_t)every) == 0; }
    else if (mode == 3) skip = count % (uint32_t)every == 0;
    else if (sPer <= 1) {
        static uint8_t ring[60] SAVESTATE_EXCLUDE; /* the last 60 pictures: too late */
        static int at SAVESTATE_EXCLUDE, sum SAVESTATE_EXCLUDE, wait_s SAVESTATE_EXCLUDE = 2;
        static uint64_t since SAVESTATE_EXCLUDE;
        extern unsigned long long hh_host_ns(void);
        const uint64_t now = hh_host_ns();
        int over;
        if (sHalf && sAvgUs < 15000u && now - since > (uint64_t)(sAvgUs < 13000u ? wait_s : 3 * wait_s) * 1000000000ull) {
            sHalf = 0; since = now; memset(ring, 0, sizeof ring); sum = 0;
        }
        if (sHalf) { sEven = !sEven; skip = !sEven || lag > 33400; over = 0; }
        else skip = over = lag > 16700;
        if (sRun >= (lag > 100000 ? 3 : 1)) skip = 0;
        sum += over - ring[at]; ring[at] = (uint8_t)over; at = (at + 1) % 60;
        if (sum > 6 && !sHalf) {
            const uint64_t was = now - since;
            wait_s = since && was < 5000000000ull ? (wait_s < 16 ? wait_s * 2 : 16) : was > 30000000000ull ? 2 : wait_s;
            sHalf = 1; sEven = skip ? 0 : 1; since = now; memset(ring, 0, sizeof ring); sum = 0;
        }
    } else { /* sHalf stays: the next 60 a second part begins as the last one ended */
        skip = lag > 33400 && sRun < (lag > 100000 ? 3 : 1);
    }
    if (sDlFlags || hh_vi_black_game != black || !sLastFb || !k64_in_fb(sLastFb)) skip = 0;
    black = hh_vi_black_game;
    if (!skip) {
        const uint64_t t = hh_os_host_ns_of(hh_os_vnow());
        sSlot = t ? t + (sPer <= 1 && !sHalf ? 1 : 2) * 16666667ull : 0;
        sRun = 0; sLastFb = sDlFb; return 0;
    }
    sRun++; sPicSkip++; sLeft = 1;
    if (sDlFb != sLastFb) memcpy((void *)(uintptr_t)(0x80000000u | sDlFb), (const void *)(uintptr_t)(0x80000000u | sLastFb), K64_FB_BYTES);
    return 1;
}

void k64_picture_drawn(uint32_t us)
{
    extern unsigned int hh_vicount;
    static int log SAVESTATE_EXCLUDE = -1;
    sAvgUs = sAvgUs ? (sAvgUs * 7 + us) / 8 : us;
    if (log < 0) log = getenv(HH_ENV("GAPLOG")) != NULL;
    if (log) printf("DRAWN %u %u%s\n", hh_vicount, (unsigned)us, sHalf ? " half" : "");
}

/* after a picture went to the screen (gfx_sdl12.c's present thread): how long after the one before */
static unsigned sGap[5] SAVESTATE_EXCLUDE; /* up to 20 ms, 36, 53, longer; [4] the longest, us */
void k64_shown_at(uint64_t now)
{
    extern unsigned int hh_vicount;
    static uint64_t was SAVESTATE_EXCLUDE;
    static int log SAVESTATE_EXCLUDE = -1;
    const unsigned us = (unsigned)((now - was) / 1000u);
    if (log < 0) log = getenv(HH_ENV("GAPLOG")) != NULL; /* K64_GAPLOG=1 (tests): each one */
    if (log) printf("GAP %u %.1f\n", hh_vicount, us / 1000.0);
    if (was) { sGap[us <= 20000 ? 0 : us <= 36000 ? 1 : us <= 53000 ? 2 : 3]++; if (us > sGap[4]) sGap[4] = us; }
    was = now;
}

/* one line after each PERF line: the game's pictures a second (30 is full speed), those shown and those left out */
void k64_perf(void)
{
    static uint64_t t0 SAVESTATE_EXCLUDE;
    extern unsigned long long hh_host_ns(void);
    const uint64_t t = hh_host_ns();
    if (t0) {
        const float s = (float)((t - t0) / 1000000u) / 1000.0f;
        port_log_always("PERF2 game %.1f/s shown %.1f/s left out %u of %u | clock behind max %.1f ms%s | shown after <=20 ms %u <=36 %u <=53 %u longer %u, longest %.1f ms\n", sPicGame / s,
                        (sPicGame - sPicSkip) / s, sPicSkip, sPicGame, sLagMax / 1000.0f, sHalf ? " | half" : "", sGap[0], sGap[1], sGap[2], sGap[3], sGap[4] / 1000.0f);
    }
    hh_between_perf();
    t0 = t; sPicGame = sPicSkip = 0; sLagMax = 0; memset(sGap, 0, sizeof sGap);
}

/* the main loop reads which part of the game comes next (0x800BE4F0). K64_MODE=<hex a>:<hex b> (tests): b in place of
 * the first a */
void k64_mode(uint8_t *rdram, recomp_context *ctx)
{
    static int from = -1, to; const char *e;
    volatile uint32_t *m = (volatile uint32_t *)(uintptr_t)0x800BE4F0u;
    if (from < 0) { from = 0; if ((e = getenv("K64_MODE")) != NULL) { from = (int)strtol(e, (char **)&e, 16); to = (int)strtol(e + 1, NULL, 16); } }
    if (from && *m == (uint32_t)from) { *m = (uint32_t)to; from = 0; }
    (void)rdram; (void)ctx;
}

/* K64_BOT=<seed>[:<first read>[:<ability hex>[:<keep health 0/1>]]] (tests): plays by dice, leaning to the right end of the level; presses A outside
 * levels. Health (and an ability, if named) are kept by writing the game's memory. Called at each controller read. */
void k64_bot(uint32_t rd, unsigned short *btn)
{
    static int on SAVESTATE_EXCLUDE = -1, act, left, t; static uint32_t from, rnd, abil, keep = 1; static uint32_t seen[8192], bestat, area;
    static const struct { short w, lo, hi; } A[] = { { 34, 60, 260 }, { 22, 20, 90 }, { 14, 30, 60 }, { 6, 8, 9 }, { 4, 40, 150 }, { 6, 6, 60 }, { 3, 20, 40 }, { 14, 50, 130 }, { 6, 20, 60 }, { 3, 20, 50 } };
    uint32_t m = hh_rd32(0x800BE4F0u), ar, h; int k, r; unsigned b = 0;
    if (on < 0) { char *e = getenv(HH_ENV("BOT")); on = e != NULL; from = 3800; if (e) { rnd = (uint32_t)strtoul(e, &e, 10) * 7919u + 1u; if (*e == ':') from = (uint32_t)strtoul(e + 1, &e, 10); if (*e == ':') abil = (uint32_t)strtoul(e + 1, &e, 16); if (*e == ':') keep = (uint32_t)strtoul(e + 1, &e, 10); } }
    if (!on || rd < from) return;
    #define DICE(n) ((int)((rnd = rnd * 1103515245u + 12345u, (rnd >> 16) & 0x7FFF) % (unsigned)(n)))
    if (m != 0xF && m != 0x21) { if (rd % 50 < 4) *btn |= 0x8000; return; }
    if (keep) hh_wr32(0x800D6E50u, 0x40C00000u);
    if (abil) { hh_wr32(0x800D6E54u, abil); hh_wr32(0x8012E850u, abil); }
    ar = hh_rd32(0x800BE508u) | hh_rd32(0x800BE504u) << 8 | hh_rd32(0x800BE500u) << 16;
    #define POS(a) ((uint32_t)(int32_t)(*(volatile float *)(uintptr_t)(a) / 80.0f))
    h = (POS(0x800E25D0u) * 73856093u ^ POS(0x800E2790u) * 19349663u ^ POS(0x800E2950u) * 83492791u ^ ar * 2654435761u) | 1u; /* places not seen before: getting on */
    for (r = 0; r < 8 && seen[(h >> 8) % 8184u + r] && seen[(h >> 8) % 8184u + r] != h; r++) {}
    if (r < 8 && seen[(h >> 8) % 8184u + r] != h) { seen[(h >> 8) % 8184u + r] = h; bestat = rd; }
    if (ar != area) { area = ar; bestat = rd; }
    if (left-- <= 0) {
        const int stuck = rd - bestat > 500;
        for (r = DICE(112 + (stuck ? 60 : 0)), k = 0; k < 9 && r >= A[k].w; k++) r -= A[k].w;
        if (r >= 0 && k == 9 && stuck) k = 3 + DICE(6);
        if (act == 7 && DICE(4)) k = DICE(3) ? 0 : 4; /* up, then on */
        act = k; left = A[k].lo + DICE(A[k].hi - A[k].lo); if (stuck && (k == 4 || k == 7)) left *= 2; t = 0;
    }
    t++;
    switch (act) {
    case 0: b = 0x100 | (t % 22 < 7 ? 0x8000 : 0); break;
    case 1: b = 0x100 | (t < 3 ? 0x4000 : 0); break;
    case 2: b = 0x100 | (t < 22 ? 0x8000 : 0); break;
    case 3: b = 0x800; break;
    case 4: b = 0x200 | (t % 22 < 7 ? 0x8000 : 0); break;
    case 5: b = t % 60 < 55 ? 0x4000 : 0; break;
    case 6: b = 0x400; break;
    case 7: b = t % 22 < 7 ? 0x8000 : 0; break;
    case 8: b = 0x100 | 0x4000; break;
    default: b = 0x200; break;
    }
    if (rd % 400 < 5) b = 0x800; /* a door */
    *btn |= (unsigned short)b;
}

#if defined(__i386__) /* tests on the PC: K64_AUCHECK=1 checks each sound list against the game's own RSP program */
#include "../tools/test/rspcheck.c"
#endif

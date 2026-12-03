/* hh_drm.c: what the shared runtime asks of the game: no static texture region (every texture is in N64 RAM), the
 * stage number for the log lines, test switches. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* ------------------------------------------------------------------------------------------------------------------
 * The pad read (0x8002A700, from our disassembly of the USA ROM), each read's presses seen once by the game.
 *
 * The game reads the pad on a controller thread, once a retrace: per pad, held (cur), pressed since the last read
 * (trig = cur & ~prev), and pressed-or-repeating (rep: the press, then every RATE reads after DELAY reads held, for
 * the buttons in the repeat mask). Its main thread wakes on every retrace too (DRM_MAIN_Q) and runs a step of the
 * game that reads trig/rep. On the N64 the two take turns: read, step, read, step.
 *
 * Here the frame is drawn when the scheduler starts the game's gfx task, on the CPU, and takes two or three
 * retraces on the Mini (TEST2: the title and menus at 30 fps). The controller thread, the lowest of the three,
 * then gets its retraces late and reads back to back: step, read, read, step, step, read, read... The second read
 * clears the first one's trig/rep before any step sees them (a press that lands there is lost), and a press the
 * second read saw is seen by two steps (doubled). On the device nearly every press was lost (TEST2: "none of the
 * controls work").
 *
 * So the reads between two wakes of the main thread OR their trig/rep together, and a wake with no read since the
 * last one finds them cleared: each read's presses reach exactly one step, as on the N64. At 60 fps (a read between
 * every two steps) nothing changes. Only reads by another thread than the main one, while the main thread wakes
 * (a loop that reads the pad itself is left as it is). DRM_PADHOLD=0: the game's own behaviour (tests). */
#include <ultra64.h>
#include "recomp.h"
#include "hh_xram.h"

#define DRM_PAD_SIQ    0x800F3E38u /* the SI message queue */
#define DRM_PAD_DATA   0x800EB4D8u /* OSContPad[4] (6 bytes each) */
#define DRM_PAD_CUR    0x800EBCF8u /* u16[4] held */
#define DRM_PAD_PREV   0x800F3E64u /* u16[4] held at the previous read */
#define DRM_PAD_TRIG   0x800FAF88u /* u16[4] pressed */
#define DRM_PAD_REP    0x800F48C4u /* u16[4] pressed, or repeating */
#define DRM_PAD_MASK   0x800F6CD8u /* u16[4] the buttons that repeat */
#define DRM_PAD_COUNT  0x80113670u /* u16[4][16] reads held, per button (bit 15 first) */
#define DRM_PAD_DELAY  0x800EF554u /* u16: reads before the repeat starts */
#define DRM_PAD_RATE   0x800F1E20u /* u16: reads between repeats */
#define DRM_MAIN_Q     0x800F4898u /* the main thread's queue: a message every retrace (and the scheduler's "done") */
#define DRM_MAIN_VIMSG 0x800EB670u /* ... the retrace's message (the step runs after it, or after "done" when that comes) */
#define DRM_PAD_GAMEIN 0x800F48B8u /* u16[4] the step's input (0x8006d150: pressed A/B/L/R, repeating left/right, held down) */
#define DRM_PAD_CAP    0x80123878u /* (trace) player 1's capsule: x, x, y, y of its halves, then orientation, colours */
#define DRM_PADHOLD_VI 8           /* the main thread woke at most this many retraces ago, or the reads are left alone */

void hle_osContStartReadData(uint8_t *rdram, recomp_context *ctx);
void hle_osRecvMesg(uint8_t *rdram, recomp_context *ctx);
void hle_osContGetReadData(uint8_t *rdram, recomp_context *ctx);
extern unsigned int hh_vicount;

static uint16_t sTrigAcc[4], sRepAcc[4]; /* the presses of the reads since the main thread's last wake */
static int sFresh = 1;                    /* the main thread woke since the last read: the next read starts over */
static int sHeld;                         /* the last read was held for the main thread */
static int sMainId = -1;                  /* the main thread's id */
static unsigned sWakeVi;                  /* its last wake */
static int sUsed;                         /* the play tick built its input from the last read (hh_drm_pad_input) */

/* DRM_PADTRACE=<from>:<to> (tests): the main thread's wakes and the pad reads in that retrace window, to stderr */
static int drm_padtrace(void)
{
    static long f = -2, t;
    if (f == -2) {
        const char *e = getenv("DRM_PADTRACE");
        f = e ? atol(e) : -1;
        t = e && strchr(e, ':') ? atol(strchr(e, ':') + 1) : 0x7FFFFFFF;
    }
    return f >= 0 && (long)hh_vicount >= f && (long)hh_vicount <= t;
}

static int drm_padhold(void)
{
    static int hold = -1;
    if (hold < 0) { const char *e = getenv("DRM_PADHOLD"); hold = !(e && e[0] == '0'); }
    return hold;
}

/* DRM_PADUSED=0 (tests): TEST4's hold, which also hands a read the play tick used on to the next read */
static int drm_padused(void)
{
    static int on = -1;
    if (on < 0) { const char *e = getenv("DRM_PADUSED"); on = !(e && e[0] == '0'); }
    return on;
}

/* hle_osRecvMesg, after a message arrived on q */
void hh_drm_recv(uint32_t q, uint32_t msg)
{
    int i;
    if (q != DRM_MAIN_Q || !drm_padhold())
        return;
    if (msg != DRM_MAIN_VIMSG) {
        if (drm_padtrace())
            fprintf(stderr, "[pad] vi %u msg %08X\n", hh_vicount, (unsigned)msg);
        return;
    }
    if (drm_padtrace()) { /* (tests only: writes a sentinel 0xFFFF into player 1's step input; "step" = rebuilt since) */
        static uint16_t last;
        const uint16_t in = hh_rd16(DRM_PAD_GAMEIN);
        fprintf(stderr, "[pad] vi %u wake t%d msg %08X %s %04X cap %08X%08X%s\n", hh_vicount, (int)osGetThreadId(NULL), (unsigned)msg,
                in == 0xFFFF ? "nostep" : "step", in == 0xFFFF ? last : in, hh_rd32(DRM_PAD_CAP), hh_rd32(DRM_PAD_CAP + 4), sFresh && sHeld ? " (cleared)" : "");
        if (in != 0xFFFF)
            last = in;
        hh_wr16(DRM_PAD_GAMEIN, 0xFFFF);
    }
    if (sFresh && sHeld) /* no read since the last wake: that wake's step saw these presses */
        for (i = 0; i < 4; i++) {
            hh_wr16(DRM_PAD_TRIG + 2 * i, 0);
            hh_wr16(DRM_PAD_REP + 2 * i, 0);
        }
    sFresh = 1;
    sMainId = (int)osGetThreadId(NULL);
    sWakeVi = hh_vicount;
}

void hh_drm_pad_read(uint8_t *rdram, recomp_context *ctx)
{
    int i, b, held;
    const uint32_t delay = hh_rd16(DRM_PAD_DELAY), rate = hh_rd16(DRM_PAD_RATE);

    ctx->r4 = (int32_t)DRM_PAD_SIQ;
    hle_osContStartReadData(rdram, ctx);
    ctx->r4 = (int32_t)DRM_PAD_SIQ;
    ctx->r5 = 0;
    ctx->r6 = 1; /* OS_MESG_BLOCK */
    hle_osRecvMesg(rdram, ctx);
    ctx->r4 = (int32_t)DRM_PAD_DATA;
    hle_osContGetReadData(rdram, ctx);

    held = drm_padhold() && sMainId >= 0 && (int)osGetThreadId(NULL) != sMainId &&
           hh_vicount - sWakeVi <= DRM_PADHOLD_VI;
    if (!held || sFresh || (sUsed && drm_padused())) { /* a read the play tick used is not handed on to the next */
        memset(sTrigAcc, 0, sizeof(sTrigAcc));
        memset(sRepAcc, 0, sizeof(sRepAcc));
    }
    sFresh = 0;
    sUsed = 0;
    sHeld = held;
    for (i = 0; i < 4; i++) {
        const uint16_t cur = hh_rd16(DRM_PAD_DATA + 6 * i), prev = hh_rd16(DRM_PAD_PREV + 2 * i);
        const uint16_t mask = hh_rd16(DRM_PAD_MASK + 2 * i);
        uint16_t trig = cur & (uint16_t)~prev, rep = 0;
        hh_wr16(DRM_PAD_CUR + 2 * i, cur);
        for (b = 0; b < 16; b++) {
            const uint16_t bit = (uint16_t)(0x8000u >> b);
            const uint32_t ca = DRM_PAD_COUNT + 32 * i + 2 * b;
            uint16_t n;
            if (!(mask & bit))
                continue;
            if (!(cur & bit)) {
                hh_wr16(ca, 0);
                continue;
            }
            n = (uint16_t)(hh_rd16(ca) + 1);
            hh_wr16(ca, n);
            if (n == 1 || (n >= delay && rate != 0 && (n - delay) % rate == 0))
                rep |= bit;
        }
        if (held) {
            trig = sTrigAcc[i] |= trig;
            rep = sRepAcc[i] |= rep;
        }
        if (i == 0 && drm_padtrace())
            fprintf(stderr, "[pad] vi %u read t%d cur %04X trig %04X rep %04X n %u/%u/%u%s\n", hh_vicount, (int)osGetThreadId(NULL),
                    cur, trig, rep,
                    hh_rd16(DRM_PAD_COUNT + 2 * 7), delay, rate, held ? "" : " (as the game)");
        hh_wr16(DRM_PAD_TRIG + 2 * i, trig);
        hh_wr16(DRM_PAD_REP + 2 * i, rep);
        hh_wr16(DRM_PAD_PREV + 2 * i, cur);
    }
}

/* The players' input for a play tick (0x8006D150, from our disassembly): per player, pressed A/B and L/R, repeating
 * d-pad left/right, and held d-pad down while neither left nor right is held, into u16[4] at 0x800F48B8.
 *
 * In play the game reads the pad on its own play thread, and each read is followed by its tick (0x80071624: wait for
 * its timer, read, this, then the tick), so every read already reaches its step. TEST3's hold then handed one read's
 * presses on to the next read: at 30 fps the two reads of a frame come between two retrace wakes of the main thread,
 * and the second tick saw the first one's press or repeat again (one tap: two columns; a held direction moved twice
 * per repeat). So a read used here is never ORed into the next one (sUsed). */
#define DRM_PAD_NMODE  0x800EFCD0u /* the game mode: players = 1 (0, 3), 2 (1), 4 (other) */
#define DRM_PAD_PLCOM  0x8012374Cu /* u8 per player (964 bytes apart): nonzero, a COM */
#define DRM_PAD_PLPAD  0x800EBD16u /* u8[4] the controller of each player */
#define DRM_PAD_PADOK  0x800FAD31u /* u8[4] a controller is plugged in */
void hh_drm_pad_input(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t mode = hh_rd32(DRM_PAD_NMODE);
    const int n = mode == 1 ? 2 : (mode == 0 || mode == 3) ? 1 : 4;
    int i;
    (void)rdram;
    (void)ctx;
    sUsed = 1;
    for (i = 0; i < n; i++) {
        const uint32_t c = hh_rd8(DRM_PAD_PLPAD + i);
        uint16_t in, cur;
        if (hh_rd8(DRM_PAD_PLCOM + 964u * i) != 0 || hh_rd8(DRM_PAD_PADOK + c) == 0)
            continue;
        in = (uint16_t)((hh_rd16(DRM_PAD_TRIG + 2 * c) & 0xC030u) | (hh_rd16(DRM_PAD_REP + 2 * c) & 0x0300u));
        hh_wr16(DRM_PAD_GAMEIN + 2 * i, in);
        cur = hh_rd16(DRM_PAD_CUR + 2 * c);
        if (!(cur & 0x0300u))
            hh_wr16(DRM_PAD_GAMEIN + 2 * i, (uint16_t)(in | (cur & 0x0400u)));
    }
}

/* hh_rate.c: an even picture rate (SNAP_STEADY, default on; SNAP_STEADY=0: as before).
 *
 * The game's loop (src/sys/gtl.c) turns at every retrace: it updates, and draws when gtlFrameCounter is a multiple of the
 * scene's draw interval and one of its two graphics contexts is free. The interval is 2 in the courses, the lab, the album and
 * the report (30 pictures a second), 1 in the logos, the intro, the title and the main menu (60). The next picture is begun once
 * the one before was swapped in at a retrace (two framebuffers), so the time of a picture is rounded up: 16 ms of drawing give
 * 60 a second, 17 give 30, 34 give 20. A scene whose work goes over and under one of these limits by a millisecond switched back
 * and forth (the owner's log: 60, 45, 38, 32, 28, 21 inside the intro). The scene's own speed is right all the time.
 *
 * With SNAP_STEADY, in a scene whose interval is 1:
 *  - when 3 of the last 32 pictures found no context free and one takes over 14.5 ms of work, the interval is 2, as in the
 *    courses: an even 30, two retraces of the scene from each picture to the next;
 *  - it goes back to 1 when a picture and its two updates took under 13 ms (of 16.7) for 5 seconds of pictures; each time that
 *    turns out wrong within 10 seconds the next try waits twice as long, up to 30 seconds. A new scene starts at its own
 *    interval.
 * A long picture now and then (a load, a texture) changes nothing, nor do a scene's first 16. Scenes that hold 60 are left alone.
 *
 * In every scene at 30 the picture goes up at its own refresh of the panel (gfx/hh_panel.h): two after the retrace it was started
 * at -- or one, where all of them are ready by then. Before it went up as soon as it was ready, at the next refresh or the one
 * after it, as its drawing took 14 ms or 18.
 *
 * A picture halfway between two frames at 30 (gfx/hh_between.h) goes up one retrace after the start, the frame's own two after it.
 *
 * Unpaced runs (SNAP_NOPACE, the tests' pictures) have no time to measure: the game's own interval. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "hh_os.h"
#include "gfx/hh_between.h"
#include "savestate.h" /* SAVESTATE_EXCLUDE: all of it is about this machine's time, not the game's */

extern unsigned int hh_vicount;
extern unsigned long long hh_host_ns(void);
extern uint32_t hh_fence_us; /* hh_gfx.c: waits for the screen */
extern uint64_t hh_vi_host_ns(unsigned vi);
extern double hh_os_real_retraces(void);

#define RATE_WAIT 150         /* pictures with room before 60 is tried again (5 s) */
#define RATE_WAIT_MAX 900
#define RATE_ROOM_US 13000u
#define RATE_BAD_US 16000u
#define RATE_FULL_US 14500u  /* more than this a picture does not hold 60 */
#define RATE_MISSED 3
#define RATE_FIRST 16         /* a scene's first pictures (its loads, its textures' imports) are not judged */

static int sOn SAVESTATE_EXCLUDE = -1;
static int sHold SAVESTATE_EXCLUDE;                        /* a picture every 2nd retrace in a scene that asks for each */
static uint32_t sMissed SAVESTATE_EXCLUDE;                 /* the last 32 pictures asked for: 1 = no context was free */
static int sSeen SAVESTATE_EXCLUDE;                        /* pictures of this scene, up to RATE_FIRST */
static int sRoom SAVESTATE_EXCLUDE, sWait SAVESTATE_EXCLUDE = RATE_WAIT;
static unsigned sBackVi SAVESTATE_EXCLUDE;                 /* the retrace 60 was tried again at; 0 = not in this scene */
static uint64_t sLastNs SAVESTATE_EXCLUDE;                 /* the last turn of the loop: when it began, the waits so far */
static uint32_t sLastIdle SAVESTATE_EXCLUDE;
static uint32_t sAcc SAVESTATE_EXCLUDE;                    /* work since the last picture was started, us */
static uint32_t sWork SAVESTATE_EXCLUDE;                   /* a picture's work with its updates, us, smoothed */
static int sStep SAVESTATE_EXCLUDE = 1;                    /* the interval in use */
static unsigned sFrom[2] SAVESTATE_EXCLUDE;                /* the retraces the pictures in work were started at, the older first */
static int sFromN SAVESTATE_EXCLUDE;
static int sAfter SAVESTATE_EXCLUDE = 2, sEarly SAVESTATE_EXCLUDE, sLate SAVESTATE_EXCLUDE; /* it goes up that many retraces after */

static unsigned sGotVi SAVESTATE_EXCLUDE;                  /* the retrace the last picture was started at, and how many after the one before */
static uint32_t sOwn SAVESTATE_EXCLUDE;                    /* a frame's own picture, us to draw, smoothed */
static int sGap SAVESTATE_EXCLUDE, sTwo SAVESTATE_EXCLUDE; /* this frame has a picture halfway */

static int rate_on(void)
{
    if (sOn < 0) {
        const char *e = getenv("SNAP_STEADY");
        sOn = !(e && e[0] == '0') && hh_os_real_retraces() >= 0.0;
        if (hh_os_real_retraces() >= 0.0) fprintf(stderr, "steady: %s\n", sOn ? "on (a scene that can't hold 60 stays at an even 30; SNAP_STEADY=0 off)" : "off");
    }
    return sOn;
}
int hh_minstep(void) { return sHold ? 2 : 1; } /* the PERF line: 2 = an even 30 in a scene that asks for 60 */

unsigned snap_scenes SAVESTATE_EXCLUDE; /* scenes begun: hh_between_game.scene (hh_snap.c) */
/* gtl.c gtlMain: a scene begins */
void hh_rate_scene(void)
{
    if (sHold && rate_on()) printf("STEADY 60: a new scene, vi %u\n", hh_vicount);
    snap_scenes++;
    sHold = 0; sMissed = 0; sSeen = 0; sRoom = 0; sWait = RATE_WAIT; sBackVi = 0; sLastNs = 0; sAcc = sWork = 0; sFromN = 0;
}

/* gtl.c gtlMain, each turn of the loop once it has its retrace: the turn before is measured */
void hh_rate_turn(void)
{
    const uint64_t now = hh_host_ns();
    const uint32_t idle = hh_os_acct_us[HH_ACCT_SLEEP] + hh_os_acct_us[HH_ACCT_HOOK] + hh_fence_us;
    const uint64_t wall = (now - sLastNs) / 1000u;
    const uint32_t waits = idle - sLastIdle;
    if (sLastNs != 0 && wall < 500000u && wall > waits) sAcc += (uint32_t)wall - waits; /* (longer: a menu, a state load) */
    sLastNs = now; sLastIdle = idle;
}

/* gtl.c gtlMain: does this turn draw? (the game's test: the counter a multiple of the interval) */
int hh_rate_draw(unsigned counter, int interval)
{
    sStep = sHold && interval == 1 ? 2 : interval;
    return counter % (unsigned)sStep == 0;
}

/* gtl.c gtlMain: it asked for a graphics context, got: one was free, the picture is started */
int hh_rate_start(int interval, int got)
{
    const unsigned vi = hh_vicount;
    uint32_t work = sAcc;
    if (got) { sGap = (int)(vi - sGotVi); sGotVi = vi; }
    if (!rate_on()) return got;
    if (got) {
        if (sFromN == 2) { sFrom[0] = sFrom[1]; sFromN = 1; }
        sFrom[sFromN++] = vi;
        sAcc = 0;
        if (work > 60000u) work = 60000u;
        sWork = sWork ? (sWork * 7 + work) / 8 : work;
    }
    if (sSeen < RATE_FIRST) { sSeen += got; sMissed = 0; sWork = 0; return got; }
    if (interval != 1) return got;
    if (!sHold) {
        sMissed = sMissed << 1 | !got;
        if (__builtin_popcount(sMissed) >= RATE_MISSED && sWork > RATE_FULL_US) {
            if (sBackVi && vi - sBackVi < 600) { if ((sWait *= 2) > RATE_WAIT_MAX) sWait = RATE_WAIT_MAX; }
            else if (sBackVi && vi - sBackVi > 3600) sWait = RATE_WAIT;
            printf("STEADY 30: vi %u, %d of the last 32 pictures had to wait, work %.1f ms; 60 again after %d pictures under %.0f ms\n",
                   vi, __builtin_popcount(sMissed), sWork / 1000.0, sWait, RATE_ROOM_US / 1000.0);
            fflush(stdout);
            sHold = 1; sRoom = 0;
        }
    } else if (got) {
        if (work < RATE_ROOM_US) sRoom++;
        else if (work > RATE_BAD_US) sRoom /= 2;
        if (sRoom >= sWait) {
            printf("STEADY 60: vi %u, work %.1f ms\n", vi, sWork / 1000.0);
            fflush(stdout);
            sHold = 0; sMissed = 0; sBackVi = vi ? vi : 1;
        }
    }
    return got;
}

/* the picture in work (hh_gfx.c): the host time of the retrace it was started at, 0: not known */
static uint64_t rate_from(unsigned *vi)
{
    const uint64_t now = hh_host_ns();
    int i;
    for (i = 0; i < sFromN; i++) { /* (one of before a state load: not it) */
        const uint64_t from = hh_vi_host_ns(*vi = sFrom[i]);
        if (from && now >= from && now - from <= 200000000u) return from;
    }
    return 0;
}

/* gfx/hh_between.h, before a frame is drawn: is it one of an even 30 a second, two retraces after the one before? */
int hh_between_due(long *since_us, long *period_us)
{
    extern int hh_vi_black_game;
    unsigned vi;
    uint64_t from;
    sTwo = 0;
    if (sStep != 2 || sGap != 2 || hh_vi_black_game) return 0;
    *since_us = -1; *period_us = 33333;
    if (hh_os_real_retraces() < 0.0) return 1;
    if (!rate_on() || !(from = rate_from(&vi))) return 0;
    if (sWork == 0 || sOwn == 0) return 0; /* a scene's first pictures */
    *since_us = (long)((hh_host_ns() - from) / 1000u);
    /* the game's other turn, at the retrace between, waits for the pictures and has to fit as well: what a picture's work is
     * more than what is done by now and its drawing. It comes after the frame's own picture, whose time to spare (hh_between.c)
     * is its own too, but for a millisecond. */
    { const long other = (long)sWork - (long)sOwn - *since_us - 1500; if (other > 0) *period_us -= other; }
    return 1;
}
/* a frame's own picture took so long to draw, in us */
void hh_rate_own(uint32_t us) { if (us < 60000u) sOwn = sOwn ? (sOwn * 7 + us) / 8 : us; }
/* the picture halfway is drawn, in us: it is not the scene's work */
void hh_rate_two(uint32_t us) { sTwo = 1; sLastIdle -= us; }

/* gfx_sdl12.c, a picture ready: the host time (ns) it is due on the panel; 0 = at once */
uint64_t hh_rate_slot(void)
{
    const uint64_t now = hh_host_ns();
    uint64_t from = 0;
    unsigned vi = 0;
    if (hh_between_drawing) return rate_from(&vi) ? hh_vi_host_ns(vi + 1u) : 0;
    while (sFromN > 0 && !from) { /* (one of before a state load: not it) */
        vi = sFrom[0]; sFrom[0] = sFrom[1]; sFromN--;
        from = hh_vi_host_ns(vi);
        if (now < from || now - from > 200000000u) from = 0;
    }
    if (!from || sStep != 2) { sEarly = sLate = 0; return 0; }
    if (sTwo) { sEarly = sLate = 0; sAfter = 2; }
    else
    if (now - from > 15000000u) { sEarly = 0; if (sAfter == 1 && ++sLate >= 2) sAfter = 2; }
    else if (now - from < 13000000u) { if (++sEarly >= 120) { sLate = 0; sAfter = 1; } }
    return hh_vi_host_ns(vi + (unsigned)sAfter);
}

/* Even pictures for a game that runs in one loop: wait for the frame's time, run it, draw it, hand it over (included by
 * gfx_sdl12.c only; the same file in every game that has it; hh_panel.h, the same as in the others, does the waiting).
 *
 * The loop's clock was the CPU's (33 ms a frame, or 16.667 a tick), and each picture went up as soon as it was drawn, at the
 * panel's next refresh. The panel's refresh is 16.73 ms, so the two slid past each other: where pictures came ready close to
 * a refresh, some stayed up for 1 or 3 refreshes in place of 2; at 60 a second they came faster than the panel takes them,
 * the game waited for it with two pictures queued, and dropped one every few seconds.
 *
 * Here the loop runs on the panel: each frame's picture has its own refresh (sLeadUp), one, two or three after the one before
 * as the game asks, and the frame begins sLead before it. The present thread holds the picture for that refresh, so it is up
 * for exactly the game's step.
 *  - sLead is what the last few seconds' pictures took from the frame's time to the flip, and 1.5 ms (2.5 with two pictures
 *    a frame, where one late picture makes the next ones late as well; at most 0.85 of a
 *    refresh over the step: the present thread has to have taken the picture before): no longer than the game needs, and no
 *    picture that is a millisecond or two slower than the others misses its refresh.
 *  - A frame that begins late by less than a refresh keeps its refresh and catches up; by more, it takes the next one free
 *    (a game of 60 ticks a second, lead_tick: its ticks keep their times and it leaves out a picture, as before).
 *  - Three pictures in a row a refresh late: they are given the refresh they do go up at (nothing moves on the panel), and
 *    sLead comes back down from there.
 * The game's second is the panel's, 0.4% longer than the CPU clock's (the sound's own feedback follows it).
 *
 * <GAME>_PANEL=0, a panel that is not at 60 Hz or whose refresh is not known (yet): the loop's own clock, each picture as
 * soon as it is ready, as before. Either way hh_shown counts for how many refreshes each stayed up (the log's SHOWN line). */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
static void hh_os_shift_clock(long ns) { (void)ns; } /* (hh_panel.h pulls the clock of a game with retraces; not used here) */
#include "hh_panel.h"
#pragma GCC diagnostic pop

unsigned hh_shown[4] SAVESTATE_EXCLUDE;       /* pictures up for 1, 2, 3, more refreshes */
#define LEAD_OLD INT64_MIN
static int sLeadOn SAVESTATE_EXCLUDE = -1;
static double sLeadP SAVESTATE_EXCLUDE;       /* ns, the refresh (0: the loop's own clock) */
static int64_t sLead SAVESTATE_EXCLUDE = 24000000;
static uint64_t sLeadUp SAVESTATE_EXCLUDE;    /* the coming frame's refresh */
static uint64_t sLeadT SAVESTATE_EXCLUDE, sLeadSlot SAVESTATE_EXCLUDE; /* the running frame's time, and its picture's (half a refresh before its own) */
static uint64_t sLeadT2 SAVESTATE_EXCLUDE, sLeadSlot2 SAVESTATE_EXCLUDE; /* the same, kept for a second picture */
static int64_t sLeadPeak SAVESTATE_EXCLUDE, sLeadTook SAVESTATE_EXCLUDE, sLeadMost SAVESTATE_EXCLUDE;
static uint64_t sLeadAt SAVESTATE_EXCLUDE;
static int64_t sLeadBlit SAVESTATE_EXCLUDE = 4000000; /* the present thread: a picture taken to the flip, the most lately */
static int sLeadBehind SAVESTATE_EXCLUDE;     /* pictures in a row that went up one refresh after their own */
static int sLeadTwo SAVESTATE_EXCLUDE;        /* the last frame had two pictures: one frame with a single picture catches up, before the times are moved */
/* the picture handed over */
static uint64_t sPresSlot SAVESTATE_EXCLUDE;  /* 0: at once */
static uint64_t sUpSlot SAVESTATE_EXCLUDE, sUpTaken SAVESTATE_EXCLUDE;

/* the game thread, where the loop waits for its frame: how late that is, ns (under 0: early), or LEAD_OLD: the loop's own
 * clock */
static int64_t lead_late(void)
{
    const uint64_t up = __atomic_load_n(&sPanUpPub, __ATOMIC_ACQUIRE), now = hh_host_ns();
    const double p = (double)__atomic_load_n(&sPanPPub, __ATOMIC_RELAXED);
    if (sLeadOn < 0) { const char *e = getenv(HH_ENV("PANEL")); sLeadOn = !(e && e[0] == '0'); }
    if (!sLeadOn || !up || fabs(p - 16666667.0) > 300000.0) { sLeadP = 0; sLeadUp = 0; sLeadT2 = sLeadSlot2 = 0; sLeadTwo = 0; return LEAD_OLD; }
    sLeadP = p;
    if (sLeadTook) { /* the last picture's; one slow one (a load, a screenshot) counts for a millisecond */
        const int64_t t = sLeadTook + __atomic_load_n(&sLeadBlit, __ATOMIC_RELAXED);
        sLeadTook = 0;
        sLeadPeak -= 20000;
        if (t > sLeadPeak) sLeadPeak = t < sLeadPeak + 1000000 ? t : sLeadPeak + 1000000;
        const int64_t to = sLeadPeak + (sLeadTwo ? 2500000 : 1500000), d = (to < sLeadMost ? to : sLeadMost) - sLead;
        sLead += d > 500000 ? 500000 : d > 0 ? d : d / 64;
    }
    if (sLeadUp && __atomic_load_n(&sLeadBehind, __ATOMIC_RELAXED) >= (sLeadTwo ? 6 : 3) && sLead < sLeadMost - (int64_t)(p / 2)) {
        __atomic_store_n(&sLeadBehind, -3, __ATOMIC_RELAXED); /* (those on their way have their old one) */
        sLeadUp += (uint64_t)p; sLead += (int64_t)p;
    }
    if (!sLeadUp || (int64_t)(now - sLeadUp) > 500000000 || (int64_t)(sLeadUp - now) > 200000000) sLeadUp = now + (uint64_t)sLead + (uint64_t)(p / 2); /* (the first, after a menu, a load) */
    sLeadUp = up + (uint64_t)(int64_t)(floor((double)(int64_t)(sLeadUp - up) / p + 0.5) * p); /* (the grid as the last flips had it) */
    return (int64_t)(now - (sLeadUp - (uint64_t)sLead));
}
static void lead_wait(void) { panel_yield_until(sLeadUp - (uint64_t)sLead); }
/* the frame begins: its picture's refresh is sLeadUp, the next frame's `step` after; a frame late by `slip` ns or more is given
 * the next refresh free, one late by less catches up; most: the longest sLead, in refreshes */
static void lead_begin_step(int step, double most, int64_t slip)
{
    int64_t late;
    sLeadT = sLeadT2 = 0; sLeadSlot = sLeadSlot2 = 0; sLeadTwo = 0;
    if (!sLeadUp) return;
    late = (int64_t)(hh_host_ns() - (sLeadUp - (uint64_t)sLead));
    if (late >= slip) sLeadUp += (uint64_t)(floor((double)late / sLeadP) * sLeadP);
    sLeadT = sLeadUp - (uint64_t)sLead;
    sLeadSlot = sLeadUp - (uint64_t)(sLeadP / 2);
    sLeadT2 = sLeadT; sLeadSlot2 = sLeadSlot;
    sLeadMost = (int64_t)(most * sLeadP);
    sLeadUp += (uint64_t)((double)step * sLeadP);
}
/* a game whose frame is a picture; vis: how many refreshes it gives it (0: no picture this time) */
static __attribute__((unused)) void lead_begin(int vis) { lead_begin_step(vis, (double)vis + 0.85, (int64_t)sLeadP); }
/* a game of 60 ticks a second that leaves pictures out rather than run slow: a late tick keeps its time (up to 0.1 s) */
static __attribute__((unused)) void lead_tick(void) { lead_begin_step(1, 1.85, 100000000); }
/* the game thread, a picture drawn: before it waits for the present thread to have taken the last one, after, and handing it over */
static void lead_ready(void) { sLeadAt = hh_host_ns(); }
static void lead_taken(void) { if (sLeadT) sLeadAt = sLeadT + (hh_host_ns() - sLeadAt); }
static void lead_due(void)
{
    sPresSlot = sLeadSlot; /* (a second picture in one frame: at once) */
    if (sLeadT) { const int64_t took = (int64_t)(hh_host_ns() - sLeadAt); if (took > sLeadTook) sLeadTook = took; }
    sLeadT = sLeadSlot = 0;
}
/* a second picture in the same frame, for the refresh after the first's (the first is handed over) */
static __attribute__((unused)) void lead_again(void)
{
    if (!sLeadT2) return;
    sLeadTwo = 1;
    sLeadT = sLeadT2 + (uint64_t)sLeadP; sLeadSlot = sLeadSlot2 + (uint64_t)sLeadP;
    sLeadT2 = sLeadSlot2 = 0;
}
/* the present thread: the picture taken (under the lock), before the flip and after it */
static void lead_take(void) { sUpSlot = sPresSlot; sUpTaken = hh_host_ns(); }
static void lead_hold(void)
{
    const int64_t b = (int64_t)(hh_host_ns() - sUpTaken), m = sLeadBlit - 20000;
    __atomic_store_n(&sLeadBlit, b < m ? m : b < m + 1000000 ? b : m + 1000000, __ATOMIC_RELAXED);
    if (sUpSlot || sPanMode < 0) panel_wait(sUpSlot);
}
static void lead_up(void)
{
    static uint64_t was SAVESTATE_EXCLUDE;
    uint64_t t;
    if (sPanMode > PANEL_OFF) {
        const int64_t d = (panel_up(), (int64_t)(sPanUp - sUpSlot));
        const int b = __atomic_load_n(&sLeadBehind, __ATOMIC_RELAXED);
        if (sUpSlot) __atomic_store_n(&sLeadBehind, b < 0 ? b + 1 : d > (int64_t)sPanP && d < (int64_t)(2 * sPanP) ? b + 1 : 0, __ATOMIC_RELAXED);
    } else if (sPanSim0) panel_sim_refresh(); /* (tests: the old way on the same panel) */
    t = hh_host_ns();
    if (was) {
        const unsigned ms = (unsigned)((t - was) / 1000000u);
        hh_shown[ms < 25 ? 0 : ms < 42 ? 1 : ms < 59 ? 2 : 3]++;
    }
    was = t;
}

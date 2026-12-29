/* The picture queue: both cores draw a picture's rows while the game thread goes on with the display list (included by the soft
 * renderers only; the same file in Diddy Kong Racing, Mario Kart 64, Star Fox 64 and Super Mario 64).
 *
 * Before, one triangle at a time was shared: the second core stood still while the first one worked out the next triangle,
 * and at every one of them one core waited for the other. Here what is to be drawn is kept (RqJob, the includer's: a triangle
 * with its set-up done, a sprite), in the order of the display list, and the screen is divided into bands of RQ_BAND lines. A
 * core takes a band nobody has, draws in it what has come since it was last looked at, in order, and gives it back. A pixel is
 * in one band, so it gets the same writes in the same order as before, by the same code from the same values: the same
 * picture to the bit. The game thread takes bands as well when the display list is done (rq_drain) and when there is no place left.
 *
 * The includer gives, before it, typedef struct {...} RqJob, and somewhere the two functions below: rq_draw draws the lines
 * y0 <= y < y1 of a job (never past a band) and returns the pixels; it only reads *j, for both cores can be at two bands of one
 * job. rq_done: the second core, at the end of its part (its thread's counters). */
#ifndef HH_ROWQ_H
#define HH_ROWQ_H
#include <sched.h>
#define RQ_JOBS  512 /* a power of two */
#define RQ_BAND  16
#define RQ_BANDS 24  /* 384 lines */
#ifndef RQ_ENV
#error "RQ_ENV: the switch's name"
#endif
static uint32_t rq_draw(RqJob *j, int y0, int y1);
static void rq_done(int worker);
static RqJob *sRqJob SAVESTATE_EXCLUDE;
static short sRqY[RQ_JOBS][2] SAVESTATE_EXCLUDE;              /* the lines a job touches */
static volatile unsigned sRqN SAVESTATE_EXCLUDE;              /* jobs given so far (never goes back) */
static volatile int sRqEnd SAVESTATE_EXCLUDE;                 /* no more come before the drain is over */
static struct { volatile unsigned pos; volatile int taken; int pad[14]; } sRqB[RQ_BANDS] __attribute__((aligned(64))) SAVESTATE_EXCLUDE;
static int sRqNB SAVESTATE_EXCLUDE;                           /* bands of the present target */
static unsigned sRqFrom SAVESTATE_EXCLUDE;                    /* sRqN when the queue was last empty */
static unsigned sRqWork SAVESTATE_EXCLUDE;                    /* about how many pixels are waiting before the second core is called */
static int sRqOpen SAVESTATE_EXCLUDE;                         /* the second core is on it */
static int sRqOn SAVESTATE_EXCLUDE = -1;
static unsigned sRqEpoch SAVESTATE_EXCLUDE = 1;               /* one more at every drain: what a cache handed to the queue is stamped with it */
static uint32_t sRqWpx SAVESTATE_EXCLUDE, sRqPx SAVESTATE_EXCLUDE;
/* for the log, since the last line: pictures' queues, jobs, pixels and the second core's share, us the game thread waited at the end, times there was no place */
static unsigned sRqLog[6] SAVESTATE_EXCLUDE;
#ifndef RQ_BLIT
extern volatile int gMiyooPresBlit; /* miyoo_worker.c: the present thread enlarges a picture, the second core is its */
#define RQ_BLIT gMiyooPresBlit
#endif
#ifndef RQ_FREE
#define RQ_FREE() 1                 /* 0: another job is still on the second core */
#endif

static inline void rq_relax(void) {
#if defined(__arm__) || defined(__aarch64__)
    __asm__ __volatile__("yield" ::: "memory");
#else
    __asm__ __volatile__("" ::: "memory");
#endif
}
/* what is waiting in band b, if nobody has it; 1: something was drawn */
static int rq_band(int b, int worker, uint32_t *px) {
    unsigned p, n;
    const int y0 = b * RQ_BAND, y1 = y0 + RQ_BAND;
    if (__atomic_load_n(&sRqB[b].taken, __ATOMIC_RELAXED) || sRqB[b].pos == __atomic_load_n(&sRqN, __ATOMIC_ACQUIRE)) return 0;
    if (__atomic_exchange_n(&sRqB[b].taken, 1, __ATOMIC_ACQUIRE)) return 0;
    p = sRqB[b].pos;
    n = __atomic_load_n(&sRqN, __ATOMIC_ACQUIRE);
    for (; p != n; p++) {
        const short *const y = sRqY[p & (RQ_JOBS - 1)];
        if (y[1] <= y0 || y[0] >= y1) continue;
        if (worker && __builtin_expect(RQ_BLIT, 0)) break; /* the band stays free for the game's core meanwhile */
        *px += rq_draw(&sRqJob[p & (RQ_JOBS - 1)], y[0] > y0 ? y[0] : y0, y[1] < y1 ? y[1] : y1);
    }
    __atomic_store_n(&sRqB[b].pos, p, __ATOMIC_RELEASE);
    __atomic_store_n(&sRqB[b].taken, 0, __ATOMIC_RELEASE);
    return 1;
}
/* bands with something left; *free: those nobody has */
static int rq_left(int *nfree) {
    const unsigned n = __atomic_load_n(&sRqN, __ATOMIC_ACQUIRE);
    int left = 0, f = 0;
    for (int b = 0; b < sRqNB; b++) {
        const int t = __atomic_load_n(&sRqB[b].taken, __ATOMIC_ACQUIRE);
        if (t || __atomic_load_n(&sRqB[b].pos, __ATOMIC_ACQUIRE) != n) { left++; if (!t) f++; }
    }
    *nfree = f;
    return left;
}
/* the second core, from the bottom band up, until the end */
static void rq_worker(void *unused) {
    uint32_t px = 0;
    unsigned idle = 0;
    (void)unused;
    for (;;) {
        const int end = __atomic_load_n(&sRqEnd, __ATOMIC_ACQUIRE); /* read first: every job before it is then seen */
        int did = 0;
        if (RQ_BLIT) { sched_yield(); if (!end) continue; }
        else for (int b = sRqNB - 1; b >= 0; b--) did |= rq_band(b, 1, &px);
        if (did) { idle = 0; continue; }
        if (end) { int f; if (rq_left(&f) == 0 || f == 0 || RQ_BLIT) break; } /* (the game's core has the rest) */
        rq_relax();
        if ((++idle & 255u) == 0) sched_yield();
    }
    sRqWpx = px;
    rq_done(1);
}
static int rq_ready(void) {
    if (sRqOn < 0) {
        const char *e = getenv(RQ_ENV);
        sRqOn = !(e && e[0] == '0') && miyoo_worker_ready();
        if (sRqOn) { sRqJob = (RqJob *)aligned_alloc(64, (RQ_JOBS * sizeof(RqJob) + 63) & ~(size_t)63); sRqOn = sRqJob != NULL; }
    }
    return sRqOn;
}
static inline int rq_held(void) { return sRqN != sRqFrom; } /* something may still be to draw */
/* the place for the next job, to be filled in and given with rq_push */
static RqJob *rq_slot(void) {
    const unsigned n = sRqN;
    unsigned spins = 0;
    int full = 0;
    if (__builtin_expect(n - sRqFrom >= RQ_JOBS, 0)) for (;;) { /* the band furthest behind must have been past the place */
        int b, worst = -1;
        unsigned most = 0;
        for (b = 0; b < sRqNB; b++) { const unsigned d = n - __atomic_load_n(&sRqB[b].pos, __ATOMIC_ACQUIRE); if (d > most) { most = d; worst = b; } }
        if (most < RQ_JOBS) break;
        if (!full) { full = 1; sRqLog[5]++; }
        if (!rq_band(worst, 0, &sRqPx)) for (b = 0; b < sRqNB; b++) if (rq_band(b, 0, &sRqPx)) break;
        rq_relax();
        if ((++spins & 1023u) == 0) sched_yield(); /* (should the worker ever be on this core) */
    }
    return &sRqJob[n & (RQ_JOBS - 1)];
}
static void rq_push(int y0, int y1, int h, unsigned work) {
    const unsigned n = sRqN;
    if (n == sRqFrom) { /* the first since the queue was empty */
        sRqNB = (h + RQ_BAND - 1) / RQ_BAND;
        for (int b = 0; b < RQ_BANDS; b++) { sRqB[b].pos = n; sRqB[b].taken = 0; }
        sRqEnd = 0; sRqWork = 0; sRqPx = 0; sRqWpx = 0; sRqOpen = 0;
    }
    sRqY[n & (RQ_JOBS - 1)][0] = (short)y0; sRqY[n & (RQ_JOBS - 1)][1] = (short)y1;
    __atomic_store_n(&sRqN, n + 1, __ATOMIC_RELEASE);
    if (!sRqOpen && (sRqWork += work + 200) >= 4000 && RQ_FREE()) { sRqOpen = 1; miyoo_worker_run(rq_worker, NULL); } /* (less is not worth waking it) */
}
/* everything given is drawn when this returns; the pixels */
static uint32_t rq_drain(void) {
    if (sRqN == sRqFrom) return 0;
    if (!sRqOpen) for (int b = 0; b < sRqNB; b++) { /* little, or the second core had something else to do till now */
        if (sRqWork >= 4000 && RQ_FREE()) { sRqOpen = 1; miyoo_worker_run(rq_worker, NULL); break; }
        rq_band(b, 0, &sRqPx);
    }
    if (sRqOpen) {
        u32 t0 = 0;
        unsigned spins = 0;
        __atomic_store_n(&sRqEnd, 1, __ATOMIC_RELEASE);
        for (;;) {
            int did = 0, f;
            for (int b = 0; b < sRqNB; b++) did |= rq_band(b, 0, &sRqPx);
            if (did) { t0 = 0; continue; }
            if (rq_left(&f) == 0) break;
            if (!t0) t0 = port_time_us() | 1u;
            rq_relax();
            if ((++spins & 1023u) == 0) sched_yield();
        }
        if (!t0) t0 = port_time_us();
        miyoo_worker_wait();
        sRqLog[4] += port_time_us() - t0;
    }
    sRqLog[0]++; sRqLog[1] += sRqN - sRqFrom; sRqLog[2] += sRqPx + sRqWpx; sRqLog[3] += sRqWpx;
    sRqFrom = sRqN; sRqOpen = 0; sRqEpoch++;
    return sRqPx + sRqWpx;
}
#endif

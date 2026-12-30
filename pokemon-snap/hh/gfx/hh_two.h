/* Two pictures for a frame of the game, or one: the rule (included by the file that presents the pictures, or by
 * hh_between.c; the same file in every game that has it).
 *
 * A frame has two refreshes of the panel, 33.5 ms. The first rule wanted every single frame to fit into them, with room to spare,
 * by the slowest pictures of late, and gave up for seconds after the third that might not: a race whose frames took 26 to 30 ms
 * spent up to nine tenths of its time at 30 (the owner's logs, 29 December). But a frame that takes longer is no harm: it begins the
 * next one late, the pictures are started early enough for that (hh_lead.h: by up to 1.85 refreshes), and the next frame that takes
 * less makes up for it. So what counts is how late the frames get:
 *  - a frame has one picture when with two it would end more than TWO_DEBT after its time. The picture left out gives back more
 *    than ten ms, so the next frame has two again: one picture of the race stays up for two refreshes, and that is all;
 *  - when that happens again and again (more than about once a second), the scene does not fit: then all frames have one, an even 30.
 *    Back to two when the average frame has had room for a while (20 frames, twice as many each time it did not last ten
 *    seconds, up to 320), and only when it takes clearly less than when it was given up (that is forgotten bit by bit). A frame with
 *    2.5 ms of room counts for three, with 3.5 ms for eight: after an explosion or a crowd that was too much for a second, 30 is
 *    over with it, while a scene that only just does not fit still waits (before, a few explosions in a row meant ten seconds at 30);
 *  - a new scene begins with two: how the last one went says nothing about it, and its first pictures are slow (textures made for the
 *    first time), which says little: what is left out in the first second and a half counts for less than half, and the way
 *    back is short. */
#ifndef TWO_DEBT
#define TWO_DEBT   6000 /* us */
#endif
#ifndef TWO_SPARE
#define TWO_SPARE  1200
#endif
#ifndef TWO_LESS
#define TWO_LESS   1200
#endif
#ifndef TWO_DECAY
#define TWO_DECAY  0.975f
#endif
#ifndef TWO_MANY
#define TWO_MANY   3.5f
#endif
#define TWO_FRESH  45   /* frames */
#ifndef TWO_NEEDMAX
#define TWO_NEEDMAX 320
#endif
static int sTwoOn SAVESTATE_EXCLUDE = 1, sTwoRoom SAVESTATE_EXCLUDE, sTwoNeed SAVESTATE_EXCLUDE = 20, sTwoLasted SAVESTATE_EXCLUDE;
static int sTwoSince SAVESTATE_EXCLUDE, sTwoNot SAVESTATE_EXCLUDE;
static float sTwoMiss SAVESTATE_EXCLUDE;
static u32 sTwoAt SAVESTATE_EXCLUDE;
static u32 sDrawUs SAVESTATE_EXCLUDE;    /* what one picture takes to draw, now */
static u32 sDrawAvg SAVESTATE_EXCLUDE;   /* and over the last second */
static u32 sTwoTook SAVESTATE_EXCLUDE, sTwoGaveUp SAVESTATE_EXCLUDE; /* an average frame with two, and what it was when 30 was gone back to */
unsigned gTwoWhy[4] SAVESTATE_EXCLUDE;   /* the log: the frames that had no room: how many, us that weren't drawing, a picture's us, how often 30 was gone back to */

/* <GAME>_TWOLOG=1 (tests): a line for every frame, what the rule saw */
static void two_log(const char *what, u32 late, u32 other, u32 frame) {
    static int on SAVESTATE_EXCLUDE = -1; static u32 n SAVESTATE_EXCLUDE;
    if (on < 0) { const char *e = getenv(HH_ENV("TWOLOG")); on = e && e[0] == '1'; }
    n++;
    if (on) fprintf(stderr, "TWOLOG %u %s late %u other %u draw %u avg %u of %u | on %d miss %.1f room %d/%d since %d\n", (unsigned)n, what, (unsigned)late,
                    (unsigned)other, (unsigned)sDrawUs, (unsigned)sDrawAvg, (unsigned)frame, sTwoOn, sTwoMiss, sTwoRoom, sTwoNeed, sTwoSince);
}
/* a new scene: from here as at the start */
static void two_scene(void) {
    sTwoOn = 1; sTwoMiss = 0.0f; sTwoNeed = 20; sTwoLasted = 0; sTwoSince = 0; sTwoGaveUp = 0; sTwoTook = 0;
}
/* a frame that has a picture halfway (two_none: for one that has none). late: how late the frame is and what was done of it before the
 * drawing; other: what else it takes; frame: the refreshes it has: us. 1: two pictures */
static int two_rule(u32 late, u32 other, u32 frame) {
    const u32 now = port_time_us(), gap = now - sTwoAt, need = late + other + 2 * sDrawUs;
    int two = 0;
    sTwoAt = now;
    if (gap > 150000) sTwoNot += 5; /* (something was loaded) */
    if (sTwoNot >= 5) two_scene(); /* (less: a camera cut) */
    sTwoNot = 0;
    if (sTwoSince < 100000) sTwoSince++;
    sTwoMiss *= TWO_DECAY;
    if (sTwoOn) {
        two = need <= frame + TWO_DEBT;
        if (sTwoLasted < 1000) sTwoLasted++;
        if (!two) {
            gTwoWhy[0]++; gTwoWhy[1] += late + other; gTwoWhy[2] += sDrawUs;
            sTwoMiss += sTwoSince > TWO_FRESH ? 1.0f : 0.4f;
            if (sTwoMiss > TWO_MANY) { /* one picture a frame from here */
                gTwoWhy[3]++;
                sTwoOn = 0; sTwoRoom = 0;
                sTwoGaveUp = other + 2 * sDrawAvg;
                sTwoNeed = sTwoSince <= TWO_FRESH ? 10 : sTwoLasted >= 300 ? 20 : sTwoNeed < TWO_NEEDMAX ? sTwoNeed * 2 : TWO_NEEDMAX;
            }
        }
    } else {
        const u32 avg = other + 2 * sDrawAvg;
        const int room = late + avg + TWO_SPARE <= frame && (!sTwoGaveUp || avg + TWO_LESS <= sTwoGaveUp);
        sTwoRoom = room ? sTwoRoom + (late + avg + 3500 <= frame ? 8 : late + avg + 2500 <= frame ? 3 : 1) : sTwoRoom > 4 ? sTwoRoom - 4 : 0;
        if (sTwoGaveUp) sTwoGaveUp += 10;
        if (sTwoRoom >= sTwoNeed) { sTwoOn = 1; sTwoMiss = 0.0f; sTwoLasted = 0; }
    }
    two_log(two ? "two" : sTwoOn ? "no-room" : "held", late, other, frame);
    return two;
}
/* a frame without a picture halfway; n: 1 a camera cut, a menu, 5 another place */
static void two_none(int n) { sTwoNot += n; two_log("none", 0, 0, 0); }
static void two_drawn(u32 us) { /* a picture is drawn */
    const int slow = sTwoSince < TWO_FRESH ? 3 : 24;
    if (us >= 60000) return; /* (a load) */
    sDrawUs = !sDrawUs ? us : us > sDrawUs + 6000 ? sDrawUs + 1500 : (u32)((int32_t)sDrawUs + ((int32_t)us - (int32_t)sDrawUs) / 4);
    sDrawAvg = sDrawAvg ? (u32)((int32_t)sDrawAvg + ((int32_t)us - (int32_t)sDrawAvg) / slow) : us;
}

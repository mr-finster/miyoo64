/* In-between pictures (D64_SMOOTH, on). The game steps 30 times a second and drew one picture a step, so on the Mini, where a
 * picture takes 6 to 9 ms, half of the panel's refreshes brought nothing new. Here a step's picture is drawn twice: first with
 * everything halfway from where it was a step ago (the view, the things, the floors and ceilings, the weapon), then as the
 * game has it. The game's own state is put back before anything else reads it, and its steps are the same ones, 30 a second.
 *
 * What was not there a step ago, or went further than its limit (a teleport, a new camera), stands at its new place at once.
 * No in-between picture in the pause menu, on the automap, in the demo or while there is no time for two pictures a step:
 * hh_smooth_time() below. D64_SMOOTH=0: off; 2: always, in the demo too (tests). */
#include "doomdef.h"
#include "p_local.h"
#include "r_local.h"

extern char *getenv(const char *);
extern int printf(const char *, ...);
extern unsigned int hh_host_sleep_us(void); /* hh_os.c: the idle time so far */
extern unsigned int hh_vicount;

#define THINGS 2048
#define SECTORS 2048
#define STEP (72 * FRACUNIT)   /* a thing or the view a step: a plasma ball goes 40, a run about 17 */
#define LIFT (24 * FRACUNIT)   /* a floor */
#define BOB (32 * FRACUNIT)    /* the weapon, in the screen's units */

int hh_smooth_mid;             /* the picture being built is the in-between one (r_phase2.c: the sky does not move on) */
static struct { mobj_t *mo; mobjtype_t type; fixed_t x, y, z; } sThing[THINGS], sKeepT[THINGS];
static struct { fixed_t f, c; } sSec[SECTORS], sKeepS[SECTORS];
static struct { fixed_t x, y, z; angle_t a; fixed_t pitch; mobj_t *of; } sView;
static struct { state_t *st; fixed_t x, y; } sPsp[NUMPSPRITES], sKeepP[NUMPSPRITES];
static int sThings, sKept, sSectors, sHave; /* sHave: a step ago is known */

static int near(fixed_t d, fixed_t lim) { return d <= lim && d >= -lim; }
static fixed_t back(fixed_t d) { return d / 2; }

void hh_smooth_reset(void) { sHave = 0; sView.of = NULL; hh_smooth_mid = 0; } /* P_Start: another map */

/* --- is there time for two pictures a step? Off: tried when the last 32 steps left 17.5 ms or more idle each (each picture has one retrace). On: off again
 * when 3 of the last 32 steps took longer than their two retraces; the next try waits 5 s, up to 40 s. --- */
static int sOn, sTried, sWait = 150, sOff, sSteps, sLate;
static unsigned int sSleep0;
extern s32 drawsync1;

static int smooth_mode(void)
{
    static int mode = -1;
    if (mode < 0) { const char *e = getenv("D64_SMOOTH"); mode = !e ? 1 : e[0] == '0' ? 0 : e[0] == '2' ? 2 : 1; }
    return mode;
}
static int hh_smooth_time(void)
{
    if (smooth_mode() != 1) return smooth_mode();
    if (sOn && drawsync1 > 2) sLate++;
    if (sOff > 0) sOff--;
    if (sOn) sTried++;
    if (sOn && sLate >= 3) {
        sOn = 0; sLate = sSteps = 0;
        sWait = sTried > 1800 ? 150 : sWait >= 600 ? 1200 : sWait * 2;
        sOff = sWait;
        sSleep0 = hh_host_sleep_us();
        printf("SMOOTH 30 after %d steps (vi %u)\n", sTried, hh_vicount);
    }
    if (++sSteps >= 32) {
        const unsigned int now = hh_host_sleep_us(), idle = (now - sSleep0) / 32u;
        if (!sOn && sOff == 0 && idle >= 17500u && idle < 100000u) { sOn = 1; sTried = 0; printf("SMOOTH 60 (vi %u, idle %u us a step)\n", hh_vicount, idle); }
        sSleep0 = now; sSteps = 0; sLate = 0;
    }
    return sOn;
}

/* the automap is up (hh_input.c) */
int hh_d64_map_on(void) { return !gamepaused && !MenuCall && (players[0].automapflags & (AF_LINES | AF_SUBSEC)) != 0; }

/* P_Drawer, before the step's picture: 1 = draw the in-between one first (everything stands halfway until hh_smooth_end) */
int hh_smooth_begin(void)
{
    mobj_t *mo;
    int i, j;
    if (hh_smooth_mid) return 0;
    if (gamepaused || MenuCall || (players[0].automapflags & (AF_LINES | AF_SUBSEC))) return 0;
    if ((demoplayback || demorecording) && smooth_mode() != 2) return 0;
    if (!hh_smooth_time() || !sHave || sView.of != cameratarget || sSectors != numsectors) return 0;
    sKept = 0;
    for (mo = mobjhead.next, j = 0; mo != &mobjhead; mo = mo->next) {
        for (i = j; i < sThings && sThing[i].mo != mo; i++) {}
        if (i >= sThings) continue; /* new: at the list's end */
        j = i + 1;
        if (mo == cameratarget || sThing[i].type != mo->type) continue; /* (the view is hh_smooth_view's) */
        {
            const fixed_t dx = mo->x - sThing[i].x, dy = mo->y - sThing[i].y, dz = mo->z - sThing[i].z;
            if (!(dx | dy | dz) || !near(dx, STEP) || !near(dy, STEP) || !near(dz, STEP)) continue;
            sKeepT[sKept].mo = mo; sKeepT[sKept].x = mo->x; sKeepT[sKept].y = mo->y; sKeepT[sKept].z = mo->z;
            sKept++;
            mo->x -= back(dx); mo->y -= back(dy); mo->z -= back(dz);
        }
    }
    for (i = 0; i < sSectors; i++) {
        const fixed_t df = sectors[i].floorheight - sSec[i].f, dc = sectors[i].ceilingheight - sSec[i].c;
        sKeepS[i].f = sectors[i].floorheight; sKeepS[i].c = sectors[i].ceilingheight;
        if (df && near(df, LIFT)) sectors[i].floorheight -= back(df);
        if (dc && near(dc, LIFT)) sectors[i].ceilingheight -= back(dc);
    }
    for (i = 0; i < NUMPSPRITES; i++) {
        pspdef_t *p = &players[0].psprites[i];
        const fixed_t dx = p->sx - sPsp[i].x, dy = p->sy - sPsp[i].y;
        sKeepP[i].x = p->sx; sKeepP[i].y = p->sy;
        if (p->state && sPsp[i].st && near(dx, BOB) && near(dy, BOB)) { p->sx -= back(dx); p->sy -= back(dy); }
    }
    hh_smooth_mid = 1;
    return 1;
}
/* the in-between picture is built: everything back where the game has it */
void hh_smooth_end(void)
{
    int i;
    for (i = 0; i < sKept; i++) { sKeepT[i].mo->x = sKeepT[i].x; sKeepT[i].mo->y = sKeepT[i].y; sKeepT[i].mo->z = sKeepT[i].z; }
    for (i = 0; i < sSectors; i++) { sectors[i].floorheight = sKeepS[i].f; sectors[i].ceilingheight = sKeepS[i].c; }
    for (i = 0; i < NUMPSPRITES; i++) { players[0].psprites[i].sx = sKeepP[i].x; players[0].psprites[i].sy = sKeepP[i].y; }
    sKept = 0;
    hh_smooth_mid = 0;
}

/* R_RenderPlayerView: the view as the game has it; halfway for the in-between picture. For the game's own, the places are kept */
void hh_smooth_view(fixed_t *x, fixed_t *y, fixed_t *z, angle_t *a, fixed_t *pitch)
{
    mobj_t *mo;
    int i;
    if (hh_smooth_mid) {
        const fixed_t dx = *x - sView.x, dy = *y - sView.y, dz = *z - sView.z, da = (fixed_t)(*a - sView.a), dp = *pitch - sView.pitch;
        if (!near(dx, STEP) || !near(dy, STEP) || !near(dz, STEP)) return;
        *x -= back(dx); *y -= back(dy); *z -= back(dz);
        if (near(da, ANG45)) *a -= (angle_t)back(da);
        if (near(dp, ANG45)) *pitch -= back(dp);
        return;
    }
    sView.x = *x; sView.y = *y; sView.z = *z; sView.a = *a; sView.pitch = *pitch; sView.of = cameratarget;
    for (mo = mobjhead.next, sThings = 0; mo != &mobjhead && sThings < THINGS; mo = mo->next, sThings++) {
        sThing[sThings].mo = mo; sThing[sThings].type = mo->type;
        sThing[sThings].x = mo->x; sThing[sThings].y = mo->y; sThing[sThings].z = mo->z;
    }
    sSectors = numsectors <= SECTORS ? numsectors : -1;
    for (i = 0; i < sSectors; i++) { sSec[i].f = sectors[i].floorheight; sSec[i].c = sectors[i].ceilingheight; }
    for (i = 0; i < NUMPSPRITES; i++) { sPsp[i].st = players[0].psprites[i].state; sPsp[i].x = players[0].psprites[i].sx; sPsp[i].y = players[0].psprites[i].sy; }
    sHave = 1;
}

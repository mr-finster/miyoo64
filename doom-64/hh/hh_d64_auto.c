/* hh_d64_auto.c (tests): D64_AUTOPILOT=1 drives controller 1 through the current map to its exit, for the scripted
 * MAP01 run (gate 3). It reads the map the game loaded (sectors, lines), plans a route over the sectors (Dijkstra on
 * the two-sided lines a player can step through, doors and lifts counted as open), steers the stick at the next
 * line's middle, presses USE (C-right) near any special line and when stuck, fires (Z) at a monster in front, and
 * at the end faces the exit line (special 52) and uses it. The game's god mode cheat is set so a fight can't end the
 * run. Only the pad is touched: the game plays itself as if a person held the controller. */
/* the game's headers clash with the host's stdio/string: what is needed, declared here */
int printf(const char *, ...);
void *fopen(const char *, const char *);
int fprintf(void *, const char *, ...);
int fclose(void *);
char *getenv(const char *);
void *memset(void *, int, unsigned int);
#define hypot __builtin_hypot
#define atan2 __builtin_atan2
#define remainder __builtin_remainder
#define fabs __builtin_fabs
#define M_PI 3.14159265358979323846
#include "doomdef.h"
#include "r_local.h"
#include "p_local.h"
extern int nummacros;
extern macro_t **macros;

extern unsigned int hh_vicount;

#define FX(v) ((double)(v) / 65536.0)
#define MAXS 4096

static line_t *sLines; /* the map the plan belongs to */
static int sExit = -1, sPath[512], sPathN, sPathAt;
static double sLastX, sLastY;
static unsigned sLastMoveVi, sPlanVi, sStuckUntil;
static int sStuckDir;
static unsigned char sBad[8192];
static int sLoose; /* lines found blocked (stuck there) */

static int on(void)
{
    static int v = -1;
    if (v < 0) { const char *e = getenv("D64_AUTOPILOT"); v = e && e[0] == '1'; }
    return v;
}

static int passable(line_t *l, int from_front)
{
    sector_t *a, *b;
    if (l->backsector == NULL || (l->flags & ML_BLOCKING)) return 0;
    a = from_front ? l->frontsector : l->backsector;
    b = from_front ? l->backsector : l->frontsector;
    {
        player_t *pl = &players[0];
        if ((l->special & MLU_BLUE) && !pl->cards[it_bluecard] && !pl->cards[it_blueskull]) return 0;
        if ((l->special & MLU_YELLOW) && !pl->cards[it_yellowcard] && !pl->cards[it_yellowskull]) return 0;
        if ((l->special & MLU_RED) && !pl->cards[it_redcard] && !pl->cards[it_redskull]) return 0;
    }
    if (sBad[(l - lines) & 8191]) return 40; /* stuck there before: only when nothing else goes */
    if (l->special || a->tag || b->tag) return 1; /* a door or a lift (used on the way), or a sector that moves */
    if (FX(b->floorheight - a->floorheight) > 24.0) return 20; /* a ledge: maybe a lift or a door's work elsewhere */
    if (FX((a->ceilingheight < b->ceilingheight ? a->ceilingheight : b->ceilingheight) -
           (a->floorheight > b->floorheight ? a->floorheight : b->floorheight)) < 56.0)
        return 20;
    return 1;
}

static void mid(line_t *l, double *x, double *y)
{
    *x = (FX(l->v1->x) + FX(l->v2->x)) / 2;
    *y = (FX(l->v1->y) + FX(l->v2->y)) / 2;
}

/* The route runs over subsectors (convex, so a straight walk between two points of their edges stays inside): its
 * waypoints are the middles of the edges crossed. A leaf edge with no seg is a miniseg (the same sector), one with a
 * two-sided seg is a line to step over (passable()), a one-sided one is a wall. */
#define MAXSS 8192
static double sWx[1024], sWy[1024];
static int sWl[1024]; /* the line crossed at each waypoint (-1: a miniseg) */

static int sGoalSS = -1; /* a key to fetch first: its subsector (-1: the exit) */
static double sGx, sGy;
static void plan_to(mobj_t *mo)
{
    static double dist[MAXSS], px[MAXSS], py[MAXSS];
    static int done[MAXSS], prev[MAXSS], vial[MAXSS];
    static float vx[MAXSS], vy[MAXSS];
    int s0 = mo->subsector - subsectors, n = numsubsectors, i, goal = -1;
    double ex, ey;
    if (n > MAXSS) n = MAXSS;
    mid(&lines[sExit], &ex, &ey);
    for (i = 0; i < n; i++) { dist[i] = 1e30; done[i] = 0; prev[i] = -1; vial[i] = -1; }
    dist[s0] = 0; px[s0] = FX(mo->x); py[s0] = FX(mo->y);
    for (;;) {
        int u = -1, k, nv;
        subsector_t *su;
        double cx = 0, cy = 0;
        for (i = 0; i < n; i++) if (!done[i] && dist[i] < 1e29 && (u < 0 || dist[i] < dist[u])) u = i;
        if (u < 0) break;
        done[u] = 1;
        su = &subsectors[u];
        nv = su->numverts;
        if (sGoalSS >= 0) { if (u == sGoalSS) { goal = u; break; } } else
        /* the exit line is one of this subsector's edges: the goal */
        for (k = 0; k < nv; k++) {
            seg_t *sg = leafs[su->leaf + k].seg;
            if (sg && sg->linedef == &lines[sExit]) { goal = u; break; }
        }
        if (goal >= 0) break;
        for (k = 0; k < nv; k++) { cx += FX(leafs[su->leaf + k].vertex->x); cy += FX(leafs[su->leaf + k].vertex->y); }
        cx /= nv; cy /= nv;
        for (k = 0; k < nv; k++) {
            leaf_t *l0 = &leafs[su->leaf + k], *l1 = &leafs[su->leaf + (k + 1) % nv];
            seg_t *sg = l0->seg;
            double x0 = FX(l0->vertex->x), y0 = FX(l0->vertex->y), x1 = FX(l1->vertex->x), y1 = FX(l1->vertex->y);
            double mx = (x0 + x1) / 2, my = (y0 + y1) / 2, nx = y1 - y0, ny = x0 - x1, nl = hypot(nx, ny), d;
            int v, li = -1, pen = 1;
            subsector_t *ns;
            if (sg != NULL) {
                line_t *ln = sg->linedef;
                if (ln == NULL || !(pen = passable(ln, sg->frontsector == ln->frontsector))) continue;
                li = ln - lines;
            }
            if (hypot(x1 - x0, y1 - y0) < 20 && li >= 0) continue; /* too narrow to walk through */
            if (nl < 1e-6) continue;
            if (nx * (mx - cx) + ny * (my - cy) < 0) { nx = -nx; ny = -ny; } /* the edge's normal, away from the middle */
            ns = R_PointInSubsector((fixed_t)((mx + nx / nl * 4) * 65536), (fixed_t)((my + ny / nl * 4) * 65536));
            v = ns - subsectors;
            if (v < 0 || v >= n || done[v]) continue;
            d = dist[u] + hypot(mx - px[u], my - py[u]) + 1 + (pen > 1 ? pen * 64.0 : 0);
            if (d < dist[v]) { dist[v] = d; px[v] = mx; py[v] = my; prev[v] = u; vial[v] = li; vx[v] = (float)mx; vy[v] = (float)my; }
        }
    }
    sPathN = 0;
    if (goal >= 0) {
        int s = goal, m = 0;
        static double tx[1024], ty[1024];
        static int tl[1024];
        while (s != s0 && s >= 0 && m < 1000) { tx[m] = vx[s]; ty[m] = vy[s]; tl[m] = vial[s]; m++; s = prev[s]; }
        while (m > 0) { m--; sWx[sPathN] = tx[m]; sWy[sPathN] = ty[m]; sWl[sPathN] = tl[m]; sPathN++; }
    } else {
        int c = 0;
        for (i = 0; i < n; i++) c += done[i];
        printf("[auto] no route: %d subsectors reached of %d\n", c, n);
        { static int once; if (!once++) for (i = 0; i < numlines; i++) { line_t *l = &lines[i]; int a, b;
            if (!l->backsector) continue; a = l->frontsector - sectors; b = l->backsector - sectors;
            { int ra = 0, rb = 0, k; for (k = 0; k < n; k++) if (done[k]) { int z = subsectors[k].sector - sectors; ra |= z == a; rb |= z == b; }
              if (ra == rb) continue; }
            printf("[auto] frontier line %d special %x tag %d flags %x: s%d f%.0f c%.0f tag%d | s%d f%.0f c%.0f tag%d\n", i, l->special, l->tag, l->flags,
                a, FX(sectors[a].floorheight), FX(sectors[a].ceilingheight), sectors[a].tag, b, FX(sectors[b].floorheight),
                FX(sectors[b].ceilingheight), sectors[b].tag); } }
    }
    if (sGoalSS >= 0) { sWx[sPathN] = sGx; sWy[sPathN] = sGy; sWl[sPathN] = -1; }
    else { sWx[sPathN] = ex; sWy[sPathN] = ey; sWl[sPathN] = sExit; }
    sPathN++;
    sPathAt = 0;
    printf("[auto] vi %u: route from subsector %d to %s: %d waypoints%s\n", hh_vicount, s0,
           sGoalSS >= 0 ? "a key" : "the exit", sPathN, goal < 0 ? " (none found)" : "");
    if (getenv("D64_AUTOLOG")) { int k; for (k = 0; k < sPathN; k++) printf("  wp %d: %.0f,%.0f line %d\n", k, sWx[k], sWy[k], sWl[k]); }
}

/* the exit; if it can't be reached (a locked door), the nearest key on the map first */
/* a switch to press first (a door or bars that open from elsewhere, found when stuck): its line, its use point */
static int sSwitch = -1;
static unsigned sSwitchAt;
static unsigned char sUsedSw[8192];
static unsigned sDashUntil;
static double sSwX, sSwY;

static int macro_has_tag(int id, int tag)
{
    macro_t *mc;
    if (id < 0 || id >= nummacros) return 0;
    for (mc = macros[id]; ; mc++) {
        if (mc->tag == tag) return 1;
        if (mc->id == 0) break;
    }
    return 0;
}

/* the nearest unused switch (or use/shoot line) that moves a sector tagged tag */
static int find_switch(mobj_t *mo, int tag)
{
    int i, best = -1;
    double bd = 1e30;
    for (i = 0; i < numlines; i++) {
        line_t *l = &lines[i];
        int sp = l->special & 0xFFFF, act = sp & 0x1FF;
        double mx, my, dd;
        if (!sp || !(sp & (MLU_USE | MLU_CROSS)) || sUsedSw[i & 8191]) continue;
        if (!((act < 256 && l->tag == tag) || (act >= 256 && macro_has_tag(act - 256, tag)))) continue;
        mid(l, &mx, &my);
        dd = hypot(mx - FX(mo->x), my - FX(mo->y));
        if (dd < bd) { bd = dd; best = i; }
    }
    return best;
}

static void set_switch(int i)
{
    line_t *l = &lines[i];
    double mx, my, dx = FX(l->v2->x) - FX(l->v1->x), dy = FX(l->v2->y) - FX(l->v1->y), n = hypot(dx, dy);
    mid(l, &mx, &my);
    sSwitch = i;
    sSwitchAt = 0;
    if (l->special & MLU_CROSS) { sSwX = mx; sSwY = my; } /* walked over */
    else { sSwX = mx + dy / n * 28; sSwY = my - dx / n * 28; } /* in front of it (the right side of v1->v2) */
    printf("[auto] vi %u: going to switch line %d (special %x tag %d) at %.0f,%.0f\n", hh_vicount, i, l->special & 0xFFFF, l->tag, sSwX, sSwY);
}

/* the walk from (ax,ay) to (bx,by) passes no wall or step closer than a player's radius (the look-ahead that cuts corners
 * the edge-middle waypoints would make) */
static double segdist(double px, double py, double ax, double ay, double bx, double by)
{
    double vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy, t = l2 > 0 ? ((px - ax) * vx + (py - ay) * vy) / l2 : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return hypot(ax + t * vx - px, ay + t * vy - py);
}
static int clear_walk(double ax, double ay, double bx, double by)
{
    int i;
    for (i = 0; i < numlines; i++) {
        line_t *l = &lines[i];
        double x0 = FX(l->v1->x), y0 = FX(l->v1->y), x1 = FX(l->v2->x), y1 = FX(l->v2->y), d1, d2;
        if (l->backsector && passable(l, 1) == 1 && passable(l, 0) == 1) continue;
        if ((x0 < ax - 40 && x1 < ax - 40 && x0 < bx - 40 && x1 < bx - 40) || (x0 > ax + 40 && x1 > ax + 40 && x0 > bx + 40 && x1 > bx + 40) ||
            (y0 < ay - 40 && y1 < ay - 40 && y0 < by - 40 && y1 < by - 40) || (y0 > ay + 40 && y1 > ay + 40 && y0 > by + 40 && y1 > by + 40))
            continue;
        d1 = (x1 - x0) * (ay - y0) - (y1 - y0) * (ax - x0);
        d2 = (x1 - x0) * (by - y0) - (y1 - y0) * (bx - x0);
        if ((d1 < 0) != (d2 < 0)) {
            double e1 = (bx - ax) * (y0 - ay) - (by - ay) * (x0 - ax), e2 = (bx - ax) * (y1 - ay) - (by - ay) * (x1 - ax);
            if ((e1 < 0) != (e2 < 0)) return 0;
        }
        if (segdist(x0, y0, ax, ay, bx, by) < 20 || segdist(x1, y1, ax, ay, bx, by) < 20 ||
            segdist(ax, ay, x0, y0, x1, y1) < 18 || segdist(bx, by, x0, y0, x1, y1) < 18)
            return 0;
    }
    return 1;
}

static void plan(mobj_t *mo)
{
    mobj_t *m, *best = NULL;
    double bd = 1e30;
    sGoalSS = -1;
    if (sSwitch >= 0) {
        sGoalSS = R_PointInSubsector((fixed_t)(sSwX * 65536), (fixed_t)(sSwY * 65536)) - subsectors;
        sGx = sSwX; sGy = sSwY;
        plan_to(mo);
        return;
    }
    plan_to(mo);
    if (sPathN > 1 || sWl[0] == sExit && hypot(sWx[0] - FX(mo->x), sWy[0] - FX(mo->y)) < 200) return;
    for (m = mobjhead.next; m != &mobjhead; m = m->next)
        if (m->type >= MT_ITEM_BLUECARDKEY && m->type <= MT_ITEM_BLUESKULLKEY) {
            double d = hypot(FX(m->x) - FX(mo->x), FX(m->y) - FX(mo->y));
            if (d < bd) { bd = d; best = m; }
        }
    if (best == NULL) return;
    sGoalSS = best->subsector - subsectors;
    sGx = FX(best->x); sGy = FX(best->y);
    plan_to(mo);
}

void hh_d64_auto(u16 *btn, int *sx, int *sy)
{
    player_t *p = &players[0];
    mobj_t *mo = p->mo;
    double x, y, tx, ty, ang, want, err, d;
    line_t *t;
    int i;
    extern int hh_d64_level_live;
    if (!on() || !hh_d64_level_live || mo == NULL || lines == NULL || numlines <= 0 || gamemap < 1 || p->playerstate != PST_LIVE)
        return;
    { static int lastmap; if (gamemap != lastmap) { lastmap = gamemap; sLines = NULL; } }
    if (sLines != lines) { /* a new map */
        sLines = lines;
        sExit = -1;
        memset(sBad, 0, sizeof(sBad));
        for (i = 0; i < numlines; i++)
            if (SPECIALMASK(lines[i].special) == 52) { sExit = i; break; } /* the exit, not the secret one (124) */
        { /* D64_AUTOMAP=<file>: the map's lines (x0 y0 x1 y1 twosided special), for a plot */
            const char *mf = getenv("D64_AUTOMAP");
            if (mf) { void *f = fopen(mf, "w"); if (f) { for (i = 0; i < numlines; i++)
                fprintf(f, "L %d %.0f %.0f %.0f %.0f %d %x %.0f %.0f\n", i, FX(lines[i].v1->x), FX(lines[i].v1->y), FX(lines[i].v2->x), FX(lines[i].v2->y),
                        lines[i].backsector != NULL, lines[i].special, FX(lines[i].frontsector->floorheight), lines[i].backsector ? FX(lines[i].backsector->floorheight) : 0);
                { mobj_t *m; for (m = mobjhead.next; m != &mobjhead; m = m->next) fprintf(f, "T %d %.0f %.0f %d\n", m->type, FX(m->x), FX(m->y), (int)(m->subsector->sector - sectors)); }
                for (i = 0; i < numsectors; i++) fprintf(f, "S %d %.0f %.0f %d %d\n", i, FX(sectors[i].floorheight), FX(sectors[i].ceilingheight), sectors[i].tag, sectors[i].special);
                for (i = 0; i < numlines; i++) fprintf(f, "M %d %d %d %d\n", i, (int)(lines[i].frontsector - sectors), lines[i].backsector ? (int)(lines[i].backsector - sectors) : -1, lines[i].tag);
                { extern int nummacros; extern macro_t **macros; int k; for (k = 0; k < nummacros; k++) { macro_t *mc = macros[k];
                    fprintf(f, "X %d", k); for (; mc->id; mc++) fprintf(f, " [%d tag %d sp %d]", mc->id, mc->tag, mc->special); fprintf(f, " [0 tag %d sp %d]\n", mc->tag, mc->special); } }
                fclose(f); } }
        }
        printf("[auto] map %d: %d lines, exit line %d (special %x, %s)\n", gamemap, numlines, sExit,
               sExit >= 0 ? lines[sExit].special : 0, sExit >= 0 && lines[sExit].backsector ? "two-sided" : "a wall");
        if (sExit < 0) return;
        p->cheats |= CF_GODMODE;
        plan(mo);
        sPlanVi = sLastMoveVi = hh_vicount;
        sLastX = FX(mo->x); sLastY = FX(mo->y);
    }
    if (sExit < 0) return;
    { /* D64_LOOK=x,y,deg (debug): stand there once, for a frame of the place */
        static int done;
        const char *e = getenv("D64_LOOK");
        if (e && !done) { extern int atoi(const char *); extern char *strchr(const char *, int);
            const char *c1 = strchr(e, ','), *c2 = c1 ? strchr(c1 + 1, ',') : 0;
            if (c2) { done = 1; P_UnsetThingPosition(mo); mo->x = atoi(e) << 16; mo->y = atoi(c1 + 1) << 16;
                mo->angle = (angle_t)((double)atoi(c2 + 1) / 360.0 * 4294967296.0); P_SetThingPosition(mo);
                mo->z = mo->floorz = mo->subsector->sector->floorheight; } }
        if (e) { *sx = *sy = 0; *btn = 0; return; }
    }
    x = FX(mo->x); y = FX(mo->y);
    { static unsigned lastp; if (hh_vicount - lastp >= 30) { lastp = hh_vicount; printf("[auto] pos %u %.0f %.0f %.0f wp %d/%d\n", hh_vicount, x, y, FX(mo->z), sPathAt, sPathN); } }
    { /* progress: the route left to walk (to the current goal) gets 32 units shorter; a new goal starts afresh */
        static double best = 1e30, lgx, lgy;
        double rem = hypot(sWx[sPathAt] - x, sWy[sPathAt] - y);
        int k;
        for (k = sPathAt; k + 1 < sPathN; k++) rem += hypot(sWx[k + 1] - sWx[k], sWy[k + 1] - sWy[k]);
        if (sWx[sPathN - 1] != lgx || sWy[sPathN - 1] != lgy) { lgx = sWx[sPathN - 1]; lgy = sWy[sPathN - 1]; best = 1e30; }
        if (rem < best - 32) { best = rem; sLastMoveVi = hh_vicount; }
        if (hh_vicount - sLastMoveVi > 300) best = 1e30; /* after a stuck turn, measure again */
    }
    if (hh_vicount - sLastMoveVi > 300 && hh_vicount > sStuckUntil) { /* 5 s without progress */
        { int k; for (k = sPathAt; k >= 0 && k >= sPathAt - 1; k--)
            if (sWl[k] >= 0 && sWl[k] != sExit && !lines[sWl[k]].special) sBad[sWl[k] & 8191] = 1; }
        printf("[auto] vi %u: stuck at waypoint %d of %d\n", hh_vicount, sPathAt, sPathN);
        static int swTries;
        if (sSwitch >= 0 && ++swTries < 3) { /* sidestep and try again */ }
        else if (sSwitch >= 0) { /* that switch can't be reached: another */
            swTries = 0;
            printf("[auto] vi %u: switch line %d can't be reached, given up\n", hh_vicount, sSwitch);
            sUsedSw[sSwitch & 8191] = 1;
            sSwitch = -1;
            plan(mo);
        }
        if (sSwitch < 0) { /* the sectors around the blocked step: one that moves has a switch somewhere */
            int k, sw = -1;
            for (k = sPathAt; k < sPathN && k <= sPathAt + 2 && sw < 0; k++) {
                sector_t *sa = R_PointInSubsector((fixed_t)(sWx[k] * 65536), (fixed_t)(sWy[k] * 65536))->sector, *sb = NULL;
                if (sWl[k] >= 0) { sa = lines[sWl[k]].frontsector; sb = lines[sWl[k]].backsector; }
                if (sa && sa->tag) sw = find_switch(mo, sa->tag);
                if (sw < 0 && sb && sb->tag) sw = find_switch(mo, sb->tag);
            }
            if (sw < 0) { /* any moving sector touching the one we stand in */
                sector_t *se = mo->subsector->sector;
                for (k = 0; k < se->linecount && sw < 0; k++) {
                    line_t *ln = se->lines[k];
                    sector_t *o = ln->frontsector == se ? ln->backsector : ln->frontsector;
                    if (o && o->tag) sw = find_switch(mo, o->tag);
                }
            }
            if (sw >= 0) set_switch(sw);
        }
        sStuckUntil = hh_vicount + 45;
        sStuckDir = !sStuckDir;
        sLastMoveVi = hh_vicount;
        plan(mo);
    }
    if (hh_vicount < sDashUntil && sPathAt + 1 >= sPathN && hypot(sWx[sPathAt] - x, sWy[sPathAt] - y) < 32) sDashUntil = 0;
    if (hh_vicount < sDashUntil) sPlanVi = hh_vicount, sLastMoveVi = hh_vicount;
    if (hh_vicount >= sDashUntil && hh_vicount - sPlanVi > 600) { sPlanVi = hh_vicount; plan(mo); } /* doors and lifts move: a fresh route now and then */
    tx = sWx[sPathAt]; ty = sWy[sPathAt];
    d = hypot(tx - x, ty - y);
    { /* the next waypoint in a clear walk: aim there (checked a few times a second) */
        static unsigned lastc;
        if (hh_vicount - lastc >= 6) {
            lastc = hh_vicount;
            while (sPathAt + 1 < sPathN && clear_walk(x, y, sWx[sPathAt + 1], sWy[sPathAt + 1])) {
                sPathAt++; tx = sWx[sPathAt]; ty = sWy[sPathAt]; d = hypot(tx - x, ty - y);
            }
        }
    }
    /* a waypoint already behind (the player is nearer the next one than it is): skip it */
    while (sPathAt + 1 < sPathN && hypot(sWx[sPathAt + 1] - x, sWy[sPathAt + 1] - y) <
                                       hypot(sWx[sPathAt + 1] - sWx[sPathAt], sWy[sPathAt + 1] - sWy[sPathAt])) {
        sPathAt++; tx = sWx[sPathAt]; ty = sWy[sPathAt]; d = hypot(tx - x, ty - y);
    }
    while (sPathAt + 1 < sPathN && d < 32) { sPathAt++; tx = sWx[sPathAt]; ty = sWy[sPathAt]; d = hypot(tx - x, ty - y); }
    t = sWl[sPathAt] >= 0 ? &lines[sWl[sPathAt]] : NULL;
    ang = (double)(u32)mo->angle / 4294967296.0 * 2 * M_PI;
    if (sSwitch >= 0 && hypot(sSwX - x, sSwY - y) < 24) { /* at the switch: face it and press USE for a second */
        double mx, my;
        mid(&lines[sSwitch], &mx, &my);
        if (sSwitchAt == 0) sSwitchAt = hh_vicount;
        err = remainder(atan2(my - y, mx - x) - ang, 2 * M_PI);
        *sx = err > 0.05 ? -60 : err < -0.05 ? 60 : 0;
        *sy = 0;
        if (fabs(err) < 0.2 && ((hh_vicount / 8) & 1)) *btn |= R_CBUTTONS;
        if (hh_vicount - sSwitchAt > 28) {
            if (!(lines[sSwitch].special & MLU_REPEAT)) sUsedSw[sSwitch & 8191] = 1; /* a repeatable one may be needed again */
            printf("[auto] vi %u: switch line %d used\n", hh_vicount, sSwitch);
            { /* D64_DASH="<line>:x,y;x,y;...": a recorded walk to take right after that switch (a timed door) */
                const char *e = getenv("D64_DASH");
                extern long strtol(const char *, char **, int);
                char *q;
                if (e && strtol(e, &q, 10) == sSwitch && *q == ':') {
                    int n = 0;
                    q++;
                    while (*q && n < 1000) {
                        sWx[n] = strtol(q, &q, 10); if (*q == ',') q++;
                        sWy[n] = strtol(q, &q, 10); sWl[n] = -1; n++;
                        if (*q == ';') q++; else break;
                    }
                    sUsedSw[sSwitch & 8191] = 1;
                    sSwitch = -1;
                    sPathN = n; sPathAt = 0; sDashUntil = hh_vicount + 600; sPlanVi = hh_vicount;
                    printf("[auto] vi %u: the recorded dash, %d waypoints\n", hh_vicount, n);
                    return;
                }
            }
            sSwitch = -1;
            memset(sBad, 0, sizeof(sBad));
            plan(mo);
        }
        return;
    }
    want = atan2(ty - y, tx - x);
    err = remainder(want - ang, 2 * M_PI);
    *btn &= ~(Z_TRIG | R_CBUTTONS);
    *sx = err > 0.3 ? -80 : err < -0.3 ? 80 : (int)(-err * 260);
    if (*sx > 80) *sx = 80;
    if (*sx < -80) *sx = -80;
    *sy = fabs(err) < 0.5 ? 80 : fabs(err) < 1.2 ? 40 : 0;
    if (d < 96 && fabs(err) > (hh_vicount < sDashUntil ? 0.6 : 0.25)) *sy = 0; /* near the waypoint: turn first, or it is circled */
    if (hh_vicount < sStuckUntil) { /* back off and sidestep */
        *sy = -60;
        *btn |= sStuckDir ? L_TRIG : R_TRIG;
    }
    if ((t && t->special && d < 96) || sWl[sPathAt] == sExit && d < 64 || hh_vicount < sStuckUntil) {
        if ((hh_vicount / 8) & 1) *btn |= R_CBUTTONS; /* USE, pressed and released */
        if (sWl[sPathAt] == sExit && d < 40 && lines[sExit].backsector == NULL) *sy = 0; /* a switch: stand and use */
    }
    { /* a monster in sight within range: turn to it, stand and fire (god mode keeps the run going) */
        mobj_t *m, *best = NULL;
        double bd = 700;
        for (m = mobjhead.next; m != &mobjhead; m = m->next) {
            double md;
            if (m == mo || m->health <= 0 || !(m->flags & MF_COUNTKILL) || !(m->flags & MF_SHOOTABLE)) continue;
            md = hypot(FX(m->x) - x, FX(m->y) - y);
            if (md < bd && P_CheckSight(mo, m)) { bd = md; best = m; }
        }
        { /* the same target with the same health for 6 s: out of reach (or not hit), left alone for 20 s */
            static mobj_t *ign, *cur; static int curhp; static unsigned since, ignUntil;
            if (best == ign && hh_vicount < ignUntil) best = NULL;
            if (best != NULL) {
                if (best != cur || best->health != curhp) { cur = best; curhp = best->health; since = hh_vicount; }
                else if (hh_vicount - since > 360) { ign = best; ignUntil = hh_vicount + 1200; best = NULL;
                    printf("[auto] vi %u: monster out of reach, ignored\n", hh_vicount); }
            }
        }
        if (best != NULL) {
            double e2 = remainder(atan2(FX(best->y) - y, FX(best->x) - x) - ang, 2 * M_PI);
            *sx = e2 > 0.05 ? -70 : e2 < -0.05 ? 70 : (int)(-e2 * 800);
            *sy = bd < 120 ? -40 : 0;
            if (fabs(e2) < 0.12 && ((hh_vicount / 4) & 1)) *btn |= Z_TRIG;
            if (bd < 400) sLastMoveVi = hh_vicount; /* a fight is not being stuck */
        }
    }
    *btn |= L_CBUTTONS; /* run (C-left is SPEED in the default layout) */
    { /* pressed against a corner: a short strafe (the waypoints are edge middles, the player is 32 wide) */
        static double px, py; static unsigned still, strafeUntil; static int side;
        if (fabs(x - px) + fabs(y - py) > 3) { px = x; py = y; still = hh_vicount; }
        else if (*sy > 0 && hh_vicount - still > 20 && hh_vicount > strafeUntil) { strafeUntil = hh_vicount + 24; side = !side; still = hh_vicount; }
        if (hh_vicount < strafeUntil) { *btn |= side ? L_TRIG : R_TRIG; *sy = 40; }
    }
    { static unsigned lastd; if (hh_vicount - lastd >= 30) { lastd = hh_vicount;
        printf("[auto] pad %u sx %d sy %d btn %04x wp %.0f,%.0f d %.0f err %.2f sw %d s103 %.0f/%.0f s102 %.0f/%.0f\n", hh_vicount, *sx, *sy, *btn, tx, ty, d, err, sSwitch,
            FX(sectors[103].floorheight), FX(sectors[103].ceilingheight), FX(sectors[102].floorheight), FX(sectors[102].ceilingheight)); } }
}

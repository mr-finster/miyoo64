/* sfrush_pilot.h (tests only): keeps car 0 on the road with the pad, so that a script can drive a whole race. Used by the
 * port (hh_input.c: SFRUSH_PILOT) and by the N64 reference's input plugin, which reads the same words of N64 RAM.
 * The path is a text file of points "x y z", the way another car went round the track (SFRUSH_CARLOG prints it); a first line
 * "loop <n>" (points of four numbers then, the last the car's speed there: the driver brakes for the bends) says the lap goes from the last point back to point n (0 without it: the points before are the way in).
 *   PILOT=<file>[:<from poll>[:<gas on a straight 0..1, default 1>]]
 *   PILOT=auto : no file: the way the computer's cars went in this race (a trail of each is kept), for any track, backwards or mirrored.
 *   PILOT=roam[:<seed>] : no way at all: gas, turns drawn by lot, reverse when stuck, any view and the horn now and then (the stunt arena, and off the road elsewhere).
 * The includer defines PILOT_RD(addr): a word of N64 RAM. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SAVESTATE_EXCLUDE
#define SAVESTATE_EXCLUDE
#endif
#define R2_CAR(i) (0x800EE700u + (uint32_t)(i) * 0xA68u) /* a car: place at +2A0 (feet: x, z on the ground, then the height y), its axes at +950 (the first column looks ahead), its velocity at +9F4 (ft/s) */
#define CAR_X 0x2A0
#define CAR_Z 0x2A4
#define CAR_Y 0x2A8
#define CAR_AHEAD 0x950
#define R2_MODE 0x800EA428u                              /* 1 track, 2 car, 3 on the road, 5 6 after the race */
#define R2_ROAD 3
#define R2_MIRROR ((PILOT_RD(0x800D9EACu) >> 16) & 1) /* the byte 0x800D9EAD: the track is shown and steered mirrored (the one before it: driven backwards) */

static float pilot_f(uint32_t a) { uint32_t w = PILOT_RD(a); float f; memcpy(&f, &w, 4); return f; }

static float CAR_V(uint32_t a) /* the speed ahead */
{
    return pilot_f(a + 0x9F4) * pilot_f(a + CAR_AHEAD) + pilot_f(a + 0x9F8) * pilot_f(a + CAR_AHEAD + 12) + pilot_f(a + 0x9FC) * pilot_f(a + CAR_AHEAD + 24);
}

struct pilot_out { int on, sx, gas, brake, abort, reverse, view, horn; };

/* PILOT=auto: follow the trail of a computer's car, another one's when that ends, jumps or is too far */
static struct pilot_out sfrush_pilot_auto(unsigned poll)
{
#define TRMAX 12000
    static float (*tr)[TRMAX][4] SAVESTATE_EXCLUDE; /* place and speed of car 1..7, a point each 10 ft; speed < 0: the car was put somewhere else here */
    static int cnt[8] SAVESTATE_EXCLUDE, cur SAVESTATE_EXCLUDE, at SAVESTATE_EXCLUDE = -1, slow SAVESTATE_EXCLUDE, tick SAVESTATE_EXCLUDE;
    struct pilot_out o = { 0 };
    const uint32_t me = R2_CAR(0);
    const float x = pilot_f(me + CAR_X), y = pilot_f(me + CAR_Y), z = pilot_f(me + CAR_Z), v = CAR_V(me);
    const float fx = pilot_f(me + CAR_AHEAD), fz = pilot_f(me + CAR_AHEAD + 12);
    int c, i;
    (void)poll;
    if (tr == NULL) tr = calloc(8, sizeof(*tr));
    if (PILOT_RD(R2_MODE) != 3) { memset(cnt, 0, sizeof(cnt)); at = -1; cur = 0; slow = 0; return o; }
    for (c = 1; c < 8; c++) {
        const uint32_t k = R2_CAR(c);
        const float p[4] = { pilot_f(k + CAR_X), pilot_f(k + CAR_Y), pilot_f(k + CAR_Z), fabsf(CAR_V(k)) };
        float *q = cnt[c] ? tr[c][cnt[c] - 1] : NULL, d = q ? (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]) : 1e9f;
        if (d < 100.0f || cnt[c] >= TRMAX) continue;
        memcpy(tr[c][cnt[c]], p, sizeof(p));
        if (q && d > 80.0f * 80.0f) tr[c][cnt[c]][3] = -1.0f;
        cnt[c]++;
    }
    tick++;
#define TR(c, i) tr[c][i]
    {
        float best = 1e18f;
        int b = -1, ok;
        if (cur) {
            for (i = at - 20 < 0 ? 0 : at - 20; i < cnt[cur] && i < at + 60; i++) {
                const float dx = TR(cur, i)[0] - x, dz = TR(cur, i)[2] - z, d = dx * dx + dz * dz;
                if (i > at && TR(cur, i)[3] < 0) break;
                if (d < best) { best = d; b = i; }
            }
            at = b;
        }
        ok = cur && b >= 0 && b + 6 < cnt[cur] && best < 60.0f * 60.0f;
        for (i = b + 1; ok && i < b + 6; i++) if (TR(cur, i)[3] < 0) ok = 0;
        if (!ok && tick % 8 == 0) { /* another trail: the nearest point that leads on, the way we look */
            float bb = 1e18f;
            int bc = 0, bi = 0, j;
            for (c = 1; c < 8; c++)
                for (i = 0; i + 8 < cnt[c]; i++) {
                    const float dx = TR(c, i)[0] - x, dy = TR(c, i)[1] - y, dz = TR(c, i)[2] - z, d = dx * dx + 4 * dy * dy + dz * dz;
                    if (d >= bb) continue;
                    if ((TR(c, i + 4)[0] - TR(c, i)[0]) * fx + (TR(c, i + 4)[2] - TR(c, i)[2]) * fz < 0) continue;
                    for (j = 1; j < 8 && TR(c, i + j)[3] >= 0; j++) {}
                    if (j == 8) { bb = d; bc = c; bi = i; }
                }
            if (bc) { cur = bc; at = bi; best = bb; b = bi; }
        }
        o.on = 1;
        if (cur && b >= 0) {
            const float ahead = 40.0f + 0.4f * fabsf(v);
            float d = 0, dx, dz, front, side, err, s;
            int k = b;
            while (k + 1 < cnt[cur] && TR(cur, k + 1)[3] >= 0 && d < ahead) {
                dx = TR(cur, k + 1)[0] - TR(cur, k)[0]; dz = TR(cur, k + 1)[2] - TR(cur, k)[2]; d += sqrtf(dx * dx + dz * dz); k++;
            }
            dx = TR(cur, k)[0] - x; dz = TR(cur, k)[2] - z;
            front = dx * fx + dz * fz; side = dz * fx - dx * fz;
            err = atan2f(side, front); s = err * 260.0f;
            if (R2_MIRROR) s = -s;
            o.sx = s > 80 ? 80 : s < -80 ? -80 : (int)s;
            o.gas = fabsf(err) < 0.45f || fabsf(v) < 60.0f;
            o.brake = fabsf(err) > 0.7f && v > 90.0f;
            for (k = b, d = 0; k + 1 < cnt[cur] && TR(cur, k + 1)[3] >= 0 && d < 0.9f * v; k++) {
                const float over = v - (TR(cur, k + 1)[3] > 50.0f ? TR(cur, k + 1)[3] : 50.0f) - 0.10f * d;
                if (over > 15.0f) o.gas = 0;
                if (over > 30.0f) o.brake = 1;
                dx = TR(cur, k + 1)[0] - TR(cur, k)[0]; dz = TR(cur, k + 1)[2] - TR(cur, k)[2]; d += sqrtf(dx * dx + dz * dz);
            }
        } else o.gas = 1;
        if (fabsf(v) < 6.0f || (fabsf(v) < 90.0f && best > 60.0f * 60.0f)) slow++; else if (slow > 0) slow = 0; else if (slow < 0) slow++;
        if (slow > 150) { o.abort = 1; if (slow > 160) { slow = -120; cur = 0; } }
    }
    return o;
#undef TR
}

static struct pilot_out sfrush_pilot_roam(unsigned seed)
{
    static unsigned r SAVESTATE_EXCLUDE, left SAVESTATE_EXCLUDE;
    static int sx SAVESTATE_EXCLUDE, slow SAVESTATE_EXCLUDE, back SAVESTATE_EXCLUDE;
    struct pilot_out o = { 0 };
    const float v = CAR_V(R2_CAR(0));
    if (PILOT_RD(R2_MODE) != 3) return o;
    if (r == 0) r = seed * 2654435761u + 1;
    if (left == 0) {
        r = r * 1103515245u + 12345u;
        left = 20 + (r >> 16) % 160;
        sx = (r >> 8) % 3 == 0 ? 0 : (int)((r >> 20) % 161) - 80;
    }
    left--;
    o.on = 1; o.sx = sx; o.gas = 1;
    o.brake = (r >> 28) == 3 && left < 20;
    o.view = (r >> 27) == 5 && left < 4;
    o.horn = (r >> 26) == 7;
    if (back > 0) { back--; o.gas = 0; o.reverse = 1; o.sx = -sx; }
    else if (fabsf(v) < 5.0f) { if (++slow > 90) { slow = 0; if (left & 1) back = 120; else o.abort = 1; } }
    else slow = 0;
    return o;
}

static struct pilot_out sfrush_pilot(const char *arg, unsigned poll)
{
    static float (*pt)[4] SAVESTATE_EXCLUDE;
    static int n SAVESTATE_EXCLUDE = -1, at SAVESTATE_EXCLUDE = -1, slow SAVESTATE_EXCLUDE, loop SAVESTATE_EXCLUDE;
    static unsigned from SAVESTATE_EXCLUDE;
    struct pilot_out o = { 0 };
    if (arg != NULL && strncmp(arg, "roam", 4) == 0) return sfrush_pilot_roam(arg[4] == ':' ? (unsigned)atoi(arg + 5) : 1);
    if (arg != NULL && strncmp(arg, "auto", 4) == 0) return sfrush_pilot_auto(poll);
    if (n < 0) {
        char file[400];
        const char *c = arg ? strchr(arg, ':') : NULL;
        FILE *f;
        float a[4] = { 0, 0, 0, 1e9f };
        n = 0;
        if (arg == NULL) return o;
        snprintf(file, sizeof(file), "%.*s", c ? (int)(c - arg) : 390, arg);
        from = c ? (unsigned)strtoul(c + 1, NULL, 10) : 0;
        pt = malloc(sizeof(*pt) * 20000);
        if ((f = fopen(file, "r")) != NULL) {
            if (fscanf(f, "loop %d", &loop) != 1) { loop = 0; rewind(f); }
            while (n < 20000 && fscanf(f, "%f %f %f", &a[0], &a[1], &a[2]) == 3 && (loop == 0 || fscanf(f, "%f", &a[3]) == 1)) { memcpy(pt[n], a, sizeof(a)); n++; }
            fclose(f);
        }
        printf("pilot: %d points\n", n);
    }
    static float gain SAVESTATE_EXCLUDE, cap SAVESTATE_EXCLUDE, damp SAVESTATE_EXCLUDE; /* SFRUSH_PILOT_GAIN: steering for a radian off; SFRUSH_PILOT_CAP: no faster than this, ft/s */
    if (gain == 0) { const char *g = getenv("SFRUSH_PILOT_GAIN"), *c = getenv("SFRUSH_PILOT_CAP"); gain = g ? (float)atof(g) : 400.0f; cap = c ? (float)atof(c) : 1e9f; damp = getenv("SFRUSH_PILOT_DAMP") ? (float)atof(getenv("SFRUSH_PILOT_DAMP")) : 0.0f; }
    if (n < 10 || poll < from || PILOT_RD(R2_MODE) != 3) { at = -1; return o; }
    {
        const uint32_t car = R2_CAR(0);
        const float x = pilot_f(car + CAR_X), z = pilot_f(car + CAR_Z), v = CAR_V(car);
        const float fx = pilot_f(car + CAR_AHEAD), fz = pilot_f(car + CAR_AHEAD + 12);
        float best = 1e18f, ahead = 45.0f + 0.45f * fabsf(v), d, dx, dz, side, front, err;
        int i, k, b = 0, span = at < 0 ? n : 120;
        for (k = at < 0 ? 0 : -30; k < span; k++) { /* the nearest point, near the last one */
            i = at < 0 ? k : at + k;
            if (i >= n) i = loop + (i - n) % (n - loop);
            if (i < 0) i = loop ? 0 : i + n;
            dx = pt[i][0] - x; dz = pt[i][2] - z; d = dx * dx + dz * dz;
            if (d < best) { best = d; b = i; }
        }
        if (best > 400.0f * 400.0f) { /* put back somewhere else: look everywhere */
            for (i = 0; i < n; i++) { dx = pt[i][0] - x; dz = pt[i][2] - z; d = dx * dx + dz * dz; if (d < best) { best = d; b = i; } }
        }
        at = b;
        for (i = b, d = 0, k = 0; k < n && d < ahead; k++) { /* the point to steer at */
            const int j = i + 1 < n ? i + 1 : loop;
            dx = pt[j][0] - pt[i][0]; dz = pt[j][2] - pt[i][2];
            d += sqrtf(dx * dx + dz * dz); i = j;
        }
        dx = pt[i][0] - x; dz = pt[i][2] - z;
        front = dx * fx + dz * fz;
        side = dz * fx - dx * fz; /* to the right of the car */
        err = atan2f(side, front);
        o.on = 1;
        {
            static float was SAVESTATE_EXCLUDE;
            float s = err * gain + (err - was) * damp;
            was = err;
            if (R2_MIRROR) s = -s;
            o.sx = s > 80 ? 80 : s < -80 ? -80 : (int)s;
        }
        o.gas = fabsf(err) < 0.45f || fabsf(v) < 60.0f;
        o.brake = fabsf(err) > 0.7f && v > 90.0f;
        for (i = b, d = 0, k = 0; k < n && d < 0.9f * v; k++) { /* no faster than the other car was, from here to a second on */
            const int j = i + 1 < n ? i + 1 : loop;
            const float over = v - (pt[j][3] < cap ? pt[j][3] : cap) - 0.10f * d;
            if (over > 12.0f) o.gas = 0;
            if (over > 25.0f) o.brake = 1;
            dx = pt[j][0] - pt[i][0]; dz = pt[j][2] - pt[i][2];
            d += sqrtf(dx * dx + dz * dz); i = j;
        }
        /* stuck: the game's own way out */
        if (fabsf(v) < 6.0f || (fabsf(v) < 90.0f && best > 50.0f * 50.0f)) slow++; else if (slow > 0) slow = 0; else if (slow < 0) slow++;
        if (slow > 150) { o.abort = 1; if (slow > 160) slow = -120; }
    }
    return o;
}

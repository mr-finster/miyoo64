/* racer_pilot.h (tests only): drives the player's pod with the pad so that a script can finish a race: it keeps the way the
 * other pods went (a trail of each) and steers along the one nearest to it. Used by the port (hh_input.c: RACER_PILOT=1) and by
 * the N64 reference's input plugin, which reads the same words of N64 RAM. The includer defines PILOT_RD(address).
 * The game keeps its things in managers {name, ?, count, size, first}: the pods' ('Test') is at 0x800A1FE0, the cameras' ('cMan')
 * at 0x800A2120. A pod: +0x20 its matrix (rows: right, ahead, up, place). A camera: +0xF4 the pod it follows. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PODS 0x800A1FE0u
#define CAMS 0x800A2120u
static float pilot_f(uint32_t a) { uint32_t w = PILOT_RD(a); float f; memcpy(&f, &w, 4); return f; }
static int pilot_ok(uint32_t a) { return a >= 0x80100000u && a < 0x80800000u && (a & 3) == 0; }
struct pilot_out { int on, sx, gas, brake; };

/* the player's pod, 0 without a race */
static uint32_t pilot_me(void)
{
    const uint32_t cam = PILOT_RD(CAMS + 16);
    uint32_t me = pilot_ok(cam) ? PILOT_RD(cam + 0xF4) : 0;
    return pilot_ok(me) && PILOT_RD(me) == 0x54657374u ? me : 0;
}

static struct pilot_out racer_pilot(void)
{
#define TRMAX 6000
    static float (*tr)[TRMAX][3];
    static int cnt[24];
    static uint32_t was;
    struct pilot_out o = { 0 };
    const uint32_t me = pilot_me(), first = PILOT_RD(PODS + 16);
    const int n = (int)PILOT_RD(PODS + 8), size = (int)PILOT_RD(PODS + 12);
    float x, y, fx, fy, best = 1e30f, tx = 0, ty = 0;
    int i, k, found = 0;
    if (tr == NULL) tr = calloc(24, sizeof(*tr));
    if (me == 0 || !pilot_ok(first) || n < 1 || n > 24) { was = 0; return o; }
    if (me != was) { memset(cnt, 0, sizeof cnt); was = me; }
    x = pilot_f(me + 0x50); y = pilot_f(me + 0x54);
    fx = pilot_f(me + 0x30); fy = pilot_f(me + 0x34);
    for (i = 0; i < n; i++) {
        const uint32_t p = first + (uint32_t)(i * size);
        const float px = pilot_f(p + 0x50), py = pilot_f(p + 0x54), pz = pilot_f(p + 0x58);
        const int c = cnt[i];
        if (p == me || PILOT_RD(p) != 0x54657374u) continue;
        if (c < TRMAX && (c == 0 || hypotf(px - tr[i][c - 1][0], py - tr[i][c - 1][1]) > 15.0f)) {
            tr[i][c][0] = px; tr[i][c][1] = py; tr[i][c][2] = pz; cnt[i]++;
        }
    }
    for (i = 0; i < n; i++) {
        float d0 = 1e30f; int at = -1;
        for (k = 0; k + 12 < cnt[i]; k++) {
            const float dx = tr[i][k][0] - x, dy = tr[i][k][1] - y, d = dx * dx + dy * dy;
            if (d < d0) { d0 = d; at = k; }
        }
        if (at < 0 || d0 >= best) continue;
        best = d0;
        for (k = at; k + 1 < cnt[i] && hypotf(tr[i][k][0] - x, tr[i][k][1] - y) < 260.0f; k++) ;
        tx = tr[i][k][0] - x; ty = tr[i][k][1] - y; found = 1;
    }
    o.on = 1; o.gas = 1;
    if (found) {
        const float l = hypotf(tx, ty) * hypotf(fx, fy), cross = l > 0 ? (fx * ty - fy * tx) / l : 0, dot = fx * tx + fy * ty;
        float s = dot < 0 ? (cross > 0 ? -1.0f : 1.0f) : -cross * 3.0f;
        s = s > 1 ? 1 : s < -1 ? -1 : s;
        o.sx = (int)(s * 78.0f);
        if (dot < 0) { o.gas = 0; o.brake = 1; }
    }
    return o;
}

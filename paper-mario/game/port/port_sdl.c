/* The native game on the Miyoo Mini (M2): the screen, the buttons and the frame pacing. Host side, device only
 * (PM64_SDL12, SDL 1.2); the desktop proxy writes PPMs instead (port_gfx.c).
 *
 * Miyoo Mini (MIYOO, with HANDHELD still defined; README_MIYOO.md, notes/miyoo.md): the renderer's 320x240 frame whole (the
 * N64's 4:3, no squeeze), doubled and turned onto the 640x480 panel by a present thread (kit miyoo_panel.c), so
 * the game thread never waits on a flip. Buttons: the d-pad is the stick (+-80, running speed); A, B and START are the
 * N64's; X is C-down (the partner's ability), Y is Z (spin dash), L1 is C-left (partners), R1 is C-right (items),
 * R2 = C-up (the status bar), SELECT held = a slow walk and L2 = N64 R; MENU (Escape) opens the Miyoo menu (miyoo_menu.c: RESUME, SAVE
 * STATE, LOAD STATE, EXIT GAME); the OS's SIGTERM (power off, any kill) takes EXIT GAME's path: the auto save, then
 * quit (port_hh.c). */
#ifdef PM64_SDL12
#include <SDL/SDL.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include "port.h"
#include "savestate.h"
#include "handheld_menu.h"
#if defined(MIYOO)
#include <stdio.h>
#include <math.h>
#include "miyoo_panel.h"
#include "miyoo_worker.h"
#include "miyoo_clock.h"
#if defined(MIYOO)
#include "miyoo_remap.h"
#endif
#endif

void port_hh_init(SDL_Surface *screen);
int port_hh_take_power(void);

#ifndef SDL_TRIPLEBUF
#define SDL_TRIPLEBUF SDL_DOUBLEBUF
#endif

extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);

static SDL_Surface *sScreen;

unsigned long long hh_host_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long) ts.tv_sec * 1000000000ull + (unsigned long long) ts.tv_nsec;
}
#ifndef HH_ENV
#define HH_ENV(name) "PM64_" name
#endif
#include "hh_lead.h" /* PM64_PANEL: each picture at its own refresh of the panel */

/* Two pictures a frame (between.h): the one halfway from the frame before, then the frame's own, a refresh apart: 60 a second,
 * with the game at its 30. Only while both fit: a frame that would take more than the two refreshes it has is drawn once, for
 * both; the third such frame within a second, and they are all drawn once until there has been room for a while: 20 frames, and
 * twice as long each time it didn't last 10 seconds, up to 80 (an even 30 a second looks better than one that jumps between the
 * two). PM64_BETWEEN=0 or fps=30 in debug.cfg: one picture a frame; PM64_BETWEEN=2 (tests): always two. */
extern unsigned gPortTwo[4];
int port_between_mode(void);
static int sTwoOn = 1, sTwoRoom, sTwoNeed = 20, sTwoLasted = 1000;
static float sTwoMiss;
static uint32_t sDrawT0, sDrawUs, sDrawAvg; /* what one picture takes to draw: the most lately, and about */
static int sTwoWas; /* the last frame drawn had two (the longest lead, below) */
static uint32_t sAudioT0, sAudioUs; /* port_perf_audio_us when the frame began, and what the last frame's sound took */
static uint32_t audio_since(void) { return port_perf_audio_us >= sAudioT0 ? port_perf_audio_us - sAudioT0 : port_perf_audio_us; }
/* A new scene or a camera cut starts afresh: its first pictures are slow (textures made for the first time) and say nothing about
 * the rest. For its first 2 seconds what a picture takes is learnt faster, and once 4 frames with room are enough to come back;
 * without that a level began at 30 for up to 5 seconds. After a cut in the same scene, how it went so far still counts. */
unsigned gTwoWhy[4]; /* the log: the frames that had no room: how many, us that weren't drawing, a picture's us, how often 30 was gone back to */
#define TWO_FRESH 60 /* frames; a new start counts only this long and half as long again after the last */
static int sTwoSince = 1000, sTwoSoon, sTwoNeedWas = 20, sTwoNot;
static uint32_t sTwoAt;
static __attribute__((unused)) void two_ready(void) { /* there is a picture between this frame and the last; sTwoNot: for how many there was none */
    const uint32_t now = port_time_us(), gap = now - sTwoAt;
    sTwoAt = now;
    if (gap > 150000) sTwoNot += 5; /* (something was loaded) */
    if (sTwoNot) {
        const int scene = sTwoNot >= 5; /* else a camera cut */
        sTwoNot = 0;
        if (sTwoSince > TWO_FRESH + TWO_FRESH / 2 || sTwoSince < 2) {
            if (scene) { sTwoNeedWas = 20; if (sTwoNeed > 20) sTwoNeed = 20; }
            sTwoSince = 0; sTwoSoon = 1;
            if (!sTwoOn && sTwoNeed > 4) { sTwoNeedWas = sTwoNeed; sTwoNeed = 4; sTwoSoon = 0; }
        }
    }
    if (sTwoSince < 1000) sTwoSince++;
}
static __attribute__((unused)) void two_hold(void) { /* one picture a frame from here, until there was room for sTwoNeed frames */
    sTwoOn = 0; sTwoRoom = 0;
    if (sTwoNeed < 20) sTwoNeed = sTwoNeedWas; /* (the quick way back didn't last: on from where it was) */
    sTwoNeed = sTwoLasted >= 300 ? 20 : sTwoNeed < 80 ? sTwoNeed * 2 : 80;
    if (sTwoSoon && sTwoSince < TWO_FRESH) { sTwoNeedWas = sTwoLasted >= 300 ? 20 : sTwoNeed / 2; sTwoNeed = 4; }
    sTwoSoon = 0;
}

int port_video_two(int ready) {
    int two = 0;
    sTwoWas = 0;
    sDrawT0 = port_time_us();
    if (!ready || savestate_boot_load_pending()) { sTwoNot++; return 0; } /* (not shown) */
    two_ready();
    if (port_between_mode() == 2) two = 1;
    else if (__atomic_load_n(&sLeadBehind, __ATOMIC_RELAXED) >= 2) two = 0; /* every picture a refresh late: a frame with one catches up */
    else if (sLeadT2) {
        const uint32_t room = (uint32_t) (2.0 * sLeadP / 1000.0) - 1200, /* 1.2 ms for what isn't counted */
                       done = audio_since(), sound = sAudioUs > done ? sAudioUs - done : 0,
                       rest = (uint32_t) ((hh_host_ns() - sLeadT2) / 1000u) + sound, need = rest + 2 * sDrawUs;
        sTwoMiss *= 0.97f;
        if (sTwoOn) {
            two = need <= room;
            if (sTwoLasted < 1000) sTwoLasted++;
            if (!two) { gTwoWhy[0]++; gTwoWhy[1] += rest; gTwoWhy[2] += sDrawUs; }
            if (!two && (sTwoMiss += 1.0f) > 2.5f) { gTwoWhy[3]++; two_hold(); }
        } else {
            /* a frame counts for more the more room it has: where it is clear, 60 is back at once; where it is close, not */
            sTwoRoom += rest + 2 * sDrawAvg + 2500 > room ? (sTwoRoom > 4 ? -4 : -sTwoRoom) : need + 5000 <= room ? 8 : need + 3500 <= room ? 3 : 1;
            if (sTwoRoom >= sTwoNeed) { sTwoOn = 1; sTwoMiss = 0.0f; sTwoLasted = 0; }
        }
    }
    gPortTwo[two ? 0 : sTwoOn ? 2 : 3]++;
    sTwoWas = two;
    return two;
}
void port_video_first_done(void) {
    lead_again();
    sDrawT0 = port_time_us();
}
/* a picture is drawn (before it waits for the screen) */
static void draw_timed(void) {
    const uint32_t us = port_time_us() - sDrawT0 + 600; /* and the copy */
    if (!sDrawT0 || us >= 60000) return; /* (a load) */
    /* (one slow picture counts for a quarter of what it took more, a millisecond at most) */
    const int slow = sTwoSince < TWO_FRESH ? 3 : 8;
    sDrawUs = us <= sDrawUs ? sDrawUs - (sDrawUs - us) / (uint32_t) slow : sDrawUs ? sDrawUs + ((us - sDrawUs) / 4 < 1000 ? (us - sDrawUs) / 4 : 1000) : us;
    sDrawAvg = sDrawAvg ? (uint32_t) ((int32_t) sDrawAvg + ((int32_t) us - (int32_t) sDrawAvg) / slow) : us;
}
/* the main loop, where it waits for the next game frame (port_host.c): 1: waited for the frame's time on the panel's clock
 * (*us longer), 0: not held to the panel, the loop's own clock */
int port_video_lead(uint32_t *us) {
    const uint32_t t0 = port_time_us();
    const int64_t late = lead_late();
    sAudioUs = audio_since();
    sAudioT0 = port_perf_audio_us;
    if (late == LEAD_OLD) return 0;
    if (late < 0) { lead_wait(); *us += port_time_us() - t0; }
    /* the game steps every second retrace; with two pictures a frame, one a refresh, the first can't be begun more than 1.85
     * refreshes ahead */
    if (sTwoWas) lead_begin_step(2, 1.85, (int64_t) sLeadP);
    else lead_begin(2);
    return 1;
}

/* SDL_TRIPLEBUF pans /dev/fb0 across three pages; a crash must put the console back on page 0 */
static void fb_unpan(void) {
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) return;
    struct fb_var_screeninfo v;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0 && v.yoffset != 0) { v.yoffset = 0; ioctl(fd, FBIOPAN_DISPLAY, &v); }
    close(fd);
}

/* ---------------------------------------------------------------- the Miyoo Mini's panel
 * The game thread copies each finished 320x240 frame into sStage32 and goes on; the present thread doubles and turns it
 * onto the panel (miyoo_panel_present32: NEON, the notice drawn first) and flips, which can wait for the panel. One
 * frame in flight: a frame that comes while the last is still unread waits for it (never dropped, never doubled). The
 * menu takes the panel with present_acquire (no frame pending, no flip running) and gives it back after. */
#define MW 320
#define MH 240
static uint32_t sStage32[MW * MH];
static SDL_mutex *sPresLock;
static SDL_cond *sPresCond;
static SDL_Thread *sPresThread;
static int sPresPending, sPresFlipping;
static uint32_t sStageFrame; /* the game frame in sStage32 */
static int sStageFirst;      /* 1: the picture between it and the one before */

/* ---- the fill (PM64_STRETCH, the handheld's stretch on the 4:3 panel; the user's device report of 2026-10-12: inset
 * black borders in the field and in battles)
 * The field and the battles draw the scene in the camera's 296x200 viewport at (12, 20) and clear the N64's overscan
 * margin around it to black (background_gfx.c; port_main.c port_letterbox_standard says when this frame did). The
 * the handheld's panel stretches that box over its screen (port_gfx.c port_panel_begin); the Mini showed the whole 320x240
 * frame doubled, border and all. Here the present stretches the same rectangle over the whole picture area (640x480):
 * the same 8-frame zoom when a scene with the box starts or ends, the whole frame where none is drawn (the logos, the
 * title, the chapter cards, the menus that draw no frame), and the paused scene keeps it (port_letterbox_keep). The box
 * fills the 4:3 panel exactly (x 2.16, y 2.4: the scene's 1.48:1 shown at 4:3, as the handheld shows it at 1:1).
 * Sharp bilinear: each source pixel stays a solid block of panel pixels and only the one panel pixel that straddles
 * two source pixels is blended (the weight (f - 0.5) * scale + 0.5, clamped), so text and the HUD stay crisp; at the
 * plain 2x it is exactly the old present (that frame takes miyoo_panel_present32 itself). The renderer's frame is not
 * touched: the stretch is the present's only. PM64_STRETCH=0 (debug.cfg too): the bordered picture, as before. */
static float sStageRect[4] = { 0, 0, MW, MH };  /* the stage's source rectangle (x, y, w, h) */
static float sFillT = -1;                         /* 0 = the whole frame, 1 = the box (the 8-frame zoom) */
static void fill_rect_for_frame(float r[4], int first) {
    const float target = port_letterbox_standard() ? 1.0f : 0.0f, was = sFillT;
    if (sFillT < 0) sFillT = target;
    else if (sFillT < target) sFillT = sFillT + 0.125f > target ? target : sFillT + 0.125f;
    else if (sFillT > target) sFillT = sFillT - 0.125f < target ? target : sFillT - 0.125f;
    const float t = first && was >= 0 ? (sFillT + was) / 2 : sFillT;
    if (first) sFillT = was; /* (the picture between two frames: the zoom halfway, and it goes on with the frame's own) */
    r[0] = 12 * t; r[1] = 20 * t; r[2] = MW - 24 * t; r[3] = MH - 40 * t;
}
static uint16_t sFxL[2048], sFyT[2048]; /* per panel column / row: the left / upper source pixel */
static uint8_t sFxW[2048], sFyW[2048];  /* the right / lower one's weight, 0..128 */
static float sFxKey[3] = { -1, -1, -1 }, sFyKey[3] = { -1, -1, -1 };
static void sharp_axis(uint16_t *idx, uint8_t *wt, int n, float r0, float rw, int smax, float *key) {
    if (key[0] == r0 && key[1] == rw && key[2] == (float) n) return;
    const float s = (float) n / rw;
    for (int o = 0; o < n; o++) {
        const float t = r0 + (o + 0.5f) / s - 0.5f;
        int i = (int) floorf(t);
        float f = (t - (float) i - 0.5f) * s + 0.5f;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        int w = (int) (f * 128.0f + 0.5f);
        if (i < 0) { i = 0; w = 0; }
        if (i >= smax - 1) { i = smax - 1; w = 0; }
        idx[o] = (uint16_t) i; wt[o] = (uint8_t) w;
    }
    key[0] = r0; key[1] = rw; key[2] = (float) n;
}
static inline uint32_t lerp_px(uint32_t a, uint32_t b, uint32_t w) {
    if (w == 0) return a;
    if (w == 128) return b;
    const uint32_t nw = 128 - w;
    const uint32_t rb = (((a & 0xFF00FFu) * nw + (b & 0xFF00FFu) * w + 0x400040u) >> 7) & 0xFF00FFu;
    const uint32_t g = (((a & 0xFF00u) * nw + (b & 0xFF00u) * w + 0x4000u) >> 7) & 0xFF00u;
    return rb | g;
}
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#define FILL_NEON 1
/* The same sums with NEON (the present runs twice as often with two pictures a frame, on the second core the drawing shares).
 * Only the bytes the panel shows are the same: where the panel has no alpha, the scalar loops leave another value in it. */
static uint16_t sFnAt[MW + 4], sFnMix[MW + 4]; /* across: a source pixel's first column, and the blended one after it */
static uint8_t sFnW[MW + 4][4], sFnV[MW + 4][4]; /* that one's weights: the pixel on its right, the pixel itself */
static int sFn0, sFn1;                           /* the source pixels across: first and last; -1: not of this shape */
static void fill_columns(int n) {
    int end = 0, was = -1; /* the columns done; the last source pixel */
    sFn0 = sFn1 = -1;
    while (end < n) {
        const int i = sFxL[end] + (sFxW[end] == 128), from = end;
        if (sFxW[end] > 0 && sFxW[end] < 128) return;
        if (i >= MW || (was >= 0 && i != was + 1)) return;
        if (was < 0) sFn0 = i;
        was = i;
        while (end < n && ((sFxL[end] == i && sFxW[end] == 0) || (sFxL[end] + 1 == i && sFxW[end] == 128))) end++;
        if (end - from > 4) { sFn0 = -1; return; }
        sFnAt[i] = (uint16_t) from;
        sFnMix[i] = (uint16_t) from; /* none: the pixel itself again */
        int w = 0;
        if (end < n && sFxL[end] == i && sFxW[end] > 0 && sFxW[end] < 128) { w = sFxW[end]; sFnMix[i] = (uint16_t) end++; }
        memset(sFnW[i], w, 4);
        memset(sFnV[i], 128 - w, 4);
    }
    sFn1 = was;
}
static void fill_across_neon(uint32_t *d, const uint32_t *s) {
    int i;
    for (i = sFn0; i <= sFn1; i++) vst1q_u32(d + sFnAt[i], vld1q_dup_u32(s + i)); /* (the next pixel covers what is too much) */
    for (i = sFn0; i + 4 <= sFn1; i += 4) {
        const uint8x16_t p = vld1q_u8((const uint8_t *) (s + i)), q = vld1q_u8((const uint8_t *) (s + i + 1));
        const uint8x16_t w = vld1q_u8(sFnW[i]), v = vld1q_u8(sFnV[i]);
        const uint32x2_t lo = vreinterpret_u32_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(p), vget_low_u8(v)), vget_low_u8(q), vget_low_u8(w)), 7));
        const uint32x2_t hi = vreinterpret_u32_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(p), vget_high_u8(v)), vget_high_u8(q), vget_high_u8(w)), 7));
        vst1_lane_u32(d + sFnMix[i], lo, 0);
        vst1_lane_u32(d + sFnMix[i + 1], lo, 1);
        vst1_lane_u32(d + sFnMix[i + 2], hi, 0);
        vst1_lane_u32(d + sFnMix[i + 3], hi, 1);
    }
    for (; i < sFn1; i++) d[sFnMix[i]] = lerp_px(s[i], s[i + 1], sFnW[i][0]);
}
/* a panel row from two rows across (lerp_px of each pixel, | a), forwards or turned; returns how many pixels it did */
static int fill_row_neon(uint32_t *d, const uint32_t *p, const uint32_t *q, uint32_t w, int n, int rot, uint32_t a) {
    const uint32x4_t va = vdupq_n_u32(a);
    const uint8x8_t vw = vdup_n_u8((uint8_t) w), vn = vdup_n_u8((uint8_t) (128 - w));
    int x = 0;
    if (w == 128) { p = q; w = 0; }
    for (; x + 8 <= n; x += 8) {
        uint32x4_t lo = vld1q_u32(p + x), hi = vld1q_u32(p + x + 4);
        if (w) {
            const uint8x16_t l = vreinterpretq_u8_u32(lo), h = vreinterpretq_u8_u32(hi);
            const uint8x16_t l2 = vld1q_u8((const uint8_t *) (q + x)), h2 = vld1q_u8((const uint8_t *) (q + x + 4));
            lo = vreinterpretq_u32_u8(vcombine_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(l), vn), vget_low_u8(l2), vw), 7),
                                                  vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(l), vn), vget_high_u8(l2), vw), 7)));
            hi = vreinterpretq_u32_u8(vcombine_u8(vrshrn_n_u16(vmlal_u8(vmull_u8(vget_low_u8(h), vn), vget_low_u8(h2), vw), 7),
                                                  vrshrn_n_u16(vmlal_u8(vmull_u8(vget_high_u8(h), vn), vget_high_u8(h2), vw), 7)));
        }
        lo = vorrq_u32(lo, va);
        hi = vorrq_u32(hi, va);
        if (rot) {
            lo = vrev64q_u32(lo);
            hi = vrev64q_u32(hi);
            vst1q_u32(d - x - 3, vcombine_u32(vget_high_u32(lo), vget_low_u32(lo)));
            vst1q_u32(d - x - 7, vcombine_u32(vget_high_u32(hi), vget_low_u32(hi)));
        } else {
            vst1q_u32(d + x, lo);
            vst1q_u32(d + x + 4, hi);
        }
    }
    return x;
}
#endif
/* the stage's rectangle r over the panel's picture area (the kit's 2x area, centred), turned like the kit's present:
 * onto pix (dw x dh, pitch bytes; the panel, or the menu's backdrop with rot 0, miyoo_port_backdrop) */
static void fill_draw(uint8_t *pix, int pitch, int dw, int dh, int rot, uint32_t a, const uint32_t *src, const float r[4]) {
    int ox, oy, tw, th; /* the kit's picture area: 2x on a Mini, the full-height fill on a Mini v4 / Flip */
    miyoo_panel_area(MW, MH, &ox, &oy, &tw, &th);
    if (tw > 2048 || th > 2048) return;
#ifdef FILL_NEON
    if (sFxKey[0] != r[0] || sFxKey[1] != r[2] || sFxKey[2] != (float) tw) {
        sharp_axis(sFxL, sFxW, tw, r[0], r[2], MW, sFxKey);
        fill_columns(tw);
    }
#else
    sharp_axis(sFxL, sFxW, tw, r[0], r[2], MW, sFxKey);
#endif
    sharp_axis(sFyT, sFyW, th, r[1], r[3], MH, sFyKey);
    static uint32_t rowbuf[2][2048 + 4];
    int rowsrc[2] = { -1, -1 };
    if (ox > 0) /* the sides of a filled Mini v4 / Flip panel: black (the menu or an earlier mode may have drawn there) */
        for (int y = 0; y < dh; y++) {
            uint32_t *d = (uint32_t *) (pix + (size_t) y * pitch);
            for (int x = 0; x < ox; x++) d[x] = d[dw - 1 - x] = a;
        }
    for (int y = 0; y < th; y++) {
        const uint32_t *h2[2];
        for (int q = 0; q < 2; q++) { /* source rows sFyT[y] and the one below, across (a two-row cache) */
            const int sr = sFyT[y] + (q && sFyT[y] < MH - 1 ? 1 : 0), slot = sr & 1;
            if (rowsrc[slot] != sr) {
                const uint32_t *srow = src + (size_t) sr * MW;
#ifdef FILL_NEON
                if (sFn1 >= 0) fill_across_neon(rowbuf[slot], srow);
                else
#endif
                for (int x = 0; x < tw; x++) rowbuf[slot][x] = lerp_px(srow[sFxL[x]], srow[sFxL[x] + (sFxL[x] < MW - 1)], sFxW[x]);
                rowsrc[slot] = sr;
            }
            h2[q] = rowbuf[slot];
        }
        const uint32_t w = sFyW[y];
        uint8_t *const drow = pix + (size_t) (rot ? dh - 1 - (oy + y) : oy + y) * pitch;
        uint32_t *const d = (uint32_t *) drow + (rot ? dw - 1 - ox : ox);
        int x = 0;
#ifdef FILL_NEON
        x = fill_row_neon(d, h2[0], h2[1], w, tw, rot, a);
#endif
        if (rot) for (; x < tw; x++) d[-x] = lerp_px(h2[0][x], h2[1][x], w) | a;
        else for (; x < tw; x++) d[x] = lerp_px(h2[0][x], h2[1][x], w) | a;
    }
}
static void fill_present(uint32_t *src, const float r[4]) {
    static SDL_Surface *sWrap;
    if (!sWrap) sWrap = SDL_CreateRGBSurfaceFrom(src, MW, MH, 32, MW * 4, 0x00FF0000, 0x0000FF00, 0x000000FF, 0);
    if (sWrap) miyoo_menu_overlay(sWrap); /* the notice, as miyoo_panel_present32 draws it */
    SDL_Surface *const p = sScreen;
    if (SDL_MUSTLOCK(p)) SDL_LockSurface(p);
    fill_draw((uint8_t *) p->pixels, p->pitch, p->w, p->h, miyoo_panel_rotated(), p->format->Amask, src, r);
    if (SDL_MUSTLOCK(p)) SDL_UnlockSurface(p);
}
static void stage_present(void) {
    const float *r = sStageRect;
    if (r[0] == 0 && r[1] == 0 && r[2] == MW && r[3] == MH) miyoo_panel_present32(sStage32, MW, MH); /* the plain 2x */
    else fill_present(sStage32, r);
}
/* the menu's dimmed backdrop (miyoo_menu.c, weak): the picture as the panel shows it */
int miyoo_menu_view_rect(float r[4]) { memcpy(r, sStageRect, sizeof sStageRect); return 1; }
/* the same on a filled Mini v4 / Flip panel (the kit's miyoo_panel_backdrop, weak): the stretched picture exactly as
 * fill_present put it there, unturned and opaque, into dst (w x h, pitch bytes). 0: the whole frame (it went through
 * miyoo_panel_present32: the kit's own), or the panel shows it doubled (a 640x480 Mini, FLIPFILL=0). dst NULL: would. */
int miyoo_port_backdrop(uint32_t *dst, int w, int h, int pitch) {
    const float *r = sStageRect;
    int ox, oy, tw, th;
    if (r[0] == 0 && r[1] == 0 && r[2] == MW && r[3] == MH) return 0;
    miyoo_panel_area(MW, MH, &ox, &oy, &tw, &th);
    if (tw == MW * 2 && th == MH * 2) return 0;
    if (!dst) return 1;
    for (int y = 0; y < h; y++) {
        uint32_t *d = (uint32_t *) ((uint8_t *) dst + (size_t) y * pitch);
        for (int x = 0; x < w; x++) d[x] = 0xFF000000u;
    }
    fill_draw((uint8_t *) dst, pitch, w, h, 0, 0xFF000000u, sStage32, r);
    return 1;
}
/* PM64_PANEL_DUMP=<dir> [PM64_PANEL_DUMP_EVERY=n] (test): the panel as the player sees it (the turn undone), every nth
 * presented frame, as PPM (panel_<game frame>.ppm), after the present and before the flip. */
static void panel_dump(uint32_t frame, int first) {
    static const char *dir;
    static int every = -1;
    if (every < 0) {
        dir = getenv("PM64_PANEL_DUMP");
        const char *e = getenv("PM64_PANEL_DUMP_EVERY");
        every = e && atoi(e) > 0 ? atoi(e) : 1;
    }
    if (!dir || !dir[0] || frame % (uint32_t) every || !sScreen || sScreen->format->BitsPerPixel != 32) return;
    char path[512];
    snprintf(path, sizeof path, "%s/%s_%05u.ppm", dir, first ? "pbetween" : "panel", (unsigned) frame);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    const int w = sScreen->w, h = sScreen->h, rot = miyoo_panel_rotated();
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    if (SDL_MUSTLOCK(sScreen)) SDL_LockSurface(sScreen);
    uint8_t *row = malloc((size_t) w * 3);
    for (int y = 0; row && y < h; y++) {
        const uint32_t *src = (const uint32_t *) ((const uint8_t *) sScreen->pixels + (size_t) (rot ? h - 1 - y : y) * sScreen->pitch);
        for (int x = 0; x < w; x++) {
            const uint32_t p = src[rot ? w - 1 - x : x];
            row[x * 3] = (uint8_t) (p >> 16); row[x * 3 + 1] = (uint8_t) (p >> 8); row[x * 3 + 2] = (uint8_t) p;
        }
        fwrite(row, 1, (size_t) w * 3, f);
    }
    free(row);
    if (SDL_MUSTLOCK(sScreen)) SDL_UnlockSurface(sScreen);
    fclose(f);
}
static int present_thread(void *arg) {
    int pinned = 0;
    (void) arg;
    SDL_mutexP(sPresLock);
    for (;;) {
        while (!sPresPending) SDL_CondWait(sPresCond, sPresLock);
        lead_take();
        if (!pinned && miyoo_worker_ready()) { pinned = 1; miyoo_worker_pin_self(1); } /* core 1, beside the worker */
        {
            extern volatile int gMiyooPresBlit; extern void miyoo_worker_let(void); /* miyoo_worker.c */
            gMiyooPresBlit = 1;
            miyoo_worker_let();
            stage_present();
            gMiyooPresBlit = 0;
        }
        panel_dump(sStageFrame, sStageFirst);
        sPresPending = 0;
        sPresFlipping = 1;
        SDL_CondBroadcast(sPresCond);
        SDL_mutexV(sPresLock); /* the flip may wait for the panel: never under the lock */
        lead_hold(); /* until the picture's refresh is the next */
        miyoo_panel_flip();
        lead_up();
        SDL_mutexP(sPresLock);
        sPresFlipping = 0;
        SDL_CondBroadcast(sPresCond);
    }
    return 0;
}
static void present_acquire(void) {
    if (!sPresLock) return;
    SDL_mutexP(sPresLock);
    while (sPresPending || sPresFlipping) SDL_CondWait(sPresCond, sPresLock);
}
static void present_release(void) {
    if (sPresLock) SDL_mutexV(sPresLock);
}

void port_video_init(void) {
    SDL_Init(SDL_INIT_VIDEO); /* before any audio: the Mini's SDL does its MI system init here (the dsp driver needs it) */
    SDL_ShowCursor(SDL_DISABLE);
    sScreen = miyoo_panel_open();
    if (!sScreen) { port_log("video: no panel: %s\n", SDL_GetError()); exit(1); }
    port_log("video: panel %dx%d, %d bpp%s, the 320x240 frame doubled (filled on a bigger panel)\n", sScreen->w, sScreen->h, sScreen->format->BitsPerPixel,
             miyoo_panel_rotated() ? ", turned 180" : "");
    miyoo_clock_boost(); /* PM64_CPUCLOCK (debug.cfg too): 1500 MHz on the Mini, 1800 on the Mini Plus; put back at exit */
    sPresLock = SDL_CreateMutex();
    sPresCond = SDL_CreateCond();
    sPresThread = sPresLock && sPresCond ? SDL_CreateThread(present_thread, NULL) : NULL;
    if (!sPresThread) port_log("video: no present thread: the game thread flips\n");
    port_hh_init(sScreen);
}

void port_video_crash(void) { miyoo_clock_restore(); }

int port_video_shutdown(void) {
    sigset_t s;

    if (!sScreen) return 1;
    present_acquire(); /* no flip running; the thread then waits for a frame that never comes */
    sScreen = NULL;
    miyoo_clock_restore();
    signal(SIGALRM, SIG_DFL);
    sigemptyset(&s);
    sigaddset(&s, SIGALRM);
    sigprocmask(SIG_UNBLOCK, &s, NULL);
    alarm(5);
    SDL_Quit();
    return 1;
}

void port_video_present(int first) {
    int w, h;
    draw_timed();
    const uint32_t *fb = gfx_soft_get_framebuffer(&w, &h);
    if (!sScreen || !fb || w != MW || h != MH) return;
    { /* PM64_LOADPIC (the ports' round of 2026-10-10, as DKR and MK64 on the Mini): a start that resumes the
       * auto save loads it a few frames in (savestate.c HH_BOOT_LOAD_FRAME); those frames -- the game's boot -- are not
       * shown, and the panel keeps the RESUME GAME screen until the first frame after the load. 0: as before. */
        static int sOn = -1, sHidden;
        if (sOn < 0) { const char *e = getenv("PM64_LOADPIC"); sOn = !(e && e[0] == '0'); }
        if (sOn && savestate_boot_load_pending()) { sHidden++; return; }
        if (sHidden > 0) { port_log("loadpic: %d frames before the resume not shown\n", sHidden); sHidden = -1; }
    }
    if (!sPresThread) { /* no thread: here, then the flip */
        memcpy(sStage32, fb, sizeof sStage32);
        fill_rect_for_frame(sStageRect, first);
        stage_present();
        panel_dump(port_frame, first);
        port_loop_stage = PORT_STAGE_FLIP;
        miyoo_panel_flip();
        port_loop_stage = PORT_STAGE_GAME;
        return;
    }
    port_loop_stage = PORT_STAGE_FLIP; /* waiting for the present thread to take the last frame */
    lead_ready();
    SDL_mutexP(sPresLock);
    while (sPresPending) SDL_CondWait(sPresCond, sPresLock);
    lead_taken();
    memcpy(sStage32, fb, sizeof sStage32);
    sStageFrame = port_frame;
    sStageFirst = first;
    fill_rect_for_frame(sStageRect, first); /* the game's state for this frame, read here on the game thread */
    lead_due();
    sPresPending = 1;
    SDL_CondBroadcast(sPresCond);
    SDL_mutexV(sPresLock);
    port_loop_stage = PORT_STAGE_GAME;
}

/* ---------------------------------------------------------------- buttons */
enum { B_A = 0x8000, B_B = 0x4000, B_Z = 0x2000, B_START = 0x1000, B_L = 0x0020, B_R = 0x0010, B_CU = 0x0008,
       B_CD = 0x0004, B_CL = 0x0002, B_CR = 0x0001 };
static uint8_t sKey[128];

void port_script_poll(void);
void port_script_read(uint16_t *button, int8_t *stick_x, int8_t *stick_y);

/* The Mini's keys (miyoo_panel.h) as letters: SELECT = the stick at part tilt, a walk ('e'), R2 = C-up ('c', the status bar), L2 = N64 R ('o', page down,
 * the pause menu's next tab). -1: not a game key. */
#if defined(MIYOO)
/* MENU > CONTROLS (kit miyoo_remap.c): the layout below, in play, as the screen shows it; a remap moves the
 * pressed buttons, so every mode and chord here follows. */
const struct miyoo_remap_row miyoo_remap_rows[] = {
    { MR_A, MB_A, 0, 0, "JUMP, TALK" },
    { MR_B, MB_B, 0, 0, "HAMMER" },
    { MR_Z, MB_Y, 0, 0, "SPIN DASH" },
    { MR_R, MB_L2, 0, 0, "PAGE, TABS" },
    { MR_START, MB_START, 0, 0, "PAUSE" },
    { MR_CUP, MB_R2, 0, 0, "STATUS BAR" },
    { MR_CDOWN, MB_X, 0, 0, "PARTNER ABILITY" },
    { MR_CLEFT, MB_L1, 0, 0, "ITEMS" },
    { MR_CRIGHT, MB_R1, 0, 0, "PARTNERS" },
    { MR_L, MB_NONE, 0, 0, NULL },
    { MR_TEXT, MB_SELECT, 0, 0, "HOLD: WALK" },
    { MR_STICK, MB_DPAD, 0, 0, "MOVE" },
    { MR_DPAD, MB_NONE, 0, 0, NULL },
};
const int miyoo_remap_nrows = (int)(sizeof(miyoo_remap_rows) / sizeof(miyoo_remap_rows[0]));
#endif

static int miyoo_key(int sym) {
#if defined(MIYOO)
    sym = miyoo_remap_key(sym); /* MENU > CONTROLS */
#endif
    switch (sym) {
    case MIYOO_KEY_UP: return 'u';
    case MIYOO_KEY_DOWN: return 'd';
    case MIYOO_KEY_LEFT: return 'l';
    case MIYOO_KEY_RIGHT: return 'r';
    case MIYOO_KEY_A: return 'a';
    case MIYOO_KEY_B: return 'b';
    case MIYOO_KEY_X: return 'x';
    case MIYOO_KEY_Y: return 'y';
    case MIYOO_KEY_L1: return 'm';
    case MIYOO_KEY_R1: return 'n';
    case MIYOO_KEY_L2: return 'o';
    case MIYOO_KEY_R2: return 'c';
    case MIYOO_KEY_SELECT: return 'e';
    case MIYOO_KEY_START: return 's';
    default: return -1;
    }
}

void port_input_poll(void) {
    port_script_poll(); /* PM64_KEYS, as on the desktop proxy (tests under qemu-arm) */
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) port_quit = 1;
        if (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) continue;
        const int sym = e.key.keysym.sym, down = e.type == SDL_KEYDOWN;
        extern int miyoo_menu_key(int down); /* miyoo_sleepsave.c: the menu opens as MENU is let go; MENU+POWER is a screenshot */
        if (sym == MIYOO_KEY_MENU && !miyoo_menu_key(down)) continue;
        if (sym == MIYOO_KEY_MENU) { /* MENU: modal until RESUME or EXIT GAME; a save it asks for runs next */
            present_acquire();
            handheld_menu_run(sScreen);
            present_release();
            port_state_stage();
            continue;
        }
        const int k = miyoo_key(sym);
        if (k >= 0) sKey[k] = (uint8_t) down;
    }
    if (port_hh_take_power()) { /* SIGTERM (the OS powering off, any kill): EXIT GAME's save, then quit */
        port_log("power: SIGTERM: the auto save, then quit\n");
        port_state_stage();
        savestate_request_exit_save();
    }
}

/* the menu hands back the key releases it swallowed, so no button stays held */
void controller_handheld_key(int sym, int down) {
    const int k = miyoo_key(sym);
    if (k >= 0) sKey[k] = (uint8_t) down;
}

void port_input_read(uint16_t *button, int8_t *stick_x, int8_t *stick_y) {
    uint16_t b = 0;
    if (sKey['a']) b |= B_A;
    if (sKey['b']) b |= B_B;
    if (sKey['s']) b |= B_START;
    if (sKey['x']) b |= B_CD;
    if (sKey['y']) b |= B_Z;
    if (sKey['m']) b |= B_CL;
    if (sKey['n']) b |= B_CR;
    if (sKey['o']) b |= B_R; /* L2 (menus page down, the pause menu's tabs) */
#if defined(MIYOO)
    if (sKey['c']) b |= B_CU; /* R2 */
#endif
    uint16_t sb;
    int8_t sx, sy;
    port_script_read(&sb, &sx, &sy);
    *button = b | sb;
    /* SELECT held: part tilt, so Mario walks (the game runs above 55) */
    const int diag = (sKey['l'] || sKey['r']) && (sKey['u'] || sKey['d']);
    const int tilt = !sKey['e'] ? 80 : diag ? 27 : 36;
    *stick_x = (int8_t) (sKey['l'] ? -tilt : sKey['r'] ? tilt : sx);
    *stick_y = (int8_t) (sKey['u'] ? tilt : sKey['d'] ? -tilt : sy);
}
#endif /* PM64_SDL12 */

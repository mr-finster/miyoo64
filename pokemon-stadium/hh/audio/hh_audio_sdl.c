/*
 * The AI's output (osAiSetNextBuffer -> hh_plat_audio_out): stereo s16 frames the audio task
 * (acmd_mixer.c) wrote in host order, at the rate osAiSetFrequency set (~22,050 Hz). They go
 * into a single-producer / single-consumer ring that SDL's audio callback drains; the legacy
 * SDL_OpenAudio API builds against SDL 2 (the desktop proxy) and SDL 1.2 (the handheld).
 *
 * hh_hw.c paces the AI on the game's own clock, as the N64's DAC did, so the game mixes one
 * retrace's worth of audio per retrace -- but in bursts, one per rendered frame (17-25 fps on the
 * device's slower levels), while the card consumes steadily. Playback starts only once the ring
 * holds a cushion (CUSHION_MS), and a ring that runs dry waits for the cushion again rather
 * than clicking through every gap (the user: "sound crackles", round 18). A full ring drops
 * the oldest frames. BK_AUDIOCUSHION=<ms> overrides the cushion.
 * The card is opened at OUT_FREQ (32 kHz, as DKR's port on the same hardware; 48 kHz on the Miyoo,
 * Q64_OUTFREQ) and the AI's rate
 * resampled here, linear and stateful across buffers: SDL 1.2's own conversion of 22,047 Hz is
 * crude (round 18).
 * BK_AUDIO=0: no device (the frames are mixed and dropped). BK_WAVOUT=<file>: every frame the
 * game hands the AI, as raw s16 stereo (tests: the proxy runs headless).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1 /* the cores in the SND line */
#endif
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "savestate.h" /* SAVESTATE_EXCLUDE: host state a state load must not overwrite (port/kit) */
#if defined(HANDHELD)
#include <SDL/SDL.h>
#else
#include <SDL2/SDL.h>
#endif

#define CUSHION_MS 150
#if defined(MIYOO)
/* Q64_OUTFREQ (default 48000): the rate handed to /dev/dsp. Onion's audioserver mixes at 48 kHz and
 * resamples any other rate itself, audibly: loud, smooth sounds crackled (issue 10; Super Mario 64's
 * fix, PR 11). The game's AI rate is resampled to 48 kHz once, here (the linear resampler below).
 * Q64_OUTFREQ=32000: as before. The card's obtained rate wins if it differs. */
static uint32_t sOutFreq SAVESTATE_EXCLUDE = 48000;
#define OUT_FREQ sOutFreq
#define RING_FRAMES 32768 /* 683 ms at 48 kHz: the cushion (150 ms) plus bursts after a slow frame */
#else
#define RING_FRAMES 16384 /* 512 ms at 32 kHz: the cushion (150 ms) plus bursts after a slow frame */
#define OUT_FREQ 32000
#endif

static int16_t sRing[RING_FRAMES * 2] SAVESTATE_EXCLUDE;
static uint32_t sCushion SAVESTATE_EXCLUDE = 3300;        /* frames: CUSHION_MS at the open rate */
static volatile int sPrimed SAVESTATE_EXCLUDE;            /* the callback plays (else it waits for the cushion) */
static volatile uint32_t sRead SAVESTATE_EXCLUDE, sWrite SAVESTATE_EXCLUDE; /* total frames read (callback) / written (game) */
static int sState SAVESTATE_EXCLUDE;                      /* 0 = not tried, 1 = open, -1 = off */
static uint32_t sRate SAVESTATE_EXCLUDE;
/* for the PERF line (hh_gfx.c): times the card ran dry / the ring overflowed, and the fill */
volatile uint32_t hh_audio_underruns SAVESTATE_EXCLUDE, hh_audio_overruns SAVESTATE_EXCLUDE;
uint32_t hh_audio_fill_ms(void) { return sState == 1 ? (sWrite - sRead) * 1000u / OUT_FREQ : 0; }

extern int hh_panel_ppm __attribute__((weak)); /* gfx/hh_panel.h: the game's clock follows the panel, that much off 60 Hz */
static volatile int sMuted SAVESTATE_EXCLUDE; /* the kit's EXIT GAME: silence through the exit save */

/* the port kit hooks (port/kit/platform: the menu and save states). The game's mixer runs in its own
 * audio thread (a game coroutine), never on the card's callback, so nothing mixes while a state is
 * captured or restored: the mix lock and the "backstop" (MK64's host-thread mixer) have nothing to
 * hold. Muting silences the card; the ring keeps filling and draining as usual. */
void port_audio_mix_lock(void) {}
void port_audio_mix_unlock(void) {}
void port_audio_backstop_enable(int on) { (void)on; }
void port_audio_out_set_muted(int muted) { sMuted = muted != 0; }

/* statefix B (the port kit k1.8, hh_declick.h): no click after the menu or a load. The primed rule above
 * (round 18) is now hhd_ready's, with the same cushion (sCushion, BK_AUDIOCUSHION); on top of it the card
 * fades in over 10 ms after every gap (the first sound, a dry ring, a load), and muting (the menu, EXIT
 * GAME), a load's hold and a ring running dry fade out over 3 ms (a dry ring fades the last frames it
 * had), where the card used to stop or start mid-waveform. Muted, the ring drains as before; a ring that
 * runs dry while muted (the game is stopped behind the menu) waits for the cushion after it, as any gap.
 * At full gain the samples pass untouched. hhd's 100 ms stall guard is off: this producer is paced by the
 * game's own DAC clock (hh_hw.c's osAiGetLength), never by this ring, so it never stops short of the
 * cushion, and the wait ends where the old rule's did. Rate control and stretch are unchanged.
 * BK_DECLICK=0: as before (tests). */
#include "hh_declick.h"
static HhDeclick sDk SAVESTATE_EXCLUDE;
static int sDeclick SAVESTATE_EXCLUDE = 1;
static int primed(void) { return sDeclick ? sDk.primed : sPrimed; }

static void ring_copy(int16_t *out, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        const uint32_t k = (sRead + i) % RING_FRAMES;
        out[i * 2] = sRing[k * 2];
        out[i * 2 + 1] = sRing[k * 2 + 1];
    }
    sRead += n;
}

#if defined(MIYOO)
/* What reaches the card, for the log's SND line (hh_audio_snd_line): "aud dry" counts a ring that ran short and nothing else. The
 * callback comes back when the card's side has room, so a block is due every 10.7 ms (512 frames at 48 kHz) and about 32 ms are
 * under way: a gap between callbacks over that was heard. */
#include <errno.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
static volatile uint32_t sCbN SAVESTATE_EXCLUDE, sCbGap[4] SAVESTATE_EXCLUDE, sCbMax SAVESTATE_EXCLUDE, sCbSilent SAVESTATE_EXCLUDE, sCbLow SAVESTATE_EXCLUDE = 0xFFFFFFFFu;
static volatile uint64_t sCbLast SAVESTATE_EXCLUDE;
static volatile int sCbTid SAVESTATE_EXCLUDE;
static uint32_t sStale SAVESTATE_EXCLUDE, sReopened SAVESTATE_EXCLUDE;
static uint64_t snd_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
static void cb_seen(uint32_t want, uint32_t have, int plays)
{
    const uint64_t now = snd_ns();
    if (!sCbTid) { /* this thread's first call. It was made by the game thread and has its pin: core 0, where the game draws, at the
                    * game's own priority. Both cores, and before the game: it works for some 0.1 ms every 10.7.
                    * <GAME>_SNDCORE=0: as it was made. */
        extern void miyoo_worker_free_self(void);
        const char *e = getenv(HH_ENV("SNDCORE"));
        const int tid = (int)syscall(SYS_gettid);
        if (!(e && e[0] == '0')) {
            miyoo_worker_free_self();
            if (setpriority(PRIO_PROCESS, (id_t)tid, -15) != 0) fprintf(stderr, "[audio] nice -15 refused (%s)\n", strerror(errno));
        }
        sCbTid = tid;
    }
    if (sCbLast) {
        const uint32_t us = (uint32_t)((now - sCbLast) / 1000u);
        sCbGap[us <= 16000 ? 0 : us <= 24000 ? 1 : us <= 32000 ? 2 : 3]++;
        if (us > sCbMax) sCbMax = us;
    }
    sCbLast = now;
    sCbN += want;
    if (!plays) sCbSilent++;
    else if (have < sCbLow) sCbLow = have;
}
/* ms the thread was ready to run and waited for a core, since it began (the kernel's schedstat; -1 none) */
static double ready_ms(int pid, int tid)
{
    char p[64], b[96]; unsigned long long run = 0, wait = 0; FILE *f; int ok = 0;
    snprintf(p, sizeof p, "/proc/%d/task/%d/schedstat", pid, tid);
    if ((f = fopen(p, "r")) == NULL) return -1.0;
    if (fgets(b, sizeof b, f)) ok = sscanf(b, "%llu %llu", &run, &wait) == 2;
    fclose(f);
    return ok ? wait / 1e6 : -1.0;
}
/* the OS's mixer between /dev/dsp and the card (Onion's audioserver): its process, 0 none */
static int server_pid(void)
{
    static int pid SAVESTATE_EXCLUDE = -1;
    DIR *d; struct dirent *e;
    if (pid >= 0) return pid;
    pid = 0;
    if ((d = opendir("/proc")) == NULL) return 0;
    while (!pid && (e = readdir(d)) != NULL) {
        char p[300], b[32] = ""; FILE *f;
        if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
        snprintf(p, sizeof p, "/proc/%s/comm", e->d_name);
        if ((f = fopen(p, "r")) == NULL) continue;
        if (fgets(b, sizeof b, f) && !strncmp(b, "audioserver", 11)) pid = atoi(e->d_name);
        fclose(f);
    }
    closedir(d);
    if (pid) {
        cpu_set_t c; CPU_ZERO(&c); sched_getaffinity(pid, sizeof c, &c);
        fprintf(stderr, "[audio] the OS's audioserver: pid %d nice %d policy %d cores %d%d\n", pid, getpriority(PRIO_PROCESS, (id_t)pid),
                sched_getscheduler(pid), !!CPU_ISSET(0, &c), !!CPU_ISSET(1, &c));
    }
    return pid;
}
/* A line a PERF window: blocks by the time since the last one (10.7 ms due), the longest, the frames a second the card took (48000:
 * all of them; less: gaps), blocks of silence written, the ring's lowest, buffers the game handed over a second time unmixed (Wave
 * Race 64: one in three until TEST3), device opened again; ms this thread and the mixer's were ready to run and had no core. */
void hh_audio_snd_line(void)
{
    extern void port_log_always(const char *fmt, ...);
    extern unsigned long long hh_ai_samples; /* what the game made: its rate, or the ring runs dry */
    static unsigned long long a0 SAVESTATE_EXCLUDE; const unsigned long long a = hh_ai_samples;
    static uint32_t n0 SAVESTATE_EXCLUDE; static uint64_t t0 SAVESTATE_EXCLUDE; static double w0 SAVESTATE_EXCLUDE, s0 SAVESTATE_EXCLUDE;
    double w = -1.0, sv = -1.0, hz = 0.0;
    uint32_t n = sCbN; const uint64_t t = sCbLast; const int srv = server_pid();
    if (sState != 1 || !sCbTid) return;
    w = ready_ms((int)getpid(), sCbTid);
    if (srv) {
        char p[64]; DIR *d; struct dirent *e;
        snprintf(p, sizeof p, "/proc/%d/task", srv);
        if ((d = opendir(p)) != NULL) {
            while ((e = readdir(d)) != NULL) if (e->d_name[0] != '.') { const double x = ready_ms(srv, atoi(e->d_name)); if (x >= 0) sv = (sv < 0 ? 0 : sv) + x; }
            closedir(d);
        }
    }
    if (t0 && t > t0) hz = (double)(n - n0) * 1e9 / (double)(t - t0);
    port_log_always("SND blocks <=16 ms %u <=24 %u <=32 %u longer %u longest %.1f | card took %.0f/s | game made %.0f/s of %u | silent %u low %u ms | stale %u reopened %u | no core for %.1f ms, mixer %.1f\n",
                    sCbGap[0], sCbGap[1], sCbGap[2], sCbGap[3], sCbMax / 1000.0, hz, t0 && t > t0 && a >= a0 ? (double)(a - a0) * 1e9 / (double)(t - t0) : 0.0, (unsigned)sRate, sCbSilent,
                    sCbLow == 0xFFFFFFFFu ? 0u : (unsigned)(sCbLow * 1000u / OUT_FREQ), sStale, sReopened, t0 && w >= 0 ? w - w0 : -1.0, t0 && sv >= 0 ? sv - s0 : -1.0);
    n0 = n; t0 = t; w0 = w; s0 = sv; a0 = a;
    sCbGap[0] = sCbGap[1] = sCbGap[2] = sCbGap[3] = sCbMax = sCbSilent = sStale = 0; sCbLow = 0xFFFFFFFFu;
}
/* a buffer the game hands over: the sound it held the last time (silence apart) means that its list had not been mixed */
static void stale_check(const void *pcm, uint32_t n)
{
    static uint32_t h[8] SAVESTATE_EXCLUDE; static unsigned at SAVESTATE_EXCLUDE;
    const uint32_t *w = (const uint32_t *)pcm;
    uint32_t x = 0, any = 0, k, i;
    if (n < 64) return;
    for (i = 0; i < 64; i++) { x = x * 31u + w[i]; any |= w[i]; }
    for (k = 0; k < 8; k++) if (any && h[k] == x) { sStale++; break; }
    h[at++ & 7] = x;
}
#endif

static void callback(void *user, Uint8 *stream, int len)
{
    int16_t *out = (int16_t *)stream;
    uint32_t want = (uint32_t)len / 4, have = sWrite - sRead, n;
    (void)user;
#if defined(MIYOO)
    cb_seen(want, have, sDeclick ? sDk.primed && !sMuted : 1);
#endif
    if (sDeclick) {
        const int silent = sMuted || sDk.hold;
        if (!hhd_ready(&sDk, have, want)) { /* after a gap: wait for the cushion */
            memset(out, 0, (size_t)len);
            return;
        }
        n = have < want ? have : want;
        ring_copy(out, n);
        if (n < want)
            memset(out + n * 2, 0, (want - n) * 4);
        if (hhd_apply(&sDk, out, n, want, silent) && !silent)
            hh_audio_underruns++;
        return;
    }
    if (!sPrimed && have >= sCushion)
        sPrimed = 1;
    if (!sPrimed) {
        memset(out, 0, (size_t)len);
        return;
    }
    n = have < want ? have : want;
    if (sMuted) { /* drain as usual, play silence */
        sRead += n;
        memset(out, 0, (size_t)len);
        return;
    }
    if (n < want) {
        sPrimed = 0; /* ran dry: refill the cushion before playing on */
        hh_audio_underruns++;
    }
    ring_copy(out, n);
    if (n < want)
        memset(out + n * 2, 0, (want - n) * 4);
}

/* The kit's savestate.c around a load (k1.8): 1 before it, the card fades out and holds; 0 after it, once
 * a whole callback has run under the hold (a load from the page cache takes under a millisecond: without
 * the wait the drop cut a buffer playing at full gain), the old timeline's queue is dropped with the
 * callback locked out, and the restored game's sound fades in once the cushion is back. The mix lock is a
 * no-op here (the game mixes on its own audio thread, parked through a load), so nothing else is held
 * under SDL_LockAudio. The resampler's carry (prevL/R, phase: not in a state) lands in the fade in. */
static void declick_sleep(uint32_t ms) { SDL_Delay(ms); }
void port_audio_out_gap(int begin)
{
    if (!sDeclick || sState != 1)
        return;
    if (begin) {
        hhd_hold(&sDk);
        return;
    }
    if (!hhd_settle(&sDk, declick_sleep, 50))
        fprintf(stderr, "[audio] load: no card buffer under the hold in 50 ms; the queue dropped anyway\n");
    SDL_LockAudio();
    sRead = sWrite;
    hhd_flush(&sDk);
    sDk.hold = 0;
    SDL_UnlockAudio();
}

static void open_device(uint32_t rate)
{
    SDL_AudioSpec want;
    const char *e = getenv(HH_ENV("AUDIO"));
    if (e && e[0] == '0') {
        sState = -1;
        return;
    }
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "[audio] SDL audio init failed: %s\n", SDL_GetError());
        sState = -1;
        return;
    }
    memset(&want, 0, sizeof want);
    want.freq = OUT_FREQ;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = callback;
#if defined(MIYOO)
    {
        const char *f = getenv(HH_ENV("OUTFREQ"));
        const int hz = f && f[0] ? atoi(f) : 48000;
        sOutFreq = hz >= 8000 && hz <= 48000 ? (uint32_t)hz : 48000;
        want.freq = (int)sOutFreq;
    }
    {
        SDL_AudioSpec got;
        if (SDL_OpenAudio(&want, &got) != 0) {
            fprintf(stderr, "[audio] SDL_OpenAudio(%u Hz) failed: %s\n", (unsigned)rate, SDL_GetError());
            sState = -1;
            return;
        }
        if (got.channels != 2 || got.format != AUDIO_S16SYS) { /* let SDL convert, as before */
            SDL_CloseAudio();
            if (SDL_OpenAudio(&want, NULL) != 0) {
                fprintf(stderr, "[audio] SDL_OpenAudio(%u Hz) failed: %s\n", (unsigned)rate, SDL_GetError());
                sState = -1;
                return;
            }
        } else if (got.freq != want.freq && got.freq >= 8000 && got.freq <= 96000) {
            fprintf(stderr, "[audio] resampling to the obtained %d Hz\n", got.freq);
            sOutFreq = (uint32_t)got.freq;
        }
    }
#else
    if (SDL_OpenAudio(&want, NULL) != 0) { /* NULL: SDL converts to what the card takes */
        fprintf(stderr, "[audio] SDL_OpenAudio(%u Hz) failed: %s\n", (unsigned)rate, SDL_GetError());
        sState = -1;
        return;
    }
#endif
    sRate = rate;
    {
        const char *c = getenv(HH_ENV("AUDIOCUSHION"));
        const uint32_t ms = (c && atoi(c) > 0) ? (uint32_t)atoi(c) : CUSHION_MS;
        sCushion = OUT_FREQ * ms / 1000;
        if (sCushion > RING_FRAMES / 2)
            sCushion = RING_FRAMES / 2;
    }
    {
        const char *d = getenv(HH_ENV("DECLICK"));
        sDeclick = !(d && d[0] == '0');
        hhd_init(&sDk, OUT_FREQ, sCushion);
        sDk.stall_frames = 0xFFFFFFFFu; /* no stall guard: see sDk */
    }
    sPrimed = 0;
    sState = 1;
    SDL_PauseAudio(0);
#if defined(MIYOO)
    fprintf(stderr, "[audio] out %u Hz, game %u Hz (" HH_ENV("OUTFREQ") ")\n", (unsigned)OUT_FREQ, (unsigned)rate);
#else
    fprintf(stderr, "[audio] %u Hz in, %d Hz out\n", (unsigned)rate, OUT_FREQ);
#endif
}

void hh_audio_push(const void *pcm, uint32_t bytes, uint32_t rate)
{
    const int16_t *s = (const int16_t *)pcm;
    uint32_t n = bytes / 4, i;
    {
        static FILE *wav SAVESTATE_EXCLUDE;
        static int tried SAVESTATE_EXCLUDE;
        if (!tried) { const char *w = getenv(HH_ENV("WAVOUT")); tried = 1; if (w) wav = fopen(w, "wb"); }
        if (wav && s) { fwrite(s, 4, n, wav); fflush(wav); }
    }
    if (sState == 0)
        open_device(rate);
    if (sState != 1 || s == NULL)
        return;
#if defined(MIYOO)
    stale_check(pcm, n);
    if (rate != sRate && rate >= 8000 && rate <= 48000) {
        /* The game changed its rate (32006 Hz in the menus, 26896 in a race). The card stays at 48 kHz whatever it is, so only the
         * step changes; the device was closed and opened, the queue dropped and 150 ms of silence played. <GAME>_SNDREOPEN=1: as before. */
        static int re SAVESTATE_EXCLUDE = -1;
        if (re < 0) { const char *e = getenv(HH_ENV("SNDREOPEN")); re = e && e[0] == '1'; }
        if (!re) sRate = rate; else sReopened++;
    }
#endif
    if (rate != sRate && rate >= 8000 && rate <= 48000) { /* the game changed the AI rate */
        SDL_CloseAudio();
        sRead = sWrite = 0;
#if defined(MIYOO)
        sCbTid = 0; sCbLast = 0; /* another thread */
#endif
        open_device(rate);
        if (sState != 1)
            return;
    }
    {
        /* linear resample rate -> OUT_FREQ: sPhase is the 16.16 position of the next output frame
         * after sPrev (the last input frame of the previous buffer) */
        static int16_t prevL SAVESTATE_EXCLUDE, prevR SAVESTATE_EXCLUDE;
        static uint32_t phase SAVESTATE_EXCLUDE = 0x10000;
        static int sRateCtl SAVESTATE_EXCLUDE = -1;
        uint32_t step = (uint32_t)(((uint64_t)sRate << 16) / OUT_FREQ);
        uint32_t out = 0, room, fill;
        if (&hh_panel_ppm != NULL && hh_panel_ppm != 0) /* as much more output from each input frame, or the ring would settle low */
            step = (uint32_t)((int64_t)step * (1000000 + hh_panel_ppm) / 1000000);
        SDL_LockAudio();
        fill = sWrite - sRead;
        room = RING_FRAMES - fill;
        SDL_UnlockAudio();
        /* Rate control (round 19, the user: "still skips every few seconds"): the game's audio
         * and the card's clock never match exactly, and any small difference drains or fills
         * the cushion until it runs dry. The step moves by up to 0.5% (RetroArch's default dynamic rate
         * control delta, inaudible)
         * toward holding the ring at the cushion: below it each input frame makes slightly
         * more output. BK_AUDIORATECTL=0: a fixed step. */
        if (sRateCtl < 0) { const char *e = getenv(HH_ENV("AUDIORATECTL")); sRateCtl = !(e && e[0] == '0'); }
        if (sRateCtl && primed()) {
            const int32_t err = (int32_t)fill - (int32_t)sCushion;       /* frames above the target */
            int32_t ppm = (int32_t)((int64_t)err * 5000 / (int32_t)sCushion); /* +-100% of the cushion = +-0.5% */
            if (ppm > 5000) ppm = 5000;
            if (ppm < -5000) ppm = -5000;
            /* Stretch before running dry (round 42, the user: in heavy smoke "the sound dropped out to
             * silence back and forth quickly like audio buffer lag"). Under sustained slow frames the
             * game's mixer can't lengthen its frames enough to cover real time, the ring drains, runs dry
             * and waits out a 150 ms refill in silence -- again and again. Below half the cushion the
             * step keeps shrinking, to -4% at empty: the sound slows by a few percent while the game lags
             * instead of cutting out. BK_AUDIOSTRETCH=0: +-0.5% only. */
            {
                static int sStretch SAVESTATE_EXCLUDE = -1;
                if (sStretch < 0) { const char *e = getenv(HH_ENV("AUDIOSTRETCH")); sStretch = !(e && e[0] == '0'); }
                const int32_t half = (int32_t)sCushion / 2;
                if (sStretch && err < -half && half > 0) {
                    int32_t deep = -err - half; /* 0 .. half */
                    if (deep > half) deep = half;
                    ppm = -5000 - (int32_t)((int64_t)deep * 35000 / half);
                }
            }
            step = (uint32_t)((int64_t)step * (1000000 + ppm) / 1000000);
        }
        for (;;) {
            const uint32_t k = phase >> 16; /* 0 = between prev and s[0], else s[k-1]..s[k] */
            if (k >= n + 0)
                break;
            {
                const int32_t f = (int32_t)(phase & 0xFFFF);
                const int32_t l0 = k == 0 ? prevL : s[(k - 1) * 2], r0 = k == 0 ? prevR : s[(k - 1) * 2 + 1];
                const int32_t l1 = s[k * 2], r1 = s[k * 2 + 1];
                const uint32_t w = (sWrite + out) % RING_FRAMES;
                sRing[w * 2] = (int16_t)(l0 + (((l1 - l0) * f) >> 16));
                sRing[w * 2 + 1] = (int16_t)(r0 + (((r1 - r0) * f) >> 16));
            }
            out++;
            phase += step;
            if (out >= RING_FRAMES)
                break;
        }
        { /* Q64_OUTDUMP=<file> (tests): the converted frames as they enter the ring, raw s16 stereo at the out rate */
            static FILE *od SAVESTATE_EXCLUDE;
            static int otried SAVESTATE_EXCLUDE;
            uint32_t j;
            if (!otried) { const char *w = getenv(HH_ENV("OUTDUMP")); otried = 1; if (w) od = fopen(w, "wb"); }
            if (od) {
                for (j = 0; j < out; j++)
                    fwrite(&sRing[((sWrite + j) % RING_FRAMES) * 2], 4, 1, od);
                fflush(od);
            }
        }
        phase -= n << 16;
        if (n > 0) { prevL = s[(n - 1) * 2]; prevR = s[(n - 1) * 2 + 1]; }
        if (out > room) { /* full: drop the oldest */
            hh_audio_overruns++;
            SDL_LockAudio();
            sRead += out - room;
            SDL_UnlockAudio();
        }
        sWrite += out;
    }
}

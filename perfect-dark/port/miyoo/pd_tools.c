/* Perfect Dark test tools (cacuracaptors, MIT): nothing here runs unless its variable is set.
 *
 * PD_PAD_RECORD=<file> writes the pad the game reads on each input frame (4 bytes: buttons, stick x, stick y);
 * PD_PAD_PLAY=<file> gives those pads back, frame by frame, instead of the buttons (until the file ends: then the
 * buttons again, and a PADPLAY line in the log). With either one the clock is fixed (sysFixClock: every frame is one
 * game step, the RNG seed fixed), so the same start plays the same game and a performance test repeats exactly.
 * PD_PAD_EXIT=1: the game quits by itself when the replay ends. PD_PAD_REALCLOCK=1: the clock isn't fixed (below).
 *
 * PD_FRAMEHASH=1: an FNV-1a hash of every finished picture in the log ("FHASH <frame> <hash>"), to compare two
 * builds or settings over the same pad replay picture by picture.
 *
 * PD_PROF=1: the sampling profiler of the Ocarina of Time and Majora's Mask ports (ITIMER_PROF, 1 kHz of process CPU
 * time, a histogram of the interrupted PC and LR); every 600 frames the top entries and /proc/self/maps go to
 * data/prof.txt (PD_PROF_OUT=<file> elsewhere). PD_PROF_FROM=<frame>: samples from that frame on, PD_PROF_TO=<frame>:
 * until that frame (then one last write). PD_PROF_CORE=<n>: only the samples taken on that core. Report: ocarina-of-time/port/tools/handheld/
 * prof_report.py prof.txt build/miyoo/ntsc-final/pd.arm (the same build).
 *
 * PD_SHOTS=<frame>,<frame>,...: those finished pictures as files (see pdToolsFrame).
 *
 * All of the tools' own variables stay out of the save states: they belong to the running process, not to the game.
 */
#define _GNU_SOURCE
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <ucontext.h>
#include <sched.h>
#include <unistd.h>
#include <ultra64.h>
#include "system.h"
#include "kit/savestate.h"

extern int sched_getcpu(void);
extern const uint32_t port_build_stamp;
extern uint32_t *gfx_soft_get_framebuffer(int *w, int *h);

/* ---- pad record / replay ---- */

static FILE *sPadRec SAVESTATE_EXCLUDE, *sPadPlay SAVESTATE_EXCLUDE;
static int sPadInit SAVESTATE_EXCLUDE, sPadEnded SAVESTATE_EXCLUDE;
static u32 sPadFrames SAVESTATE_EXCLUDE;

static void PdPad_Init(void)
{
	const char *e;
	sPadInit = 1;
	if ((e = getenv("PD_PAD_RECORD")) != NULL && e[0]) {
		sPadRec = fopen(e, "wb");
		sysLogPrintf(LOG_NOTE, "PADREC %s %s", e, sPadRec ? "recording" : "cannot open");
	}
	if ((e = getenv("PD_PAD_PLAY")) != NULL && e[0]) {
		sPadPlay = fopen(e, "rb");
		sysLogPrintf(LOG_NOTE, "PADPLAY %s %s", e, sPadPlay ? "playing" : "cannot open");
	}
}

s32 pdPadReplayOn(void)
{
	/* PD_PAD_REALCLOCK=1: a replay on the real clock (it drifts from the recording, but frames and sound run at
	 * their real pace: the sound's dropouts, measured) */
	const char *rc = getenv("PD_PAD_REALCLOCK");
	if (rc && rc[0] == '1') return 0;
	const char *a = getenv("PD_PAD_RECORD"), *b = getenv("PD_PAD_PLAY");
	return (a && a[0]) || (b && b[0]);
}

/* Once per input frame, on the pad just built (input_miyoo.c buildPad). */
void pdPadFilter(OSContPad *pad)
{
	if (!sPadInit) {
		PdPad_Init();
	}
	if (sPadPlay) {
		uint8_t b[4];
		if (fread(b, 1, 4, sPadPlay) == 4) {
			pad->button = (u16)(b[0] | (b[1] << 8));
			pad->stick_x = (s8)b[2];
			pad->stick_y = (s8)b[3];
		} else {
			sysLogPrintf(LOG_NOTE, "PADPLAY end at input frame %u", sPadFrames);
			fclose(sPadPlay);
			sPadPlay = NULL;
			sPadEnded = 1;
		}
	}
	if (sPadRec) {
		const uint8_t b[4] = { (uint8_t)pad->button, (uint8_t)(pad->button >> 8), (uint8_t)pad->stick_x,
		                       (uint8_t)pad->stick_y };
		fwrite(b, 1, 4, sPadRec);
		if ((sPadFrames & 255) == 0) {
			fflush(sPadRec);
		}
	}
	sPadFrames++;
}

/* ---- profiler ---- */

#define PROF_SLOTS 16384 /* power of two */
#define PROF_PROBE 32

typedef struct {
	uint32_t pc;
	uint32_t count;
} ProfSlot;

static ProfSlot *sPcHist SAVESTATE_EXCLUDE, *sLrHist SAVESTATE_EXCLUDE, *sSorted SAVESTATE_EXCLUDE; /* PROF_SLOTS each, with PD_PROF only */
static volatile uint32_t sSamples SAVESTATE_EXCLUDE, sDropped SAVESTATE_EXCLUDE;
static int sProfOn SAVESTATE_EXCLUDE = -1;
static long sProfFrames SAVESTATE_EXCLUDE, sProfFrom SAVESTATE_EXCLUDE, sProfTo SAVESTATE_EXCLUDE;
static volatile int sCounting SAVESTATE_EXCLUDE = 1;
static int sCore SAVESTATE_EXCLUDE = -1;

static void prof_add(ProfSlot *hist, uint32_t pc)
{
	uint32_t h = (pc >> 2) * 2654435761u;
	for (int i = 0; i < PROF_PROBE; i++) {
		ProfSlot *s = &hist[(h + i) & (PROF_SLOTS - 1)];
		if (s->pc == pc) { s->count++; return; }
		if (s->pc == 0) { s->pc = pc; s->count = 1; return; }
	}
	sDropped++;
}

static void prof_handler(int sig, siginfo_t *info, void *ctx)
{
	ucontext_t *uc = ctx;
	uint32_t pc = 0, lr = 0;
	(void)sig; (void)info;
	if (!sCounting) return;
	if (sCore >= 0 && sched_getcpu() != sCore) return;
#if defined(__arm__)
	pc = (uint32_t)uc->uc_mcontext.arm_pc;
	lr = (uint32_t)uc->uc_mcontext.arm_lr;
#else
	(void)uc;
#endif
	sSamples++;
	prof_add(sPcHist, pc);
	if (lr != 0) prof_add(sLrHist, lr & ~1u);
}

static int prof_cmp(const void *a, const void *b)
{
	const ProfSlot *x = a, *y = b;
	return (x->count < y->count) - (x->count > y->count);
}

static void prof_dump_hist(FILE *f, const char *tag, const ProfSlot *hist, int top)
{
	ProfSlot *const sorted = sSorted;
	int n = 0;
	for (int i = 0; i < PROF_SLOTS; i++) if (hist[i].pc != 0) sorted[n++] = hist[i];
	qsort(sorted, n, sizeof(sorted[0]), prof_cmp);
	for (int i = 0; i < n && i < top; i++) fprintf(f, "%s %08x %u\n", tag, sorted[i].pc, sorted[i].count);
}

static const char *prof_path(void)
{
	const char *e = getenv("PD_PROF_OUT");
	return e && e[0] ? e : "data/prof.txt";
}

static void prof_dump(void)
{
	char tmp[600], line[512];
	snprintf(tmp, sizeof(tmp), "%s.tmp", prof_path());
	FILE *f = fopen(tmp, "w");
	if (!f) return;
	fprintf(f, "samples %u dropped %u frames %ld build %08x\n", sSamples, sDropped, sProfFrames, (unsigned)port_build_stamp);
	prof_dump_hist(f, "pc", sPcHist, 2000);
	prof_dump_hist(f, "lr", sLrHist, 500);
	FILE *maps = fopen("/proc/self/maps", "r");
	if (maps) {
		while (fgets(line, sizeof(line), maps)) fprintf(f, "map %s", line);
		fclose(maps);
	}
	fflush(f);
	fsync(fileno(f));
	fclose(f);
	rename(tmp, prof_path());
}

static void prof_exit(void) { if (sProfOn > 0 && !(sProfTo > 0 && sProfFrames >= sProfTo)) prof_dump(); }

static void prof_init(void)
{
	const char *e = getenv("PD_PROF");
	sProfOn = e && e[0] && e[0] != '0';
	if (!sProfOn) return;
	sPcHist = calloc(PROF_SLOTS, sizeof(ProfSlot));
	sLrHist = calloc(PROF_SLOTS, sizeof(ProfSlot));
	sSorted = calloc(PROF_SLOTS, sizeof(ProfSlot));
	if (!sPcHist || !sLrHist || !sSorted) { sProfOn = 0; return; }
	if ((e = getenv("PD_PROF_CORE")) != NULL) sCore = atoi(e);
	if ((e = getenv("PD_PROF_FROM")) != NULL) { sProfFrom = atol(e); sCounting = sProfFrom <= 0; }
	if ((e = getenv("PD_PROF_TO")) != NULL) sProfTo = atol(e);
	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = prof_handler;
	sa.sa_flags = SA_SIGINFO | SA_RESTART;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGPROF, &sa, NULL);
	struct itimerval it;
	it.it_interval.tv_sec = 0;
	it.it_interval.tv_usec = 1000;
	it.it_value = it.it_interval;
	setitimer(ITIMER_PROF, &it, NULL);
	atexit(prof_exit);
	sysLogPrintf(LOG_NOTE, "PROF on (1 kHz), %s every 600 frames", prof_path());
}

/* ---- once per finished frame (video_miyoo.c videoEndFrame) ---- */

/* PD_SHOTS_PNG=1: the shots as PNG (stored deflate blocks, no compression), which the agent's image viewer opens */
static u32 pngCrcTab[256] SAVESTATE_EXCLUDE;
static u32 pngCrc(u32 c, const u8 *b, size_t n)
{
	if (!pngCrcTab[1]) {
		for (u32 i = 0; i < 256; i++) { u32 x = i; for (int k = 0; k < 8; k++) x = x & 1 ? 0xEDB88320u ^ (x >> 1) : x >> 1; pngCrcTab[i] = x; }
	}
	for (size_t i = 0; i < n; i++) c = pngCrcTab[(c ^ b[i]) & 0xff] ^ (c >> 8);
	return c;
}
static void pngBe32(u8 *b, u32 v) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }
static void pngChunk(FILE *f, const char *type, const u8 *data, u32 len)
{
	u8 hdr[8];
	pngBe32(hdr, len); memcpy(hdr + 4, type, 4);
	fwrite(hdr, 1, 8, f);
	if (len) fwrite(data, 1, len, f);
	u32 c = pngCrc(0xFFFFFFFFu, hdr + 4, 4);
	c = pngCrc(c, data, len) ^ 0xFFFFFFFFu;
	u8 cb[4]; pngBe32(cb, c); fwrite(cb, 1, 4, f);
}
static void pngWrite(FILE *f, const uint32_t *p, int w, int h)
{
	static const u8 sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
	fwrite(sig, 1, 8, f);
	u8 ihdr[13];
	pngBe32(ihdr, (u32)w); pngBe32(ihdr + 4, (u32)h);
	ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = ihdr[11] = ihdr[12] = 0;
	pngChunk(f, "IHDR", ihdr, 13);
	const size_t raw = (size_t)h * (1 + 3 * (size_t)w);
	const size_t nblk = (raw + 65534) / 65535;
	u8 *z = malloc(2 + raw + nblk * 5 + 4);
	u8 *r = malloc(raw);
	if (!z || !r) { free(z); free(r); return; }
	size_t o = 0;
	for (int y = 0; y < h; y++) {
		r[o++] = 0;
		for (int x = 0; x < w; x++) { const uint32_t c = p[y * w + x]; r[o++] = (u8)(c >> 16); r[o++] = (u8)(c >> 8); r[o++] = (u8)c; }
	}
	size_t zo = 0;
	z[zo++] = 0x78; z[zo++] = 0x01;
	u32 a = 1, b = 0;
	for (size_t i = 0; i < raw; i++) { a = (a + r[i]) % 65521u; b = (b + a) % 65521u; }
	for (size_t i = 0; i < raw; i += 65535) {
		const size_t n = raw - i < 65535 ? raw - i : 65535;
		z[zo++] = i + n >= raw ? 1 : 0;
		z[zo++] = (u8)n; z[zo++] = (u8)(n >> 8); z[zo++] = (u8)~n; z[zo++] = (u8)(~n >> 8);
		memcpy(z + zo, r + i, n); zo += n;
	}
	pngBe32(z + zo, (b << 16) | a); zo += 4;
	pngChunk(f, "IDAT", z, (u32)zo);
	pngChunk(f, "IEND", NULL, 0);
	free(z); free(r);
}

void pdToolsFrame(void)
{
	static int sHash SAVESTATE_EXCLUDE = -1;
	if (sProfOn < 0) prof_init();
	if (sProfOn > 0) {
		++sProfFrames;
		if (sProfTo > 0 && sProfFrames >= sProfTo) {
			if (sCounting) { sCounting = 0; prof_dump(); }
		} else {
			if (sProfFrames >= sProfFrom) sCounting = 1;
			if (sProfFrames % 600 == 0) prof_dump();
		}
	}
	if (sHash < 0) { const char *e = getenv("PD_FRAMEHASH"); sHash = e && e[0] == '1'; }
	if (sHash > 0) {
		static u32 n SAVESTATE_EXCLUDE;
		int w = 0, h = 0;
		const uint32_t *p = gfx_soft_get_framebuffer(&w, &h);
		if (p && w > 0 && h > 0) {
			uint32_t x = 2166136261u;
			for (int i = 0, k = w * h; i < k; i++) x = (x ^ (p[i] & 0xFFFFFFu)) * 16777619u;
			sysLogPrintf(LOG_NOTE, "FHASH %u %08x", n, (unsigned)x);
		}
		n++;
	}
	/* PD_SHOTS=<frame>,<frame>,...: those finished pictures as data/shot_<frame>.ppm (PD_SHOTS_DIR=<dir> elsewhere),
	 * to compare two settings over the same replay by eye */
	static int sShots SAVESTATE_EXCLUDE = -1;
	static u32 sShotAt[32] SAVESTATE_EXCLUDE, sShotN SAVESTATE_EXCLUDE, sShotFrame SAVESTATE_EXCLUDE;
	if (sShots < 0) {
		const char *e = getenv("PD_SHOTS");
		sShots = 0;
		for (; e && *e && sShotN < 32; ) {
			sShotAt[sShotN++] = (u32)strtoul(e, (char **)&e, 10);
			sShots = 1;
			if (*e == ',') e++; else break;
		}
	}
	if (sShots > 0) {
		for (u32 i = 0; i < sShotN; i++) {
			if (sShotAt[i] != sShotFrame) continue;
			int w = 0, h = 0;
			const uint32_t *p = gfx_soft_get_framebuffer(&w, &h);
			const char *d = getenv("PD_SHOTS_DIR");
			char path[512];
			const int png = getenv("PD_SHOTS_PNG") != NULL;
			snprintf(path, sizeof(path), "%s/shot_%u.%s", d && d[0] ? d : (getenv("PD_DATA") ? getenv("PD_DATA") : "."), sShotFrame, png ? "png" : "ppm");
			FILE *f = p && w > 0 && h > 0 ? fopen(path, "wb") : NULL;
			if (f && png) {
				pngWrite(f, p, w, h);
				fclose(f);
			} else if (f) {
				fprintf(f, "P6\n%d %d\n255\n", w, h);
				for (int k = 0; k < w * h; k++) { const uint8_t c[3] = { (uint8_t)(p[k] >> 16), (uint8_t)(p[k] >> 8), (uint8_t)p[k] }; fwrite(c, 1, 3, f); }
				fclose(f);
			}
		}
		sShotFrame++;
	}
}

/* once per game frame, on the game thread (with PD_PIPE the pictures end on the renderer's) */
void pdToolsGameFrame(void)
{
	if (sPadEnded) {
		const char *e = getenv("PD_PAD_EXIT");
		extern void port_request_exit(void); /* pd_glue.c: the menu's EXIT GAME, without its save */
		sPadEnded = 0;
		if (e && e[0] == '1') port_request_exit();
	}
}

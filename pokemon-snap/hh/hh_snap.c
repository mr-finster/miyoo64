/* hh_snap.c: what Pokemon Snap's cartridge and its N64 link gave the game, on the host.
 *
 * - The sound banks, the sequence file and the compressed MIDI headers come from the ROM big-endian: they are put in
 *   host order before libultra turns their offsets into pointers (sys/audio.c calls these under SNAP_PORT,
 *   decomp.patch). SNAP_AUDIO=0: the game runs without sound (the trial's path: empty players).
 * - The RCP's registers the game reads (rcp.h's IO_READ, decomp.patch): what a working N64 shows after its boot.
 * - libultra's _Printf on the host's vsnprintf; the idle loop; small helpers and test switches.
 * - The overlays: each time the game loads one (sys/dma.c's dmaLoadOverlay, dmaReadVPK0), its data and .bss are put
 *   back as the N64's load leaves them (hh_ovl_init, snap_ovl_reset; hh/tools/ovl.py). */
#include <ultra64.h>
#include <PR/rcp.h>
#include <PR/os_gbpak.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "hh_os.h"
#include "hh_hw.h"
u32 hh_ai_queued(void); /* hh_hw.c */
#include "savestate.h"
#include "hh_ovl.h"
#include "gfx/hh_between.h"

/* no asset region after the bss (gfx_pc.c's static-texture test): the game's data is in .data/.rodata */
__asm__(".globl __assets_start\n.set __assets_start, 0\n.globl __assets_end\n.set __assets_end, 0\n");
int32_t gFramebufferWidth = 320, gFramebufferHeight = 240;

/* ------------------------------------------------------------------------------------ */
/* overlays                                                                             */
/* On the N64 every dmaLoadOverlay copies the overlay's data from the ROM again and zeroes its .bss, and dmaReadVPK0
 * inflates its segment again: what the last visit left there is gone, and the game counts on that (the window
 * overlay's button-image list: the name entry leaves an entry in it, and Oak's lab, whose window overlay is a fresh
 * load on the N64, deletes "every" entry with UIButtonImage_DeleteAll -- here it found the stale one, freed memory,
 * and crashed). Here the overlays are linked in once, so each load puts the overlay's data back from the recipe (the
 * ROM's words, hh_recipes_replay) and from a copy of the words no recipe fills, kept from the start, and zeroes its
 * .bss. SNAP_OVLRESET=0: not done (as TEST1). */
typedef struct {
    u32 *runs, nwords; /* the words no recipe fills: (word offset, count, the words) runs */
    u32 loads;
} OvlKeep;
static OvlKeep *sOvlKeep SAVESTATE_EXCLUDE;
static int sOvlOn SAVESTATE_EXCLUDE = -1;

void hh_ovl_init(void)
{
    int i;
    size_t total = 0, kept = 0;
    const char *e = getenv("SNAP_OVLRESET");
    sOvlOn = !(e && e[0] == '0');
    if (!sOvlOn)
        return;
    sOvlKeep = calloc((size_t)hh_ovl_count, sizeof(*sOvlKeep));
    for (i = 0; i < hh_ovl_count; i++) {
        const HhOvl *o = &hh_ovl_table[i];
        u32 n = (u32)(o->data_end - o->data) / 4, k, nr = 0, nw = 0, *w;
        unsigned char *bits = calloc(n / 8 + 1, 1);
        const u32 *d = (const u32 *)o->data;
        if (bits == NULL || sOvlKeep == NULL)
            hh_fatal("overlays: out of memory");
        hh_recipes_mark(o->data, o->data_end, bits);
        for (k = 0; k < n; k++) /* the runs of words no recipe fills: count, then copy */
            if (!(bits[k >> 3] >> (k & 7) & 1)) {
                if (k == 0 || (bits[(k - 1) >> 3] >> ((k - 1) & 7) & 1))
                    nr++;
                nw++;
            }
        w = sOvlKeep[i].runs = malloc(4 * (2 * nr + nw) + 4);
        if (w == NULL)
            hh_fatal("overlays: out of memory");
        for (k = 0; k < n;) {
            u32 a = k;
            if (bits[k >> 3] >> (k & 7) & 1) { k++; continue; }
            while (k < n && !(bits[k >> 3] >> (k & 7) & 1))
                k++;
            *w++ = a;
            *w++ = k - a;
            memcpy(w, d + a, 4 * (k - a));
            w += k - a;
        }
        sOvlKeep[i].nwords = (u32)(w - sOvlKeep[i].runs);
        total += 4 * n;
        kept += 4 * sOvlKeep[i].nwords;
        free(bits);
    }
    printf("[ovl] %d overlays, data %u KB, kept %u KB (the rest from the ROM)\n", hh_ovl_count, (unsigned)(total >> 10),
           (unsigned)(kept >> 10));
}

/* Lean save states (kit/platform/savestate.c, HH_SS_LEAN): the overlays' data, all of it the ROM's or kept here, is the
 * range a state leaves out where the game has not changed it; put back the same way as at an overlay's load. */
int hh_game_pristine_range(char **lo, char **hi)
{
    int i;
    unsigned char *a = NULL, *b = NULL;
    if (sOvlOn <= 0)
        return 0;
    for (i = 0; i < hh_ovl_count; i++) {
        const HhOvl *o = &hh_ovl_table[i];
        if (o->data == o->data_end)
            continue;
        if (a == NULL || o->data < a) a = o->data;
        if (o->data_end > b) b = o->data_end;
    }
    *lo = (char *) a;
    *hi = (char *) b;
    return a != NULL;
}
void hh_game_pristine_fill(char *lo, char *hi)
{
    int i;
    unsigned char *l = (unsigned char *) lo, *h = (unsigned char *) hi;
    for (i = 0; i < hh_ovl_count; i++) {
        const HhOvl *o = &hh_ovl_table[i];
        u32 *w, *end, k;
        if (o->data_end <= l || o->data >= h)
            continue;
        for (w = sOvlKeep[i].runs, end = w + sOvlKeep[i].nwords; w < end; w += 2 + w[1]) {
            u32 *d = (u32 *) o->data + w[0];
            if ((unsigned char *) (d + w[1]) <= l || (unsigned char *) d >= h)
                continue;
            for (k = 0; k < w[1]; k++)
                if ((unsigned char *) (d + k) >= l && (unsigned char *) (d + k) < h)
                    d[k] = w[2 + k];
        }
    }
    hh_recipes_replay(l, h);
}

/* Pointers relink.py could not tie to one segment (the address is in several: app_render's tables for the camera
 * check's photo re-render, which name the models of whichever level the photo is from; a level's pointer into a
 * Pokemon model it DMAs in) stay N64 numbers in the build; the table gives each one's native address per segment.
 * At each load of a segment (dmaLoadOverlay, dmaReadVPK0, dmaReadRom) its entries are written in, so they name
 * the segment the game has just loaded, as the N64 address does there. */
typedef struct { u32 *site; void *target; u32 rom, vram, vram_end; } HhRawFix;
extern const HhRawFix hh_rawfix_table[];
extern const u32 hh_rawfix_count;
/* anim.c: an animation command the loop doesn't know (see animProcessModelAnimation); the first few are logged */
void snap_anim_bad(const char *what, unsigned cmd, const void *at, const void *dobj, const void *gobj, int id, const void *cb)
{
    static int n;
    if (n++ < 8)
        fprintf(stderr, "[anim] unknown %s cmd %u (word %08x) at %p, dobj %p gobj %p id %d cb %p\n", what, cmd,
                at ? *(const unsigned *) at : 0u, at, dobj, gobj, id, cb);
}

/* 47380.c: the camera check re-renders each photo's Pokemon from tables of N64 pointers (fixed per loaded segment by
 * snap_rawfix_load); SNAP_RAWFIXLOG=1 shows which model and textures each one gets */
void snap_photo_dbg(s32 id, void *model, void *textures)
{
    static int on = -1;
    if (on < 0)
        on = getenv("SNAP_RAWFIXLOG") != NULL;
    if (on) {
        u32 *t = textures, *t0 = t ? (u32 *) (uintptr_t) t[0] : NULL;
        fprintf(stderr, "[photo] pokemon %d model %p textures %p [0] %p [0][0] %08x\n", (int) id, model, textures,
                (void *) t0, t0 ? t0[0] : 0u);
    }
}

void snap_rawfix_load(u32 rom)
{
    static int sLog = -1;
    u32 i, n = 0;
    if (sLog < 0)
        sLog = getenv("SNAP_RAWFIXLOG") != NULL;
    for (i = 0; i < hh_rawfix_count; i++)
        if (hh_rawfix_table[i].rom == rom) {
            *hh_rawfix_table[i].site = (u32) (uintptr_t) hh_rawfix_table[i].target;
            n++;
        }
    if (sLog && n)
        printf("[rawfix] rom %#x: %u pointers\n", (unsigned) rom, (unsigned) n);
}

void snap_ovl_reset(unsigned int rom)
{
    int i;
    if (sOvlOn <= 0)
        return;
    for (i = 0; i < hh_ovl_count; i++) {
        const HhOvl *o = &hh_ovl_table[i];
        u32 *w, *end;
        if (o->rom != rom)
            continue;
        for (w = sOvlKeep[i].runs, end = w + sOvlKeep[i].nwords; w < end; w += 2 + w[1])
            memcpy(o->data + 4 * w[0], w + 2, 4 * w[1]);
        hh_recipes_replay(o->data, o->data_end);
        memset(o->bss, 0, (size_t)(o->bss_end - o->bss));
        if (sOvlKeep[i].loads++ < 2 || getenv("SNAP_OVLLOG"))
            printf("[ovl] %s loaded: data %u KB and bss %u KB put back\n", o->name, (unsigned)((o->data_end - o->data) >> 10),
                   (unsigned)((o->bss_end - o->bss) >> 10));
        return;
    }
}
void hh_heap_check(void) {}

/* gfx_pc.c (offscreen colour images): is this colour image one of the frame buffers the scheduler shows
 * (sys/sched.c's scFrameBuffers, set from vi.c), or the one last given to osViSwapBuffer? Before the game has set
 * any, every image counts as a frame buffer. */
extern void *scFrameBuffers[3];
int hh_snap_cimg_display(const void *addr)
{
    int i, any = 0;
    for (i = 0; i < 3; i++) {
        if (scFrameBuffers[i] == addr)
            return 1;
        any |= scFrameBuffers[i] != NULL;
    }
    return !any || addr == osViGetNextFramebuffer();
}
/* ------------------------------------------------------------------------------------ */
/* the picture halfway between two frames (gfx/hh_between.h)                             */
/* The game writes most matrices anew each frame, into the heap of its graphics context (two in turn), some in place in the
 * object's own OMMtx. sys/render.c says which OMMtx each is of: that is its name for as long as the object lives. */
extern struct { void *start; u32 length; } gtlDLBuffers[2][4];     /* include/sys/gtl.h DLBuffer */
extern struct { u32 id; void *start, *end, *ptr; } gtlGfxHeaps[2]; /* include/sys/ml.h DynamicBuffer */
extern s32 gtlContextId;
extern unsigned snap_scenes; /* hh_rate.c */
#define NAMES 8192
static uint32_t sName[2][NAMES] SAVESTATE_EXCLUDE; /* by the matrix's place in the heap, 64 bytes each */
static uint16_t sNameOf[2][NAMES] SAVESTATE_EXCLUDE, sNameNow[2] SAVESTATE_EXCLUDE;
static void names_new(int c) { if (++sNameNow[c] == 0) { memset(sNameOf[c], 0, sizeof sNameOf[c]); sNameNow[c] = 1; } }
void snap_names_new(void) { if ((unsigned)gtlContextId < 2) names_new(gtlContextId); }
void snap_names_forget(void) { names_new(0); names_new(1); } /* a state is loaded */
void snap_name(void *mtx, void *ommtx)
{
    const int c = gtlContextId;
    uint32_t i;
    if ((unsigned)c >= 2 || (i = ((uint32_t)mtx - (uint32_t)gtlGfxHeaps[c].start) / 64u) >= NAMES) return;
    sName[c][i] = (uint32_t)ommtx; sNameOf[c][i] = sNameNow[c];
}
static uint32_t snap_place(uint32_t a)
{
    int c;
    for (c = 0; c < 2; c++) {
        const uint32_t i = (a - (uint32_t)gtlGfxHeaps[c].start) / 64u;
        if (a >= (uint32_t)gtlGfxHeaps[c].start && a < (uint32_t)gtlGfxHeaps[c].end) return i < NAMES && sNameOf[c][i] == sNameNow[c] ? sName[c][i] : 0;
    }
    return a - 8u /* include/sys/om.h OMMtx: its own matrix */;
}
static int snap_fresh(uint32_t a)
{
    int c, k;
    for (c = 0; c < 2; c++) {
        if (a >= (uint32_t)gtlGfxHeaps[c].start && a < (uint32_t)gtlGfxHeaps[c].end) return 1;
        for (k = 0; k < 4; k++) if (a - (uint32_t)gtlDLBuffers[c][k].start < gtlDLBuffers[c][k].length) return 1;
    }
    return 0;
}
static uint32_t snap_scene(void) { return snap_scenes; }
static int snap_aside(uint32_t a) { return !hh_snap_cimg_display((const void *)a); }
struct hh_between_game hh_between_game = { .place = snap_place, .fresh = snap_fresh, .scene = snap_scene, .aside = snap_aside,
    .far = 400.0f, .near = 60.0f, .cut_far = 600.0f, .cut_turn = 0.90f };

s32 hh_bk_map(void) { return 0; } /* the logs' "stage" column: no scene number yet */

/* the crash screen's thread waits for a CPU fault before reading this (sys/error.c) */
static OSThread sFaulted;
OSThread *__osGetCurrFaultedThread(void) { return &sFaulted; }

/* libultra pieces the game calls that hh_os.c / hh_hw.c do not carry */
void __osSetWatchLo(u32 v) { (void)v; }
OSThread *__osGetActiveQueue(void) { return NULL; }
static OSPiHandle sCartHandle;
OSPiHandle *osCartRomInit(void)
{
    sCartHandle.type = DEVICE_TYPE_CART;
    sCartHandle.baseAddress = 0xB0000000;
    return &sCartHandle;
}
/* cartridge DMA through a handle (sys/dma.c): the ROM; the flash's own calls go through osFlash* (hh_hw.c) */
s32 osEPiStartDma(OSPiHandle *h, OSIoMesg *mb, s32 dir)
{
    (void)h;
    return osPiStartDma(mb, OS_MESG_PRI_NORMAL, dir, mb->devAddr, mb->dramAddr, mb->size, mb->hdr.retQueue);
}
/* controller paks, the rumble pak and the Transfer Pak (Pikachu in the pak): none plugged in */
s32 osPfsInitPak(OSMesgQueue *mq, OSPfs *pfs, int ch) { (void)mq; (void)pfs; (void)ch; return PFS_ERR_NOPACK; }
s32 osPfsFileState(OSPfs *pfs, s32 f, OSPfsState *st) { (void)pfs; (void)f; (void)st; return PFS_ERR_NOPACK; }
s32 __osContRamRead(OSMesgQueue *mq, int ch, u16 a, u8 *b) { (void)mq; (void)ch; (void)a; (void)b; return PFS_ERR_NOPACK; }
s32 __osContRamWrite(OSMesgQueue *mq, int ch, u16 a, u8 *b, int f) { (void)mq; (void)ch; (void)a; (void)b; (void)f; return PFS_ERR_NOPACK; }
s32 __osMotorAccess(OSPfs *pfs, s32 on) { (void)pfs; (void)on; return PFS_ERR_NOPACK; }
s32 osGbpakInit(OSMesgQueue *mq, OSPfs *pfs, int ch) { (void)mq; (void)pfs; (void)ch; return PFS_ERR_NOPACK; }
s32 osGbpakPower(OSPfs *pfs, s32 f) { (void)pfs; (void)f; return PFS_ERR_NOPACK; }
s32 osGbpakReadId(OSPfs *pfs, OSGbpakId *id, u8 *st) { (void)pfs; (void)id; (void)st; return PFS_ERR_NOPACK; }
s32 osGbpakReadWrite(OSPfs *pfs, u16 f, u16 a, u8 *b, u16 n) { (void)pfs; (void)f; (void)a; (void)b; (void)n; return PFS_ERR_NOPACK; }
s32 osGbpakCheckConnector(OSPfs *pfs, u8 *st) { (void)pfs; (void)st; return PFS_ERR_NOPACK; }

/* RCP register reads (rcp.h's IO_READ under SNAP_PORT): main.c's RSP memory checks see what a working N64 shows
 * after boot (IMEM's first word of rspboot, DMEM all ones); sys/audio.c reads AI_LEN_REG itself (it does not call
 * osAiGetLength) to size its next buffer: what is left to play (hh_hw.c hh_ai_queued); everything else reads 0 (idle, empty).
 * Until 2026-12-22 AI_LEN_REG read 0 too: every buffer was the longest one (640 samples, 38400 a second against the
 * DAC's 32006), one in six found the FIFO full and was lost, a skip each time. SNAP_AILEN=0: as before (tests). */
unsigned int snap_io_read(unsigned int addr)
{
    if (addr == AI_LEN_REG) {
        static int on SAVESTATE_EXCLUDE = -1;
        if (on < 0)
            on = !(getenv("SNAP_AILEN") && getenv("SNAP_AILEN")[0] == '0');
        return on ? hh_ai_queued() : 0;
    }
    if (addr == SP_IMEM_START)
        return 6103;
    if (addr == SP_DMEM_START)
        return 0xFFFFFFFFu;
    return 0;
}

/* SNAP_SCENE=<id> (tests): the scene the game starts in instead of the title (46270.c start_scene_manager; ids in
 * include/enums.h's SCENE_*: 0 the Beach, 8 the main menu (the default)) */
int snap_start_scene(void)
{
    const char *e = getenv("SNAP_SCENE");
    return e ? atoi(e) : -1;
}

/* The retraces the audio thread's queue holds (sys/audio.c): 8, the N64's 1 (SNAP_AUTICKS=1, tests). */
int snap_audio_ticks(void)
{
    const char *e = getenv("SNAP_AUTICKS");
    return e && atoi(e) >= 1 && atoi(e) <= 8 ? atoi(e) : 8;
}

/* SNAP_AUDIO=0: no sound (sys/audio.c's players are made empty and the audio thread only reports ready) */
int snap_audio_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("SNAP_AUDIO");
        on = !(e && e[0] == '0');
    }
    return on;
}

/* libultra's sprintf/osSyncPrintf back end, on the host's vsnprintf */
typedef char *(*outfun)(char *, const char *, size_t);
int _Printf(outfun prout, char *arg, const char *fmt, va_list args)
{
    char buf[1024];
    int n = vsnprintf(buf, sizeof buf, fmt, args);
    if (n < 0)
        return n;
    if (n >= (int)sizeof buf)
        n = sizeof buf - 1;
    if (prout(arg, buf, n) == NULL)
        return -1;
    return n;
}
const float __libm_qnan_f = __builtin_nanf("");

/* ------------------------------------------------------------------------------------ */
/* sound banks, the sequence file and compressed MIDI, to host order (from the Pilotwings 64 port's wraps: the same
 * libultra bank format). Each is swapped once, as loaded from the ROM. */
#define RD32(p) ((u32)((((const u8 *)(p))[0] << 24) | (((const u8 *)(p))[1] << 16) | (((const u8 *)(p))[2] << 8) | ((const u8 *)(p))[3]))
static u8 *sB;
static u8 *sDone;
static s32 sLen;
static void sw16(s32 o) { if (o >= 0 && o + 2 <= sLen) { u8 t = sB[o]; sB[o] = sB[o + 1]; sB[o + 1] = t; } }
static void sw32(s32 o) { if (o >= 0 && o + 4 <= sLen) { u32 v = RD32(sB + o); memcpy(sB + o, &v, 4); } }
static void sw16n(s32 o, s32 n) { while (n-- > 0) { sw16(o); o += 2; } }
static void sw32n(s32 o, s32 n) { while (n-- > 0) { sw32(o); o += 4; } }
static s16 h16(s32 o) { s16 v = 0; if (o >= 0 && o + 2 <= sLen) memcpy(&v, sB + o, 2); return v; }
static s32 h32(s32 o) { s32 v = 0; if (o >= 0 && o + 4 <= sLen) memcpy(&v, sB + o, 4); return v; }
static int once(s32 o)
{
    if (o <= 0 || o >= sLen) return 0;
    if (sDone[o >> 3] & (1u << (o & 7))) return 0;
    sDone[o >> 3] |= 1u << (o & 7);
    return 1;
}
static void bnk_wave(s32 o)
{
    s32 book, loop;
    if (!once(o)) return;
    sw32n(o, 2);       /* base, len */
    sw32n(o + 12, 2);  /* loop, book (ADPCM) */
    loop = h32(o + 12);
    book = h32(o + 16);
    if (sB[o + 8] == 0) { /* AL_ADPCM_WAVE */
        if (once(book)) { sw32n(book, 2); sw16n(book + 8, h32(book) * h32(book + 4) * 8); }
        if (once(loop)) { sw32n(loop, 3); sw16n(loop + 12, 16); }
    } else if (once(loop)) {
        sw32n(loop, 3);
    }
}
static void bnk_inst(s32 o)
{
    s32 i, n;
    if (!once(o)) return;
    sw16n(o + 12, 2);  /* bendRange, soundCount */
    n = h16(o + 14);
    sw32n(o + 16, n);
    for (i = 0; i < n; i++) {
        s32 s = h32(o + 16 + 4 * i);
        if (!once(s)) continue;
        sw32n(s, 3);   /* envelope, keyMap, wavetable */
        if (once(h32(s))) { sw32n(h32(s), 3); } /* ALEnvelope: attackTime, decayTime, releaseTime (s32) */
        bnk_wave(h32(s + 8));
    }
}
/* an ALBankFile of len bytes, as read from the ROM (before alBnkfNew) */
void snap_swap_bankfile(void *file, s32 len)
{
    s32 i, n;
    sB = file;
    sLen = len;
    sDone = calloc((size_t)len / 8 + 1, 1);
    if (sDone == NULL)
        return;
    sw16n(0, 2);       /* revision, bankCount */
    n = h16(2);
    sw32n(4, n);
    for (i = 0; i < n; i++) {
        s32 b = h32(4 + 4 * i), k, ni;
        if (!once(b)) continue;
        sw16(b);           /* instCount */
        sw32n(b + 4, 2);   /* sampleRate, percussion */
        ni = h16(b);
        sw32n(b + 12, ni);
        if (h32(b + 8)) bnk_inst(h32(b + 8)); /* percussion */
        for (k = 0; k < ni; k++) bnk_inst(h32(b + 12 + 4 * k));
    }
    free(sDone);
    sDone = NULL;
}
/* ALSeqFile: s16 revision, s16 seqCount, {u8 *offset; s32 len}[seqCount]; len bytes of it are loaded (the game reads
 * the 4-byte header first, then the whole table): only what is there is swapped, and a table already in host order
 * (a big-endian seqCount reads as n << 8) is left. */
void snap_swap_seqfile(void *file, s32 len)
{
    u8 *p = file;
    s32 n;
    if (len < 4 || !(p[2] == 0 && p[3] != 0))
        return;
    sB = p;
    sLen = len;
    sw16n(0, 2);
    n = h16(2);
    sw32n(4, 2 * n);
}
/* ALCMidiHdr: s32 trackOffset[16], s32 division -- swapped when they read as big-endian (the track data after them
 * is a byte stream) */
void snap_swap_cseq(void *data)
{
    u32 *w = data;
    int i, be = 0, le = 0;
    for (i = 0; i < 17; i++) {
        if (w[i] == 0) continue;
        if (w[i] < 0x01000000u) le++;
        else if (__builtin_bswap32(w[i]) < 0x01000000u) be++;
    }
    if (be > le)
        for (i = 0; i < 17; i++)
            w[i] = __builtin_bswap32(w[i]);
}

/* ------------------------------------------------------------------------------------ */
/* sys/main.c's idle thread and the boot thread block here for good (the kernel loop idles instead) */
void hh_idle_forever(void)
{
    static OSMesgQueue q;
    static OSMesg m[1];
    OSMesg x;
    osCreateMesgQueue(&q, m, 1);
    for (;;)
        osRecvMesg(&q, &x, OS_MESG_BLOCK);
}

void hh_swap16n(void *p, int n)
{
    u16 *q = p;
    while (n-- > 0) { *q = __builtin_bswap16(*q); q++; }
}
void hh_swap32n(void *p, int n)
{
    u32 *q = p;
    while (n-- > 0) { *q = __builtin_bswap32(*q); q++; }
}

/* a test switch read once per name (game code's debug hooks) */
int hh_dbg_env(const char *name)
{
    static const char *names[16];
    static signed char vals[16];
    int i;
    for (i = 0; i < 16 && names[i]; i++)
        if (names[i] == name) return vals[i];
    {
        const char *e = getenv(name);
        int v = e && e[0] && e[0] != '0';
        if (i < 16) { names[i] = name; vals[i] = (signed char)v; }
        return v;
    }
}

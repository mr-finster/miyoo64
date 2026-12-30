/* hh_aspnaudio.c: n_aspMain, the n_audio microcode (nusys's audio manager, libmus), in C for a recompiled game: the
 * command lists the game's own n_audio library builds, run with the kernels in hh_mixer.c (Harvest Moon 64's, the same
 * microcode for a native port). The difference is N64 RAM: here it is the static recompiler's layout, each 32-bit word
 * in host order (a halfword at a ^ 2, a byte at a ^ 3). DMEM holds host s16, so:
 *   LOADBUFF / SAVEBUFF move halfwords (rd16/wr16): sample buffers the game sees stay in N64 order;
 *   an ADPCM stream loaded that way has its bytes pairwise swapped in DMEM: ADPCM puts its input frames back in byte
 *     order before decoding;
 *   LOADADPCM (the codebook) and SETLOOP (the loop's start state, copied by the game from the bank) are read as
 *     halfwords into host memory;
 *   the state blocks only the microcode reads and writes (ADPCM, RESAMPLE, ENVMIX) stay host-native at their address.
 * The commands (mupen64plus rsp-hle's alist_process_naudio, HM64's hh_aspmain.c): DMEM offsets are the library's. The
 * audio heap's addresses come as K0 or physical addresses, both reached through the RAM mapped at 0x80000000. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "hh_mixer.h"

uint8_t *hh_mixer_dmem(void);

/* The RSP's DMA takes 24 bits of the address, and there is nothing past the 4 MB of RAM. The game does send such addresses:
 * as the screen changes after a cup's trophy, a codebook at 0x70000A. Those reads find zeros, and those writes go nowhere
 * (here the first was a crash). */
#define RAM_END 0x400000u
static uint8_t sNowhere[0x1000] __attribute__((aligned(16)));

static inline void *ram(uint32_t a)
{
    a &= 0xFFFFFFu;
    if (__builtin_expect(a >= RAM_END, 0)) {
        static unsigned n;
        if (n++ < 8) printf("[audio] an address past the RAM: %06x\n", (unsigned)a);
        memset(sNowhere, 0, sizeof sNowhere);
        return sNowhere + (a & 0x7FF);
    }
    return (void *)(uintptr_t)(a | 0x80000000u);
}
static inline int16_t rd16(uint32_t a) { return *(int16_t *)ram(a ^ 2); }
static inline void wr16(uint32_t a, int16_t v) { *(int16_t *)ram(a ^ 2) = v; }

void hh_mixer_set_resample_table(const int16_t *t);
int hh_mixer_soft_peak(void);

/* The resample filter is in the microcode's data (its DMEM image, 0xB0 on: 64 x 4 halfwords), as the RSP reads it:
 * taken from the task's ucode_data at the first task (the game's own copy in RAM, from the player's ROM). */
void hh_aspnaudio_task_data(uint32_t ucode_data)
{
    static int done; /* the table it fills is in the mixer's state: saved and loaded with it */
    int16_t t[256];
    int i;
    if (done || ucode_data == 0)
        return;
    for (i = 0; i < 256; i++)
        t[i] = rd16(ucode_data + 0xB0 + 2 * i);
    hh_mixer_set_resample_table(t);
    done = 1;
}

static ADPCM_STATE sLoop; /* the loop state SETLOOP named, read when it is named (the next ADPCM uses it) */

void hh_aspnaudio_run(const uint32_t *cmd, int count)
{
    uint8_t *dmem = hh_mixer_dmem();
    int k, i;
    for (k = 0; k < count; k++, cmd += 2) {
        const uint32_t w0 = cmd[0], w1 = cmd[1];
        switch (w0 >> 24) {
        case 1: { /* ADPCM: flags, count, in (4 bits), out */
            const uint16_t in = (uint16_t)((w1 >> 12) & 0xF), n = (uint16_t)((w1 >> 16) & 0xFFF);
            const int frames = ((n + 31) & ~31) / 32;
            uint16_t lo = in & ~1u, hi = (uint16_t)(in + frames * 9 + 1) & ~1u;
            for (i = lo; i < hi; i += 2) { const uint8_t t = dmem[i]; dmem[i] = dmem[i + 1]; dmem[i + 1] = t; }
            aADPCMdecImpl((uint8_t)(w1 >> 28), ram(w0 & 0xFFFFFF), (int)n, in, (uint16_t)(w1 & 0xFFF));
            break;
        }
        case 2: aClearBufferImpl((uint16_t)(w0 & 0xFFFFFF), (int)(w1 & 0xFFF)); break;
        case 3: aEnvMixerImpl((uint8_t)(w0 >> 16), ram(w1), (int16_t)w0); break;
        case 4: { /* LOADBUFF: count, dmem <- dram */
            const uint16_t d = (uint16_t)(w0 & 0xFFF), n = (uint16_t)(((w0 >> 12) & 0xFFF) + 7) & ~7u;
            int16_t *p = (int16_t *)(dmem + d);
            if ((w1 & 0xFFFFFFu) >= RAM_END - n) { /* past the RAM: nothing there */
                memset(p, 0, n);
                break;
            }
            for (i = 0; i < n / 2; i++) p[i] = rd16(w1 + 2 * i);
            if ((d == 0x7C0 || d == 0x930) && hh_mixer_soft_peak()) /* the CPU's own sounds, no envelope: the announcer, the Game Boy cries */
                for (i = 0; i < n / 2; i++) p[i] = (int16_t)(p[i] * 3 / 4);
            break;
        }
        case 5: /* RESAMPLE */
            aResampleImpl((uint8_t)(w1 >> 30), (uint16_t)(w1 >> 14), ram(w0 & 0xFFFFFF), (uint16_t)((w1 >> 2) & 0xFFF),
                          (uint8_t)(w1 & 3));
            break;
        case 6: { /* SAVEBUFF: count, dmem -> dram */
            const uint16_t d = (uint16_t)(w0 & 0xFFF), n = (uint16_t)(((w0 >> 12) & 0xFFF) + 7) & ~7u;
            const int16_t *p = (const int16_t *)(dmem + d);
            for (i = 0; i < n / 2; i++) wr16(w1 + 2 * i, p[i]);
            break;
        }
        case 9: aSetVolumeImpl((uint8_t)(w0 >> 16), (int16_t)w0, (int16_t)(w1 >> 16), (int16_t)w1); break;
        case 10: aDMEMMoveImpl((uint16_t)(w0 & 0xFFFFFF), (uint16_t)(w1 >> 16), (int)(w1 & 0xFFFF)); break;
        case 11: { /* LOADADPCM: the codebook, at most 8 predictors */
            int16_t book[8 * 2 * 8];
            int n = (int)(w0 & 0xFFFFFF);
            if (n > (int)sizeof book) n = sizeof book;
            for (i = 0; i < n / 2; i++) book[i] = rd16(w1 + 2 * i);
            aLoadADPCMImpl(n, book);
            break;
        }
        case 12: aMixImpl((uint8_t)(w0 >> 16), (int16_t)w0, (uint16_t)(w1 >> 16), (uint16_t)w1); break;
        case 13: aInterleaveImpl(); break;
        case 14: aRate1LowImpl((uint16_t)w1); break;
        case 15: /* SETLOOP */
            for (i = 0; i < 16; i++) sLoop[i] = rd16(w1 + 2 * i);
            aSetLoopImpl(&sLoop);
            break;
        default: break; /* SPNOOP, SEGMENT, SETBUFF: nothing in n_audio */
        }
    }
}

/* hh_jmp.h: the game's setjmp/longjmp on coroutines (hh_jmp.c). Shared runtime, for a game whose code switches
 * between stacks of its own with setjmp/longjmp (Mario Party 3's process scheduler: one stack per process).
 *
 * The generated code calls the game's setjmp through HH_MIPS_SETJMP, a macro (gen_syms.py names it in the generated
 * header): the host side of a setjmp has to be taken in the caller's own C frame, since a longjmp returns there a second
 * time. hle_longjmp is an ordinary replaced function. */
#ifndef HH_JMP_H
#define HH_JMP_H
#include <stdint.h>
#include "recomp.h"

/* a host jump buffer (hh_ctx.S): i386 ebx esi edi ebp esp eip; ARM r4-r11 sp lr d8-d15 */
typedef struct { uint32_t w[28]; } hh_sj_buf;
int hh_sj_set(hh_sj_buf *b) __attribute__((returns_twice));
void hh_sj_jump(hh_sj_buf *b, int v) __attribute__((noreturn));

/* the game's setjmp(buf = a0): writes buf as the game's own setjmp does, records the MIPS registers and the coroutine;
 * returns the host buffer to set */
hh_sj_buf *hh_mips_setjmp_begin(uint8_t *rdram, recomp_context *ctx);
/* back from a longjmp to that buffer: the MIPS registers as setjmp saw them, v0 = the longjmp's value */
void hh_mips_setjmp_resumed(uint8_t *rdram, recomp_context *ctx);

#define HH_MIPS_SETJMP(rdram, ctx)                                    \
    do {                                                              \
        if (hh_sj_set(hh_mips_setjmp_begin((rdram), (ctx))) == 0)     \
            (ctx)->r2 = 0;                                            \
        else                                                          \
            hh_mips_setjmp_resumed((rdram), (ctx));                   \
    } while (0)

void hle_longjmp(uint8_t *rdram, recomp_context *ctx);
/* tests (MP3_JMPLOG=1) and the crash dump: how many coroutines are in use */
int hh_jmp_fibers_used(void);
#endif

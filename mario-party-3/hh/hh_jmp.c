/* hh_jmp.c: the game's setjmp/longjmp on coroutines. Shared runtime, no game knowledge beyond the MIPS jmp_buf layout
 * the game's own setjmp uses (sp, ra, s0-s7, s8, then f20-f31 as 32-bit words: GCC's N64 libc).
 *
 * A game that runs "processes" on stacks of its own switches between them with setjmp/longjmp: a process yields with
 * if (!setjmp(&self->jmp)) longjmp(&scheduler, 1); the scheduler resumes one with longjmp(&proc->jmp, 1); a new
 * process starts from a jmp_buf the game fills in itself (sp = its stack's top, ra = its function). In recompiled code
 * the MIPS stack moves with sp as on the N64, but the host's C frames of the recompiled functions do not: each MIPS
 * stack needs a host stack of its own. So each one runs on a coroutine (a fiber of the game thread that calls the
 * scheduler, hh_ctx.S), and the host side of setjmp/longjmp is a host setjmp (hh_sj_set, taken in the recompiled
 * caller's own frame: the HH_MIPS_SETJMP macro) plus a switch to the coroutine that owns the buffer:
 *
 *   setjmp(buf)        records buf -> (this coroutine, the host buffer, the MIPS registers) and writes buf as the
 *                      game's setjmp does; returns 0.
 *   longjmp(buf, v)    the coroutine that set buf takes over and returns from that setjmp with v (a host longjmp on
 *                      its own stack, the MIPS registers back as they were). A buf no setjmp of ours set, or one the
 *                      game has since rewritten (its sp/ra words differ), is a new start: a fresh coroutine with the
 *                      registers in buf runs from its ra (ra = the function: when it returns, it runs again, as jr ra
 *                      would).
 *
 * A coroutine other than the game thread's own stack that leaves with no setjmp of its own taken since it last ran
 * (a process that ended) can never be resumed: its stack is free once another one runs. One whose buffer the game has
 * since rewritten or dropped is collected when the pool runs short. Everything here is plain data in .bss, the stacks
 * included, so a save state (taken with every game thread parked) carries the coroutines with the N64 RAM. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp.h"
#include "hh_xram.h"
#include "hh_jmp.h"

typedef struct { void *sp; } hh_ctx; /* hh_os.c's */
void hh_ctx_switch(hh_ctx *from, hh_ctx *to);
void hh_ctx_prepare(hh_ctx *c, uint8_t *stack, uint32_t size); /* hh_os.c: a fresh stack that runs hh_fiber_start */
extern void (*hh_fiber_start)(void);
void hh_fatal(const char *fmt, ...) __attribute__((noreturn));

#define FIB_MAX 128
#define FIB_STACK (64u << 10)
#define ENT_MAX 384
#define CANARY 0xC0DE5AFEu
#define CANARY_WORDS 32
#define NREG 23 /* sp ra s0-s7 s8 f20-f31 (words) */

struct ent {
    uint32_t buf;          /* the game's jmp_buf (0: free entry) */
    int fib;               /* the coroutine that set it */
    uint32_t sp, ra;       /* its sp/ra words as written: a buffer the game rewrote is not ours any more */
    gpr s[9];              /* s0-s7, s8 */
    gpr gsp, gra;
    fpr f[12];             /* f20-f31 */
    hh_sj_buf nj;          /* the host side */
};
struct fib {
    hh_ctx ctx;
    int used, dead, armed; /* armed: a setjmp taken since it last resumed */
    int pend;              /* the entry to return to when switched in (-1: a fresh start) */
    uint32_t pend_v;
    uint32_t start[NREG];  /* a fresh start's registers, from the buffer */
};

static uint8_t sStack[FIB_MAX][FIB_STACK] __attribute__((aligned(16)));
static struct fib sFib[FIB_MAX]; /* [0]: the game thread's own stack */
static struct ent sEnt[ENT_MAX];
static int sCur, sInit, sResumeEnt;
static uint32_t sResumeV;
static int sLog = -1;

static int jlog(void)
{
    if (sLog < 0) { const char *e = getenv(HH_ENV("JMPLOG")); sLog = e && e[0] == '1'; }
    return sLog;
}

int hh_jmp_fibers_used(void)
{
    int i, n = 0;
    for (i = 1; i < FIB_MAX; i++)
        n += sFib[i].used;
    return n;
}

static void init(void)
{
    if (sInit)
        return;
    sInit = 1;
    sFib[0].used = 1;
    sFib[0].pend = -1;
}

static int find_ent(uint32_t buf)
{
    int i;
    for (i = 0; i < ENT_MAX; i++)
        if (sEnt[i].buf == buf)
            return i;
    return -1;
}

static void drop_fib_ents(int f)
{
    int i;
    for (i = 0; i < ENT_MAX; i++)
        if (sEnt[i].buf && sEnt[i].fib == f)
            sEnt[i].buf = 0;
}

static int ent_matches(int e)
{
    return sFib[sEnt[e].fib].used && !sFib[sEnt[e].fib].dead && hh_rd32(sEnt[e].buf) == sEnt[e].sp &&
           hh_rd32(sEnt[e].buf + 4) == sEnt[e].ra;
}

/* the pool ran short: entries the game rewrote are gone; a coroutine left with none (not the running one, not the
 * game thread's) is free */
static void collect(void)
{
    int i, f, n = 0;
    for (i = 0; i < ENT_MAX; i++)
        if (sEnt[i].buf && !ent_matches(i))
            sEnt[i].buf = 0;
    for (f = 1; f < FIB_MAX; f++) {
        int has = 0;
        if (!sFib[f].used || f == sCur)
            continue;
        for (i = 0; i < ENT_MAX && !has; i++)
            has = sEnt[i].buf && sEnt[i].fib == f;
        if (!has) {
            sFib[f].used = 0;
            n++;
        }
    }
    if (jlog())
        fprintf(stderr, "[jmp] collected %d coroutines, %d in use\n", n, hh_jmp_fibers_used());
}

static int new_ent(uint32_t buf)
{
    int i, pass;
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < ENT_MAX; i++)
            if (sEnt[i].buf == 0) {
                memset(&sEnt[i], 0, sizeof(sEnt[i]));
                sEnt[i].buf = buf;
                return i;
            }
        collect();
    }
    hh_fatal("setjmp: more than %d jump buffers in use", ENT_MAX);
}

static void check_canary(int f)
{
    const uint32_t *w = (const uint32_t *)sStack[f];
    int i;
    if (f == 0)
        return;
    for (i = 0; i < CANARY_WORDS; i++)
        if (w[i] != CANARY)
            hh_fatal("stack overflow in process coroutine %d", f);
}

static int fib_alloc(void)
{
    int i, pass;
    for (pass = 0; pass < 2; pass++) {
        for (i = 1; i < FIB_MAX; i++)
            if (!sFib[i].used) {
                memset(&sFib[i], 0, sizeof(sFib[i]));
                sFib[i].used = 1;
                sFib[i].pend = -1;
                for (int k = 0; k < CANARY_WORDS; k++)
                    ((uint32_t *)sStack[i])[k] = CANARY;
                return i;
            }
        collect();
    }
    hh_fatal("longjmp: more than %d process coroutines", FIB_MAX - 1);
}

hh_sj_buf *hh_mips_setjmp_begin(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t buf = (uint32_t)ctx->r4;
    const gpr *s[9] = { &ctx->r16, &ctx->r17, &ctx->r18, &ctx->r19, &ctx->r20, &ctx->r21, &ctx->r22, &ctx->r23, &ctx->r30 };
    const fpr *fp[12] = { &ctx->f20, &ctx->f21, &ctx->f22, &ctx->f23, &ctx->f24, &ctx->f25, &ctx->f26, &ctx->f27,
                          &ctx->f28, &ctx->f29, &ctx->f30, &ctx->f31 };
    struct ent *e;
    int i, k;
    (void)rdram;
    init();
    k = find_ent(buf);
    if (k < 0)
        k = new_ent(buf);
    e = &sEnt[k];
    e->fib = sCur;
    e->gsp = ctx->r29;
    e->gra = ctx->r31;
    for (i = 0; i < 9; i++)
        e->s[i] = *s[i];
    for (i = 0; i < 12; i++)
        e->f[i] = *fp[i];
    /* the game's own setjmp: sp, ra, s0-s7, s8, then $f20..$f31 (32-bit FPU mode: an odd one is its even pair's
     * upper half) */
    e->sp = (uint32_t)ctx->r29;
    e->ra = (uint32_t)ctx->r31;
    hh_wr32(buf, e->sp);
    hh_wr32(buf + 4, e->ra);
    for (i = 0; i < 9; i++)
        hh_wr32(buf + 8 + 4 * i, (uint32_t)*s[i]);
    for (i = 0; i < 12; i++) {
        const fpr *ev = fp[i & ~1];
        hh_wr32(buf + 44 + 4 * i, ctx->mips3_float_mode ? fp[i]->u32l : (i & 1) ? ev->u32h : ev->u32l);
    }
    sFib[sCur].armed = 1;
    return &e->nj;
}

void hh_mips_setjmp_resumed(uint8_t *rdram, recomp_context *ctx)
{
    gpr *s[9] = { &ctx->r16, &ctx->r17, &ctx->r18, &ctx->r19, &ctx->r20, &ctx->r21, &ctx->r22, &ctx->r23, &ctx->r30 };
    fpr *fp[12] = { &ctx->f20, &ctx->f21, &ctx->f22, &ctx->f23, &ctx->f24, &ctx->f25, &ctx->f26, &ctx->f27,
                    &ctx->f28, &ctx->f29, &ctx->f30, &ctx->f31 };
    const struct ent *e = &sEnt[sResumeEnt];
    int i;
    (void)rdram;
    ctx->r29 = e->gsp;
    ctx->r31 = e->gra;
    for (i = 0; i < 9; i++)
        *s[i] = e->s[i];
    for (i = 0; i < 12; i++)
        *fp[i] = e->f[i];
    ctx->r2 = (gpr)(int64_t)(int32_t)sResumeV;
}

void hh_mips_setjmp_ptr(uint8_t *rdram, recomp_context *ctx)
{
    (void)rdram;
    hh_fatal("setjmp called through a pointer (ra %08X)", (unsigned)ctx->r31);
}

/* switched in: free the coroutine that left for good (we are off its stack now), then return from the setjmp the
 * switch was for */
static void reap(void)
{
    int f;
    for (f = 1; f < FIB_MAX; f++)
        if (sFib[f].used && sFib[f].dead && f != sCur) {
            check_canary(f);
            sFib[f].used = 0;
            sFib[f].dead = 0;
        }
}

static void woke(void) __attribute__((noreturn));
static void woke(void)
{
    struct fib *me = &sFib[sCur];
    const int e = me->pend;
    reap();
    if (e < 0 || sEnt[e].buf == 0 || sEnt[e].fib != sCur)
        hh_fatal("process coroutine %d resumed with no setjmp to return to", sCur);
    me->pend = -1;
    me->armed = 0;
    sResumeEnt = e;
    sResumeV = me->pend_v;
    hh_sj_jump(&sEnt[e].nj, 1);
}

static void fiber_main(void)
{
    static const recomp_context zero;
    recomp_context c = zero;
    struct fib *me = &sFib[sCur];
    gpr *s[9] = { &c.r16, &c.r17, &c.r18, &c.r19, &c.r20, &c.r21, &c.r22, &c.r23, &c.r30 };
    int i;
    reap();
    c.f_odd = &c.f0.u32h;
    c.mips3_float_mode = 0;
    c.status_reg = 0;
    c.r29 = (gpr)(int64_t)(int32_t)me->start[0];
    c.r31 = (gpr)(int64_t)(int32_t)me->start[1];
    for (i = 0; i < 9; i++)
        *s[i] = (gpr)(int64_t)(int32_t)me->start[2 + i];
    for (i = 0; i < 12; i += 2) {
        fpr *f = &c.f20 + i;
        f->u32l = me->start[11 + i];
        f->u32h = me->start[12 + i];
    }
    c.r2 = (gpr)(int64_t)(int32_t)me->pend_v;
    if (jlog())
        fprintf(stderr, "[jmp] coroutine %d starts %08X sp %08X (%d in use)\n", sCur, me->start[1], me->start[0],
                hh_jmp_fibers_used());
    for (;;)
        get_function((int32_t)(uint32_t)c.r31)((uint8_t *)(uintptr_t)HH_RDRAM, &c); /* jr ra */
}

static void switch_to(int t) __attribute__((noreturn));
static void switch_to(int t)
{
    const int me = sCur;
    if (me != 0 && !sFib[me].armed) { /* it leaves with nothing to come back to: a process that ended */
        sFib[me].dead = 1;
        drop_fib_ents(me);
    }
    check_canary(me);
    sCur = t;
    hh_ctx_switch(&sFib[me].ctx, &sFib[t].ctx);
    /* switched back in (sCur is me again) */
    woke();
}

void hle_longjmp(uint8_t *rdram, recomp_context *ctx)
{
    const uint32_t buf = (uint32_t)ctx->r4;
    const uint32_t v = (uint32_t)ctx->r5 ? (uint32_t)ctx->r5 : 1u;
    int e, n, i;
    (void)rdram;
    init();
    e = find_ent(buf);
    if (e >= 0 && !ent_matches(e)) {
        sEnt[e].buf = 0;
        e = -1;
    }
    if (e >= 0) {
        const int t = sEnt[e].fib;
        if (t == sCur) {
            sResumeEnt = e;
            sResumeV = v;
            sFib[t].armed = 0;
            hh_sj_jump(&sEnt[e].nj, 1);
        }
        sFib[t].pend = e;
        sFib[t].pend_v = v;
        switch_to(t);
    }
    /* a new start: the registers the game put in buf */
    n = fib_alloc();
    for (i = 0; i < NREG; i++)
        sFib[n].start[i] = hh_rd32(buf + 4 * i);
    sFib[n].pend_v = v;
    hh_ctx_prepare(&sFib[n].ctx, sStack[n], FIB_STACK);
    hh_fiber_start = fiber_main;
    switch_to(n);
}

/* hh_ctx.S: stack switching for the game-thread coroutines (hh_os.c).
 *
 *   void hh_ctx_switch(hh_ctx *from, hh_ctx *to);
 *
 * Saves the callee-saved registers of the caller on its own stack, stores the stack
 * pointer in *from, loads the one in *to and restores that context's registers. A fresh
 * context (hh_ctx_init in hh_os.c) "returns" into hh_ctx_trampoline, which calls
 * hh_thread_main() and never returns. The FP control registers (MXCSR / FPSCR) are
 * shared by all contexts and are not switched.
 */

#if defined(__i386__)
        .text
        .globl  hh_ctx_switch
        .type   hh_ctx_switch, @function
hh_ctx_switch:
        movl    4(%esp), %eax           /* from */
        movl    8(%esp), %edx           /* to */
        pushl   %ebp
        pushl   %ebx
        pushl   %esi
        pushl   %edi
        movl    %esp, (%eax)
        movl    (%edx), %esp
        popl    %edi
        popl    %esi
        popl    %ebx
        popl    %ebp
        ret
        .size   hh_ctx_switch, .-hh_ctx_switch

        /* Entered by hh_ctx_switch's ret with %esp 16-byte aligned. */
        .globl  hh_ctx_trampoline
        .type   hh_ctx_trampoline, @function
hh_ctx_trampoline:
        xorl    %ebp, %ebp
        call    hh_thread_main
        ud2
        .size   hh_ctx_trampoline, .-hh_ctx_trampoline

#if defined(MP3)
        /* int hh_sj_set(hh_sj_buf *b): a host setjmp without pointer mangling (hh_jmp.c; a save state carries the
         * buffers, so they must mean the same in the next session): ebx esi edi ebp, the caller's esp and eip */
        .globl  hh_sj_set
        .type   hh_sj_set, @function
hh_sj_set:
        movl    4(%esp), %eax
        movl    %ebx, 0(%eax)
        movl    %esi, 4(%eax)
        movl    %edi, 8(%eax)
        movl    %ebp, 12(%eax)
        leal    4(%esp), %ecx
        movl    %ecx, 16(%eax)
        movl    (%esp), %ecx
        movl    %ecx, 20(%eax)
        xorl    %eax, %eax
        ret
        .size   hh_sj_set, .-hh_sj_set

        /* void hh_sj_jump(hh_sj_buf *b, int v): back to that hh_sj_set, which returns v */
        .globl  hh_sj_jump
        .type   hh_sj_jump, @function
hh_sj_jump:
        movl    4(%esp), %edx
        movl    8(%esp), %eax
        movl    0(%edx), %ebx
        movl    4(%edx), %esi
        movl    8(%edx), %edi
        movl    12(%edx), %ebp
        movl    16(%edx), %esp
        jmp     *20(%edx)
        .size   hh_sj_jump, .-hh_sj_jump

#endif
#elif defined(__arm__)
        .syntax unified
        .arm
        .fpu    neon-vfpv4
        .text
        .globl  hh_ctx_switch
        .type   hh_ctx_switch, %function
hh_ctx_switch:                          @ r0 = from, r1 = to
        push    {r4-r12, lr}            @ r12 only keeps the frame 8-byte aligned
        vpush   {d8-d15}
        str     sp, [r0]
        ldr     sp, [r1]
        vpop    {d8-d15}
        pop     {r4-r12, pc}
        .size   hh_ctx_switch, .-hh_ctx_switch

        .globl  hh_ctx_trampoline
        .type   hh_ctx_trampoline, %function
hh_ctx_trampoline:
        mov     fp, #0
        mov     lr, #0
        bl      hh_thread_main
        udf     #0
        .size   hh_ctx_trampoline, .-hh_ctx_trampoline
#if defined(MP3)
        @ int hh_sj_set(hh_sj_buf *b) / void hh_sj_jump(hh_sj_buf *b, int v): r4-r11 sp lr d8-d15 (hh_jmp.c)
        .globl  hh_sj_set
        .type   hh_sj_set, %function
hh_sj_set:
        mov     ip, sp
        stmia   r0!, {r4-r11, ip, lr}
        vstmia  r0, {d8-d15}
        mov     r0, #0
        bx      lr
        .size   hh_sj_set, .-hh_sj_set

        .globl  hh_sj_jump
        .type   hh_sj_jump, %function
hh_sj_jump:
        ldmia   r0!, {r4-r11, ip, lr}
        vldmia  r0, {d8-d15}
        mov     sp, ip
        movs    r0, r1
        moveq   r0, #1
        bx      lr
        .size   hh_sj_jump, .-hh_sj_jump
#endif
#else
#error "hh_ctx.S: unsupported architecture"
#endif

        .section .note.GNU-stack,"",%progbits

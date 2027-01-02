/* hh_boot.c: process start. Maps the N64 RAM, loads the cartridge, starts the platform, plays IPL3 (the first MB of
 * the cartridge at the entry point, the boot variables) and runs the cartridge's own entry point, recompiled, on a boot
 * thread; then hands the CPU to the kernel loop (hh_os.c).
 *
 * Memory: 8 MB of N64 RAM at 0x80000000 and again at 0xA0000000 (hh_xram.h): every address the game uses is a host
 * pointer. */
#define _GNU_SOURCE 1 /* REG_EIP */
#include <ultra64.h>
#include <stdio.h>
#if defined(MM64)
#include <stdarg.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#if defined(MM64)
#include <pthread.h>
#include <time.h>
#endif
#if defined(__GLIBC__)
#include <execinfo.h>
#endif
#include "hh_os.h"
#include "hh_hw.h"
#include "hh_plat.h"
#include "hh_romscreen.h"
#include "savestate.h"

extern char etext[]; /* end of .text */
#define __executable_end_guess etext[0]
#include "hh_xram.h"
#if defined(MP3)
#include "mp3_layout.h"
#elif defined(MM64)
#include "mm64_layout.h"
#elif defined(DRM)
#include "drm_layout.h"
#else /* Q64 */
#include "ys_layout.h"
#endif
#define HH_DRAM_BASE HH_RDRAM
#define HH_DRAM_SIZE HH_RDRAM_SIZE

const char *hh_card_setup(void); /* hh_card.c: the handheld's log, knobs and ROM */
void hh_card_allow_rebuild(void), hh_card_rebuild_done(void); /* hh_card.c: <data dir>/rebuild */

/* The N64's DRAM (mapped at a fixed address): everything the recompiled game keeps -- the third range of a save state
 * (kit savestate.c). */
int hh_game_extra_range(char **base, size_t *size)
{
    *base = (char *)(uintptr_t)HH_DRAM_BASE;
    *size = HH_DRAM_SIZE;
    return 1;
}

/* 8 MB of N64 RAM at 0x80000000 (KSEG0) and the same pages at 0xA0000000 (KSEG1): one memfd mapped twice */
static void hh_map_dram(void)
{
    int fd = -1;
    void *p, *q;
#if defined(__NR_memfd_create) || defined(SYS_memfd_create)
    fd = (int)syscall(SYS_memfd_create, "n64ram", 0);
#endif
    if (fd < 0) {
        char tmpl[] = "/tmp/n64ramXXXXXX";
        fd = mkstemp(tmpl);
        if (fd >= 0) unlink(tmpl);
    }
    if (fd < 0 || ftruncate(fd, HH_DRAM_SIZE) != 0) {
        fprintf(stderr, "FATAL: no memory for the N64 RAM: %s\n", strerror(errno));
        exit(1);
    }
    p = mmap((void *)(uintptr_t)HH_DRAM_BASE, HH_DRAM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0);
    q = mmap((void *)(uintptr_t)0xA0000000u, HH_DRAM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0);
    if (p != (void *)(uintptr_t)HH_DRAM_BASE || q != (void *)(uintptr_t)0xA0000000u) {
        fprintf(stderr, "FATAL: cannot map N64 RAM at 0x%08x / 0xA0000000: %s\n", HH_DRAM_BASE, strerror(errno));
        exit(1);
    }
    close(fd);
}

/* What IPL3 leaves: the first MB of the cartridge after the header copied to the entry point, and the boot variables
 * at 0x80000300 (TV type NTSC, ROM base, cold reset, 4 MB). */
static void hh_ipl3(void)
{
    u32 n = hh_rom_size - 0x1000u < 0x100000u ? hh_rom_size - 0x1000u : 0x100000u;
#if defined(MP3)
    hh_xram_put(MP3_ENTRY, hh_rom + 0x1000, n);
#elif defined(MM64)
    hh_xram_put(MM64_ENTRY, hh_rom + 0x1000, n);
#elif defined(DRM)
    hh_xram_put(DRM_ENTRY, hh_rom + 0x1000, n);
#else /* Q64 */
    hh_xram_put(YS_ENTRY, hh_rom + 0x1000, n);
#endif
#ifdef YS_PAL
    hh_wr32(0x80000300u, OS_TV_PAL);
#else
    hh_wr32(0x80000300u, 1);           /* osTvType: NTSC */
#endif
    hh_wr32(0x80000304u, 0);           /* osRomType */
    hh_wr32(0x80000308u, 0xB0000000u); /* osRomBase */
    hh_wr32(0x8000030Cu, 0);           /* osResetType: cold */
#if defined(YS)
    hh_wr32(0x80000310u, 6104);        /* osCicId as this cartridge's boot code (CIC 6106) writes it; the game checks it */
#else
    hh_wr32(0x80000310u, 6102);        /* osCicId */
#endif
    hh_wr32(0x80000314u, 0);           /* osVersion */
    hh_wr32(0x80000318u, 0x400000u);   /* osMemSize */
#if defined(YS)
    { /* the first words of the RSP's memories as the boot code (CIC 6106) leaves them: the game reads both once at the
       * start (0x80067330) and later compares them, a check for copiers */
        uint32_t *p = mmap((void *)(uintptr_t)0xA4000000u, 0x2000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
        if (p == (uint32_t *)(uintptr_t)0xA4000000u) { p[0] = 0xFFFFFFFFu; p[0x400] = 0x17D8u; }
    }
#endif
}

/* The cartridge in big-endian (z64) order. A z64 dump is mapped as is; v64 (byte-swapped)
 * and n64 (word-swapped) dumps are read and put in order. */
static void hh_load_rom(const char *path)
{
    int fd = open(path, O_RDONLY);
    struct stat st;
    u8 *p;
    u32 i, n;
    if (fd < 0 || fstat(fd, &st) != 0 || st.st_size < 0x1000) {
        fprintf(stderr, "FATAL: cannot open the ROM %s: %s\n", path, strerror(errno));
        exit(1);
    }
    n = (u32)st.st_size;
    p = mmap(NULL, n, PROT_READ, MAP_PRIVATE, fd, 0);
    if (p == MAP_FAILED) {
        fprintf(stderr, "FATAL: cannot map the ROM %s: %s\n", path, strerror(errno));
        exit(1);
    }
    if (p[0] == 0x80 && p[1] == 0x37) {
        hh_rom = p;
    } else if ((p[0] == 0x37 && p[1] == 0x80) || (p[0] == 0x40 && p[1] == 0x12)) {
        u8 *q = malloc(n);
        int v64 = p[0] == 0x37;
        if (q == NULL) {
            fprintf(stderr, "FATAL: out of memory for the ROM\n");
            exit(1);
        }
        for (i = 0; i + 3 < n; i += 4) {
            if (v64) {
                q[i] = p[i + 1]; q[i + 1] = p[i]; q[i + 2] = p[i + 3]; q[i + 3] = p[i + 2];
            } else {
                q[i] = p[i + 3]; q[i + 1] = p[i + 2]; q[i + 2] = p[i + 1]; q[i + 3] = p[i];
            }
        }
        munmap(p, n);
        hh_rom = q;
    } else {
        fprintf(stderr, "FATAL: %s is not an N64 ROM\n", path);
        exit(1);
    }
    close(fd);
    hh_rom_size = n;
#if defined(MP3)
    if (memcmp(hh_rom + 0x20, "MarioParty3 ", 12) != 0 || hh_rom[0x3E] != 'E') {
        fprintf(stderr, "FATAL: %s is not Mario Party 3 (USA)\n", path);
#elif defined(MM64)
    if (memcmp(hh_rom + 0x20, "Mega Man 64 ", 12) != 0 || hh_rom[0x3E] != 'E') {
        fprintf(stderr, "FATAL: %s is not Mega Man 64 (USA)\n", path);
#elif defined(DRM)
    if (memcmp(hh_rom + 0x20, "DR.MARIO 64", 11) != 0 || hh_rom[0x3E] != 'E') {
        fprintf(stderr, "FATAL: %s is not Dr. Mario 64 (USA)\n", path);
#else /* Q64 */
#ifdef YS_PAL
    extern int ys_pal_verified(const u8 *, u32);
    if (!ys_pal_verified(hh_rom, n)) {
#else
    if (memcmp(hh_rom + 0x20, "YOSHI STORY", 11) != 0 || hh_rom[0x3E] != 'E') {
#endif
        fprintf(stderr, "FATAL: %s is not Yoshi's Story (" YS_REGION ")\n", path);
#endif
        exit(1);
    }
}

/* gdb cannot ptrace under Rosetta: say where it died, for addr2line. */
static void hh_crash_handler(int sig, siginfo_t *si, void *ucv)
{
    ucontext_t *uc = ucv;
    unsigned long pc = 0, lr = 0, sp = 0;
#if defined(__i386__)
    pc = uc->uc_mcontext.gregs[REG_EIP];
    sp = uc->uc_mcontext.gregs[REG_ESP];
#elif defined(__arm__)
    pc = uc->uc_mcontext.arm_pc;
    lr = uc->uc_mcontext.arm_lr;
    sp = uc->uc_mcontext.arm_sp;
#endif
    fprintf(stderr, "CRASH: signal %d at pc %08lx lr %08lx sp %08lx, address %p\n", sig, pc, lr, sp,
            si->si_addr);
#if defined(__i386__) || defined(__arm__)
    /* a call through a bad pointer: the return address is on top of the stack (i386);
     * on ARM the saved lr values further up the frames */
    if (sp > 0x1000ul) {
        int i;
        fprintf(stderr, "CRASH: stack");
        for (i = 0; i < 4; i++)
            fprintf(stderr, " [%08x]", ((u32 *)sp)[i]);
        fprintf(stderr, "\n");
        /* code addresses further up (return addresses of the callers) */
        for (i = 4; i < 256; i++) {
            u32 w = ((u32 *)sp)[i];
            if (w < (u32)(uintptr_t)&__executable_end_guess && w > 0x10000u)
                fprintf(stderr, "CRASH: stack code [%08x] at +%x\n", w, i * 4);
        }
    }
#endif
    hh_os_dump("crash");
#if defined(TARGET_MIYOO)
    { extern void miyoo_clock_restore(void); miyoo_clock_restore(); } /* a crash skips atexit: the clock back first */
#endif
#if defined(__GLIBC__)
    {
        void *bt[48];
        int n = backtrace(bt, 48);
        backtrace_symbols_fd(bt, n, 2);
    }
#endif
    signal(sig, SIG_DFL);
    raise(sig);
}

/* The device backend's fatal handler (gfx_sdl12.c) unpans the panel, then reports here. */
void hh_crash_handler_chain(int sig, siginfo_t *si, void *uc) { hh_crash_handler(sig, si, uc); }

/* With -fstack-protector (debug builds): name the function whose frame was smashed --
 * the unwinder cannot walk a smashed stack. */
void __stack_chk_fail(void)
{
    fprintf(stderr, "CRASH: stack smashed in the function at %p\n", __builtin_return_address(0));
    hh_os_dump("stack smash");
    _exit(134);
}

static void hh_install_crash_handler(void)
{
    static u8 altstack[64 << 10];
    stack_t ss;
    struct sigaction sa;
    int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
    unsigned i;
    ss.ss_sp = altstack;
    ss.ss_size = sizeof(altstack);
    ss.ss_flags = 0;
    sigaltstack(&ss, NULL);
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = hh_crash_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++)
        sigaction(sigs[i], &sa, NULL);
    /* BK_WATCHDOG=<seconds>: report where the process is after that long (hangs) */
    if (getenv(HH_ENV("WATCHDOG")) != NULL) {
        sigaction(SIGALRM, &sa, NULL);
        alarm((unsigned)atoi(getenv(HH_ENV("WATCHDOG"))));
    }
}

#if defined(MM64)
/* ---- the boot timeline and the hang watch (TEST2) ------------------------------------------------------------------
 * TEST1 on the owner's Mini: the kit came up (video, audio, sleepsave), then a black screen with nothing more in
 * console.log, and the game took no SIGTERM (the kit takes it at a frame), so the device had to be rebooted. Now:
 * - boot lines, "boot +<s>: <step>" (the process's own clock), each written through to the card at once, from main()
 *   to the 3rd frame shown, and once a second until then the kernel's place (handheld_loop_detail);
 * - a watch thread that, when the game hangs, writes where (the kernel's place; the game's host pc, lr and the code
 *   addresses on its stack, for addr2line against the unstripped build; every thread's state) and ends the process
 *   with the usual exit handlers (the FlashRAM written, the clock and screen given back), so the OS's menu comes back:
 *     no first frame <MM64_HANG_BOOT> s (default 20) after the game's boot thread started;
 *     a game thread that makes no OS call for <MM64_HANG> s (default 10; the kernel's turns stand still);
 *     no new frame for 3 x <MM64_HANG> s while the kernel turns (a game waiting for good);
 *     a SIGTERM (the OS's power-off or kill) the game has not taken in 4 s (it is taken at a frame).
 *   A sleep (the process stopped: the watch's tick comes over 1 s late) restarts the counts. MM64_HANGWATCH=0: off. */
static u64 sBootT0 SAVESTATE_EXCLUDE;
static volatile int sBootMarks SAVESTATE_EXCLUDE = 1; /* boot lines still written (until the 3rd frame) */
static pthread_t sMainThread SAVESTATE_EXCLUDE;

static u64 hh_mono_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec;
}

static double hh_boot_secs(void) { return sBootT0 ? (double)(hh_mono_ns() - sBootT0) / 1e9 : 0.0; }

/* one boot line, through to the card at once (a hang that ends in a reboot keeps it) */
void hh_boot_mark(const char *fmt, ...)
{
    char line[256];
    va_list ap;
    int n;
    if (!sBootMarks)
        return;
    n = snprintf(line, sizeof(line), "boot +%.3f s: ", hh_boot_secs());
    va_start(ap, fmt);
    vsnprintf(line + n, sizeof(line) - (size_t)n, fmt, ap);
    va_end(ap);
    fflush(stdout);
    fprintf(stderr, "%s\n", line);
    fflush(stderr);
    fsync(2);
}

/* hh_plat.c: a new frame shown (the boot lines end at the 3rd) */
void hh_boot_frame(unsigned frames, unsigned vi)
{
    if (sBootMarks && frames <= 3) {
        hh_boot_mark("frame %u shown (vi %u)", frames, vi);
        if (frames == 3)
            sBootMarks = 0;
    }
}

/* SIGUSR2 from the watch: where the main thread (the kernel and the game threads) is, in host code */
static void hh_hang_where(int sig, siginfo_t *si, void *ucv)
{
    ucontext_t *uc = ucv;
    unsigned long pc = 0, lr = 0, sp = 0;
    (void)sig; (void)si;
#if defined(__i386__)
    pc = uc->uc_mcontext.gregs[REG_EIP];
    sp = uc->uc_mcontext.gregs[REG_ESP];
#elif defined(__arm__)
    pc = uc->uc_mcontext.arm_pc;
    lr = uc->uc_mcontext.arm_lr;
    sp = uc->uc_mcontext.arm_sp;
#endif
    fprintf(stderr, "HANG: main thread at pc %08lx lr %08lx sp %08lx (text ends at %p)\n", pc, lr, sp,
            (void *)&__executable_end_guess);
    if (sp > 0x1000ul) {
        int i, k = 0;
        for (i = 0; i < 512 && k < 24; i++) {
            u32 w = ((u32 *)sp)[i];
            if (w < (u32)(uintptr_t)&__executable_end_guess && w > 0x10000u) {
                fprintf(stderr, "HANG: stack code [%08x] at +%x\n", w, i * 4);
                k++;
            }
        }
    }
    hh_os_dump("hang");
    fflush(stdout);
    fflush(stderr);
    fsync(2);
}

static void hh_hang_exit(const char *why)
{
    extern int gfx_wm_shutdown(void) __attribute__((weak)); /* gfx_sdl12.c (the device) */
    char detail[256];
    struct sigaction sa;
    extern unsigned handheld_loop_detail(char *buf, size_t n);
    const unsigned turns = handheld_loop_detail(detail, sizeof(detail));
    fprintf(stderr, "HANG: %s at +%.1f s: %s, kernel turns %u; exiting (no resume state is written)\n", why,
            hh_boot_secs(), detail, turns);
    fflush(stderr);
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = hh_hang_where;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGUSR2, &sa, NULL);
    pthread_kill(sMainThread, SIGUSR2);
    usleep(300000);
    if (gfx_wm_shutdown != NULL) /* the screen back to the OS (5 s at most: its alarm ends the process) */
        fprintf(stderr, gfx_wm_shutdown() ? "exit: SDL shut down\n" : "exit: SDL left up (a flip still running)\n");
    fprintf(stderr, "HANG: exit 3\n");
    fflush(stdout);
    fflush(stderr);
    fsync(2);
    exit(3); /* the exit handlers: the FlashRAM and Controller Pak files, the CPU clock, the panel */
}

static void *hh_hang_watch(void *arg)
{
    extern unsigned handheld_loop_detail(char *buf, size_t n);
    extern int handheld_power_pending(void) __attribute__((weak)); /* gfx_sdl12.c: a SIGTERM not yet taken */
    extern u32 hh_frames;
    const char *e;
    const double boot_s = (e = getenv(HH_ENV("HANG_BOOT"))) && atof(e) > 0 ? atof(e) : 20.0;
    const double hang_s = (e = getenv(HH_ENV("HANG"))) && atof(e) > 0 ? atof(e) : 10.0;
    u64 prev = hh_mono_ns(), t_turns = prev, t_frame = prev, t_term = 0, t_beat = prev;
    u32 turns = (u32)-1, frames = hh_frames;
    int where = 0, thread = -1;
    char detail[256];
    (void)arg;
    for (;;) {
        u64 now;
        u32 t;
        usleep(250000);
        now = hh_mono_ns();
        if (now - prev > 1250000000ull) { /* the process was stopped (a sleep): start the counts again */
            t_turns = t_frame = now;
            t_term = 0;
        }
        prev = now;
        t = hh_os_where(&where, &thread);
        if (t != turns) { turns = t; t_turns = now; }
        if (hh_frames != frames) { frames = hh_frames; t_frame = now; }
        if (sBootMarks && now - t_beat >= 1000000000ull) { /* the boot's heartbeat, to the 3rd frame */
            t_beat = now;
            const unsigned tn = handheld_loop_detail(detail, sizeof(detail));
            hh_boot_mark("watch: %s, kernel turns %u", detail, tn);
        }
        if (handheld_power_pending != NULL && handheld_power_pending()) {
            if (t_term == 0)
                t_term = now;
            else if (now - t_term > 4000000000ull)
                hh_hang_exit("a SIGTERM not taken by the game in 4 s");
        } else
            t_term = 0;
        if (frames == 0 && (double)(now - t_frame) / 1e9 > boot_s)
            hh_hang_exit("no first frame");
        if (where == HH_WHERE_THREAD && (double)(now - t_turns) / 1e9 > hang_s)
            hh_hang_exit("a game thread made no OS call");
        if (frames != 0 && now - t_turns < 1000000000ull && (double)(now - t_frame) / 1e9 > 3 * hang_s)
            hh_hang_exit("no new frame while the kernel turns");
    }
    return NULL;
}

static void hh_hang_watch_start(void)
{
    const char *e = getenv(HH_ENV("HANGWATCH"));
    pthread_t th;
    pthread_attr_t a;
    if (e && e[0] == '0') {
        hh_boot_mark("hang watch off (MM64_HANGWATCH=0)");
        return;
    }
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 256u << 10);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &a, hh_hang_watch, NULL) != 0)
        hh_boot_mark("hang watch: no thread");
    pthread_attr_destroy(&a);
}

#endif
int main(int argc, char **argv)
{
    const char *rom = getenv(HH_ENV("ROM"));
    char path[512];
    (void)argc;
#if defined(MM64)
    sBootT0 = hh_mono_ns();
    sMainThread = pthread_self();
#endif
    setvbuf(stdout, NULL, _IOLBF, 0);
    savestate_parse_args(argc, argv); /* --loadStateFile <path>: an resume relaunch (port/kit) */
#ifdef TARGET_HANDHELD
    hh_card_allow_rebuild(); /* the game's own start (not the bench's parent) may redo the first start's job */
    rom = hh_card_setup(); /* the log, debug.cfg, the ROM (hh_card.c); its first-start screen
                            * (hh_romscreen.c) stays up through the tables' fill, below */
#endif
    {
        extern const uint32_t port_build_stamp;
        extern const char port_build_version[], port_build_release[];
#if defined(MP3)
        printf("SESSION mp3 %s version %s build %08X\n", port_build_release, port_build_version, (unsigned)port_build_stamp);
        fflush(stdout);
    }
    { /* kit k1.6: nice -10 before any thread or child exists, so all inherit it (an OS helper script
       * stole a frame every 2 s); after the card setup so the log has the line and
       * debug.cfg's BK_PRIO counts. BK_PRIO=0: off. */
#elif defined(MM64)
        printf("SESSION mm64 %s version %s build %08X\n", port_build_release, port_build_version, (unsigned)port_build_stamp);
        fflush(stdout);
    }
    hh_boot_mark("card set up, rom %s", rom ? rom : HH_DEFAULT_ROM);
    { /* kit k1.6: nice -10 before any thread or child exists, so all inherit it (an OS helper script
       * stole a frame every 2 s); after the card setup so the log has the line and
       * debug.cfg's BK_PRIO counts. BK_PRIO=0: off. */
#elif defined(DRM)
        printf("SESSION drm %s version %s build %08X\n", port_build_release, port_build_version, (unsigned)port_build_stamp);
        fflush(stdout);
    }
    { /* kit k1.6: nice -10 before any thread or child exists, so all inherit it (an OS helper script
       * stole a frame every 2 s); after the card setup so the log has the line and
       * debug.cfg's BK_PRIO counts. BK_PRIO=0: off. */
#else /* Q64 */
        printf("SESSION " HH_GAME_ID " %s version %s build %08X\n", port_build_release, port_build_version, (unsigned)port_build_stamp);
        fflush(stdout);
    }
    { /* kit k1.6: nice -10 before any thread or child exists, so all inherit it (an OS helper script
       * stole a frame every 2 s); after the card setup so the log has the line and
       * debug.cfg's BK_PRIO counts. BK_PRIO=0: off. */
#endif
        extern void hh_game_priority(void);
        hh_game_priority();
    }
#if defined(TARGET_MIYOO)
    { /* the Mini's CPU clock (kit miyoo_clock.c): 1500 MHz (Mini) / 1800 MHz (Mini Plus, the user's pick), below Onion's
       * own ceilings, unless debug.cfg's cpuclock= (BK_CPUCLOCK) says otherwise, 0 = leave it; put back at exit
       * (port_request_exit, atexit, the crash handler) */
        extern int miyoo_clock_boost_to(int mhz);
        (void)miyoo_clock_boost_to(-1);
    }
#endif
    hh_install_crash_handler();
    hh_map_dram();
#if defined(MM64)
    hh_boot_mark("N64 RAM mapped");
#endif
    hh_load_rom(rom ? rom : HH_DEFAULT_ROM);
#if defined(MM64)
    hh_boot_mark("rom loaded (%u bytes)", (unsigned)hh_rom_size);
#endif
    hh_romscreen_finish(); /* the first-start screen: "Done", then black; SDL stays up for hh_plat_init */
#ifdef TARGET_HANDHELD
    hh_card_rebuild_done(); /* a rebuild request worked: its file is removed */
#endif
#if defined(MP3)
    { /* the game's EEPROM (16 Kbit): <save dir>/eeprom.bin (hh_hw.c) */
        extern const char *hh_plat_save_dir(void);
        extern void hh_eeprom_load(const char *path);
        snprintf(path, sizeof(path), "%s/eeprom.bin", hh_plat_save_dir());
        hh_eeprom_load(path);
    }
#elif defined(MM64)
    hh_boot_mark("platform start (video, audio)");
#elif defined(DRM)
    snprintf(path, sizeof(path), "%s/eeprom.bin", hh_plat_save_dir());
    hh_eeprom_load(path);
#else /* YS */
    {
        extern const char *hh_plat_save_dir(void);
        extern void hh_eeprom_load(const char *path);
        snprintf(path, sizeof(path), "%s/eeprom.bin", hh_plat_save_dir());
        hh_eeprom_load(path);
    }
#endif
    hh_plat_init();
#if defined(MM64)
    hh_boot_mark("platform up");
#endif
    savestate_boot_prompt(); /* RESUME GAME / NEW GAME when an auto save is on the card (the screen is up) */
    hh_os_init(getenv(HH_ENV("NOPACE")) == NULL);
#if defined(MM64)
    hh_boot_mark("kernel %s", getenv(HH_ENV("NOPACE")) == NULL ? "paced (real time)" : "unpaced (MM64_NOPACE)");
#endif
    hh_ipl3();
    { /* the N64's boot: the cartridge's entry point (recompiled) on a boot thread; it clears its bss, sets its own
       * stack and starts the game's threads. The OSThread for it sits in low RAM nothing else uses. */
        extern void hh_os_create_thread(OSThread *t, OSId id, u32 entry, u32 arg, u32 sp, OSPri pri);
        OSThread *bootThread = (OSThread *)(uintptr_t)0x80000100u;
#if defined(MP3)
        hh_os_create_thread(bootThread, 99, MP3_ENTRY, 0, 0x80000100u, 0x7F);
#elif defined(MM64)
        hh_os_create_thread(bootThread, 99, MM64_ENTRY, 0, 0x80000100u, 0x7F);
#elif defined(DRM)
        hh_os_create_thread(bootThread, 99, DRM_ENTRY, 0, 0x80000100u, 0x7F);
#else /* Q64 */
        hh_os_create_thread(bootThread, 99, YS_ENTRY, 0, 0x80000100u, 0x7F);
        /* two words of the boot code's copy in low RAM, which the game compares (0x800687DC, 0x8005D444): with either
         * wrong it swaps its objects' release function for an empty one and runs out of objects a few scenes later.
         * This thread's saved registers lie over the first; it never waits, so nothing writes them. */
        hh_wr32(0x80000164u, 0x01EC6021u);
        hh_wr32(0x800002B8u, 0x8941680Cu);
#endif
        osStartThread(bootThread);
    }
#if defined(MM64)
    hh_boot_mark("the game's boot thread started");
    hh_hang_watch_start();
#endif
    hh_os_run();
}

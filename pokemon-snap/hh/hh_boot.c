/* hh_boot.c: process start. Recreates the N64 memory map, loads the cartridge, fills the game's data from it
 * (hh_recipes.c), starts the platform, then runs Pokemon Snap's own boot (game_main, sys/main.c: thread 1, which
 * starts thread 5 and the service threads) and hands the CPU to the kernel loop (hh_os.c).
 *
 * Memory: the N64's DRAM is a mapping at 0x80000000 (8 MB: the game's 4 MB, and the 4 MB its printer-kiosk check
 * reads), also seen at 0xA0000000 (KSEG1, the same pages); this binary is linked at 0x40000000, below it, so every
 * address the game computes from a fixed N64 address (its heaps, the VPK0 buffer, the frame buffers) is real memory,
 * and every pointer into the binary is told apart from an N64 address by its top bit (the renderer's
 * PORT_REAL_PTR_MIN, 0x40000000 here). */
#define _GNU_SOURCE 1 /* REG_EIP */
#include <ultra64.h>
#include <stdio.h>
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
#if defined(__GLIBC__)
#include <execinfo.h>
#endif
#include "hh_os.h"
#include "hh_hw.h"
#include "hh_plat.h"
#include "hh_romscreen.h"
#include "savestate.h"

#define HH_DRAM_BASE 0x80000000u
#define HH_DRAM_SIZE 0x00800000u
#define HH_BIN_END 0x80000000u /* the binary and its bss end below the DRAM window */

extern char _end[];
extern char etext[]; /* end of .text */
#define __executable_end_guess etext[0]
const char *hh_card_setup(void); /* hh_card.c: the handheld's log, knobs and ROM */
void hh_card_allow_rebuild(void), hh_card_rebuild_done(void); /* hh_card.c: <data dir>/rebuild */
void hh_ovl_init(void); /* hh_snap.c */
int hh_recipes_apply(const u8 *rom, u32 size); /* hh_recipes.c: the game's data, from the ROM */

/* The N64's DRAM (4 MB, mapped at a fixed address, outside the binary): the game's heap, its loaded
 * segments and frame buffers -- the third range of a save state (port/kit/platform/savestate.c). */
int hh_game_extra_range(char **base, size_t *size)
{
    *base = (char *)(uintptr_t)HH_DRAM_BASE;
    *size = HH_DRAM_SIZE;
    return 1;
}

static void hh_map_dram(void)
{
    /* one set of pages seen at KSEG0 and KSEG1 (a memfd mapped twice), as on the N64 */
    int fd = (int)syscall(SYS_memfd_create, "n64dram", 0);
    void *p;
    if (fd < 0 || ftruncate(fd, HH_DRAM_SIZE) != 0) {
        fprintf(stderr, "FATAL: no memory for the N64 DRAM: %s\n", strerror(errno));
        exit(1);
    }
    p = mmap((void *)(uintptr_t)HH_DRAM_BASE, HH_DRAM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0);
    if (p != (void *)(uintptr_t)HH_DRAM_BASE ||
        mmap((void *)(uintptr_t)0xA0000000u, HH_DRAM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0) !=
            (void *)(uintptr_t)0xA0000000u) {
        fprintf(stderr, "FATAL: cannot map N64 DRAM at 0x%08x / 0xA0000000: %s\n", HH_DRAM_BASE, strerror(errno));
        exit(1);
    }
    close(fd);
    /* the RCP's registers: plain memory (rcp.h's IO_READ goes to snap_io_read, hh_snap.c; IO_WRITE lands here) */
    if (mmap((void *)(uintptr_t)0xA4000000u, 0x00900000u, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED,
             -1, 0) != (void *)(uintptr_t)0xA4000000u) {
        fprintf(stderr, "FATAL: cannot map the RCP's registers: %s\n", strerror(errno));
        exit(1);
    }
    if ((uintptr_t)_end > HH_BIN_END) {
        fprintf(stderr, "FATAL: the binary ends at %p, inside the DRAM window\n", (void *)_end);
        exit(1);
    }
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
    if (memcmp(hh_rom + 0x20, "POKEMON SNAP", 12) != 0 || hh_rom[0x3E] != 'E') {
        fprintf(stderr, "FATAL: %s is not Pokemon Snap (USA)\n", path);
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
    if (sp >= 0x40000000ul && sp < 0x80000000ul) { /* a game thread (the stack pool, hh_os.c) */
        int i;
        fprintf(stderr, "CRASH: stack");
        for (i = 0; i < 4; i++)
            fprintf(stderr, " [%08x]", ((u32 *)sp)[i]);
        fprintf(stderr, "\n");
        /* code addresses further up (return addresses of the callers) */
        for (i = 4; i < 256; i++) {
            u32 w = ((u32 *)sp)[i];
            if (w >= 0x40000000u && w < (u32)(uintptr_t)&__executable_end_guess)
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
    if (getenv("SNAP_WATCHDOG") != NULL) {
        sigaction(SIGALRM, &sa, NULL);
        alarm((unsigned)atoi(getenv("SNAP_WATCHDOG")));
    }
}

static void hh_snap_boot(void *arg)
{
    extern void game_main(void);
    (void)arg;
    game_main();
    hh_idle_forever();
}

int main(int argc, char **argv)
{
    const char *rom = getenv("SNAP_ROM");
    char path[512];
    (void)argc;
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
        printf("SESSION snap %s version %s build %08X\n", port_build_release, port_build_version, (unsigned)port_build_stamp);
        fflush(stdout);
    }
    { /* kit k1.6: nice -10 before any thread or child exists, so all inherit it (an OS helper script
       * stole a frame every 2 s); after the card setup so the log has the line and
       * debug.cfg's BK_PRIO counts. BK_PRIO=0: off. */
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
    hh_load_rom(rom ? rom : HH_DEFAULT_ROM);
    hh_romscreen_finish(); /* the first-start screen: "Done", then black; SDL stays up for hh_plat_init */
#ifdef TARGET_HANDHELD
    hh_card_rebuild_done(); /* a rebuild request worked: its file is removed */
#endif
    if (hh_recipes_apply(hh_rom, hh_rom_size) != 0) /* the game's data: before anything reads it */
        exit(1);
    hh_ovl_init(); /* the overlays' data as linked, before a save state can change it (hh_snap.c) */
    savestate_pristine_init(); /* ... and what a state may leave out of it (kit savestate.c, HH_SS_LEAN) */
    snprintf(path, sizeof(path), "%s/flash.bin", hh_plat_save_dir());
    hh_flash_load(path);
    hh_plat_init();
    savestate_boot_prompt(); /* RESUME GAME / NEW GAME when an auto save is on the card (the screen is up) */
    hh_os_init(getenv("SNAP_NOPACE") == NULL);
    { /* the N64's boot: entry.s jumps to game_main (sys/main.c) with no thread; here it runs on a boot thread,
       * which then idles for good (game_main's osStartThread of thread 1 would never come back on the N64) */
        static OSThread bootThread;
        static u64 bootStack[0x400];
        osCreateThread(&bootThread, 99, hh_snap_boot, NULL, bootStack + 0x400, 0x7F);
        osStartThread(&bootThread);
    }
    hh_os_run();
}

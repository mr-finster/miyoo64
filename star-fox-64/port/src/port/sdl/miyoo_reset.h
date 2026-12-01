/* PAL reset relaunch: the process retains its PID and therefore its OS signal
 * target. Call only after the port's normal thread and SDL shutdown. */
#ifndef MIYOO_RESET_H
#define MIYOO_RESET_H
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define MIYOO_RESET_BOOT_ENV "MIYOO_PAL_RESET_ONCE"
static inline int miyoo_reset_boot_pending(void) {
    const char *s = getenv(MIYOO_RESET_BOOT_ENV);
    return s && strcmp(s, "1") == 0;
}
static inline int miyoo_reset_consume_boot(void) {
    int pending = miyoo_reset_boot_pending();
    if (pending) unsetenv(MIYOO_RESET_BOOT_ENV);
    return pending;
}
static inline int miyoo_reset_exec(char *const argv[]) {
    int saved_errno;
    DIR *fds = opendir("/proc/self/fd");
    struct dirent *entry;
    if (!fds) return -1;
    /* Close non-standard inherited resources at exec, without disturbing the
     * running process if exec fails. SDL has already been shut down. */
    while ((entry = readdir(fds)) != NULL) {
        char *end;
        long fd = strtol(entry->d_name, &end, 10);
        if (*entry->d_name && !*end && fd > 2 && fd != dirfd(fds)) {
            int flags = fcntl((int)fd, F_GETFD);
            if (flags >= 0) (void)fcntl((int)fd, F_SETFD, flags | FD_CLOEXEC);
        }
    }
    closedir(fds);
    if (setenv(MIYOO_RESET_BOOT_ENV, "1", 1) != 0) return -1;
    /* gfx_wm_shutdown arms an alarm which would otherwise survive exec. */
    alarm(0);
    execv("/proc/self/exe", argv);
    saved_errno = errno;
    unsetenv(MIYOO_RESET_BOOT_ENV);
    errno = saved_errno;
    return -1;
}
#endif

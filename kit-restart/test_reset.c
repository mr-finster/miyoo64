/* Host test: restart retains PID, consumes the one-shot marker and does not
 * modify the fake quicksave. Does not simulate SDL or the game engine. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "miyoo_reset.h"
int main(int argc, char **argv) {
    char buf[64];
    assert(argc == 3);
    if (miyoo_reset_consume_boot()) {
        assert((long)getpid() == strtol(argv[2], NULL, 10));
        assert(!miyoo_reset_consume_boot());
        int inherited = atoi(getenv("MIYOO_TEST_OPEN_FD"));
        assert(inherited > 2 && fcntl(inherited, F_GETFD) == -1 && errno == EBADF);
        FILE *f = fopen(argv[1], "rb"); assert(f);
        assert(fgets(buf, sizeof(buf), f)); assert(!strcmp(buf, "existing quicksave\n"));
        assert(!fclose(f));
        return 0;
    }
    FILE *f = fopen(argv[1], "wb"); assert(f);
    assert(fputs("existing quicksave\n", f) >= 0); assert(!fclose(f));
    int extra = open("/dev/null", O_RDONLY); assert(extra > 2);
    char fd[32]; snprintf(fd, sizeof(fd), "%d", extra); assert(!setenv("MIYOO_TEST_OPEN_FD", fd, 1));
    char pid[32]; snprintf(pid, sizeof(pid), "%ld", (long)getpid());
    char *args[] = { argv[0], argv[1], pid, NULL };
    miyoo_reset_exec(args);
    perror("exec");
    return 1;
}

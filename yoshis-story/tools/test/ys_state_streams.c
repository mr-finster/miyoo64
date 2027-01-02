/* From yoshis-story/, with LZ4 from the PAL build tree:
 * cc -O2 -pthread -ffunction-sections -fdata-sections -Wl,--gc-sections \
 *    -DYS_PAL -Ihh -Ihh/include -Ihh/kit/platform -I"$TREE/lz4/lib" \
 *    tools/test/ys_state_streams.c "$TREE/lz4/lib/lz4.c" -o "$TREE/ys-streams"
 * "$TREE/ys-streams" 2>"$TREE/ys-streams.log"
 */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>

/* Model glibc COPY relocations in a page whose other bytes we can overwrite. */
static union Page {
    char page[4096];
    struct { char prefix[32]; FILE *in, *out, *err; } io;
} live;
static void init_streams(void) {
    live.io.in = stdin;
    live.io.out = stdout;
    live.io.err = stderr;
}
#undef stdin
#undef stdout
#undef stderr
#define stdin  live.io.in
#define stdout live.io.out
#define stderr live.io.err
#include "savestate.c"

static atomic_int stop, lines;
static void *logger(void *unused) {
    (void)unused;
    while (!atomic_load(&stop)) {
        fputs("restore in progress\n", stderr);
        atomic_fetch_add(&lines, 1);
    }
    return NULL;
}

int main(void) {
    char page[SS_PAGE] = {0};
    union Page expected;
    SsRange src = {page, sizeof(page)}, dst = {live.page, sizeof(live.page)};
    init_streams();
    FILE *in = stdin, *out = stdout, *err = stderr;
    for (int kind = 0; kind < 3; kind++) {
        if (kind == 1) memset(page, 0x55, sizeof(page));
        if (kind == 2) for (size_t i = 0; i < sizeof(page); i++) page[i] = rand();
        FILE *f = tmpfile();
        assert(f && ys_pack(f, &src, 1));
        long size = ftell(f);
        assert(kind == 0 ? size == 5 : kind == 1 ? size < SS_PAGE : size == SS_PAGE + 9);
        memcpy(expected.page, page, sizeof(page));
        expected.io.in = in;
        expected.io.out = out;
        expected.io.err = err;
        live.page[0] = 1;
        rewind(f);
        assert(ys_read(f, &dst, 1, 1) == STATE_OK);
        assert(!memcmp(expected.page, live.page, sizeof(expected)));

        pthread_t thread;
        atomic_store(&stop, 0);
        atomic_store(&lines, 0);
        assert(!pthread_create(&thread, NULL, logger, NULL));
        while (!atomic_load(&lines)) sched_yield();
        int before = atomic_load(&lines);
        for (int i = 0; i < 100; i++) {
            live.page[0] = 1;
            rewind(f);
            assert(ys_read(f, &dst, 1, 1) == STATE_OK);
            assert(stdin == in && stdout == out && stderr == err);
            sched_yield();
        }
        atomic_store(&stop, 1);
        assert(!pthread_join(thread, NULL));
        assert(atomic_load(&lines) > before);
        fclose(f);
    }
    puts("PASS: zero, LZ4 and raw pages with a concurrent logger");
}

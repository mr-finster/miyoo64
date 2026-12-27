/* hh_d64_audchk.c (tests, D64_AUDCHK=1): watches the synthesizer's voice filter chains (each aux-bus source: the
 * envelope mixer, its resampler, its decoder) for a changed handler, the field TEST1's device crash called through;
 * reports the first check point after which one changed. */
#include <libaudio.h>
#include "synthInternals.h"
int printf(const char *, ...);
char *getenv(const char *);
extern unsigned int hh_vicount;
#define MAXF 128
static ALFilter *f[MAXF];
static void *h[MAXF];
static int nf = -1, on = -1;
void *hh_audchk_watch;
static const char *lastok = "start";
void hh_d64_audchk(const char *where)
{
    int i;
    if (on < 0) { const char *e = getenv("D64_AUDCHK"); on = e && e[0] == '1'; }
    if (!on || alGlobals == 0) return;
    if (nf < 0) {
        ALAuxBus *m = alGlobals->drvr.auxBus;
        nf = 0;
        for (i = 0; i < m->sourceCount; i++) {
            ALFilter *x = m->sources[i];
            int d;
            for (d = 0; x != 0 && d < 4 && nf < MAXF; d++, x = x->source) { f[nf] = x; h[nf] = (void *)x->handler; nf++; }
        }
        hh_audchk_watch = f[0];
        printf("[audchk] %d filters, filter 0 at %p\n", nf, (void *)f[0]);
        return;
    }
    for (i = 0; i < nf; i++)
        if ((void *)f[i]->handler != h[i]) {
            unsigned *w = (unsigned *)f[i];
            int k;
            printf("[audchk] vi %u: filter %d (%p) handler %p (was %p): changed between \"%s\" and \"%s\"; words:", hh_vicount, i,
                   (void *)f[i], (void *)f[i]->handler, h[i], lastok, where);
            for (k = -8; k < 16; k++) printf(" %08x", w[k]);
            printf("\n");
            on = 0;
            return;
        }
    lastok = where;
}

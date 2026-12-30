#include "text_layout.h"
#include <stdlib.h>
#include <string.h>

size_t text_line_end(const char *s, int width, TextMeasure measure, void *ctx)
{
    size_t len = strlen(s), pos = 0, fit = 0, space = 0;
    char *line;
    if (!len || s[0] == '\n') return 0;
    line = malloc(len + 1);
    if (!line) return 0;
    while (pos < len && s[pos] != '\n') {
        size_t next = pos + 1;
        int pixels;
        while (next < len && ((unsigned char)s[next] & 0xc0) == 0x80) next++;
        memcpy(line, s, next);
        line[next] = '\0';
        pixels = measure(line, ctx);
        if (pixels < 0 || pixels > width) {
            if (!fit) fit = next;
            else if (space) fit = space;
            break;
        }
        fit = next;
        if (s[pos] == ' ') space = pos;
        pos = next;
    }
    free(line);
    return fit;
}

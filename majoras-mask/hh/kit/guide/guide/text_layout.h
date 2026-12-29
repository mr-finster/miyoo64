#ifndef TEXT_LAYOUT_H
#define TEXT_LAYOUT_H
#include <stddef.h>
/* Measure a UTF-8 string, returning its width in pixels or a negative value. */
typedef int (*TextMeasure)(const char *, void *);
/* Return a break at a UTF-8 boundary, including at least one character. */
size_t text_line_end(const char *s, int width, TextMeasure measure, void *ctx);
#endif

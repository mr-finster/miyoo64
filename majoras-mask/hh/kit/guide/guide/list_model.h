#ifndef LIST_MODEL_H
#define LIST_MODEL_H
#include "guide.h"
#define LIST_ROW_HEIGHT 42
#define LIST_HEADER_HEIGHT 36
int list_header_fits(int y, int start, int end);
/* Compute content height and selection bounds from visible entries. */
int list_metrics(const Guide *g, int *selected_top, int *selected_bottom);
int list_keep_visible(const Guide *g, int scroll, int height);
void list_jump_chapter(Guide *g, int direction);
#endif

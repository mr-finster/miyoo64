#include "list_model.h"
int list_header_fits(int y, int start, int end)
{
    return y >= start && y + LIST_HEADER_HEIGHT + LIST_ROW_HEIGHT <= end;
}
int list_metrics(const Guide *g, int *selected_top, int *selected_bottom)
{
    size_t i;
    int y = 0, have_phase = 0, phase = 0;
    *selected_top = *selected_bottom = -1;
    for (i = 0; i < g->count; ++i) {
        if (!guide_visible(g, i)) continue;
        int item_top = y;
        if (!have_phase || g->entries[i].phase != phase) {
            y += LIST_HEADER_HEIGHT;
            phase = g->entries[i].phase;
            have_phase = 1;
        }
        else item_top = y;
        if (i == g->selected) *selected_top = item_top;
        y += LIST_ROW_HEIGHT;
        if (i == g->selected) *selected_bottom = y;
    }
    return y;
}
int list_keep_visible(const Guide *g, int scroll, int height)
{
    int top, bottom, total = list_metrics(g, &top, &bottom);
    if (top >= 0 && top < scroll) scroll = top;
    if (bottom > scroll + height) scroll = bottom - height;
    if (scroll > total - height) scroll = total - height;
    return scroll < 0 ? 0 : scroll;
}
void list_jump_chapter(Guide *g, int direction)
{
    size_t i, first = g->count;
    int current, target = 0, found = 0;
    if (!g->count || !guide_visible(g, g->selected)) return;
    current = g->entries[g->selected].phase;
    for (i = 0; i < g->count; ++i) {
        int phase = g->entries[i].phase;
        if (!guide_visible(g, i)) continue;
        if ((direction > 0 && phase > current && (!found || phase < target)) ||
            (direction < 0 && phase < current && (!found || phase > target))) {
            target = phase; first = i; found = 1;
        }
    }
    if (found) g->selected = first;
}

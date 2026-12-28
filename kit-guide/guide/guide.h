#ifndef GUIDE_H
#define GUIDE_H
#include <stddef.h>
#define GUIDE_MAX 512
#define GUIDE_TEXT 512
#define GUIDE_GROUP_MAX 31
typedef struct { char id[64], name[128]; } GuideGroup;
typedef struct { char id[64], chapter[128], category[128], title[128], location[GUIDE_TEXT], description[GUIDE_TEXT], flags[128]; char stage[256], source[256]; int phase, route_order, source_index; int checked, auto_done; unsigned groups; } Entry;
typedef struct { char game[64], guide[64]; GuideGroup groups[GUIDE_GROUP_MAX]; unsigned group_count; Entry entries[GUIDE_MAX]; size_t count, selected; int open_only; unsigned hidden_groups, exclusive_group; char filter_category[128], filter_flag[128]; } Guide;
Guide *guide_load_new(const char *path);
int guide_load(Guide *g, const char *path);
int progress_archive(const char *path,const char *reason);
int progress_load(Guide *g, const char *path);
int progress_save(const Guide *g, const char *path);
void guide_move(Guide *g, int direction);
void guide_filter(Guide *g);
void guide_toggle(Guide *g);
void guide_set_filter(Guide *g, int open_only, const char *category, const char *flag);
int guide_visible(const Guide *g, size_t index);
int guide_load_groups(Guide *g, const char *path);
void guide_legacy_group_names(Guide *g, int language);
/* Returns a safe break position, consuming at most width bytes. */
size_t guide_wrap(const char *s, size_t width);
#endif

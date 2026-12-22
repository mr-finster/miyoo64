#ifndef MIYOO_GUIDE_H
#define MIYOO_GUIDE_H
#include <SDL/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* App-local guide files. */
#define MIYOO_GUIDE_DEFAULT_ROOT "guide"
static inline const char *miyoo_guide_resource_root(void) {
    const char *p=getenv("GUIDE_RESOURCE_ROOT");
    return p && *p ? p : MIYOO_GUIDE_DEFAULT_ROOT;
}
static inline int miyoo_guide_path(char *out, size_t size, const char *suffix) {
    int n=snprintf(out,size,"%s/%s",miyoo_guide_resource_root(),suffix);
    return n>=0 && (size_t)n<size;
}

void miyoo_guide_set_language(int language);
void miyoo_guide_set_capability(int (*supported)(const char *));
/* Optional read-only status: -1 unknown, 0 not found, 1 found. */
void miyoo_guide_set_auto(int (*query)(void *, const char *), void *ctx);
void miyoo_guide_set_auto_package(const char *game, const char *guide);
/* Paths are provided by the calling port; parent directories must exist. */
typedef struct { const char *game_id, *root, *font, *progress, *settings; int slot; /* negative outside gameplay */ } MiyooGuideConfig;
/* Optional per-port image action: returns a localized status index. */
typedef int (*MiyooGuideImageAction)(void *context);
void miyoo_guide_set_image_action(MiyooGuideImageAction action, void *context);
/* App-owned, optional ID-to-symbol mapping; pointers remain valid until cleared. */
void miyoo_guide_set_shared_images(const char *game,const char *guide,const char *map,const char *directory);
/* Optional minimum size for small square symbols; zero keeps their original size. */
void miyoo_guide_set_symbol_size(int size);
int miyoo_guide_packages(SDL_Surface *, void (*)(void), void (*)(int,int), int (*)(void), const MiyooGuideConfig *, const char *legacy);
/* Uses the caller's SDL surface and lifecycle. Returns -1 for SDL_QUIT. */
int miyoo_guide_screen(SDL_Surface *, void (*)(void), void (*)(int,int), int (*)(void), const MiyooGuideConfig *, const char *tsv, const char *progress);
#endif

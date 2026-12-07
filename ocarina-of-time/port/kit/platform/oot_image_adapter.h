#ifndef OOT_IMAGE_ADAPTER_H
#define OOT_IMAGE_ADAPTER_H
typedef struct { const char *converter; const char *rom; const char *output; const char *installer; const char *root; const char *ca; } OotImageAdapter;
int oot_image_action(void *context);
#endif

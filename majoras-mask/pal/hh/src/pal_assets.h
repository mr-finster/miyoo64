#ifndef MM_PAL_ASSETS_H
#define MM_PAL_ASSETS_H
extern int port_pal_language(void);
extern const void *HhPack_Ptr(uintptr_t vrom);
static const u32 pal_do_action_static[4] = {0xa88000,0xa8c000,0xa90000,0xa94000};
static const u32 pal_parameter_static2[4] = {0x202b000,0x202c000,0x202d000,0x202e000};
static const u32 pal_map_name_static[4] = {0x9f7f20,0x9f9840,0x9fb330,0x9fd200};
static const u32 pal_item_name_static[4] = {0x9c2660,0x9d02f0,0x9dcd40,0x9ea4e0};
static const u32 pal_icon_item_jpn_static[4] = {0x997000,0x99f000,0x9a7000,0x9af000};
static const u32 pal_daytelop_static[4] = {0x2033000,0x203d000,0x2047000,0x2051000};
#define PAL_ROM(n) (pal_##n[port_pal_language()])
#define PAL_HUD(off) ((void *)HhPack_Ptr(PAL_ROM(parameter_static2)+(off)))
#endif

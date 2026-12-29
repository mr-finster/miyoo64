/* Perfect Dark's own display-list tags (gDPNoOpTag), for the game's code and the renderer. */
#ifndef PD_TAGS_H
#define PD_TAGS_H
/* The menus' blurred background (menu.c, gfx_soft.c gfx_soft_menu_bg): its passes stand between PASSES(how many) and END. */
#define PD_TAG_MENUBG_PASSES(n) (0x50444D30u + (n)) /* 'PDM1' to 'PDM9' */
#define PD_TAG_MENUBG_END PD_TAG_MENUBG_PASSES(0)
#endif

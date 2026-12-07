#include "common.h"
#include "game_modes.h"
#if VERSION_PAL
#include "pm_guide_map.h"
extern int savestate_boot_load_pending(void);
static int read_game(void *ctx,int kind,int value) {
 (void)ctx; int mode=get_game_mode(); if (savestate_boot_load_pending() || (mode!=GAME_MODE_WORLD && mode!=GAME_MODE_BATTLE)) return -1;
 if (kind==PM_GUIDE_FLAG) return get_global_flag(value)!=0;
 if (kind==PM_GUIDE_QUIZ) { int n=get_global_byte(0x160); return n>=0 && n<=64 ? n>=value : -1; }
 if (kind==PM_GUIDE_CHEATO) { int n=get_global_byte(0x038); return n>=0 && n<=10 ? n>=value : -1; }
 if (kind==PM_GUIDE_KOOT) {
  int n=get_global_byte(0x15b), stage=get_global_byte(0x15a);
  if (n<0 || n>20 || stage<0 || stage>2) return -1;
  if (n<value) return 0;
  if (n>value || stage!=2) return 1;
  return -1; /* reward may still be in progress */
 }
 if (kind==PM_GUIDE_BADGE) {
  int found=0, i, badge;
  for(i=0;i<128;i++) { badge=gPlayerData.badges[i]; if(badge && !IS_BADGE(badge)) return -1; if(badge==value) found=1; }
  for(i=0;i<64;i++) { badge=gPlayerData.equippedBadges[i]; if(badge && !IS_BADGE(badge)) return -1; if(badge==value) found=1; }
  return found;
 }
 return -1;
}
int pm_guide_live_query(void *ctx,const char *id) { PmGuideSource s={read_game,0}; (void)ctx; return pm_guide_query(&s,id); }

#endif

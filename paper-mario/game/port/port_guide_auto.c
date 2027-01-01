#include "common.h"
#include "game_modes.h"
#if VERSION_PAL
#include "pm_guide_map.h"
extern int savestate_boot_load_pending(void);
int pm_guide_slot(void) {
 int mode=get_game_mode();
 if(savestate_boot_load_pending() || (mode!=GAME_MODE_WORLD && mode!=GAME_MODE_BATTLE && mode!=GAME_MODE_PAUSE)
    || !gGameStatusPtr || gGameStatusPtr->demoState!=DEMO_STATE_NONE || gGameStatusPtr->saveSlot>=4)return -1;
 return gGameStatusPtr->saveSlot;
}

int pm_guide_file_menu(void) { return get_game_mode()==GAME_MODE_FILE_SELECT; }

static int read_game(void *ctx,int kind,int value) {
 (void)ctx; if(pm_guide_slot()<0)return -1;
 if (kind==PM_GUIDE_FLAG) return get_global_flag(value)!=0;
 if (kind==PM_GUIDE_STORY) return get_global_byte(EVT_INDEX_OF_GAME_BYTE(GB_StoryProgress))>=value;
 if (kind==PM_GUIDE_KEY) {
  int i; for(i=0;i<32;i++) if(gPlayerData.keyItems[i]==value)return 1;
  return 0;
 }
 if (kind==PM_GUIDE_QUIZ) { int n=get_global_byte(EVT_INDEX_OF_GAME_BYTE(GB_CompletedQuizzes)); return n>=0 && n<=64 ? n>=value : -1; }
 if (kind==PM_GUIDE_CHEATO) { int n=get_global_byte(EVT_INDEX_OF_GAME_BYTE(GB_TIK15_RipCheato_PurchaseCount)); return n>=0 && n<=10 ? n>=value : -1; }
 if (kind==PM_GUIDE_KOOT) {
  int n=get_global_byte(EVT_INDEX_OF_GAME_BYTE(GB_KootFavor_Completed)), stage=get_global_byte(EVT_INDEX_OF_GAME_BYTE(GB_KootFavor_State));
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

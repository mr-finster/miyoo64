#include "z64play.h"
#include "z64save.h"
#include "savestate.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

extern GameStateOverlay* volatile gHhOvl;
extern GameState* volatile gHhGameState;
#define RULE(id,test) id,
static const char* const ids[]={
#include "mm_rules.inc"
};
#undef RULE
static signed char status[sizeof(ids)/sizeof(*ids)] SAVESTATE_EXCLUDE;
static int index_of(const char* id) {
    int lo=0, hi=sizeof(ids)/sizeof(*ids);
    while(lo<hi) {
        int mid=(lo+hi)/2, c=strcmp(id,ids[mid]);
        if(!c)return mid;
        if(c<0)hi=mid;else lo=mid+1;
    }
    return -1;
}
int mm_guide_supported(const char *id){return index_of(id)>=0;}
int mm_guide_query(void *ctx,const char *id){int i=index_of(id);return i<0?-1:status[i];}

/* Active scene flags are written back to cycleSceneFlags only at a transition/save. */
static unsigned flag(PlayState *p,int scene,int type,int bit){
    CycleSceneFlags *saved=&gSaveContext.cycleSceneFlags[scene];
    unsigned value;
    if(Play_GetOriginalSceneId(p->sceneId)==scene){
        ActorContextSceneFlags *cur=&p->actorCtx.sceneFlags;
        value=type==0?cur->chest:type==1?cur->collectible[0]:cur->switches[bit/32];
    }else value=type==0?saved->chest:type==1?saved->collectible:bit<32?saved->switch0:saved->switch1;
    return (value>>(bit%32))&1;
}
#define I(item) (INV_CONTENT(item)==(item))
#define W(event) CHECK_WEEKEVENTREG(event)
#define Q(item) CHECK_QUEST_ITEM(item)
#define O(owl) GET_OWL_STATUE_ACTIVATED(owl)
#define S(scene,b) flag(play,scene,2,b)
#define C(scene,b) flag(play,scene,1,b)
#define T(scene,b) flag(play,scene,0,b)
#define U(kind,level) (CUR_UPG_VALUE(kind)>=(level))
#define E(value) (GET_CUR_EQUIP_VALUE(EQUIP_TYPE_SHIELD)==(value))
#define P(field) (gSaveContext.save.saveInfo.playerData.field)
#define R(field) (gSaveContext.save.saveInfo.field)
#define L(item) (STOLEN_ITEM_1==(item) || STOLEN_ITEM_2==(item))
#define D(kind) (GET_CUR_EQUIP_VALUE(EQUIP_TYPE_SWORD)==EQUIP_VALUE_SWORD_##kind || STOLEN_ITEM_1==ITEM_SWORD_##kind || STOLEN_ITEM_2==ITEM_SWORD_##kind)
#define RULE(id,test) status[i++]=!!(test);
int mm_guide_snapshot(void) {
    PlayState *play=(PlayState*)gHhGameState;
    int file=gSaveContext.fileNum;
    if(!play || gHhOvl!=&gGameStateOverlayTable[GAMESTATE_PLAY] ||
       gSaveContext.gameMode!=GAMEMODE_NORMAL || file<0 || file>=2 ||
       play->sceneId<0 || play->sceneId>=SCENE_MAX){
        memset(status,-1,sizeof status);
        return -1;
    }
    unsigned i=0;
#include "mm_rules.inc"
    if(getenv("MM_MENU_KEYS")) {
        fprintf(stderr,"UG file=%d scene=%d count=%u done:",file,play->sceneId,i);
        for(unsigned j=0;j<i;j++)if(status[j]>0)fprintf(stderr," %s",ids[j]);
        fprintf(stderr,"\n");
    }
    return file;
}

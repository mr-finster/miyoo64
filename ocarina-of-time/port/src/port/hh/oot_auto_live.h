#ifndef OOT_AUTO_LIVE_H
#define OOT_AUTO_LIVE_H
/* Read only: the game loop and save state are re-read on every query. */
static int port_guide_collectible(int scene_id, unsigned mask) {
 const PlayState *play = (const PlayState *)gHhMainLoop.gameState;
 unsigned flags = play->sceneId == scene_id ? play->actorCtx.flags.collect
                                             : gSaveContext.save.info.sceneFlags[scene_id].collect;
 return !!((flags & mask) != 0);
}
static int port_guide_chest(int scene_id, unsigned mask) {
 const PlayState *play = (const PlayState *)gHhMainLoop.gameState;
 unsigned flags = play->sceneId == scene_id ? play->actorCtx.flags.chest
                                             : gSaveContext.save.info.sceneFlags[scene_id].chest;
 return !!((flags & mask) != 0);
}
int port_guide_auto_supported(const char *id) {
 return id && (!strcmp(id,"HT010") || (!strcmp(id,"HT005") || !strcmp(id,"HT016") || !strcmp(id,"HT018") || !strcmp(id,"HT021") || !strcmp(id,"HT022") || !strcmp(id,"HT027") || !strcmp(id,"GS056") || !strcmp(id,"GS085") || !strcmp(id,"GS053") || !strcmp(id,"GS058") || !strcmp(id,"GS060") || !strcmp(id,"GS080") || !strcmp(id,"GS081") || !strcmp(id,"GS084") || !strcmp(id,"GS091") || !strcmp(id,"HT004") || !strcmp(id,"HT009") || !strcmp(id,"HT023") || !strcmp(id,"HT028") || !strcmp(id,"HT031") || !strcmp(id,"HT035") || !strcmp(id,"GS001") || !strcmp(id,"GS002") || !strcmp(id,"GS003") || !strcmp(id,"GS004") || !strcmp(id,"GS005") || !strcmp(id,"GS008") || !strcmp(id,"GS009") || !strcmp(id,"GS011") || !strcmp(id,"GS012") || !strcmp(id,"GS027") || !strcmp(id,"GS028") || !strcmp(id,"GS029") || !strcmp(id,"GS014") || !strcmp(id,"GS015") || !strcmp(id,"GS016") || !strcmp(id,"GS017") || !strcmp(id,"GS018") || !strcmp(id,"GS020") || !strcmp(id,"GS021") || !strcmp(id,"GS019") || !strcmp(id,"GS050") || !strcmp(id,"GS089") || !strcmp(id,"GS023") || !strcmp(id,"GS040") || !strcmp(id,"GS041") || !strcmp(id,"GS044") || !strcmp(id,"GS074") || !strcmp(id,"GS075") || !strcmp(id,"GS076") || !strcmp(id,"GS031") || !strcmp(id,"GS034") || !strcmp(id,"GS035") || !strcmp(id,"GS036") || !strcmp(id,"GS037") || !strcmp(id,"GS038") || !strcmp(id,"GS039") || !strcmp(id,"GS071") || !strcmp(id,"GS087") || !strcmp(id,"GS088") || !strcmp(id,"GS092") || !strcmp(id,"GS083") || !strcmp(id,"GS078") || !strcmp(id,"GS079") || !strcmp(id,"GS093") || !strcmp(id,"GS094") || !strcmp(id,"GS098") || !strcmp(id,"GS045") || !strcmp(id,"GS046") || !strcmp(id,"GS049") || !strcmp(id,"GS052") || !strcmp(id,"GS054") || !strcmp(id,"GS063") || !strcmp(id,"GS064") || !strcmp(id,"GS068") || !strcmp(id,"GS077") || !strcmp(id,"GS082") || !strcmp(id,"GS086") || !strcmp(id,"GS090") || !strcmp(id,"GS095") || !strcmp(id,"GS096") || !strcmp(id,"GS057") || !strcmp(id,"GS069") || !strcmp(id,"GS072") || !strcmp(id,"GS073") || !strcmp(id,"GS067") || !strcmp(id,"GS062") || !strcmp(id,"GS059") || !strcmp(id,"GS007") || !strcmp(id,"GS006") || !strcmp(id,"GS061") || !strcmp(id,"GS010") || !strcmp(id,"GS032") || !strcmp(id,"GS033") || !strcmp(id,"GS013") || !strcmp(id,"GS070") || !strcmp(id,"GS030") || !strcmp(id,"GS047") || !strcmp(id,"GS055") || !strcmp(id,"GS048") || !strcmp(id,"GS051") || !strcmp(id,"GS100") || !strcmp(id,"GS043") || !strcmp(id,"GS065") || !strcmp(id,"GS042") || !strcmp(id,"GS066") || !strcmp(id,"GS022") || !strcmp(id,"GS024") || !strcmp(id,"GS025") || !strcmp(id,"GS026") || !strcmp(id,"GS097") || !strcmp(id,"GS099") || !strcmp(id,"HT006") || !strcmp(id,"HT007") || !strcmp(id,"HT008") || !strcmp(id,"HT011") || !strcmp(id,"HT017") || !strcmp(id,"HT019") || !strcmp(id,"HT020") || !strcmp(id,"HT024") || !strcmp(id,"HT025") || !strcmp(id,"HT026") || !strcmp(id,"HT029") || !strcmp(id,"HT030") || !strcmp(id,"HT036") || !strcmp(id,"HT013") || !strcmp(id,"HT014") || !strcmp(id,"HT015") || !strcmp(id,"HT032") || !strcmp(id,"HT033") || !strcmp(id,"HT001") || !strcmp(id,"HT002") || !strcmp(id,"HT003") || !strcmp(id,"HT012") || !strcmp(id,"HT034")));
}
int port_guide_slot(void) {
 return gHhMainLoop.curInit==Play_Init && gHhMainLoop.gameState &&
        gSaveContext.gameMode==GAMEMODE_NORMAL && gSaveContext.fileNum>=0 &&
        gSaveContext.fileNum<3 ? gSaveContext.fileNum : -1;
}

static int guide_direct_flag(const char *id) {
 if(!strcmp(id,"GS053"))return (GET_GS_FLAGS(14)&0x01)?1:0;
 if(!strcmp(id,"GS058"))return (GET_GS_FLAGS(16)&0x20)?1:0;
 if(!strcmp(id,"GS060"))return (GET_GS_FLAGS(16)&0x02)?1:0;
 if(!strcmp(id,"GS080"))return (GET_GS_FLAGS(17)&0x10)?1:0;
 if(!strcmp(id,"GS081"))return (GET_GS_FLAGS(17)&0x08)?1:0;
 if(!strcmp(id,"GS084"))return (GET_GS_FLAGS(17)&0x04)?1:0;
 if(!strcmp(id,"GS091"))return (GET_GS_FLAGS(19)&0x02)?1:0;
 if(!strcmp(id,"HT004"))return !!(GET_ITEMGETINF(ITEMGETINF_1B));
 if(!strcmp(id,"HT009"))return port_guide_chest(0x3F,1u);
 if(!strcmp(id,"HT023"))return port_guide_chest(0x58,1u);
 if(!strcmp(id,"HT028"))return !!(HIGH_SCORE(HS_FISHING)&HS_FISH_PRIZE_CHILD);
 if(!strcmp(id,"HT031"))return port_guide_collectible(0x3E,1u<<1);
 if(!strcmp(id,"HT035"))return port_guide_chest(0x5D,1u);
 if(!strcmp(id,"GS001"))return (GET_GS_FLAGS(0)&0x08)?1:0;
 if(!strcmp(id,"GS002"))return (GET_GS_FLAGS(0)&0x04)?1:0;
 if(!strcmp(id,"GS003"))return (GET_GS_FLAGS(0)&0x02)?1:0;
 if(!strcmp(id,"GS004"))return (GET_GS_FLAGS(0)&0x01)?1:0;
 if(!strcmp(id,"GS005"))return (GET_GS_FLAGS(1)&0x10)?1:0;
 if(!strcmp(id,"GS008"))return (GET_GS_FLAGS(1)&0x08)?1:0;
 if(!strcmp(id,"GS009"))return (GET_GS_FLAGS(1)&0x02)?1:0;
 if(!strcmp(id,"GS011"))return (GET_GS_FLAGS(2)&0x01)?1:0;
 if(!strcmp(id,"GS012"))return (GET_GS_FLAGS(2)&0x02)?1:0;
 if(!strcmp(id,"GS027"))return (GET_GS_FLAGS(9)&0x02)?1:0;
 if(!strcmp(id,"GS028"))return (GET_GS_FLAGS(9)&0x04)?1:0;
 if(!strcmp(id,"GS029"))return (GET_GS_FLAGS(9)&0x01)?1:0;
 if(!strcmp(id,"GS014"))return (GET_GS_FLAGS(3)&0x02)?1:0;
 if(!strcmp(id,"GS015"))return (GET_GS_FLAGS(3)&0x08)?1:0;
 if(!strcmp(id,"GS016"))return (GET_GS_FLAGS(3)&0x01)?1:0;
 if(!strcmp(id,"GS017"))return (GET_GS_FLAGS(3)&0x04)?1:0;
 if(!strcmp(id,"GS018"))return (GET_GS_FLAGS(3)&0x10)?1:0;
 if(!strcmp(id,"GS019"))return (GET_GS_FLAGS(8)&0x04)?1:0;
 if(!strcmp(id,"GS020"))return (GET_GS_FLAGS(8)&0x02)?1:0;
 if(!strcmp(id,"GS021"))return (GET_GS_FLAGS(8)&0x01)?1:0;
 if(!strcmp(id,"GS050"))return (GET_GS_FLAGS(14)&0x08)?1:0;
 if(!strcmp(id,"GS089"))return (GET_GS_FLAGS(18)&0x08)?1:0;
 if(!strcmp(id,"GS023"))return (GET_GS_FLAGS(4)&0x04)?1:0;
 if(!strcmp(id,"GS040"))return (GET_GS_FLAGS(6)&0x10)?1:0;
 if(!strcmp(id,"GS041"))return (GET_GS_FLAGS(6)&0x08)?1:0;
 if(!strcmp(id,"GS044"))return (GET_GS_FLAGS(6)&0x04)?1:0;
 if(!strcmp(id,"GS074"))return (GET_GS_FLAGS(15)&0x80)?1:0;
 if(!strcmp(id,"GS075"))return (GET_GS_FLAGS(15)&0x01)?1:0;
 if(!strcmp(id,"GS076"))return (GET_GS_FLAGS(15)&0x40)?1:0;
 if(!strcmp(id,"GS031"))return (GET_GS_FLAGS(5)&0x04)?1:0;
 if(!strcmp(id,"GS034"))return (GET_GS_FLAGS(5)&0x01)?1:0;
 if(!strcmp(id,"GS035"))return (GET_GS_FLAGS(7)&0x08)?1:0;
 if(!strcmp(id,"GS036"))return (GET_GS_FLAGS(7)&0x02)?1:0;
 if(!strcmp(id,"GS037"))return (GET_GS_FLAGS(7)&0x01)?1:0;
 if(!strcmp(id,"GS071"))return (GET_GS_FLAGS(15)&0x02)?1:0;
 if(!strcmp(id,"GS087"))return (GET_GS_FLAGS(18)&0x04)?1:0;
 if(!strcmp(id,"GS088"))return (GET_GS_FLAGS(18)&0x01)?1:0;
 if(!strcmp(id,"GS092"))return (GET_GS_FLAGS(19)&0x01)?1:0;
 if(!strcmp(id,"GS083"))return (GET_GS_FLAGS(17)&0x80)?1:0;
 if(!strcmp(id,"GS078"))return (GET_GS_FLAGS(17)&0x02)?1:0;
 if(!strcmp(id,"GS079"))return (GET_GS_FLAGS(17)&0x01)?1:0;
 if(!strcmp(id,"GS093"))return (GET_GS_FLAGS(19)&0x08)?1:0;
 if(!strcmp(id,"GS094"))return (GET_GS_FLAGS(19)&0x04)?1:0;
 if(!strcmp(id,"GS098"))return (GET_GS_FLAGS(21)&0x08)?1:0;
 if(!strcmp(id,"GS045"))return (GET_GS_FLAGS(10)&0x01)?1:0;
 if(!strcmp(id,"GS046"))return (GET_GS_FLAGS(10)&0x02)?1:0;
 if(!strcmp(id,"GS049"))return (GET_GS_FLAGS(12)&0x04)?1:0;
 if(!strcmp(id,"GS052"))return (GET_GS_FLAGS(14)&0x02)?1:0;
 if(!strcmp(id,"GS054"))return (GET_GS_FLAGS(11)&0x04)?1:0;
 if(!strcmp(id,"GS063"))return (GET_GS_FLAGS(16)&0x40)?1:0;
 if(!strcmp(id,"GS064"))return (GET_GS_FLAGS(16)&0x80)?1:0;
 if(!strcmp(id,"GS068"))return (GET_GS_FLAGS(13)&0x04)?1:0;
 if(!strcmp(id,"GS077"))return (GET_GS_FLAGS(15)&0x20)?1:0;
 if(!strcmp(id,"GS082"))return (GET_GS_FLAGS(17)&0x40)?1:0;
 if(!strcmp(id,"GS086"))return (GET_GS_FLAGS(18)&0x02)?1:0;
 if(!strcmp(id,"GS090"))return (GET_GS_FLAGS(18)&0x10)?1:0;
 if(!strcmp(id,"GS095"))return (GET_GS_FLAGS(20)&0x02)?1:0;
 if(!strcmp(id,"GS096"))return (GET_GS_FLAGS(20)&0x01)?1:0;
 if(!strcmp(id,"GS056"))return (GET_GS_FLAGS(11)&0x02)?1:0;
 if(!strcmp(id,"GS057"))return (GET_GS_FLAGS(11)&0x01)?1:0;
 if(!strcmp(id,"GS085"))return (GET_GS_FLAGS(17)&0x20)?1:0;
 if(!strcmp(id,"GS069"))return (GET_GS_FLAGS(13)&0x08)?1:0;
 if(!strcmp(id,"GS072"))return (GET_GS_FLAGS(15)&0x10)?1:0;
 if(!strcmp(id,"GS007"))return (GET_GS_FLAGS(1)&0x04)?1:0;
 if(!strcmp(id,"GS006"))return (GET_GS_FLAGS(1)&0x01)?1:0;
 if(!strcmp(id,"GS061"))return (GET_GS_FLAGS(16)&0x04)?1:0;
 if(!strcmp(id,"GS010"))return (GET_GS_FLAGS(2)&0x08)?1:0;
 if(!strcmp(id,"GS032"))return (GET_GS_FLAGS(5)&0x02)?1:0;
 if(!strcmp(id,"GS033"))return (GET_GS_FLAGS(5)&0x08)?1:0;
 if(!strcmp(id,"GS013"))return (GET_GS_FLAGS(2)&0x04)?1:0;
 if(!strcmp(id,"GS070"))return (GET_GS_FLAGS(15)&0x04)?1:0;
 if(!strcmp(id,"GS030"))return (GET_GS_FLAGS(5)&0x10)?1:0;
 if(!strcmp(id,"GS047"))return (GET_GS_FLAGS(12)&0x02)?1:0;
 if(!strcmp(id,"GS055"))return (GET_GS_FLAGS(11)&0x08)?1:0;
 if(!strcmp(id,"GS048"))return (GET_GS_FLAGS(12)&0x01)?1:0;
 if(!strcmp(id,"GS051"))return (GET_GS_FLAGS(14)&0x04)?1:0;
 if(!strcmp(id,"GS100"))return (GET_GS_FLAGS(21)&0x04)?1:0;
 if(!strcmp(id,"GS043"))return (GET_GS_FLAGS(6)&0x02)?1:0;
 if(!strcmp(id,"GS065"))return (GET_GS_FLAGS(16)&0x01)?1:0;
 if(!strcmp(id,"GS042"))return (GET_GS_FLAGS(6)&0x01)?1:0;
 if(!strcmp(id,"GS066"))return (GET_GS_FLAGS(13)&0x01)?1:0;
 if(!strcmp(id,"GS022"))return (GET_GS_FLAGS(4)&0x01)?1:0;
 if(!strcmp(id,"GS024"))return (GET_GS_FLAGS(4)&0x02)?1:0;
 if(!strcmp(id,"GS025"))return (GET_GS_FLAGS(4)&0x10)?1:0;
 if(!strcmp(id,"GS026"))return (GET_GS_FLAGS(4)&0x08)?1:0;
 if(!strcmp(id,"GS059"))return (GET_GS_FLAGS(16)&0x08)?1:0;
 if(!strcmp(id,"GS062"))return (GET_GS_FLAGS(16)&0x10)?1:0;
 if(!strcmp(id,"GS067"))return (GET_GS_FLAGS(13)&0x02)?1:0;
 if(!strcmp(id,"GS073"))return (GET_GS_FLAGS(15)&0x08)?1:0;
 if(!strcmp(id,"GS097"))return (GET_GS_FLAGS(21)&0x02)?1:0;
 if(!strcmp(id,"GS099"))return (GET_GS_FLAGS(21)&0x01)?1:0;
 if(!strcmp(id,"GS038"))return (GET_GS_FLAGS(7)&0x10)?1:0;
 if(!strcmp(id,"GS039"))return (GET_GS_FLAGS(7)&0x04)?1:0;
 if(!strcmp(id,"HT005"))return !!GET_ITEMGETINF(ITEMGETINF_12);
 if(!strcmp(id,"HT016"))return port_guide_collectible(0x61,1u<<2);
 if(!strcmp(id,"HT018"))return port_guide_collectible(0x61,1u<<8);
 if(!strcmp(id,"HT021"))return !!GET_EVENTCHKINF(EVENTCHKINF_SONGS_FOR_FROGS_STORMS);
 if(!strcmp(id,"HT022"))return !!GET_EVENTCHKINF(EVENTCHKINF_SONGS_FOR_FROGS_CHOIR);
 if(!strcmp(id,"HT027"))return !!GET_ITEMGETINF(ITEMGETINF_DEKU_HEART_PIECE);
 if(!strcmp(id,"HT013"))return port_guide_collectible(0x48,1u<<7);
 if(!strcmp(id,"HT014"))return port_guide_collectible(0x53,1u<<4);
 if(!strcmp(id,"HT015"))return port_guide_collectible(0x62,1u<<31);
 if(!strcmp(id,"HT032"))return port_guide_collectible(0x5A,1u<<1);
 if(!strcmp(id,"HT033"))return port_guide_collectible(0x5A,1u<<2);
 if(!strcmp(id,"HT006"))return port_guide_collectible(0x4C,1u<<1);
 if(!strcmp(id,"HT007"))return port_guide_collectible(0x37,1u<<1);
 if(!strcmp(id,"HT008"))return port_guide_collectible(0x48,1u<<1);
 if(!strcmp(id,"HT017"))return port_guide_collectible(0x60,1u<<30);
 if(!strcmp(id,"HT019"))return port_guide_collectible(0x54,1u<<4);
 if(!strcmp(id,"HT020"))return port_guide_collectible(0x54,1u<<11);
 if(!strcmp(id,"HT024"))return port_guide_collectible(0x59,1u<<1);
 if(!strcmp(id,"HT025"))return port_guide_collectible(0x59,1u<<20);
 if(!strcmp(id,"HT026"))return port_guide_collectible(0x09,1u<<1);
 if(!strcmp(id,"HT029"))return port_guide_collectible(0x57,1u<<30);
 if(!strcmp(id,"HT036"))return port_guide_collectible(0x5C,1u<<13);
 if(!strcmp(id,"HT011"))return !!(GET_ITEMGETINF(ITEMGETINF_15));
 if(!strcmp(id,"HT030"))return !!(GET_ITEMGETINF(ITEMGETINF_10));
 if(!strcmp(id,"HT001"))return GET_ITEMGETINF(ITEMGETINF_16)?1:0;
 if(!strcmp(id,"HT002"))return GET_ITEMGETINF(ITEMGETINF_17)?1:0;
 if(!strcmp(id,"HT003"))return GET_INFTABLE(INFTABLE_191)?1:0;
 if(!strcmp(id,"HT034"))return !!(GET_INFTABLE(INFTABLE_190));
 return !!(GET_EVENTCHKINF(EVENTCHKINF_SKULLTULA_REWARD_50));
}

int port_guide_auto_query(void *unused,const char *id) {
 (void)unused;
 if(port_guide_slot()<0 || !port_guide_auto_supported(id))return -1;
 if(strcmp(id,"HT010"))return guide_direct_flag(id);
 if(!GET_ITEMGETINF(ITEMGETINF_1C))return 0;

 /* Only the inferred reward must wait for delayed direct flags. */
 const PlayState *play=(const PlayState *)gHhMainLoop.gameState;
 if(play->msgCtx.msgMode!=MSGMODE_NONE)return -1;
 int capacity=gSaveContext.save.info.playerData.healthCapacity;
 unsigned pieces=(unsigned)gSaveContext.save.info.inventory.questItems >> QUEST_HEART_PIECE_COUNT;
 if(capacity<0x30 || capacity>0x140 || capacity%16 || pieces>3)return -1;
 int containers=(capacity-0x30)/0x10;
 for(int scene=SCENE_DEKU_TREE_BOSS;scene<=SCENE_SHADOW_TEMPLE_BOSS;scene++)
     containers-=port_guide_collectible(scene,1u<<0x1F);
 int total=4*containers+(int)pieces;
 if(total<1 || total>36)return 0;
 int known=0;
 char other[]="HT000";
 for(int i=1;i<=36;i++){
     if(i==10)continue;
     other[3]='0'+i/10;
     other[4]='0'+i%10;
     int flag=guide_direct_flag(other);
     if(flag<0)return -1;
     known+=!!flag;
 }
 return total==known+1;
}

#endif

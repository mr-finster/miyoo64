/* Included in FileSelect_DrawOptionsImpl. The five PAL vertex groups are
 * native in the pack. Segmented texture addresses stay relative to title_static. */
{
    extern const void *HhPack_Ptr(uintptr_t);
    extern int port_pal_language(void);
    typedef struct { u32 tex[4]; u16 w,h; } Label;
    typedef struct { u32 tex; u16 w,h; } Choice;
    const u32 base=0xdc3880;
    const Label *labels=HhPack_Ptr(base+0x11e08);
    const Choice *choices=HhPack_Ptr(base+0x11ef8);
    int lang=port_pal_language();
    int alpha=this->titleAlpha[FS_TITLE_CUR];
    static const u32 offsets[]={0x117c0,0x11380,0x11540,0x118c0,0x11740};
    static const int counts[]={4,6,6,4,2};
    int wideTarget=lang==1 || lang==3;
    for (j=0;j<5;j++) {
        const Vtx *group=HhPack_Ptr(base+offsets[j]);
        if (j==1 && wideTarget) {
            Vtx *expanded=GRAPH_ALLOC(this->state.gfxCtx,24*sizeof(Vtx));
            for (i=0;i<24;i++) expanded[i]=group[i];
            for (i=9;i<=11;i+=2) {
                expanded[i].v.ob[0]+=80;
                expanded[i].v.tc[0]=144*32;
            }
            group=expanded;
        }
        gSPVertex(POLY_OPA_DISP++,group,counts[j]*4,0);
        for (i=0;i<counts[j];i++) {
            const void *tex;
            int w,h,selected=0,active=0;
            int r=255,g=255,b=255,env=0;
            if (j==0) {
                tex=(const void*)0x01021ad0;
                w=256; h=2; r=0;
            } else if (j==4) {
                tex=(const void*)0x01021bd0;
                w=96; h=16; r=g=b=i?30:55; env=i?0:40;
            } else {
                if (j==3) {
                    tex=(const void*)choices[i].tex;
                    w=choices[i].w; h=choices[i].h;
                    selected=lang==i;
                    active=sSelectedSetting==FS_SETTING_LANGUAGE;
                } else {
                    const Label *label=&labels[(j-1)*6+i];
                    tex=(const void*)label->tex[lang];
                    w=(j==1 && i==2 && wideTarget) ? 144 : label->w; h=label->h;
                    if (j==2) {
                        selected=i<4 ? i==gSaveContext.options.audioSetting : i-4==gSaveContext.options.zTargetSetting;
                        active=sSelectedSetting==(i<4?FS_SETTING_AUDIO:FS_SETTING_ZTARGET);
                    }
                }
                if (j!=1 && !selected) r=g=b=120;
                if (selected && active) { r=sCursorPrimRed; g=sCursorPrimGreen; b=sCursorPrimBlue; }
                if (j==1 && i==5 && gSaveContext.options.audioSetting!=SAVE_AUDIO_SURROUND) continue;
            }
            gDPPipeSync(POLY_OPA_DISP++);
            gDPSetCombineLERP(POLY_OPA_DISP++,PRIMITIVE,ENVIRONMENT,TEXEL0,ENVIRONMENT,TEXEL0,0,PRIMITIVE,0,
                             PRIMITIVE,ENVIRONMENT,TEXEL0,ENVIRONMENT,TEXEL0,0,PRIMITIVE,0);
            gDPSetPrimColor(POLY_OPA_DISP++,0,0,r,g,b,alpha);
            gDPSetEnvColor(POLY_OPA_DISP++,env,env,env,255);
            if(j==1 && i==5) {
                gDPLoadTextureBlock(POLY_OPA_DISP++,tex,G_IM_FMT_I,G_IM_SIZ_8b,w,h,0,0,0,0,0,0,0);
            } else {
                gDPLoadTextureBlock_4b(POLY_OPA_DISP++,tex,G_IM_FMT_IA,w,h,0,0,0,0,0,0,0);
            }
            vtx=i*4;
            gSP1Quadrangle(POLY_OPA_DISP++,vtx,vtx+2,vtx+3,vtx+1,0);
        }
    }
}

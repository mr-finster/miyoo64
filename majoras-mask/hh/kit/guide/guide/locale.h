#ifndef GUIDE_LOCALE_H
#define GUIDE_LOCALE_H
/* Optional overlays: ID, chapter, title, stage, location, description, intro, hint.
 * Empty fields leave the base text intact. IDs, category, order and flags never change. */
static void guide_apply_locale(Guide *g,const char *tsv,int language) {
    static const char *const suffix[]={"en","de","fr","es"};
    char path[1024],line[4096],*parts[8];const char *slash=strrchr(tsv,'/');struct stat st;
    if(language==MIYOO_DE || language<MIYOO_EN || language>MIYOO_ES || !slash)return;
    if(snprintf(path,sizeof path,"%.*s/translations-%s.tsv",(int)(slash-tsv),tsv,suffix[language])>=(int)sizeof path || lstat(path,&st) || !S_ISREG(st.st_mode))return;
    FILE *f=fopen(path,"rb"); if(!f)return; unsigned char seen[GUIDE_MAX]={0};
    while(fgets(line,sizeof line,f)) {
        if(!strchr(line,'\n')&&!feof(f)){int c;while((c=fgetc(f))!='\n'&&c!=EOF){}continue;}
        line[strcspn(line,"\r\n")]=0;if(!*line||line[0]=='#')continue;
        char *q=line;int i;
        for(i=0;i<8;i++){parts[i]=q;if(i<7){q=strchr(q,'\t');if(!q)break;*q++=0;}}
        if(i!=8||strchr(parts[7],'\t'))continue;
        size_t k;for(k=0;k<g->count;k++)if(!strcmp(g->entries[k].id,parts[0]))break;
        if(k==g->count||seen[k])continue;
        Entry *e=&g->entries[k];
        if(strlen(parts[1])>=sizeof e->chapter||strlen(parts[2])>=sizeof e->title||strlen(parts[3])>=sizeof e->stage||strlen(parts[4])>=sizeof e->location||strlen(parts[5])>=sizeof e->description||strlen(parts[6])>=512||strlen(parts[7])>=512)continue;
        seen[k]=1;
        if(*parts[1])strcpy(e->chapter,parts[1]);
        if(*parts[2])strcpy(e->title,parts[2]);
        if(*parts[3])strcpy(e->stage,parts[3]);
        if(*parts[4])strcpy(e->location,parts[4]);
        if(*parts[5])strcpy(e->description,parts[5]);
#ifdef GUIDE_HOST_HINTS
        Hint *hint=NULL;for(size_t j=0;j<hint_count;j++)if(!strcmp(hints[j].id,e->id)){hint=&hints[j];break;}
        if(!hint && *parts[6] && *parts[7] && hint_count<GUIDE_MAX){hint=&hints[hint_count++];memset(hint,0,sizeof *hint);strcpy(hint->id,e->id);}
        if(hint){if(*parts[6])strcpy(hint->intro,parts[6]);if(*parts[7])strcpy(hint->hint,parts[7]);}
#endif
    }
    fclose(f);
}
#endif

#define _POSIX_C_SOURCE 200809L
#include "guide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>

static int valid(const char *s) { return *s && strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.")==strlen(s); }
static int split(char *s, char **v, int n) { int i; for(i=0;i<n;i++){ v[i]=s; if(i<n-1){s=strchr(s,'\t'); if(!s)return 0; *s++=0;} } return !strchr(s,'\t'); }
static int copy(char *dst,size_t n,const char *s) { if(strlen(s)>=n)return 0; strcpy(dst,s); return 1; }
Guide *guide_load_new(const char *path) {
 FILE *f=fopen(path,"r"); char *line=NULL,*v[12]; size_t cap=0; ssize_t n; Guide *tmp=calloc(1,sizeof *tmp); int ok=0;
 if(!tmp){if(f)fclose(f);return NULL;}
 if(!f){free(tmp);return NULL;}
 n=getline(&line,&cap,f); if(n<0)goto done; line[strcspn(line,"\r\n")]=0;
 if(!split(line,v,2)||!valid(v[0])||!valid(v[1])||!copy(tmp->game,sizeof tmp->game,v[0])||!copy(tmp->guide,sizeof tmp->guide,v[1]))goto done;
 while((n=getline(&line,&cap,f))>=0){ Entry *e; size_t i; line[strcspn(line,"\r\n")]=0; if(!*line||*line=='#')continue; if(tmp->count==GUIDE_MAX)goto done; { int tabs=0; char *q; for(q=line;*q;q++) if(*q=='\t') tabs++; if(tabs!=6 && tabs!=11)goto done; if(!split(line,v,tabs+1)||!valid(v[0]))goto done; if(tabs==6) v[7]=NULL; } e=&tmp->entries[tmp->count];
 for(i=0;i<tmp->count;i++)if(!strcmp(tmp->entries[i].id,v[0]))goto done;
 if(!copy(e->id,sizeof e->id,v[0])||!copy(e->chapter,sizeof e->chapter,v[1])||!copy(e->category,sizeof e->category,v[2])||!copy(e->title,sizeof e->title,v[3])||!copy(e->location,sizeof e->location,v[4])||!copy(e->description,sizeof e->description,v[5])||!copy(e->flags,sizeof e->flags,v[6]))goto done;
 if(v[7]) { if(!copy(e->stage,sizeof e->stage,v[8])||!copy(e->source,sizeof e->source,v[10]))goto done; e->phase=atoi(v[7]); e->route_order=atoi(v[9]); e->source_index=atoi(v[11]); } tmp->count++;
 } if(ferror(f)||!tmp->count)goto done; ok=1;
 done: free(line); fclose(f); if(!ok){free(tmp);return NULL;} return tmp;
}
int guide_load(Guide *g,const char *path) {
 Guide *tmp=guide_load_new(path); if(!tmp)return -1; *g=*tmp; free(tmp); return 0;
}
int guide_visible(const Guide *g,size_t i){const Entry *e=&g->entries[i]; const char *p; size_t n; if(g->open_only==1&&(e->checked||e->auto_done))return 0; if(g->open_only==2&&!(e->checked||e->auto_done))return 0; if(g->exclusive_group){if(g->exclusive_group>GUIDE_GROUP_MAX || !(e->groups&(1u<<(g->exclusive_group-1))))return 0; if((!strcmp(g->groups[g->exclusive_group-1].id,"method_auto") || !strcmp(g->groups[g->exclusive_group-1].id,"method_manual")) && (e->groups & g->hidden_groups & ~(1u<<(g->exclusive_group-1))))return 0;}else if(e->groups&g->hidden_groups)return 0; if(*g->filter_category&&strcmp(g->filter_category,e->category))return 0; if(!*g->filter_flag)return 1; n=strlen(g->filter_flag); p=e->flags; while(*p){const char *end=strchr(p,','); size_t len=end?(size_t)(end-p):strlen(p); if(len==n&&!strncmp(p,g->filter_flag,n))return 1; if(!end)break; p=end+1;} return 0;}
int guide_load_groups(Guide *g,const char *path){
 static const char *legacy[]={"merlow","shop","koopa_koot","quizmo"};
 unsigned masks[GUIDE_MAX]={0}; GuideGroup groups[GUIDE_GROUP_MAX]={0}; unsigned count=0; char *line=NULL,*fields[3]; size_t cap=0; ssize_t n; FILE *f=fopen(path,"r"); int ok=1,defined=0;
 if(!f)return errno==ENOENT?1:-1;
 /* Explicit definitions are read first; old Paper Mario files use a fixed legacy mapping. */
 while((n=getline(&line,&cap,f))>=0){line[strcspn(line,"\r\n")]=0;if(strncmp(line,"#group\t",7))continue;
  if(!split(line,fields,3)||!valid(fields[1])||!*fields[2]||strlen(fields[1])>=64||strlen(fields[2])>=128||count==GUIDE_GROUP_MAX){ok=0;break;}
  for(unsigned j=0;j<count;j++)if(!strcmp(groups[j].id,fields[1]))ok=0;
  if(!ok)break;
  strcpy(groups[count].id,fields[1]);strcpy(groups[count++].name,fields[2]);defined=1;
 }
 if(!defined && ok)for(unsigned j=0;j<4;j++){strcpy(groups[j].id,legacy[j]);strcpy(groups[j].name,legacy[j]);count++;}
 rewind(f);
 while(ok&&(n=getline(&line,&cap,f))>=0){ size_t i,j; line[strcspn(line,"\r\n")]=0; if(!*line||*line=='#')continue;
  if(!split(line,fields,2)){ok=0;break;} for(i=0;i<g->count;i++)if(!strcmp(g->entries[i].id,fields[0]))break;
  for(j=0;j<count;j++)if(!strcmp(fields[1],groups[j].id))break;
  if(i==g->count||j==count||(masks[i]&(1u<<j))){ok=0;break;} masks[i]|=1u<<j;
 }
 if(ferror(f))ok=0;
 free(line); fclose(f);if(!ok)return -1;
 memcpy(g->groups,groups,sizeof groups);g->group_count=count;
 for(size_t i=0;i<g->count;i++)g->entries[i].groups=masks[i];
 return 0;
}
/* Names for pre-G3.17 Paper Mario group files, which had IDs only. */
void guide_legacy_group_names(Guide *g,int language){
 static const char *ids[]={"merlow","shop","koopa_koot","quizmo"};
 static const char *names[4][4]={{"Merlow trades","Merlow-Tauschorden","Échanges Merlow","Canjes de Merlow"},{"Shop badges","Ladenorden","Badges en boutique","Insignias de tienda"},{"Koopa Koot favors","Mekoopalem-Aufträge","Services Koopa Koot","Favores de Koopa Koot"},{"Quizmo rewards","Quizmo-Belohnungen","Récompenses Quizmo","Premios de Quizmo"}};
 if(strcmp(g->game,"paper-mario-pal")||language<0||language>3)return;
 for(unsigned i=0;i<g->group_count;i++)for(unsigned j=0;j<4;j++)if(!strcmp(g->groups[i].id,ids[j])&&!strcmp(g->groups[i].name,ids[j]))strcpy(g->groups[i].name,names[j][language]);
}
void guide_move(Guide *g,int d){ size_t i=g->selected,n; if(!g->count)return; for(n=0;n<g->count;n++){i=d>0?(i+1)%g->count:(i+g->count-1)%g->count;if(guide_visible(g,i)){g->selected=i;return;}} }
void guide_set_filter(Guide *g,int open_only,const char *category,const char *flag){g->open_only=open_only; snprintf(g->filter_category,sizeof g->filter_category,"%s",category); snprintf(g->filter_flag,sizeof g->filter_flag,"%s",flag); if(!guide_visible(g,g->selected))guide_move(g,1);}
void guide_filter(Guide *g){guide_set_filter(g,!g->open_only,"","");}
void guide_toggle(Guide *g){if(!g->count||!guide_visible(g,g->selected))return;g->entries[g->selected].checked=!g->entries[g->selected].checked;if(!guide_visible(g,g->selected))guide_move(g,1);}
size_t guide_wrap(const char *s,size_t width){size_t i,last=0;if(!width)return 0;for(i=0;s[i]&&i<width&&s[i]!='\n';i++)if(s[i]==' ')last=i; if(s[i]&&s[i]!='\n'&&last)return last;return i;}
int progress_save(const Guide *g,const char *path){char *tmp=malloc(strlen(path)+12); int fd,ok=0; FILE *f; size_t i; if(!tmp)return -1; sprintf(tmp,"%s.tmpXXXXXX",path); fd=mkstemp(tmp); if(fd<0){free(tmp);return -1;} f=fdopen(fd,"w"); if(!f){close(fd);unlink(tmp);free(tmp);return -1;} if(fprintf(f,"GUIDE1\t%s\t%s\nselected\t%s\n",g->game,g->guide,g->entries[g->selected].id)<0)goto done; for(i=0;i<g->count;i++)if(g->entries[i].checked&&fprintf(f,"checked\t%s\n",g->entries[i].id)<0)goto done; if(fflush(f)||fsync(fd))goto done; ok=1; done: if(fclose(f))ok=0; if(ok&&rename(tmp,path))ok=0; if(!ok)unlink(tmp); free(tmp); return ok?0:-1;}
/* Single writer on the device. Reserve a fresh name even on FAT (no hard links). */
int progress_archive(const char *path,const char *reason) {
    char backup[1300];
    struct stat st;
    if(lstat(path,&st))return errno==ENOENT?0:-1;
    if(!S_ISREG(st.st_mode))return -1;
    int n=snprintf(backup,sizeof backup,"%s.%s.XXXXXX",path,reason);
    if(n<0 || n>=(int)sizeof backup)return -1;
    int fd=mkstemp(backup);
    if(fd<0)return -1;
    if(close(fd) || rename(path,backup)){unlink(backup);return -1;}
    return 0;
}

/* 1 missing, -1 I/O error (never replace), -2 malformed, 0 loaded. */
int progress_load(Guide *g,const char *path) {
    struct stat st;
    if(lstat(path,&st))return errno==ENOENT?1:-1;
    if(!S_ISREG(st.st_mode))return -1;
    FILE *f=fopen(path,"r");
    if(!f)return -1;
    char *line=NULL,*v[3];
    size_t cap=0;
    ssize_t n;
    int checked[GUIDE_MAX]={0},selected=-1,seen=0,header=0,ok=0;
    while((n=getline(&line,&cap,f))>=0){
        if(!n || line[n-1]!='\n' || memchr(line,0,n))goto done;
        line[--n]=0;
        if(n && line[n-1]=='\r')line[--n]=0;
        if(!header){
            if(!split(line,v,3) || strcmp(v[0],"GUIDE1") ||
               strcmp(v[1],g->game) || strcmp(v[2],g->guide))goto done;
            header=1;
            continue;
        }
        if(!split(line,v,2) || !valid(v[1]))goto done;
        int selection=!strcmp(v[0],"selected");
        if(selection ? seen++ : strcmp(v[0],"checked"))goto done;
        /* Ignore removed IDs when the guide itself has changed. */
        for(size_t i=0;i<g->count;i++)if(!strcmp(g->entries[i].id,v[1])){
            if(selection)selected=(int)i;
            else checked[i]=1;
        }
    }
    ok=seen && feof(f);
done:
    free(line);
    int failed=ferror(f) || (!feof(f) && n<0);
    if(fclose(f) || failed)return -1;
    if(!ok)return -2;
    for(size_t i=0;i<g->count;i++)g->entries[i].checked=checked[i];
    if(selected>=0)g->selected=(size_t)selected;
    return 0;
}

#ifndef GUIDE_SETTINGS_H
#define GUIDE_SETTINGS_H
#include <errno.h>
#include <ctype.h>
#include <unistd.h>
typedef struct { char id[64]; unsigned hidden,open,exclusive,seen; } GuideSetting;
typedef struct { GuideSetting values[32]; size_t count; } GuideSettings;
static int guide_settings_id(const char *s) { return *s && strlen(s)<64 && strspn(s,"abcdefghijklmnopqrstuvwxyz0123456789-_")==strlen(s); }
static int guide_settings_read(const char *path,GuideSettings *prefs) {
 char line[256]; struct stat st; memset(prefs,0,sizeof *prefs);
 if(lstat(path,&st))return errno==ENOENT?1:-1;
 if(!S_ISREG(st.st_mode)||st.st_size<0||st.st_size>65536)return -1;
 FILE*f=fopen(path,"rb");if(!f)return -1; GuideSetting*cur=NULL;int valid=1;
 while(fgets(line,sizeof line,f)) {
  if(!strchr(line,'\n')&&!feof(f)){valid=0;break;} line[strcspn(line,"\r\n")]=0; if(!*line)continue;
  if(!strncmp(line,"#exclusive=",11)) {if(!cur||(cur->seen&4)||!isdigit((unsigned char)line[11])){valid=0;break;}{char *end;unsigned long v=strtoul(line+11,&end,10);if(*end||v>31){valid=0;break;}cur->exclusive=(unsigned)v;}cur->seen|=4;continue;}
  if(line[0]=='#')continue;
  if(line[0]=='['){size_t len=strlen(line); if(len<3||line[len-1]!=']'||prefs->count==32){valid=0;break;}line[len-1]=0;
   if(!guide_settings_id(line+1)){valid=0;break;}for(size_t i=0;i<prefs->count;i++)if(!strcmp(prefs->values[i].id,line+1)){valid=0;break;}if(!valid)break;
   cur=&prefs->values[prefs->count++];strcpy(cur->id,line+1);
  } else if(cur && !strncmp(line,"open=",5) && !(cur->seen&1) && (line[5]=='0'||line[5]=='1') && !line[6]) {cur->open=(unsigned)(line[5]-'0');cur->seen|=1;}
  else if(cur && !strncmp(line,"hidden=",7) && !(cur->seen&2)) {char*end;unsigned long v=strtoul(line+7,&end,10);if(end==line+7||*end||v>2147483647UL){valid=0;break;}cur->hidden=(unsigned)v;cur->seen|=2;}
  else if(cur && !strncmp(line,"exclusive=",10) && !(cur->seen&4) && isdigit((unsigned char)line[10])) {char *end;unsigned long v=strtoul(line+10,&end,10);if(*end||v>31){valid=0;break;}cur->exclusive=(unsigned)v;cur->seen|=4;}
  else {valid=0;break;}
 }
 if(ferror(f))valid=0;
 if(fclose(f))valid=0;
 for(size_t i=0;i<prefs->count;i++)if((prefs->values[i].seen&3)!=3)valid=0;
 if(!valid){memset(prefs,0,sizeof *prefs);return -1;}return 0;
}
static void guide_settings_load(const char *path,const char *id,unsigned *hidden,int *open,unsigned *exclusive) {
 GuideSettings prefs;*hidden=0;*open=0;*exclusive=0;if(guide_settings_read(path,&prefs)<0)return;
 for(size_t i=0;i<prefs.count;i++)if(!strcmp(prefs.values[i].id,id)){*hidden=prefs.values[i].hidden;*open=(int)prefs.values[i].open;*exclusive=prefs.values[i].exclusive;break;}
}
static int guide_settings_save(const char *path,const char *id,unsigned hidden,int open,unsigned exclusive) {
 GuideSettings prefs;if(!guide_settings_id(id)||hidden>2147483647UL||exclusive>31||guide_settings_read(path,&prefs)<0)return -1;size_t i;
 for(i=0;i<prefs.count;i++)if(!strcmp(prefs.values[i].id,id))break;
 if(i<prefs.count && prefs.values[i].hidden==hidden && prefs.values[i].open==!!open && prefs.values[i].exclusive==exclusive)return 0;
 if(i==prefs.count && !hidden && !open && !exclusive)return 0;
 if(i==prefs.count){if(i==32)return -1;strcpy(prefs.values[i].id,id);prefs.count++;}
 prefs.values[i].hidden=hidden;prefs.values[i].open=open?1:0;prefs.values[i].exclusive=exclusive;
 char tmp[1024];if(snprintf(tmp,sizeof tmp,"%s.tmpXXXXXX",path)>=(int)sizeof tmp)return -1;int fd=mkstemp(tmp);if(fd<0)return -1;FILE*f=fdopen(fd,"w");if(!f){close(fd);unlink(tmp);return -1;}int ok=1;
 for(i=0;i<prefs.count;i++)if(fprintf(f,"[%s]\nopen=%u\nhidden=%u\n#exclusive=%u\n",prefs.values[i].id,prefs.values[i].open,prefs.values[i].hidden,prefs.values[i].exclusive)<0)ok=0;
 if(fflush(f)||fsync(fd))ok=0;
 if(fclose(f))ok=0;
 if(ok&&rename(tmp,path))ok=0;
 if(!ok)unlink(tmp);
 return ok?0:-1;
}
#endif

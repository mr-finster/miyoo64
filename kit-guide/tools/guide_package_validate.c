#define _POSIX_C_SOURCE 200809L
#include "../guide/guide.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <sys/stat.h>

static int utf8(const unsigned char *s){
 while(*s){unsigned c=*s++,n,min,v;if(c<0x80)continue;if(c>=0xc2&&c<=0xdf){n=1;min=0x80;v=c&31;}else if(c>=0xe0&&c<=0xef){n=2;min=0x800;v=c&15;}else if(c>=0xf0&&c<=0xf4){n=3;min=0x10000;v=c&7;}else return 0;while(n--){if((*s&0xc0)!=0x80)return 0;v=(v<<6)|(*s++&63);}if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return 0;}return 1;
}
static int token(const char *s){return *s&&strspn(s,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-")==strlen(s);}
static int split(char *s,char **v,int max){int n=0;while(n<max){v[n++]=s;s=strchr(s,'\t');if(!s)return n;*s++=0;}return -1;}
static int line(FILE *f,char **s,size_t *cap){ssize_t n=getline(s,cap,f);if(n<0)return ferror(f)?-1:0;if(n>8192||memchr(*s,0,(size_t)n)||!utf8((unsigned char*)*s))return -1;while(n&&((*s)[n-1]=='\n'||(*s)[n-1]=='\r'))(*s)[--n]=0;return 1;}
static FILE *openfile(const char *root,const char *name,int required){char p[512];struct stat st;snprintf(p,sizeof p,"%s/%s",root,name);if(lstat(p,&st)){if(errno==ENOENT&&!required)return NULL;return (FILE*)-1;}if(!S_ISREG(st.st_mode))return (FILE*)-1;{FILE *f=fopen(p,"rb");return f?f:(FILE*)-1;}}
static int entry(const Guide *g,const char *id){size_t i;for(i=0;i<g->count;i++)if(!strcmp(id,g->entries[i].id))return (int)i;return -1;}
static int manifest(const char *root,const char *id){
 static const char *keys[]={"id","name","auto","name_de","name_en","name_fr","name_es"};unsigned seen=0;FILE *f=openfile(root,"manifest.ini",1);char *s=NULL;size_t cap=0;int r,ok=1;if(f==(FILE*)-1||!f)return 0;
 while((r=line(f,&s,&cap))>0){char *p;size_t i;if(!*s||*s=='#')continue;p=strchr(s,'=');if(!p){ok=0;break;}*p++=0;for(i=0;i<7;i++)if(!strcmp(s,keys[i]))break;if(i==7||(seen&(1u<<i))){ok=0;break;}seen|=1u<<i;if(i==0&&strcmp(p,id))ok=0;if(i==2&&strcmp(p,"none")&&strcmp(p,"paper-mario-pal-v1"))ok=0;if(i==1||i>=3){const unsigned char *q=(unsigned char*)p;if(!*p||strlen(p)>=128)ok=0;while(*q){if(*q<32||*q==127)ok=0;q++;}}if(!ok)break;}
 if(r<0||(seen&3)!=3)ok=0;
 free(s);fclose(f);return ok;
}
static int base(const char *root,const char *port,Guide **result){
 static const size_t limits[]={64,128,128,128,512,512,128,32,256,32,256,32};char path[512],*s=NULL,*v[13];size_t cap=0,i;int r,n,first=1,ok=1;FILE *f=openfile(root,"guide.tsv",1);Guide *g;
 if(f==(FILE*)-1||!f)return 0;
 while((r=line(f,&s,&cap))>0){if(first){first=0;n=split(s,v,13);if(n!=2||!token(v[0])||!token(v[1])||strlen(v[0])>=64||strlen(v[1])>=64||strcmp(v[0],port)){ok=0;break;}continue;}if(!*s||*s=='#')continue;n=split(s,v,13);if((n!=7&&n!=12)||!token(v[0])){ok=0;break;}for(i=0;i<(size_t)n;i++)if(strlen(v[i])>=limits[i])ok=0;if(!ok)break;}
 if(r<0||first)ok=0;
 free(s);fclose(f);if(!ok)return 0;
 snprintf(path,sizeof path,"%s/guide.tsv",root);g=guide_load_new(path);if(!g)return 0;*result=g;return 1;
}
static int optional(const char *root,const char *name,const Guide *g,int type){
 FILE *f=openfile(root,name,0);char *s=NULL,*v[10];size_t cap=0,i;int r,n,ok=1;unsigned char seen[GUIDE_MAX]={0};char **keys=NULL;size_t keycount=0;
 if(!f)return 1;
 if(f==(FILE*)-1)return 0;
 while((r=line(f,&s,&cap))>0){int idx;if(type!=0&&type!=3&&(!*s||*s=='#'))continue;n=split(s,v,10);
  if(type==0){if(n!=3||(idx=entry(g,v[0]))<0||seen[idx]++||!*v[1]||!*v[2]||strlen(v[1])>=512||strlen(v[2])>=512){ok=0;break;}}
  else if(type==1){if(n!=2){ok=0;break;}}
  else if(type==2){static const size_t lim[]={64,128,128,256,512,512,512,512};int any=0;if(n!=8||(idx=entry(g,v[0]))<0||seen[idx]++){ok=0;break;}for(i=0;i<8;i++){if(strlen(v[i])>=lim[i])ok=0;if(i&&*v[i])any=1;}if(!ok||!any){ok=0;break;}}
  else {const char *image;int found=0;if(n!=2){ok=0;break;}if(*v[0]=='@'){for(i=0;i<g->count;i++)if(!strcmp(v[0]+1,g->entries[i].category))found=1;}else found=entry(g,*v[0]=='!'?v[0]+1:v[0])>=0;image=v[1];if(!strncmp(image,"private/",8))image+=8;if(!*image||strspn(image,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=strlen(image))found=0;for(i=0;i<keycount;i++)if(!strcmp(keys[i],v[0]))found=0;if(!found||keycount>=1536){ok=0;break;}{char **a=realloc(keys,(keycount+1)*sizeof *keys);if(!a){ok=0;break;}keys=a;keys[keycount]=strdup(v[0]);if(!keys[keycount]){ok=0;break;}keycount++;}}
 }
 if(r<0)ok=0;
 for(i=0;i<keycount;i++)free(keys[i]);
 free(keys);free(s);fclose(f);
 if(ok&&type==1){char path[512];snprintf(path,sizeof path,"%s/%s",root,name);if(guide_load_groups((Guide*)g,path))ok=0;}
 return ok;
}
int guide_package_validate(const char *root,const char *id,const char *port){Guide *g=NULL;int ok;if(!manifest(root,id)||!base(root,port,&g))return 0;ok=optional(root,"hints.tsv",g,0)&&optional(root,"groups.tsv",g,1)&&optional(root,"translations-en.tsv",g,2)&&optional(root,"translations-fr.tsv",g,2)&&optional(root,"translations-es.tsv",g,2)&&optional(root,"images/map.tsv",g,3);free(g);return ok;}

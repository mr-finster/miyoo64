#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include "oot_image_adapter.h"
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
/* A replaced guide-directory symlink must not redirect converter writes. */
static int image_parent_safe(const OotImageAdapter *a) {
 char parent[4096], resolved_parent[4096], resolved_root[4096], output[4096];
 struct stat st;
 if (!a->root || lstat(a->root,&st) || !S_ISDIR(st.st_mode) || !realpath(a->root,resolved_root) ||
     snprintf(parent,sizeof parent,"%s",a->root)>=(int)sizeof parent ||
     snprintf(output,sizeof output,"%s/images",parent)>=(int)sizeof output ||
     strcmp(output,a->output) || !realpath(parent,resolved_parent)) return 0;
 return !strcmp(resolved_root,resolved_parent);
}
#include "../../../tools/guide-converter/image_valid.h"
extern int port_guide_find_rom(char *, size_t);
int oot_image_action(void *context){
 OotImageAdapter *a=context;struct stat st;int status;pid_t pid,got; char rom_path[512]; const char *rom;
 if(!a||!a->converter||!a->output||!a->root)return 5;
 if(!image_parent_safe(a))return 6;
 if(!lstat(a->output,&st)){
  if(!S_ISDIR(st.st_mode))return 6;
  const char *names[]={"heart-tile.bmp","skulltula-tile.bmp","world-map.bmp"};char path[4096];int all=1;
  for(int i=0;i<3;i++){
   if(snprintf(path,sizeof path,"%s/%s",a->output,names[i])>=(int)sizeof path)return 6;
   if(lstat(path,&st)){if(errno!=ENOENT)return 6;all=0;continue;}
   if(!S_ISREG(st.st_mode))return 6;
   if(!image_valid(path,i==2?216:192))all=0;
  }
  if(all)return 1;
 }else if(errno!=ENOENT)return 6;
 rom=a->rom;
 if(!rom || !*rom){int result=port_guide_find_rom(rom_path,sizeof rom_path);if(result<0)return 3;if(!result)return 2;rom=rom_path;}
 if(access(rom,R_OK))return 2;
 if(lstat(a->converter,&st)||!S_ISREG(st.st_mode)||access(a->converter,X_OK))return 5;
 if(!image_parent_safe(a))return 6;
 if(lstat(a->output,&st)){if(errno!=ENOENT||mkdir(a->output,0700)||lstat(a->output,&st))return 6;}if(!S_ISDIR(st.st_mode))return 6;
 pid=fork();if(pid==0){execl(a->converter,a->converter,rom,a->output,(char*)0);_exit(127);}if(pid<0)return 6;
 do{got=waitpid(pid,&status,0);}while(got<0&&errno==EINTR);
 if(got!=pid||!WIFEXITED(status))return 6;
 switch(WEXITSTATUS(status)){case 0:return 0;case 10:return 1;case 2:return 2;case 3:return 3;case 4:return 4;case 127:return 5;default:return 6;}
}

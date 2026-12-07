#define _POSIX_C_SOURCE 200809L
#include "oot_image_adapter.h"
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
int oot_image_action(void *context){
 OotImageAdapter *a=context;struct stat st;int status;pid_t pid,got;
 if(!a||!a->converter||!a->rom||!a->output||!a->installer||!a->root||!a->ca)return 5;
 if(!lstat(a->output,&st) && S_ISDIR(st.st_mode)){
  const char *names[]={"heart-tile.bmp","skulltula-tile.bmp","world-map.bmp"};char path[4096];int all=1;
  for(int i=0;i<3;i++)if(snprintf(path,sizeof path,"%s/%s",a->output,names[i])>=(int)sizeof path||lstat(path,&st)||!S_ISREG(st.st_mode)){all=0;break;}
  if(all)return 1;
 }
 if(access(a->rom,R_OK))return 2;
 pid=fork();if(pid==0){execlp("sh","sh",a->installer,a->root,a->ca,"install","ocarina-of-time-pal",(char*)0);_exit(127);}if(pid<0)return 5;
 do{got=waitpid(pid,&status,0);}while(got<0&&errno==EINTR);
 if(got!=pid||!WIFEXITED(status)||WEXITSTATUS(status)!=0||lstat(a->converter,&st)||!S_ISREG(st.st_mode)||access(a->converter,X_OK))return 5;
 if(lstat(a->output,&st)){if(errno!=ENOENT||mkdir(a->output,0700)||lstat(a->output,&st))return 6;}if(!S_ISDIR(st.st_mode))return 6;
 pid=fork();if(pid==0){execl(a->converter,a->converter,a->rom,a->output,(char*)0);_exit(127);}if(pid<0)return 6;
 do{got=waitpid(pid,&status,0);}while(got<0&&errno==EINTR);
 if(got!=pid||!WIFEXITED(status))return 6;
 switch(WEXITSTATUS(status)){case 0:return 0;case 10:return 1;case 2:return 2;case 3:return 3;case 4:return 4;case 127:return 5;default:return 6;}
}

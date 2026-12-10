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
/* The released converter preserves existing files, including corrupt ones.
 * Reject malformed output rather than reporting successful reuse. */
static int image_valid(const char *path, int width) {
 struct stat st; unsigned char h[54]; FILE *f;
 if(lstat(path,&st)||!S_ISREG(st.st_mode)||st.st_size!=54+width*128*4)return 0;
 f=fopen(path,"rb"); if(!f)return 0;
 int ok=fread(h,1,sizeof h,f)==sizeof h; fclose(f);
 return ok && h[0]=='B' && h[1]=='M' && h[10]==54 && h[11]==0 && h[12]==0 && h[13]==0 &&
  h[14]==40 && h[15]==0 && h[16]==0 && h[17]==0 &&
  h[18]==(width&255) && h[19]==(width>>8) && h[20]==0 && h[21]==0 &&
  h[22]==128 && h[23]==0 && h[24]==0 && h[25]==0 && h[26]==1 && h[27]==0 &&
  h[28]==32 && h[29]==0 && h[30]==0 && h[31]==0 && h[32]==0 && h[33]==0;
}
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
   if(!image_valid(path,i==2?216:192))return 6;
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

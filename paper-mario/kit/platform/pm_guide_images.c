/* Paper Mario PAL: invoke the app-local, ROM-free image converter. */
#define _XOPEN_SOURCE 700
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern int port_known_rom(char *, uint32_t);
extern int port_find_rom(char *, uint32_t, char *, uint32_t);

static int run_converter(const char *rom,const char *images) {
 const char *exe="guide/tools/paper-mario-pal-image-converter";
 pid_t pid=fork();int status;pid_t got;
 if(pid==0){execl(exe,exe,"--offline","guide/content/guide_pal_badge_recipe.json",rom,images,(char *)0);_exit(127);}
 if(pid<0)return -1;
 do{got=waitpid(pid,&status,0);}while(got<0 && errno==EINTR);
 return got==pid && WIFEXITED(status)?WEXITSTATUS(status):-1;
}
int pm_guide_image_action(void *context) {
 char guide[PATH_MAX],images[PATH_MAX],expected[PATH_MAX],rom[512],why[256];struct stat st;int result;
 const char *exe="guide/tools/paper-mario-pal-image-converter";(void)context;
 if(lstat("guide",&st)||!S_ISDIR(st.st_mode)||!realpath("guide",guide))return 6;
 if(lstat("guide/tools",&st)||!S_ISDIR(st.st_mode))return 5;
 if(lstat("guide/content",&st)||!S_ISDIR(st.st_mode))return 6;
 if(lstat(exe,&st)||!S_ISREG(st.st_mode)||access(exe,X_OK))return 5;
 if(lstat("guide/images",&st)){if(errno!=ENOENT||mkdir("guide/images",0700)||lstat("guide/images",&st))return 6;}
 if(!S_ISDIR(st.st_mode)||!realpath("guide/images",images)||snprintf(expected,sizeof expected,"%s/images",guide)>=(int)sizeof expected||strcmp(images,expected))return 6;
 /* The converter checks existing images before opening the ROM. */
 result=run_converter("/nonexistent-paper-mario-rom",images);
 if(result==0||result==11)return 1;
 if(result!=2)return result==127?5:6;
 if(getenv("PM64_ROM") && *getenv("PM64_ROM")) {
  if(access(getenv("PM64_ROM"),R_OK))return 2;
  if(!port_find_rom(rom,sizeof rom,why,sizeof why))return 3;
 } else if(!port_known_rom(rom,sizeof rom) && !port_find_rom(rom,sizeof rom,why,sizeof why)) return 2;
 result=run_converter(rom,images);
 switch(result){case 0:return 0;case 11:return 1;case 2:return 2;case 3:return 2;case 4:case 5:case 8:case 9:case 10:return 3;case 127:return 5;default:return 6;}
}

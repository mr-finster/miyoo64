#pragma once
#include <stdio.h>
#include <sys/stat.h>
static int image_valid(const char *path, int width) {
 struct stat st; unsigned char h[54]; FILE *f;
 if(lstat(path,&st)||!S_ISREG(st.st_mode)||st.st_size!=54+width*128*4)return 0;
 f=fopen(path,"rb"); if(!f)return 0;
 int ok=fread(h,1,sizeof h,f)==sizeof h; fclose(f);
 unsigned size=54+width*128*4;
 return ok && h[2]==(size&255) && h[3]==((size>>8)&255) && h[4]==(size>>16) && !h[5] &&
  !h[34] && h[35]==(((size-54)>>8)&255) && h[36]==((size-54)>>16) && !h[37] && h[0]=='B' && h[1]=='M' && h[10]==54 && h[11]==0 && h[12]==0 && h[13]==0 &&
  h[14]==40 && h[15]==0 && h[16]==0 && h[17]==0 &&
  h[18]==(width&255) && h[19]==(width>>8) && h[20]==0 && h[21]==0 &&
  h[22]==128 && h[23]==0 && h[24]==0 && h[25]==0 && h[26]==1 && h[27]==0 &&
  h[28]==32 && h[29]==0 && h[30]==0 && h[31]==0 && h[32]==0 && h[33]==0;
}

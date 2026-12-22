#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#define HASH "f29d21e10f77c44d933f07ff6d0f593d4267925f1e6834ce55e239b6037549e7"
static uint32_t be(const unsigned char*p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
/* Normalize z64, v64 or n64 reads without creating a second ROM file. */
static int rom_order;
static int rom_read(FILE *f, long off, void *dst, size_t n) {
 long start=off & ~3L; size_t skip=(size_t)(off-start), len=(skip+n+3)&~(size_t)3;
 unsigned char *buf=malloc(len); if(!buf)return 0;
 if(fseek(f,start,SEEK_SET)||fread(buf,1,len,f)!=len){free(buf);return 0;}
 if(rom_order)for(size_t i=0;i<len;i+=4){unsigned char a=buf[i],b=buf[i+1],c=buf[i+2],d=buf[i+3];
  if(rom_order==1){buf[i]=b;buf[i+1]=a;buf[i+2]=d;buf[i+3]=c;}
  else{buf[i]=d;buf[i+1]=c;buf[i+2]=b;buf[i+3]=a;}}
 memcpy(dst,buf+skip,n);free(buf);return 1;
}
/* SHA-256 compression adapted from the MIT-licensed Paper Mario PAL converter.
 * Copyright (c) 2026 SunnyBoon; see ocarina-of-time/guide/LICENSE. */
static uint32_t ror32(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static void sha256_block(uint32_t h[8],const unsigned char b[64]){
 static const uint32_t k[64]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 uint32_t w[64],a,b0,c,d,e,f,g,z,t1,t2;unsigned i;
 for(i=0;i<16;i++)w[i]=((uint32_t)b[4*i]<<24)|((uint32_t)b[4*i+1]<<16)|((uint32_t)b[4*i+2]<<8)|b[4*i+3];
 for(;i<64;i++)w[i]=w[i-16]+(ror32(w[i-15],7)^ror32(w[i-15],18)^(w[i-15]>>3))+w[i-7]+(ror32(w[i-2],17)^ror32(w[i-2],19)^(w[i-2]>>10));
 a=h[0];b0=h[1];c=h[2];d=h[3];e=h[4];f=h[5];g=h[6];z=h[7];
 for(i=0;i<64;i++){t1=z+(ror32(e,6)^ror32(e,11)^ror32(e,25))+((e&f)^(~e&g))+k[i]+w[i];t2=(ror32(a,2)^ror32(a,13)^ror32(a,22))+((a&b0)^(a&c)^(b0&c));z=g;g=f;f=e;e=d+t1;d=c;c=b0;b0=a;a=t1+t2;}
 h[0]+=a;h[1]+=b0;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;
}
/* The canonical PAL input is exactly 32 MiB, a multiple of the SHA-256 block size.
 * Normalize in place and hash incrementally; never materialize another ROM. */
static int verify(const char *p) {
 uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 unsigned char chunk[65536],tail[64]={0}; char hex[65]; size_t n; uint64_t total=0;
 FILE *f=fopen(p,"rb"); if(!f)return 0;
 while((n=fread(chunk,1,sizeof chunk,f))>0) {
  if(n%64 || total+n>0x2000000u){fclose(f);return 0;}
  if(rom_order)for(size_t i=0;i<n;i+=4){unsigned char a=chunk[i],b=chunk[i+1],c=chunk[i+2],d=chunk[i+3];
   if(rom_order==1){chunk[i]=b;chunk[i+1]=a;chunk[i+2]=d;chunk[i+3]=c;}
   else{chunk[i]=d;chunk[i+1]=c;chunk[i+2]=b;chunk[i+3]=a;}}
  for(size_t i=0;i<n;i+=64)sha256_block(h,chunk+i);
  total+=n;
 }
 int ok=!ferror(f) && total==0x2000000u; if(fclose(f))ok=0; if(!ok)return 0;
 tail[0]=0x80; uint64_t bits=total*8; for(unsigned i=0;i<8;i++)tail[63-i]=(unsigned char)(bits>>(8*i));
 sha256_block(h,tail);
 for(unsigned i=0;i<8;i++)snprintf(hex+i*8,9,"%08x",h[i]);
 return !memcmp(hex,HASH,64);
}
static unsigned char *segment(FILE*f,int idx,size_t *size){unsigned char e[16],*src=0,*out=0;uint32_t a,b,c,d;size_t inlen,pos=16,o=0;if(!rom_read(f,0x7950+idx*16,e,16))return 0;a=be(e);b=be(e+4);c=be(e+8);d=be(e+12);if(b<a||b-a>8*1024*1024||c==0xffffffff)return 0;*size=b-a;inlen=d?d-c:*size;if((d&&d<c)||inlen>8*1024*1024)return 0;src=malloc(inlen);out=malloc(*size);if(!src||!out||!rom_read(f,c,src,inlen))goto fail;if(!d){memcpy(out,src,*size);free(src);return out;}if(inlen<16||memcmp(src,"Yaz0",4)||be(src+4)!=*size)goto fail;while(o<*size){if(pos>=inlen)goto fail;unsigned code=src[pos++];for(int bit=0;bit<8&&o<*size;bit++,code<<=1){if(code&128){if(pos>=inlen)goto fail;out[o++]=src[pos++];}else{if(pos+2>inlen)goto fail;unsigned x=src[pos++],y=src[pos++],dist=((x&15)<<8|y)+1,len=x>>4;if(!len){if(pos>=inlen)goto fail;len=src[pos++]+18;}else len+=2;if(dist>o||len>*size-o)goto fail;while(len--){out[o]=out[o-dist];o++;}}}}free(src);return out;fail:free(src);free(out);return 0;}
static void le16(unsigned char*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void le32(unsigned char*p,unsigned n){le16(p,n);le16(p+2,n>>16);}
#include "image_valid.h"
static int bmp(const char *dir,const char *name,const unsigned char *rgba,int w,int h){
    char path[4096],tmp[4120];
    unsigned char head[54]={0};
    struct stat st;
    if(snprintf(path,sizeof path,"%s/%s",dir,name)>=(int)sizeof path)return 0;
    if(!lstat(path,&st)){
        if(!S_ISREG(st.st_mode))return 0;
        if(image_valid(path,w))return 2;
    }else if(errno!=ENOENT)return 0;
    snprintf(tmp,sizeof tmp,"%s.tmpXXXXXX",path);
    int fd=mkstemp(tmp);
    if(fd<0)return 0;
    FILE *f=fdopen(fd,"wb");
    if(!f){close(fd);unlink(tmp);return 0;}
    head[0]='B';head[1]='M';le32(head+2,54+w*h*4);le32(head+10,54);le32(head+14,40);le32(head+18,w);le32(head+22,h);le16(head+26,1);le16(head+28,32);le32(head+34,w*h*4);int ok=fwrite(head,1,54,f)==54;for(int y=h-1;y>=0&&ok;y--)for(int x=0;x<w;x++){const unsigned char*p=rgba+(y*w+x)*4;unsigned char q[]={p[2],p[1],p[0],p[3]};if(fwrite(q,1,4,f)!=4){ok=0;break;}}
    if(fflush(f) || fsync(fd))ok=0;
    if(fclose(f))ok=0;
    if(!ok || !image_valid(tmp,w) || rename(tmp,path)){unlink(tmp);return 0;}
    return 1;
}
/* Scale the ROM's 24x24 RGBA icon 4x, alpha-composited on the guide background. */
static unsigned char *make_tile(const unsigned char *src){
 const int w=192,h=128;unsigned char *d=malloc(w*h*4);if(!d)return NULL;
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  unsigned char *p=d+4*(y*w+x);int border=x<2||y<2||x>=w-2||y>=h-2;
  p[0]=border?52:20;p[1]=border?72:31;p[2]=border?94:48;p[3]=255;
  if(x>=48&&x<144&&y>=16&&y<112){const unsigned char *q=src+4*(((y-16)/4)*24+(x-48)/4);unsigned alpha=q[3];for(int c=0;c<3;c++)p[c]=(q[c]*alpha+p[c]*(255-alpha)+127)/255;}
 }return d;
}
int main(int argc,char**argv){if(argc!=3){fprintf(stderr,"usage: %s verified-pal.z64 new-output-directory\n",argv[0]);return 2;}struct stat st;if(lstat(argv[2],&st)||!S_ISDIR(st.st_mode)){fprintf(stderr,"output directory must exist and not be a symlink\n");return 1;}if(access(argv[1],R_OK)){fprintf(stderr,"ROM missing or unreadable\n");return 2;}FILE *probe=fopen(argv[1],"rb");unsigned char magic[4];if(!probe||fread(magic,1,4,probe)!=4){if(probe)fclose(probe);return 2;}fclose(probe);if(!memcmp(magic,"\x80\x37\x12\x40",4))rom_order=0;else if(!memcmp(magic,"\x37\x80\x40\x12",4))rom_order=1;else if(!memcmp(magic,"\x40\x12\x37\x80",4))rom_order=2;else return 3;int verified=verify(argv[1]);if(!verified){fprintf(stderr,"ROM SHA-256 mismatch\n");return 3;}FILE*f=fopen(argv[1],"rb");if(!f)return 2;size_t n,m;unsigned char*a=segment(f,8,&n),*b=segment(f,9,&m);fclose(f);if(!a||!b||n<0x7e00||m<0x6e00){fprintf(stderr,"invalid segments\n");free(a);free(b);return 1;}unsigned char*map=malloc(216*128*4);if(!map)return 1;for(int i=0;i<216*128;i++){unsigned c=(b[0x6c00+2*b[i]]<<8)|b[0x6c01+2*b[i]];map[4*i]=(((c>>11)&31)<<3)|((c>>11)&31)>>2;map[4*i+1]=(((c>>6)&31)<<3)|((c>>6)&31)>>2;map[4*i+2]=(((c>>1)&31)<<3)|((c>>1)&31)>>2;map[4*i+3]=(c&1)?255:0;}unsigned char *heart=make_tile(a+0x7500),*skull=make_tile(a+0x6300);if(!heart||!skull){free(heart);free(skull);free(a);free(b);free(map);return 1;}int result[3];result[0]=bmp(argv[2],"heart-tile.bmp",heart,192,128);result[1]=bmp(argv[2],"skulltula-tile.bmp",skull,192,128);result[2]=bmp(argv[2],"world-map.bmp",map,216,128);free(heart);free(skull);free(a);free(b);free(map);if(!result[0]||!result[1]||!result[2]){fprintf(stderr,"output failed or partial; valid images preserved\n");return 5;}if(result[0]==2&&result[1]==2&&result[2]==2){puts("all images already present");return 10;}puts("missing images created; valid images preserved");return 0;}

#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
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
static int verify(const char*p){
 int in[2],out[2],st;char b[80]={0};pid_t pid;FILE *f;unsigned char chunk[65536];size_t n;int ok=1;
 if(pipe(in))return 0;if(pipe(out)){close(in[0]);close(in[1]);return 0;}
 pid=fork();if(pid==0){dup2(in[0],0);dup2(out[1],1);close(in[0]);close(in[1]);close(out[0]);close(out[1]);execlp("sha256sum","sha256sum","-",(char*)0);_exit(127);}
 close(in[0]);close(out[1]);if(pid<0){close(in[1]);close(out[0]);return 0;}
 f=fopen(p,"rb");struct sigaction old,ign;memset(&ign,0,sizeof ign);ign.sa_handler=SIG_IGN;sigaction(SIGPIPE,&ign,&old);
 if(!f)ok=0;else {long off=0;while((n=fread(chunk,1,sizeof chunk,f))>0){
  if(n%4){ok=0;break;}if(rom_order)for(size_t i=0;i<n;i+=4){unsigned char a=chunk[i],b0=chunk[i+1],c=chunk[i+2],d=chunk[i+3];if(rom_order==1){chunk[i]=b0;chunk[i+1]=a;chunk[i+2]=d;chunk[i+3]=c;}else{chunk[i]=d;chunk[i+1]=c;chunk[i+2]=b0;chunk[i+3]=a;}}
  size_t sent=0;while(sent<n){ssize_t w=write(in[1],chunk+sent,n-sent);if(w<0&&errno==EINTR)continue;if(w<=0){ok=0;break;}sent+=(size_t)w;}if(!ok)break;off+=(long)n;
 }if(ferror(f)||off!=0x2000000L)ok=0;fclose(f);}
 close(in[1]);sigaction(SIGPIPE,&old,NULL);size_t got=0;while(got<64){ssize_t r=read(out[0],b+got,64-got);if(r<0&&errno==EINTR)continue;if(r<=0)break;got+=(size_t)r;}close(out[0]);
 while(waitpid(pid,&st,0)<0){if(errno!=EINTR)return 0;}if(WIFEXITED(st)&&WEXITSTATUS(st)==127)return -1;
 return ok&&got==64&&WIFEXITED(st)&&WEXITSTATUS(st)==0&&!memcmp(b,HASH,64);
}
static unsigned char *segment(FILE*f,int idx,size_t *size){unsigned char e[16],*src=0,*out=0;uint32_t a,b,c,d;size_t inlen,pos=16,o=0;if(!rom_read(f,0x7950+idx*16,e,16))return 0;a=be(e);b=be(e+4);c=be(e+8);d=be(e+12);if(b<a||b-a>8*1024*1024||c==0xffffffff)return 0;*size=b-a;inlen=d?d-c:*size;if((d&&d<c)||inlen>8*1024*1024)return 0;src=malloc(inlen);out=malloc(*size);if(!src||!out||!rom_read(f,c,src,inlen))goto fail;if(!d){memcpy(out,src,*size);free(src);return out;}if(inlen<16||memcmp(src,"Yaz0",4)||be(src+4)!=*size)goto fail;while(o<*size){if(pos>=inlen)goto fail;unsigned code=src[pos++];for(int bit=0;bit<8&&o<*size;bit++,code<<=1){if(code&128){if(pos>=inlen)goto fail;out[o++]=src[pos++];}else{if(pos+2>inlen)goto fail;unsigned x=src[pos++],y=src[pos++],dist=((x&15)<<8|y)+1,len=x>>4;if(!len){if(pos>=inlen)goto fail;len=src[pos++]+18;}else len+=2;if(dist>o||len>*size-o)goto fail;while(len--){out[o]=out[o-dist];o++;}}}}free(src);return out;fail:free(src);free(out);return 0;}
static void le16(unsigned char*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void le32(unsigned char*p,unsigned n){le16(p,n);le16(p+2,n>>16);}
static int bmp(const char*dir,const char*name,const unsigned char*rgba,int w,int h){char path[4096];unsigned char head[54]={0};if(snprintf(path,sizeof path,"%s/%s",dir,name)>=(int)sizeof path)return 0;int fd=open(path,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(fd<0){if(errno==EEXIST){struct stat st;if(!lstat(path,&st)&&S_ISREG(st.st_mode))return 2;}return 0;}FILE*f=fdopen(fd,"wb");if(!f){close(fd);unlink(path);return 0;}head[0]='B';head[1]='M';le32(head+2,54+w*h*4);le32(head+10,54);le32(head+14,40);le32(head+18,w);le32(head+22,h);le16(head+26,1);le16(head+28,32);le32(head+34,w*h*4);int ok=fwrite(head,1,54,f)==54;for(int y=h-1;y>=0&&ok;y--)for(int x=0;x<w;x++){const unsigned char*p=rgba+(y*w+x)*4;unsigned char q[]={p[2],p[1],p[0],p[3]};if(fwrite(q,1,4,f)!=4){ok=0;break;}}if(fclose(f))ok=0;if(!ok)unlink(path);return ok;}
/* Scale the ROM's 24x24 RGBA icon 4x, alpha-composited on the guide background. */
static unsigned char *make_tile(const unsigned char *src){
 const int w=192,h=128;unsigned char *d=malloc(w*h*4);if(!d)return NULL;
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  unsigned char *p=d+4*(y*w+x);int border=x<2||y<2||x>=w-2||y>=h-2;
  p[0]=border?52:20;p[1]=border?72:31;p[2]=border?94:48;p[3]=255;
  if(x>=48&&x<144&&y>=16&&y<112){const unsigned char *q=src+4*(((y-16)/4)*24+(x-48)/4);unsigned alpha=q[3];for(int c=0;c<3;c++)p[c]=(q[c]*alpha+p[c]*(255-alpha)+127)/255;}
 }return d;
}
int main(int argc,char**argv){if(argc!=3){fprintf(stderr,"usage: %s verified-pal.z64 new-output-directory\n",argv[0]);return 2;}struct stat st;if(lstat(argv[2],&st)||!S_ISDIR(st.st_mode)){fprintf(stderr,"output directory must exist and not be a symlink\n");return 1;}if(access(argv[1],R_OK)){fprintf(stderr,"ROM missing or unreadable\n");return 2;}FILE *probe=fopen(argv[1],"rb");unsigned char magic[4];if(!probe||fread(magic,1,4,probe)!=4){if(probe)fclose(probe);return 2;}fclose(probe);if(!memcmp(magic,"\x80\x37\x12\x40",4))rom_order=0;else if(!memcmp(magic,"\x37\x80\x40\x12",4))rom_order=1;else if(!memcmp(magic,"\x40\x12\x37\x80",4))rom_order=2;else return 3;int verified=verify(argv[1]);if(verified<0){fprintf(stderr,"sha256sum unavailable\n");return 4;}if(!verified){fprintf(stderr,"ROM SHA-256 mismatch\n");return 3;}FILE*f=fopen(argv[1],"rb");if(!f)return 2;size_t n,m;unsigned char*a=segment(f,8,&n),*b=segment(f,9,&m);fclose(f);if(!a||!b||n<0x7e00||m<0x6e00){fprintf(stderr,"invalid segments\n");free(a);free(b);return 1;}unsigned char*map=malloc(216*128*4);if(!map)return 1;for(int i=0;i<216*128;i++){unsigned c=(b[0x6c00+2*b[i]]<<8)|b[0x6c01+2*b[i]];map[4*i]=(((c>>11)&31)<<3)|((c>>11)&31)>>2;map[4*i+1]=(((c>>6)&31)<<3)|((c>>6)&31)>>2;map[4*i+2]=(((c>>1)&31)<<3)|((c>>1)&31)>>2;map[4*i+3]=(c&1)?255:0;}unsigned char *heart=make_tile(a+0x7500),*skull=make_tile(a+0x6300);if(!heart||!skull){free(heart);free(skull);free(a);free(b);free(map);return 1;}int result[3];result[0]=bmp(argv[2],"heart-tile.bmp",heart,192,128);result[1]=bmp(argv[2],"skulltula-tile.bmp",skull,192,128);result[2]=bmp(argv[2],"world-map.bmp",map,216,128);free(heart);free(skull);free(a);free(b);free(map);if(!result[0]||!result[1]||!result[2]){fprintf(stderr,"output failed or partial; existing files preserved\n");return 5;}if(result[0]==2&&result[1]==2&&result[2]==2){puts("all images already present");return 10;}puts("missing images created; existing files preserved");return 0;}

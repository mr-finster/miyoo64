/* Europe Rev 1. Read the verified mmap, never reopen the ROM or decode a PNG. */
#define _GNU_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Same SHA-256 helpers as the local Paper Mario PAL converter. */
#include "mm_image_sha.inc"
extern int HhYaz0(const unsigned char*,size_t,unsigned char*,size_t);
extern void port_log_always(const char*,...);
enum Format { IA8=1, RGBA16=2, RGBA32=4 };
typedef struct {
    const char *name;
    uint32_t offset, bytes;
    unsigned char w,h,scale,format,compressed;
    const char *sha;
} Symbol;
static const Symbol symbols[]={
#include "mm_images.inc"
};

static void le32(unsigned char *p,unsigned v){
    p[0]=v; p[1]=v>>8; p[2]=v>>16; p[3]=v>>24;
}
static int render(const Symbol *s,const unsigned char *pack,size_t size,
                  unsigned char *bmp,size_t length,unsigned char *raw){
    size_t bytes=s->w*s->h*s->format;
    if(s->offset>size || s->bytes>size-s->offset || bytes>4096)return 0;
    const unsigned char *src=pack+s->offset;
    if(s->compressed){
        if(!HhYaz0(src,s->bytes,raw,bytes))return 0;
        src=raw;
    }else if(bytes!=s->bytes)return 0;
    int w=s->w*s->scale,h=s->h*s->scale;
    memset(bmp,0,54);
    bmp[0]='B';bmp[1]='M';le32(bmp+2,length);bmp[10]=54;bmp[14]=40;
    le32(bmp+18,w);le32(bmp+22,h);bmp[26]=1;bmp[28]=24;le32(bmp+34,length-54);
    for(int y=0;y<s->h;y++){
        unsigned char *row=bmp+54+(h-1-y*s->scale)*3*w;
        for(int x=0;x<s->w;x++,src+=s->format){
            unsigned r,g,b,a;
            if(s->format==RGBA32){r=src[0];g=src[1];b=src[2];a=src[3];}
            else if(s->format==RGBA16){
                unsigned v=src[0]*256+src[1];
                r=(v>>11)*255/31; g=((v>>6)&31)*255/31; b=((v>>1)&31)*255/31;
                a=(v&1)*255;
            }else{r=g=b=(src[0]>>4)*17;a=(src[0]&15)*17;}
            /* BMP bottom-up BGR, alpha over the Guide's #141f30. */
            unsigned char *p=row+3*x*s->scale;
            for(int j=0;j<s->scale;j++){
                *p++=(b*a+48*(255-a)+127)/255;
                *p++=(g*a+31*(255-a)+127)/255;
                *p++=(r*a+20*(255-a)+127)/255;
            }
        }
        for(int j=1;j<s->scale;j++)memcpy(row-j*w*3,row,w*3);
    }
    return hash_matches(bmp,length,s->sha);
}

static int cached(int dir,const char *name,unsigned char *bmp,size_t length,const char *sha){
    struct stat st;
    if(fstatat(dir,name,&st,AT_SYMLINK_NOFOLLOW))return errno==ENOENT?0:-1;
    if(!S_ISREG(st.st_mode))return -1;
    if(st.st_size!=(off_t)length)return 0;
    int fd=openat(dir,name,O_RDONLY|O_NOFOLLOW);
    if(fd<0)return -1;
    size_t pos=0;
    while(pos<length){
        ssize_t got=read(fd,bmp+pos,length-pos);
        if(got<0 && errno==EINTR)continue;
        if(got<=0)break;
        pos+=got;
    }
    close(fd);
    return pos==length && hash_matches(bmp,length,sha);
}
static int commit(int dir,const char *name,const unsigned char *data,size_t length){
    /* Single process. A power loss may leave only this disposable temporary. */
    const char *tmp=".m31-symbol.tmp";
    unlinkat(dir,tmp,0);
    int fd=openat(dir,tmp,O_CREAT|O_EXCL|O_WRONLY|O_NOFOLLOW,0600);
    if(fd<0)return 0;
    size_t pos=0;
    while(pos<length){
        ssize_t n=write(fd,data+pos,length-pos);
        if(n<0 && errno==EINTR)continue;
        if(n<=0)break;
        pos+=n;
    }
    if(!close(fd) && pos==length && !renameat(dir,tmp,dir,name))return 1;
    unlinkat(dir,tmp,0);
    return 0;
}
static long long millis(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000LL+t.tv_nsec/1000000;
}
int mm_images_build(const unsigned char *pack,size_t size){
    long long start=millis();
    int parent=open("data",O_DIRECTORY|O_RDONLY|O_NOFOLLOW);
    if(parent<0)return 6;
    if(mkdirat(parent,"guide-images",0700) && errno!=EEXIST){close(parent);return 6;}
    int dir=openat(parent,"guide-images",O_DIRECTORY|O_RDONLY|O_NOFOLLOW);
    close(parent);
    if(dir<0)return 6;
    enum { CAP=54+200*130*3, WORK=CAP+4096 };
    unsigned char *bmp=malloc(WORK);
    if(!bmp){close(dir);return 6;}
    unsigned made=0,reused=0,failed=0;
    for(size_t i=0;i<sizeof symbols/sizeof *symbols;i++){
        const Symbol *s=&symbols[i];
        char name[96];
        snprintf(name,sizeof name,"%s.bmp",s->name);
        int w=s->w*s->scale,h=s->h*s->scale;
        if(!w || w%4 || w>200 || !h || h>130){failed++;continue;}
        size_t length=54+w*h*3;
        int valid=cached(dir,name,bmp,length,s->sha);
        if(valid==1){reused++;continue;}
        if(!valid && render(s,pack,size,bmp,length,bmp+CAP) && commit(dir,name,bmp,length))made++;
        else {failed++;port_log_always("UG image unavailable: %s\n",name);}
    }
    free(bmp);close(dir);
    port_log_always("UG images: made=%u reused=%u failed=%u workspace=%d time=%lld ms\n",
                    made,reused,failed,WORK,millis()-start);
    return failed?6:made?0:1;
}

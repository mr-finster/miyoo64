#define _POSIX_C_SOURCE 200809L
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <ctype.h>

#define ZIP_MAX (4u*1024*1024)
#define CONTENT_MAX (16u*1024*1024)
#define FILE_MAX (2u*1024*1024)
#define COUNT_MAX 256
#define PATH_MAX_G 256
struct item { char name[PATH_MAX_G]; uint32_t size; int dir; };
static struct item items[COUNT_MAX];
static unsigned count;
static const char *package_id, *port_id;
static const char *converter_name;
int guide_package_validate(const char *path,const char *package,const char *port);
static unsigned u16(const unsigned char *p){return p[0]|(unsigned)p[1]<<8;}
static uint32_t u32(const unsigned char *p){return u16(p)|(uint32_t)u16(p+2)<<16;}
static int idok(const char *s){size_t n=strlen(s),i;if(!n||n>63)return 0;for(i=0;i<n;i++)if(!((s[i]>='a'&&s[i]<='z')||(s[i]>='0'&&s[i]<='9')||s[i]=='_'||s[i]=='-'))return 0;return 1;}
static int image_name(const char *s){size_t n=strlen(s),i;if(n<5||strcmp(s+n-4,".bmp"))return 0;for(i=0;i<n-4;i++)if(!((s[i]>='a'&&s[i]<='z')||(s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')||s[i]=='_'||s[i]=='-'))return 0;return 1;}
static int allowed(const char *name,int dir){
 const char *p; size_t n=strlen(package_id);
 if(converter_name) return !dir && !strcmp(name,converter_name);
 if(strncmp(name,package_id,n)||name[n]!='/')return 0;
 p=name+n+1;
 if(dir)return !*p || !strcmp(p,"images/") || !strcmp(p,"images/private/");
 if(!strcmp(p,"manifest.ini")||!strcmp(p,"guide.tsv")||!strcmp(p,"hints.tsv")||!strcmp(p,"groups.tsv")||!strcmp(p,"translations-en.tsv")||!strcmp(p,"translations-fr.tsv")||!strcmp(p,"translations-es.tsv")||!strcmp(p,"images/map.tsv"))return 1;
 if(!strcmp(p,"guide_pal_badge_recipe.json"))return !strcmp(port_id,"paper-mario-pal");
 if(strncmp(p,"images/",7))return 0;
 p+=7;
 if(!strncmp(p,"private/",8))p+=8;
 return image_name(p);
}
static int samefold(const char *a,const char *b){while(*a&&*b){if(tolower((unsigned char)*a++)!=tolower((unsigned char)*b++))return 0;}return !*a&&!*b;}
/* Ignore only conventional timestamp and Unix owner metadata. In particular,
   reject Unicode path overrides and ZIP64, which can change name interpretation. */
static int extras(const unsigned char *p,size_t n){while(n){unsigned tag,len;if(n<4)return 0;tag=u16(p);len=u16(p+2);p+=4;n-=4;if(len>n||(tag!=0x5455&&tag!=0x7875))return 0;p+=len;n-=len;}return 1;}
static int zipcheck(const unsigned char *b,size_t n){
 size_t p,end,local=0; unsigned i,j; uint64_t total=0;
 if(n<22||u32(b+n-22)!=0x06054b50||u16(b+n-2)||u16(b+n-18)||u16(b+n-16)||u16(b+n-14)!=u16(b+n-12))return 0;
 count=u16(b+n-12);if(!count||count>COUNT_MAX)return 0;
 p=u32(b+n-6);end=n-22;if(p>end||u32(b+n-10)!=end-p)return 0;
 for(i=0;i<count;i++){
  unsigned nl,el,cl,flags,method,mode,host,isd;uint32_t off,cs,us;const unsigned char *h;
  if(end-p<46||u32(b+p)!=0x02014b50)return 0;
  h=b+p;host=u16(h+4)>>8;flags=u16(h+8);method=u16(h+10);cs=u32(h+20);us=u32(h+24);nl=u16(h+28);el=u16(h+30);cl=u16(h+32);off=u32(h+42);mode=u32(h+38)>>16;
  if(!nl||nl>=PATH_MAX_G||nl>end-p-46||el>end-p-46-nl||cl>end-p-46-nl-el||!extras(h+46+nl,el)||cl||u16(h+34)||off!=local||(flags&~0x800u)||(method!=0&&method!=8)||us>FILE_MAX||(total+=us)>CONTENT_MAX)return 0;
  memcpy(items[i].name,h+46,nl);items[i].name[nl]=0;if(strlen(items[i].name)!=nl)return 0;
  isd=items[i].name[nl-1]=='/';items[i].dir=(int)isd;items[i].size=us;
  if(host==3){if((mode&0170000)!=(isd?0040000:0100000))return 0;}else if(host==0){if(!!(u32(h+38)&0x10)!=isd)return 0;}else return 0;
  if((isd&&(us||cs))||!allowed(items[i].name,(int)isd))return 0;
  for(j=0;j<i;j++)if(samefold(items[i].name,items[j].name))return 0;
  if(off>p||p-off<30||u32(b+off)!=0x04034b50||u16(b+off+6)!=flags||u16(b+off+8)!=method||u32(b+off+14)!=u32(h+16)||u32(b+off+18)!=cs||u32(b+off+22)!=us||u16(b+off+26)!=nl||p-off-30<nl||memcmp(b+off+30,h+46,nl))return 0;
  {size_t le=u16(b+off+28),remaining=p-off-30-nl;if(le>remaining||!extras(b+off+30+nl,le)||cs>remaining-le)return 0;local=off+30+nl+le+cs;}
  p+=46+nl+el+cl;
 }
 return p==end&&local==u32(b+n-6)&&(!converter_name || count==1);
}
static int wait_ok(pid_t pid){int st;while(waitpid(pid,&st,0)<0){if(errno!=EINTR)return 0;}return WIFEXITED(st)&&WEXITSTATUS(st)==0;}
static int command(char *const *args){pid_t pid=fork();if(pid<0)return 0;if(!pid){execvp(args[0],args);_exit(127);}return wait_ok(pid);}
static int extract(const char *zip,const char *dest,const struct item *it,uint64_t *total){
 int fds[2],fd,ok=1;pid_t pid;char path[512],buf[8192];ssize_t n;uint64_t size=0;
 if(it->dir)return 1;
 if(snprintf(path,sizeof path,"%s/%s",dest,it->name)>=(int)sizeof path)return 0;
 fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return 0;
 if(pipe(fds)){close(fd);return 0;}pid=fork();
 if(pid<0){close(fd);close(fds[0]);close(fds[1]);return 0;}
 if(!pid){close(fds[0]);if(dup2(fds[1],1)<0)_exit(127);close(fds[1]);execlp("unzip","unzip","-p",zip,it->name,(char*)NULL);_exit(127);}
 close(fds[1]);
 while((n=read(fds[0],buf,sizeof buf))!=0){ssize_t off=0;if(n<0){if(errno==EINTR)continue;ok=0;break;}size+=(size_t)n;*total+=(size_t)n;if(size>it->size||*total>CONTENT_MAX){ok=0;break;}while(off<n){ssize_t w=write(fd,buf+off,(size_t)(n-off));if(w<0&&errno==EINTR)continue;if(w<=0){ok=0;break;}off+=w;}if(!ok)break;}
 close(fds[0]);if(close(fd))ok=0;if(!wait_ok(pid))ok=0;return ok&&size==it->size;
}
static void cleanup(const char *dir){char p[512];unsigned i;for(i=0;i<count;i++)if(!items[i].dir){snprintf(p,sizeof p,"%s/%.255s",dir,items[i].name);unlink(p);}if(converter_name){snprintf(p,sizeof p,"%s/tools/PaperMarioPAL",dir);rmdir(p);snprintf(p,sizeof p,"%s/tools/OcarinaOfTimePAL",dir);rmdir(p);snprintf(p,sizeof p,"%s/tools",dir);rmdir(p);}
snprintf(p,sizeof p,"%s/%s/images/private",dir,package_id);rmdir(p);snprintf(p,sizeof p,"%s/%s/images",dir,package_id);rmdir(p);snprintf(p,sizeof p,"%s/%s",dir,package_id);rmdir(p);snprintf(p,sizeof p,"%s/archive.zip",dir);unlink(p);snprintf(p,sizeof p,"%s/checksum",dir);unlink(p);rmdir(dir);}
int main(int argc,char **argv){
 char dir[]="/tmp/guide-extract-XXXXXX",zip[512],path[512],check[512],inferred[64];unsigned char *buf=NULL;FILE *in=NULL,*out=NULL;size_t n=0,k,i;uint64_t total=0;int ok=0;
 /* Catalog ID, package-directory ID and port ID are distinct existing metadata. */
 if(argc!=7||!idok(argv[2])||(strcmp(argv[3],"-")&&(!idok(argv[3])||!strcmp(argv[3],"paper-mario-standard")))||!idok(argv[4])||strcmp(argv[5],"1")||strlen(argv[6])!=64||strspn(argv[6],"0123456789abcdef")!=64){fprintf(stderr,"FAIL: usage: %s ZIP CATALOG_ID PACKAGE_DIR|- PORT FORMAT SHA256\n",argv[0]);return 1;}
 package_id=strcmp(argv[3],"-")?argv[3]:"invalid";port_id=argv[4];
 if(!strcmp(argv[3],"converter")){if(!strcmp(port_id,"paper-mario-pal")&&!strcmp(argv[2],"paper-mario-pal-converter"))converter_name="tools/PaperMarioPAL/guide-pal-rom-converter";else if(!strcmp(port_id,"ocarina-of-time-pal")&&!strcmp(argv[2],"ocarina-of-time-pal-converter"))converter_name="tools/OcarinaOfTimePAL/oot-pal-image-converter";else return 1;}umask(077);if(!mkdtemp(dir)){perror("FAIL: temporary directory");return 1;}
 buf=malloc(ZIP_MAX+1);if(!buf||!(in=fopen(argv[1],"rb")))goto done;
 while(n<ZIP_MAX+1&&(k=fread(buf+n,1,ZIP_MAX+1-n,in))>0)n+=k;
 if(!strcmp(argv[3],"-")&&n>=22&&u32(buf+n-22)==0x06054b50){size_t p=u32(buf+n-6),len=0;if(p<=n-22&&n-22-p>=46&&u32(buf+p)==0x02014b50){size_t nl=u16(buf+p+28);if(nl<=n-22-p-46){while(len<nl&&len<63&&buf[p+46+len]!='/')len++;if(len&&len<nl&&buf[p+46+len]=='/'){memcpy(inferred,buf+p+46,len);inferred[len]=0;if(idok(inferred)&&strcmp(inferred,"paper-mario-standard"))package_id=inferred;}}}}
 if(ferror(in)||n>ZIP_MAX||!zipcheck(buf,n)){fprintf(stderr,"FAIL: unsafe or unsupported ZIP\n");count=0;goto done;}
 fclose(in);in=NULL;snprintf(zip,sizeof zip,"%s/archive.zip",dir);out=fopen(zip,"wb");if(!out||fwrite(buf,1,n,out)!=n)goto done;if(fclose(out)){out=NULL;goto done;}out=NULL;
 snprintf(check,sizeof check,"%s/checksum",dir);out=fopen(check,"w");if(!out||fprintf(out,"%s  %s\n",argv[6],zip)<0)goto done;if(fclose(out)){out=NULL;goto done;}out=NULL;
 {char *a[]={"sha256sum","-c",check,NULL};if(!command(a)){fprintf(stderr,"FAIL: archive SHA-256\n");goto done;}}
 if(converter_name){snprintf(path,sizeof path,"%s/tools",dir);if(mkdir(path,0700))goto done;snprintf(path,sizeof path,"%s/tools/%s",dir,!strcmp(port_id,"paper-mario-pal")?"PaperMarioPAL":"OcarinaOfTimePAL");if(mkdir(path,0700))goto done;}else{
 snprintf(path,sizeof path,"%s/%s",dir,package_id);if(mkdir(path,0700))goto done;
 snprintf(path,sizeof path,"%s/%s/images",dir,package_id);if(mkdir(path,0700))goto done;
 snprintf(path,sizeof path,"%s/%s/images/private",dir,package_id);if(mkdir(path,0700))goto done;}
 for(i=0;i<count;i++)if(!extract(zip,dir,&items[i],&total)){fprintf(stderr,"FAIL: ZIP extraction or size\n");goto done;}
 snprintf(path,sizeof path,"%s/%s",dir,converter_name?converter_name:package_id);if(!converter_name && !guide_package_validate(path,package_id,port_id)){fprintf(stderr,"FAIL: guide format\n");goto done;}
 unlink(zip);unlink(check);printf("PASS: %s\n",path);ok=1;
 done:if(in)fclose(in);if(out)fclose(out);free(buf);if(!ok){cleanup(dir);fprintf(stderr,"FAIL: extraction aborted\n");}return ok?0:1;
}

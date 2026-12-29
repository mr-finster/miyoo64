#define _POSIX_C_SOURCE 200809L
/* Modal guide: shared menu surface and no SDL video lifecycle. */
#define GUIDE_HOST_HINTS 1
#include "miyoo_guide.h"
#include "guide/guide.h"
#include "guide/list_model.h"
#include "guide/text_layout.h"
#include <string.h>
#include "miyoo_i18n.h"
/* Shared PAL menu font: UTF-8 glyphs and clipping use the same renderer. */
extern void miyoo_text(SDL_Surface *, int, int, int, const char *, unsigned int);
typedef int GuideFont;
static int guide_font_lineskip(GuideFont *f) { (void)f; return 22; }
/* The guide uses the menu's glyphs with a slightly narrower fixed advance.
 * Measure and draw one UTF-8 codepoint at a time using the same advance. */
static int guide_font_advance(GuideFont *f) { return f==(GuideFont *)2 ? 7 : 15; }
static int guide_font_size(GuideFont *f, const char *s, int *w, int *h) {
    int count=0; const char *p=s;
    while (*p) { (void)miyoo_utf8_next(&p); count++; }
    if (w) *w=count?(count-1)*guide_font_advance(f)+(f==(GuideFont *)2?8:16):0;
    if (h) *h=f==(GuideFont *)2?12:22;
    return 0;
}
static void guide_font_draw(SDL_Surface *s, GuideFont *f, int x, int y, const char *str) {
    int scale=f==(GuideFont *)2?1:2;
    while (*str) {
        const char *start=str; char glyph[5]; size_t len;
        (void)miyoo_utf8_next(&str); len=(size_t)(str-start);
        if (len>4) len=1;
        memcpy(glyph,start,len); glyph[len]=0;
        miyoo_text(s,x,y,scale,glyph,0xf0f0f0);
        x+=guide_font_advance(f);
    }
}
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "guide/strings.h"
#include "guide/settings.h"
static char guide_settings_package[64]="standard";
static char guide_display_name[128];
static MiyooGuideImageAction port_image_action;
static void *port_image_context;
void miyoo_guide_set_image_action(MiyooGuideImageAction action,void *context){port_image_action=action;port_image_context=context;}
static const char *image_port_status(int code) {
 static const char *const messages[][4]={
 {"Images added.","Bilder ergänzt.","Images ajoutées.","Imágenes añadidas."},
 {"Images already present.","Bilder bereits vorhanden.","Images déjà présentes.","Imágenes ya presentes."},
 {"ROM missing or unreadable.","ROM fehlt oder ist nicht lesbar.","ROM absente ou illisible.","ROM ausente o ilegible."},
 {"Wrong ROM revision.","Falsche ROM-Version.","Mauvaise version ROM.","Version ROM incorrecta."},
 {"sha256sum unavailable.","sha256sum fehlt.","sha256sum absent.","Falta sha256sum."},
 {"Converter missing or not executable.","Konverter fehlt oder ist nicht ausfuehrbar.","Convertisseur absent.","Falta el conversor."},
 {"Image generation failed or incomplete.","Bilderzeugung fehlgeschlagen oder unvollstaendig.","Generation echouee ou incomplete.","Generacion fallida o incompleta."}};
 return messages[code>=0&&code<=6?code:6][guide_language];
}


static const char *symbol_game,*symbol_guide,*symbol_map,*symbol_directory;
static int image_is_symbol;
static int symbol_size;
void miyoo_guide_set_symbol_size(int size) { symbol_size=size>0 && size<=130 ? size : 0; }
void miyoo_guide_set_shared_images(const char *game,const char *guide,const char *map,const char *directory) {
 symbol_game=game;symbol_guide=guide;symbol_map=map;symbol_directory=directory;
}
/* Check the header and file length before SDL allocates an image surface. */
static SDL_Surface *load_bounded_bmp(const char *path) {
    unsigned char b[54]; FILE *fp; long length;
    struct stat st;
    if (lstat(path,&st) || !S_ISREG(st.st_mode)) return NULL;
    fp=fopen(path,"rb"); if (!fp) return NULL;
    int ok=fread(b,1,sizeof b,fp)==sizeof b && !fseek(fp,0,SEEK_END) && (length=ftell(fp))>=54 && length<=1048576;
    fclose(fp);
    if (!ok || b[0]!='B' || b[1]!='M') return NULL;
    unsigned off=(unsigned)b[10]|(unsigned)b[11]<<8|(unsigned)b[12]<<16|(unsigned)b[13]<<24;
    unsigned dib=(unsigned)b[14]|(unsigned)b[15]<<8|(unsigned)b[16]<<16|(unsigned)b[17]<<24;
    unsigned w=(unsigned)b[18]|(unsigned)b[19]<<8|(unsigned)b[20]<<16|(unsigned)b[21]<<24;
    unsigned h=(unsigned)b[22]|(unsigned)b[23]<<8|(unsigned)b[24]<<16|(unsigned)b[25]<<24;
    unsigned bits=(unsigned)b[28]|(unsigned)b[29]<<8;
    unsigned compression=(unsigned)b[30]|(unsigned)b[31]<<8|(unsigned)b[32]<<16|(unsigned)b[33]<<24;
    unsigned planes=(unsigned)b[26]|(unsigned)b[27]<<8;
    if (dib!=40 || w==0 || w>512 || h==0 || h>512 || planes!=1 || (bits!=24 && bits!=32) || compression!=0 || off<54 || off>(unsigned long)length) return NULL;
    unsigned row=((w*bits+31)/32)*4;
    if ((unsigned long)off+(unsigned long)row*h>(unsigned long)length) return NULL;
    return SDL_LoadBMP(path);
}
/* Optional shared image references are resolved inside this guide's images directory. */
static SDL_Surface *guide_image_reference(const char *dir,const char *name) {
    char path[1024]; const char *sub=""; struct stat st;
    if(!strncmp(name,"private/",8)) {
        sub="/private"; name+=8;
        if(snprintf(path,sizeof path,"%s/private",dir)>=(int)sizeof path || lstat(path,&st) || !S_ISDIR(st.st_mode))return NULL;
    }
    if(!*name || strspn(name,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=strlen(name))return NULL;
    if(snprintf(path,sizeof path,"%s%s/%s.bmp",dir,sub,name)>=(int)sizeof path)return NULL;
    return load_bounded_bmp(path);
}
static SDL_Surface *guide_shared_symbol(const Guide *g,const Entry *e) {
 struct stat st;char line[256],priority[128]="",wanted[128]="",fallback[128]="";SDL_Surface *image=NULL;
 if(!g||!symbol_game||!symbol_guide||!symbol_map||!symbol_directory||strcmp(g->game,symbol_game)||strcmp(g->guide,symbol_guide))return NULL;
 if(lstat(symbol_directory,&st)||!S_ISDIR(st.st_mode))return NULL;
 if(lstat(symbol_map,&st)||!S_ISREG(st.st_mode)||st.st_size>32768)return NULL;
 FILE *f=fopen(symbol_map,"rb");if(!f)return NULL;
 while(fgets(line,sizeof line,f)) {
  if(!strchr(line,'\n')&&!feof(f)){int c;while((c=fgetc(f))!='\n'&&c!=EOF){}continue;}
  line[strcspn(line,"\r\n")]=0;char *name=strchr(line,'\t');if(!name)continue;*name++=0;
  if(strlen(name)>=sizeof wanted || strchr(name,'\t'))continue;
  if(line[0]=='!'&&!strcmp(line+1,e->id))strcpy(priority,name);
  else if(!strcmp(line,e->id))strcpy(wanted,name);
  else if(line[0]=='@'&&!strcmp(line+1,e->category))strcpy(fallback,name);
 }
 fclose(f);
 if(*priority)image=guide_image_reference(symbol_directory,priority);
 if(!image && *wanted)image=guide_image_reference(symbol_directory,wanted);
 if(!image && *fallback)image=guide_image_reference(symbol_directory,fallback);
 if(image)image_is_symbol=1;return image;
}
static SDL_Surface *guide_image(const char *tsv,const Guide *g,const Entry *e) {
    const char *slash=strrchr(tsv,'/'); char dir[1024],map[1024],line[256],priority[128]="",wanted[128]="",fallback[128]=""; struct stat st;
    image_is_symbol=0;
    if(!slash || snprintf(dir,sizeof dir,"%.*s/images",(int)(slash-tsv),tsv)>=(int)sizeof dir || lstat(dir,&st) || !S_ISDIR(st.st_mode))return guide_shared_symbol(g,e);
    if(snprintf(map,sizeof map,"%s/map.tsv",dir)<(int)sizeof map && !lstat(map,&st) && S_ISREG(st.st_mode)) {
        FILE *f=fopen(map,"rb");
        if(f) {
            while(fgets(line,sizeof line,f)) {
                if(!strchr(line,'\n')&&!feof(f)){int c;while((c=fgetc(f))!='\n'&&c!=EOF){}continue;}
                line[strcspn(line,"\r\n")]=0;char *v=strchr(line,'\t');if(!v)continue;*v++=0;
                if(strlen(v)>=sizeof wanted || strchr(v,'\t'))continue;
                if(line[0]=='!'&&!strcmp(line+1,e->id))strcpy(priority,v);
                else if(!strcmp(line,e->id))strcpy(wanted,v);
                else if(line[0]=='@'&&!strcmp(line+1,e->category))strcpy(fallback,v);
            }
            fclose(f);
        }
    }
    SDL_Surface *image;
    if(*priority && (image=guide_image_reference(dir,priority)))return image;
    if((image=guide_image_reference(dir,e->id)))return image;
    if(*wanted && (image=guide_image_reference(dir,wanted)))return image;
    if(*fallback && (image=guide_image_reference(dir,fallback)))return image;
    return guide_shared_symbol(g,e);
}
#ifdef GUIDE_HOST_HINTS
#include "savestate.h"
#include "guide/hints.h"
#endif
#include "guide/locale.h"
static int (*auto_capability)(const char *);
void miyoo_guide_set_capability(int (*supported)(const char *)) { auto_capability=supported; }
static int (*auto_query)(void *,const char *);
static void *auto_context;
static const char *auto_game,*auto_guide;
void miyoo_guide_set_auto_package(const char *game,const char *guide){auto_game=game;auto_guide=guide;}
void miyoo_guide_set_auto(int (*query)(void *,const char *),void *ctx) { auto_query=query; auto_context=ctx; }
static char auto_mark(const char *id) { int v=auto_query?auto_query(auto_context,id):-1; return v==1?'+':v==0?'-':'?'; }
static void rect(SDL_Surface *s, int x, int y, int w, int h, Uint32 c) {
    SDL_Rect r={(Sint16)x,(Sint16)y,(Uint16)w,(Uint16)h};
    SDL_FillRect(s,&r,SDL_MapRGB(s->format,(c>>16)&255,(c>>8)&255,c&255));
}
/* Automatic and manual progress stay independent; automatic wins visually. */
static int check_kind(const Entry *e) {
    if (auto_mark(e->id)=='+') return 2;
    return e->checked ? 1 : 0;
}
static void draw_check(SDL_Surface *s, int x, int y, int kind) {
    if (!kind) return;
    Uint32 color=kind==2 ? 0x54dc70 : 0x62b5ff;
    rect(s,x,y+7,3,4,color);
    rect(s,x+3,y+10,3,4,color);
    rect(s,x+6,y+7,3,4,color);
    rect(s,x+9,y+4,3,4,color);
    rect(s,x+12,y+1,3,4,color);
}
/* Intersect with the caller's viewport so scrolled text cannot draw over it. */
static void guide_clip(SDL_Surface *s, SDL_Rect *clip, SDL_Rect *old) {
    int x1,y1,x2,y2;
    SDL_GetClipRect(s,old);
    x1=clip->x>old->x?clip->x:old->x; y1=clip->y>old->y?clip->y:old->y;
    x2=clip->x+clip->w<old->x+old->w?clip->x+clip->w:old->x+old->w;
    y2=clip->y+clip->h<old->y+old->h?clip->y+clip->h:old->y+old->h;
    clip->x=x1; clip->y=y1; clip->w=x2>x1?x2-x1:0; clip->h=y2>y1?y2-y1:0;
    SDL_SetClipRect(s,clip);
}
static void text(SDL_Surface *s, GuideFont *f, int x, int y, int max, const char *str) {
    char shortened[1024]; int width=0;
    if(guide_font_size(f,str,&width,NULL)==0 && width>max && strlen(str)<sizeof shortened-4) {
        strcpy(shortened,str);size_t n=strlen(shortened);
        while(n) { do { n--; } while(n && ((unsigned char)shortened[n]&0xc0)==0x80);shortened[n]=0;strcat(shortened,"...");
            if(!guide_font_size(f,shortened,&width,NULL) && width<=max)break;
            shortened[n]=0; }
        str=shortened;
    }
    SDL_Rect oldclip, clip={(Sint16)x,(Sint16)y,(Uint16)(max>0?max:0),24};
    guide_clip(s,&clip,&oldclip);
    guide_font_draw(s,f,x,y+(f==(GuideFont *)2?3:6),str); SDL_SetClipRect(s,&oldclip);
}
/* The same 640x480 chrome is shared by lists, details and dialogs. */
static void ui_frame(SDL_Surface *s) {
    int ox=(s->w-640)/2,oy=(s->h-480)/2;
    rect(s,0,0,s->w,s->h,0x141f30);
    rect(s,ox,oy,640,47,0x101827);rect(s,ox,oy+47,640,1,0x34485e);
    rect(s,ox,oy+418,640,62,0x101827);rect(s,ox,oy+418,640,1,0x34485e);
}
static void ui_title(SDL_Surface *s,GuideFont *f,const char *title) {
    int ox=(s->w-640)/2,oy=(s->h-480)/2;text(s,f,ox+15,oy+12,610,title);
}
/* Parse the existing localized control legends, keeping their actions and keys. */
static int ui_key_kind(const char *word) {
    char key[64];size_t i=0;
    while(word[i] && i<sizeof key-1){char c=word[i];key[i]=(char)(c>='a'&&c<='z'?c-'a'+'A':c);i++;}key[i]=0;
    if(!strcmp(key,"SELECT"))return 1;
    if(!strcmp(key,"UP/DOWN")||!strcmp(key,"HOCH/RUNTER")||!strcmp(key,"AUF/AB")||!strcmp(key,"HAUT/BAS")||!strcmp(key,"ARRIBA/ABAJO"))return 2;
    if(!strcmp(key,"LEFT/RIGHT")||!strcmp(key,"LINKS/RECHTS")||!strcmp(key,"GAUCHE/DROITE")||!strcmp(key,"IZQ./DER."))return 3;
    if(*key && strspn(key,"ABXY/")==strlen(key) && key[0]!='/' && key[strlen(key)-1]!='/')return 4;
    return 0;
}
static void ui_arrow(SDL_Surface *s,int x,int y,int direction) {
    const Uint32 c=0xb4d6f5;
    if(direction==0||direction==1){
        rect(s,x+5,y+5,2,8,c);
        for(int i=0;i<4;i++)rect(s,x+5-i,y+(direction==0?4+i:12-i),2+2*i,1,c);
    } else {
        rect(s,x+2,y+8,8,2,c);
        for(int i=0;i<4;i++)rect(s,x+(direction==2?1+i:9-i),y+8-i,1,2+2*i,c);
    }
}
static int ui_icon(SDL_Surface *s,GuideFont *f,int x,int y,int kind,const char *word) {
    if(kind==1){int width=0;guide_font_size(f,"SELECT",&width,NULL);if(s){rect(s,x,y+2,width+8,19,0x365b79);text(s,f,x+4,y,width+1,"SELECT");}return width+13;}
    if(kind==2||kind==3){if(s){ui_arrow(s,x,y,kind==2?0:2);ui_arrow(s,x+11,y,kind==2?1:3);}return 26;}
    int used=0;
    for(const char *p=word;*p;p++){
        if(*p=='/'){if(s)text(s,f,x+used,y,12,"/");used+=9;continue;}
        char label[2]={*p,0};if(s){rect(s,x+used,y+2,20,19,0x365b79);text(s,f,x+used+4,y,16,label);}used+=23;
    }
    return used+2;
}
/* Returns the complete untruncated width for layout regression tests. */
static int ui_footer_line(SDL_Surface *s,GuideFont *f,int x,int y,int max,const char *line) {
    const char *p=line;int used=0;SDL_Rect old,clip={(Sint16)x,(Sint16)y,(Uint16)max,24};
    if(s){SDL_GetClipRect(s,&old);SDL_SetClipRect(s,&clip);}
    while(p && *p){char word[160];size_t n=0;int key=0,colon=0;
        while(*p==' ')p++;
        if(!*p)break;
        while(p[n] && p[n]!=' ' && n<sizeof word-1)n++;
        memcpy(word,p,n);word[n]=0;p+=n;
        if(n && word[n-1]==':'){word[--n]=0;colon=1;}
        else if(*p==' '){const char *q=p;while(*q==' ')q++;if(*q==':'){colon=1;p=q+1;}}
        if(colon)key=ui_key_kind(word);
        if(key){if(used)used+=16;used+=ui_icon(s,f,x+used,y,key,word);}
        else {
            if(colon && n<sizeof word-1){word[n++]=':';word[n]=0;}
            int width=0;guide_font_size(f,word,&width,NULL);if(s)text(s,f,x+used,y,max,word);used+=width+2;
        }
    }
    if(s)SDL_SetClipRect(s,&old);
    return used;
}
typedef struct { char key[64],label[128]; } UiFooterAction;
typedef struct { UiFooterAction actions[3][6]; int count[3]; } UiFooterGroups;
static void ui_footer_add(UiFooterGroups *groups,int group,const char *key,UiFooterAction **current) {
    if(groups->count[group]>=6){*current=NULL;return;}
    *current=&groups->actions[group][groups->count[group]++];
    snprintf((*current)->key,sizeof (*current)->key,"%s",key);(*current)->label[0]=0;
}
/* The existing legends already identify keys; group them by their function. */
static void ui_footer_parse(UiFooterGroups *groups,const char *line) {
    const char *p=line;UiFooterAction *current=NULL;
    while(p && *p){char word[160];size_t n=0;int colon=0,kind=0;
        while(*p==' ')p++;
        if(!*p)break;
        while(p[n] && p[n]!=' ' && n<sizeof word-1)n++;
        memcpy(word,p,n);word[n]=0;p+=n;
        if(n && word[n-1]==':'){word[--n]=0;colon=1;}
        else if(*p==' '){const char *q=p;while(*q==' ')q++;if(*q==':'){colon=1;p=q+1;}}
        if(colon)kind=ui_key_kind(word);
        if(kind){
            int group=kind==2||kind==3?0:kind==1||!strcmp(word,"B")?2:1;
            ui_footer_add(groups,group,word,&current);
        } else if(current){size_t used=strlen(current->label);if(used && used+1<sizeof current->label)current->label[used++]=' ';snprintf(current->label+used,sizeof current->label-used,"%s",word);}
    }

}
static void ui_footer_action(char out[256],const UiFooterAction *a) {
    const char *label=a->label;
    if(!strcmp(label,"Guide wechseln"))label="Wechsel";
    else if(!strcmp(label,"Switch guide"))label="Switch";
    else if(!strcmp(label,"Changer de guide"))label="Changer";
    else if(!strcmp(label,"Cambiar guía"))label="Cambiar";
    else if(!strcmp(label,"Anwenden")||!strcmp(label,"Apply")||!strcmp(label,"Appliquer")||!strcmp(label,"Aplicar"))label="OK";
    else if(!strcmp(label,"Install converter"))label="Converter setup";
    else if(!strcmp(label,"Installer convertisseur"))label="Install. conv.";
    else if(!strcmp(label,"Instalar conversor"))label="Inst. conversor";
    snprintf(out,256,"%s: %s",a->key,label);
}
enum { UI_FOOTER_X0=15,UI_FOOTER_X1=175,UI_FOOTER_X2=370,UI_FOOTER_SEP1=168,UI_FOOTER_SEP2=363 };
static int ui_footer(SDL_Surface *s,GuideFont *f,const char *first,const char *second) {
    f=(GuideFont *)1; /* Use the same readable glyph size as the guide text. */
    int ox=s?(s->w-640)/2:0,oy=s?(s->h-480)/2:0,valid=1;
    static const int starts[3]={UI_FOOTER_X0,UI_FOOTER_X1,UI_FOOTER_X2};
    static const int widths[3]={150,180,255};
    UiFooterGroups groups={0};ui_footer_parse(&groups,first);ui_footer_parse(&groups,second);
    if(s){rect(s,ox+UI_FOOTER_SEP1,oy+425,1,45,0x34485e);rect(s,ox+UI_FOOTER_SEP2,oy+425,1,45,0x34485e);}
    for(int col=0;col<3;col++){
        int count=groups.count[col];char items[6][256],lines[2][520]={{0}};
        for(int j=0;j<count;j++)ui_footer_action(items[j],&groups.actions[col][j]);
        if(count>4){valid=0;count=4;}
        if(count<=2){for(int j=0;j<count;j++)snprintf(lines[j],sizeof lines[j],"%.255s",items[j]);}
        else {
            int best=2147483647,one=0,two=1,rest=2,four=3;
            for(int i=0;i<count;i++)for(int j=i+1;j<count;j++){
                int remaining[2],r=0;char a[520],b[520];
                for(int k=0;k<count;k++)if(k!=i&&k!=j)remaining[r++]=k;
                snprintf(a,sizeof a,"%.255s  %.255s",items[i],items[j]);
                if(r==2)snprintf(b,sizeof b,"%.255s  %.255s",items[remaining[0]],items[remaining[1]]);
                else snprintf(b,sizeof b,"%.255s",items[remaining[0]]);
                int w1=ui_footer_line(NULL,f,0,0,610,a),w2=ui_footer_line(NULL,f,0,0,610,b),widest=w1>w2?w1:w2;
                if(widest<best){best=widest;one=i;two=j;rest=remaining[0];if(r==2)four=remaining[1];}
            }
            snprintf(lines[0],sizeof lines[0],"%.255s  %.255s",items[one],items[two]);
            if(count==4)snprintf(lines[1],sizeof lines[1],"%.255s  %.255s",items[rest],items[four]);
            else snprintf(lines[1],sizeof lines[1],"%.255s",items[rest]);
        }
        for(int row=0;row<2;row++)if(*lines[row]){
            GuideFont *line_font=f;
            int pixels=ui_footer_line(NULL,line_font,0,0,widths[col],lines[row]);
            if(pixels>widths[col]) {
                line_font=(GuideFont *)2;
                pixels=ui_footer_line(NULL,line_font,0,0,widths[col],lines[row]);
            }
            if(pixels>widths[col])valid=0;
            if(s)ui_footer_line(s,line_font,ox+starts[col],oy+425+row*26,widths[col],lines[row]);
        }
    }
    return valid;
}
static int ui_position_x(GuideFont *font,const char *value) {
    int width=0;if(guide_font_size(font,value,&width,NULL))return 15;
    return 625-width;
}
static void ui_header_progress(SDL_Surface *s,GuideFont *font,int ox,int oy,const char *filter,const char *value) {
    int pos_x=ui_position_x(font,value),pos_width=625-pos_x;
    text(s,font,ox+15,oy+23,pos_x-25,filter);
    text(s,font,ox+pos_x,oy+23,pos_width+1,value);
}
static int ui_message(SDL_Surface *s,GuideFont *font,const char *message,int x,int y,int width,int height);
static void ui_notice(SDL_Surface *s,GuideFont *f,const char *title,const char *message,const char *footer) {
    int ox=(s->w-640)/2,oy=(s->h-480)/2;
    ui_frame(s);ui_title(s,f,title);ui_message(s,f,message,ox+15,oy+100,610,300);ui_footer(s,f,footer,NULL);
}
static void ui_row(SDL_Surface *s,int x,int y,int width,int height,int selected) {
    if(selected)rect(s,x,y,width,height-1,0x305d7d);
    rect(s,x,y+height-1,width,1,0x344052);
}
/* Turn the caller-supplied game ID into a readable fallback title. */
static void ui_game_name(const char *id,char out[128]) {
    size_t i;int upper=1;
    if (id && !strcmp(id,"ocarina-of-time-pal")) { snprintf(out,128,"Ocarina of Time"); return; }
    if (id && !strcmp(id,"paper-mario-pal")) { snprintf(out,128,"Paper Mario PAL"); return; }
    for(i=0;id && *id && i<127;id++){unsigned char c=(unsigned char)*id;
        if(c=='-'||c=='_'){out[i++]=' ';upper=1;continue;}
        out[i++]=(char)(upper && c>='a' && c<='z'?c-'a'+'A':c);upper=0;
    }out[i]=0;
}
/* Start paused, move at 30 pixels/s, pause at the end, then restart. */
static int group_marquee_offset(int width,int viewport,Uint32 elapsed) {
    int distance=width-viewport;
    if(distance<=0)return 0;
    Uint32 travel=(Uint32)(((unsigned long long)distance*1000+29)/30);
    Uint32 phase=elapsed%(700u+travel+900u);
    if(phase<700u)return 0;
    if(phase>=700u+travel)return distance;
    return (int)(((unsigned long long)(phase-700u)*30)/1000) & ~1;
}
/* Match the PAL menu: 500 ms initial pause, one pixel per 35 ms,
 * then a 48-step pause before restarting. */
static int list_marquee_offset(int width,int viewport,Uint32 elapsed) {
    if(width<=viewport || elapsed<=500u)return 0;
    int span=width-viewport+24;
    Uint32 phase=((elapsed-500u)/35u)%(Uint32)(span+48);
    return phase<(Uint32)span?(int)phase:span;
}
static void guide_marquee_draw(SDL_Surface *s,GuideFont *f,int x,int y,int width,const char *str,int offset) {
    SDL_Rect oldclip,clip={(Sint16)x,(Sint16)y,(Uint16)width,24};
    guide_clip(s,&clip,&oldclip);
    guide_font_draw(s,f,x-offset,y+6,str);
    SDL_SetClipRect(s,&oldclip);
}
static void group_marquee_selection(int old_menu,int old_choice,int menu,int choice,Uint32 now,Uint32 *start,int *last) {
    if(menu!=old_menu || choice!=old_choice){*start=now;*last=-1;}
}
/* The source rectangle clips the text, without changing the surface clip. */
static void group_marquee_text(SDL_Surface *s,GuideFont *f,int x,int y,int width,const char *str,Uint32 elapsed) {
    int full=0; guide_font_size(f,str,&full,NULL);
    int offset=group_marquee_offset(full,width,elapsed);
    SDL_Rect oldclip, clip={(Sint16)x,(Sint16)y,(Uint16)width,24};
    guide_clip(s,&clip,&oldclip);
    guide_font_draw(s,f,x-offset,y+6,str); SDL_SetClipRect(s,&oldclip);
}
static int measure(const char *s, void *ctx) {
    int width=0; return guide_font_size((GuideFont *)ctx,s,&width,NULL) ? -1 : width;
}
static void paragraph(SDL_Surface *surface, GuideFont *font, const char *str, int x, int top,
                      int scroll, int line_height, int *y, int paint, int width, int viewport) {
    while (*str) {
        if (*str=='\n') { *y+=line_height; str++; continue; }
        size_t n=text_line_end(str,width,measure,font); if (!n) break;
        char line[GUIDE_TEXT+1]; if (n>GUIDE_TEXT) n=GUIDE_TEXT;
        memcpy(line,str,n); line[n]=0;
        if (paint && *y+line_height>scroll && *y<scroll+viewport)
            text(surface,font,x,top+*y-scroll,width,line);
        *y+=line_height; str+=n; while (*str==' ') str++; if (*str=='\n') str++;
    }
}
/* Wrap informational text inside the content area, without touching the footer. */
static int ui_message(SDL_Surface *s,GuideFont *font,const char *message,int x,int top,int width,int height) {
    SDL_Rect old,clip={(Sint16)x,(Sint16)top,(Uint16)width,(Uint16)height};int y=0,h=guide_font_lineskip(font);
    if(h<1)h=23;
    SDL_GetClipRect(s,&old);SDL_SetClipRect(s,&clip);
    paragraph(s,font,message,x,top,0,h,&y,1,width,height);SDL_SetClipRect(s,&old);return y;
}
/* Tags remain on Entry for filtering; semicolon-delimited metadata is not prose. */
static const char *detail_location(const Entry *e) {return strcmp(e->stage,e->location)?e->location:"";}
static const char *detail_flags(const Entry *e) {return strchr(e->flags,';')?"":e->flags;}
static int detail_content(SDL_Surface *surface, GuideFont *font, const Entry *e,
                          int x, int top, int scroll, int paint, int image_height) {
#ifdef GUIDE_HOST_HINTS
    int y=0, width=image_height?390:610, viewport=326;
#else
    int y=image_height, width=610, viewport=370;
#endif
    int h=guide_font_lineskip(font); if (h<1) h=23;
    char title[280]; snprintf(title,sizeof title,"[%c] %s",auto_mark(e->id),e->title);
#ifdef GUIDE_HOST_HINTS
    if(auto_mark(e->id)=='?') {
        const char *unknown[]={"Status unavailable. Open a file.","Nicht zuverlässig erkennbar. Spieldatei öffnen.","État inconnu. Ouvrez un fichier.","Estado incierto. Abre un archivo."};
        paragraph(surface,font,unknown[guide_language],x,top,scroll,h,&y,paint,width,viewport);
    }
    if (!hint_expert && hint_stage<3) {
        paragraph(surface,font,title,x,top,scroll,h,&y,paint,width,viewport);
        y+=h/2;
        const Hint *hint=find_hint(e->id);
        const char *message=hint ? (hint_stage==1 ? hint->intro : hint->hint) : gs(GS_NO_HINT);
        paragraph(surface,font,message,x,top,scroll,h,&y,paint,width,viewport);
        return y;
    }
#endif
    const char *fields[]={title,e->stage,detail_location(e),e->description,detail_flags(e)};
    for (unsigned i=0;i<sizeof fields/sizeof fields[0];i++) {
        if (!*fields[i]) continue;
        if (y) y+=h/2;
        paragraph(surface,font,fields[i],x,top,scroll,h,&y,paint,width,viewport);
    }
    return y;
}
static void draw(SDL_Surface *s, GuideFont *f, const Guide *g, int scroll, int failed,
                 int detail, int detail_scroll, int filter, int menu, int choice,
                 const int *options, int option_count, SDL_Surface *image, Uint32 marquee_elapsed, Uint32 list_elapsed, const char *game_name) {
    const char *labels[]={gs(GS_ALL),gs(GS_OPEN),gs(GS_BUILD),gs(GS_COMPLETED)};
    const int ox=(s->w-640)/2, oy=(s->h-480)/2;
    ui_frame(s);
    char position[32];size_t completed=0, known=0, total=0;
    for(size_t j=0;j<g->count;j++) {
        /* Count the chosen categories independently of the open/done view. */
        unsigned groups=g->entries[j].groups;
        if(g->exclusive_group ? !(groups & (1u<<(g->exclusive_group-1))) : (groups & g->hidden_groups))continue;
        total++;
        completed+=g->entries[j].auto_done;
        known+=auto_mark(g->entries[j].id)!='?';
    }
    snprintf(position,sizeof position,"%zu/%zu",completed,total);
    if(!known)strcpy(position,"?");
    if(menu) ui_title(s,f,gs(GS_FILTER));
    else {
        text(s,f,ox+15,oy+1,310,game_name);
        rect(s,ox+335,oy+4,1,17,0x34485e);
        text(s,f,ox+345,oy+1,280,g->entries[g->selected].stage);
        char filter_name[200];snprintf(filter_name,sizeof filter_name,"%s: %s",gs(GS_FILTER_SHORT),g->exclusive_group && g->exclusive_group<=g->group_count?g->groups[g->exclusive_group-1].name:g->hidden_groups?gs(GS_GROUPS):labels[filter]);
        ui_header_progress(s,f,ox,oy,filter_name,position);
    }
#ifdef GUIDE_HOST_HINTS
    if (detail) {
        const char *stages[]={gs(GS_DISCOVER),gs(GS_HINT),gs(GS_SOLUTION)};
        for (int i=0;i<3;i++) {
            int active=hint_expert ? i==2 : i+1==hint_stage;
            rect(s,ox+15+i*205,oy+50,195,28,active?0x305d7d:0x263342);
            text(s,f,ox+21+i*205,oy+53,184,stages[i]);
        }
    }
    SDL_Rect clip={(Sint16)(ox+15),(Sint16)(oy+(detail?82:48)),610,(Uint16)(detail?326:370)};
#else
    SDL_Rect clip={(Sint16)(ox+15),(Sint16)(oy+48),610,370};
#endif
    SDL_SetClipRect(s,&clip);
    if (detail && guide_visible(g,g->selected)) {
#ifdef GUIDE_HOST_HINTS
        if (image) { SDL_Rect dst={(Sint16)(ox+15),(Sint16)(oy+82),0,0}; SDL_BlitSurface(image,NULL,s,&dst); }
        detail_content(s,f,&g->entries[g->selected],ox+(image?235:15),oy+82,detail_scroll,1,image!=NULL);
#else
        if (image) { SDL_Rect dst={(Sint16)(ox+15),(Sint16)(oy+48-detail_scroll),0,0}; SDL_BlitSurface(image,NULL,s,&dst); }
        detail_content(s,f,&g->entries[g->selected],ox+15,oy+48,detail_scroll,1,image ? image->h+(image_is_symbol?36:12) : 0);
#endif
    } else {
        int y=oy+48-scroll, have_phase=0, phase=0;
        for (size_t i=0;i<g->count;i++) {
            const Entry *e=&g->entries[i]; if (!guide_visible(g,i)) continue;
            if (!have_phase || e->phase!=phase) {
                if (list_header_fits(y,oy+48,oy+418)) {
                    const char *chapter=e->chapter, *p=chapter; int count=0,x=0;
                    while(*p){(void)miyoo_utf8_next(&p);count++;}
                    int width=count*22+2;
                    SDL_Surface *header=SDL_CreateRGBSurface(SDL_SWSURFACE,width,34,s->format->BitsPerPixel,s->format->Rmask,s->format->Gmask,s->format->Bmask,s->format->Amask);
                    if(header) {
                        SDL_FillRect(header,NULL,SDL_MapRGB(header->format,0x14,0x1f,0x30));
                        while(*chapter) {
                            const char *start=chapter; char glyph[5]; size_t len;
                            (void)miyoo_utf8_next(&chapter);len=(size_t)(chapter-start);
                            if(len>4)len=1;
                            memcpy(glyph,start,len);glyph[len]=0;
                            miyoo_text(header,x,3,3,glyph,0xf0f0f0);x+=22;
                        }
                        SDL_Rect dst={(Sint16)(ox+18),(Sint16)y,(Uint16)(width>600?600:width),34};
                        SDL_SoftStretch(header,NULL,s,&dst);SDL_FreeSurface(header);
                    }
                }
                y+=LIST_HEADER_HEIGHT; phase=e->phase; have_phase=1;
            }
            if (y>=oy+48 && y+LIST_ROW_HEIGHT<=oy+418) {
                ui_row(s,ox+15,y,610,LIST_ROW_HEIGHT-2,i==g->selected);
                draw_check(s,ox+22,y+10,check_kind(e));
                if(!e->checked && auto_query && auto_capability && auto_capability(e->id) && auto_mark(e->id)=='?')text(s,f,ox+22,y+9,20,"?");
                int title_width=0;
                if(i==g->selected)guide_font_size(f,e->title,&title_width,NULL);
                if(i==g->selected && title_width>570)
                    guide_marquee_draw(s,f,ox+49,y+9,570,e->title,list_marquee_offset(title_width,570,list_elapsed));
                else text(s,f,ox+49,y+9,570,e->title);

            }
            y+=LIST_ROW_HEIGHT;
        }
        if (!have_phase) text(s,f,ox+20,oy+58,600,gs(GS_EMPTY));
    }
    SDL_SetClipRect(s,NULL);
    if(failed){rect(s,ox+15,oy+389,610,28,0x101827);text(s,f,ox+22,oy+392,590,gs(GS_ERROR));}
    if(menu)ui_footer(s,f,gs(GS_FILTER_KEYS),options[choice]>=3 && options[choice]<3+GUIDE_GROUP_MAX?gs(GS_FILTER_EXTRA):gs(GS_SWITCH_SHORT));
#ifdef GUIDE_HOST_HINTS
    else if(detail)ui_footer(s,f,gs(GS_DETAIL),gs(GS_DETAIL_HINT));
#else
    else if(detail)ui_footer(s,f,gs(GS_DETAIL),gs(GS_SWITCH));
#endif
    else ui_footer(s,f,gs(GS_LIST),gs(GS_SWITCH));
    if (menu) {
        rect(s,ox+15,oy+48,610,370,0x141f30);
        int start=choice>7?choice-7:0;
        for (int i=start;i<option_count && i<start+8;i++) { int y=oy+66+(i-start)*42, option=options[i]; char line[256];
            ui_row(s,ox+20,y-3,600,39,i==choice);
            if(option<3) snprintf(line,sizeof line,"%s%s",option==filter?"* ":"  ",labels[option]);
            else if(option==4+GUIDE_GROUP_MAX)snprintf(line,sizeof line,"%s%s",filter==3?"* ":"  ",labels[3]);
            else if(option<3+GUIDE_GROUP_MAX)snprintf(line,sizeof line,"[%c]%s %s",(g->hidden_groups&(1u<<(option-3)))?' ':'x',g->exclusive_group==(unsigned)(option-2)?"*":" ",g->groups[option-3].name);
            else snprintf(line,sizeof line,"%s",gs(GS_SHOW_ALL));
            if(i==choice && option>=3 && option<3+GUIDE_GROUP_MAX) {
                char mark[8];snprintf(mark,sizeof mark,"[%c]%s",(g->hidden_groups&(1u<<(option-3)))?' ':'x',g->exclusive_group==(unsigned)(option-2)?"*":" ");
                text(s,f,ox+30,y,65,mark);
                group_marquee_text(s,f,ox+100,y,515,g->groups[option-3].name,marquee_elapsed);
            } else text(s,f,ox+30,y,575,line);
        }

    }
}
/* Filter availability comes from this guide's actual flags and group data. */
static int guide_filter_back(SDLKey key) {return key==SDLK_LCTRL || key==SDLK_LSHIFT;}
static int guide_filter_options(const Guide *g,int *options,unsigned *available) {
    unsigned groups=0;int core=0,n=0;
    for(size_t i=0;i<g->count;i++){
        const char *p=g->entries[i].flags;groups|=g->entries[i].groups;
        while(*p){const char *end=strchr(p,',');size_t len=end?(size_t)(end-p):strlen(p);if(len==4&&!strncmp(p,"core",4))core=1;if(!end)break;p=end+1;}
    }
    options[n++]=0;options[n++]=1;if(core)options[n++]=2;
    for(unsigned i=0;i<g->group_count;i++)
        if(strcmp(g->groups[i].id,"manual_check") || (groups&(1u<<i)))options[n++]=3+(int)i;
    if(g->group_count)options[n++]=3+GUIDE_GROUP_MAX;
    if(auto_query && auto_capability && strcmp(g->game,"paper-mario-pal"))options[n++]=4+GUIDE_GROUP_MAX;
    *available=groups;return n;
}
static void guide_filter_sanitize(Guide *g,unsigned available) {
    g->hidden_groups&=available;
    if(g->exclusive_group>GUIDE_GROUP_MAX || (g->exclusive_group && !(available&(1u<<(g->exclusive_group-1)))))g->exclusive_group=0;
}
/* Last selection is keyed by stable game and package IDs, never a list index. */
static int guide_last_path(const MiyooGuideConfig *cfg,char path[1024]) {
    return cfg && cfg->settings && cfg->game_id && *cfg->game_id && snprintf(path,1024,"%s.last",cfg->settings)<1024;
}
static int guide_last_load(const MiyooGuideConfig *cfg,char id[64]) {
    char path[1024],line[256],*tab;struct stat st;FILE *f;id[0]=0;
    if(!guide_last_path(cfg,path) || lstat(path,&st) || !S_ISREG(st.st_mode) || st.st_size<1 || st.st_size>200 || !(f=fopen(path,"rb")))return 0;
    if(!fgets(line,sizeof line,f) || !strchr(line,'\n') || fgetc(f)!=EOF){fclose(f);return 0;}fclose(f);line[strcspn(line,"\r\n")]=0;
    tab=strchr(line,'\t');if(!tab)return 0;*tab++=0;
    if(strcmp(line,cfg->game_id) || !*tab || strlen(tab)>=64 || strspn(tab,"abcdefghijklmnopqrstuvwxyz0123456789-_")!=strlen(tab))return 0;
    strcpy(id,tab);return 1;
}
static int guide_last_save(const MiyooGuideConfig *cfg,const char *id) {
    char path[1024],tmp[1100];struct stat st;int fd,ok;FILE *f;
    if(!guide_last_path(cfg,path) || !id || !*id || strlen(id)>=64 || strspn(id,"abcdefghijklmnopqrstuvwxyz0123456789-_")!=strlen(id) || strspn(cfg->game_id,"abcdefghijklmnopqrstuvwxyz0123456789-_")!=strlen(cfg->game_id))return -1;
    if(!lstat(path,&st) && !S_ISREG(st.st_mode))return -1;
    if(snprintf(tmp,sizeof tmp,"%s.tmpXXXXXX",path)>=(int)sizeof tmp)return -1;
    fd=mkstemp(tmp);if(fd<0)return -1;f=fdopen(fd,"w");if(!f){close(fd);unlink(tmp);return -1;}
    ok=fprintf(f,"%s\t%s\n",cfg->game_id,id)>0 && !fflush(f) && !fsync(fd);if(fclose(f))ok=0;
    if(ok && rename(tmp,path))ok=0;
    if(!ok)unlink(tmp);
    return ok?0:-1;
}
static void guide_group_locale(Guide *g,const char *path,int language) {
    const char *langs[]={"en","de","fr","es"};char prefix[24],line[512];
    if(language<0||language>3||language==1)return;
    snprintf(prefix,sizeof prefix,"#group-%s\t",langs[language]);
    FILE *f=fopen(path,"r");if(!f)return;
    while(fgets(line,sizeof line,f)){if(strncmp(line,prefix,strlen(prefix)))continue;
        char *id=line+strlen(prefix),*name=strchr(id,'\t');if(!name)continue;*name++=0;name[strcspn(name,"\r\n")]=0;
        if(!*name||strlen(name)>=128)continue;
        for(unsigned i=0;i<g->group_count;i++)if(!strcmp(id,g->groups[i].id))strcpy(g->groups[i].name,name);
    }fclose(f);
}
/* An app may supply group metadata for one exact guide when no central file exists. */
static int guide_groups_for(Guide *g,const char *tsv,char groups_path[1024]) {
    const char *slash=strrchr(tsv,'/');struct stat st;
    if(!slash || snprintf(groups_path,1024,"%.*s/groups.tsv",(int)(slash-tsv),tsv)>=1024)return -1;
    int result=guide_load_groups(g,groups_path);
    if(result==1){const char *game=getenv("GUIDE_GROUPS_GAME"),*guide=getenv("GUIDE_GROUPS_GUIDE"),*path=getenv("GUIDE_GROUPS_PATH");
        if(game && guide && path && !strcmp(g->game,game) && !strcmp(g->guide,guide) && !lstat(path,&st) && S_ISREG(st.st_mode) && strlen(path)<1024){
            strcpy(groups_path,path);result=guide_load_groups(g,groups_path);
        }
    }
    return result;
}
static int guide_refresh_auto(Guide *g, char *status) {
    int changed=0;
    for(size_t i=0;i<g->count;i++) {
        char mark=auto_mark(g->entries[i].id);
        int done=(mark=='+');
        if(status[i]!=mark) { status[i]=mark; changed=1; }
        if(g->entries[i].auto_done!=done) { g->entries[i].auto_done=done; changed=1; }
    }
    return changed;
}
static void guide_add_method_groups(Guide *g) {
    /* Reuse the existing group filter for recognition method, scoped to ports
       with a registered capability callback. Paper Mario retains its menu. */
    if (auto_query && auto_capability && strcmp(g->game,"paper-mario-pal") && g->group_count+2<=GUIDE_GROUP_MAX) {
        unsigned automatic=g->group_count++, manual=g->group_count++;
        strcpy(g->groups[automatic].id,"method_auto");strcpy(g->groups[automatic].name,gs(GS_AUTOMATIC));
        strcpy(g->groups[manual].id,"method_manual");strcpy(g->groups[manual].name,gs(GS_MANUAL));
        for(size_t i=0;i<g->count;i++)g->entries[i].groups|=1u<<(auto_capability(g->entries[i].id)?automatic:manual);
    }
}
static SDL_Surface *detail_image(SDL_Surface *image,const char *tsv,const Guide *g,int detail) {
    if (image) { SDL_FreeSurface(image); image=NULL; }
    if (detail) {
        SDL_Surface *raw=guide_image(tsv,g,&g->entries[g->selected]);
        if(getenv("MM_MENU_KEYS"))fprintf(stderr,"UG BMP %s %dx%d\n",g->entries[g->selected].id,raw?raw->w:0,raw?raw->h:0);
        if (raw && raw->w>0 && raw->h>0) {
            int w=raw->w,h=raw->h;
            if(image_is_symbol && symbol_size && w==h && w<symbol_size) w=h=symbol_size;
            if (w>200) { h=h*200/w; w=200; }
            if (h>130) { w=w*130/h; h=130; }
            if (w>0 && h>0) { image=SDL_CreateRGBSurface(SDL_SWSURFACE,w,h,raw->format->BitsPerPixel,raw->format->Rmask,raw->format->Gmask,raw->format->Bmask,raw->format->Amask); if (image && SDL_SoftStretch(raw,NULL,image,NULL)<0) { SDL_FreeSurface(image); image=NULL; } }
        }
        if (raw) SDL_FreeSurface(raw);
    }
    return image;
}
int miyoo_guide_screen(SDL_Surface *surface, void (*show)(void), void (*key)(int,int),
                       int (*close_requested)(void), const MiyooGuideConfig *cfg, const char *tsv,
                       const char *progress) {
    Guide *g=guide_load_new(tsv); GuideFont *f=NULL; int result=0, scroll=0, error=0, progress_writable=1, running=1, dirty=1;
    int pending_save=0, detail=0, filter=0, menu=0, choice=0, detail_scroll[GUIDE_MAX]={0},options[GUIDE_GROUP_MAX+6],option_count;
    unsigned available=0,declared_groups=0;
    char game_name[128];ui_game_name(cfg?cfg->game_id:NULL,game_name);
    Uint32 marquee_start=SDL_GetTicks(),list_start=marquee_start;int marquee_last=-1,list_last=-1,list_active=0;
    size_t list_selected=(size_t)-1;
    SDL_Surface *image=NULL;
    if (!g || !cfg || !cfg->game_id || !cfg->settings || strcmp(g->game,cfg->game_id)) { result=1; goto done; }
    { char groups_path[1024];
      if(!guide_groups_for(g,tsv,groups_path)){guide_legacy_group_names(g,guide_language);guide_group_locale(g,groups_path,guide_language);}
    }
#ifdef GUIDE_HOST_HINTS
    load_hints(tsv); hint_stage=1; hint_expert=0;
#endif
    for(size_t i=0;i<g->count;i++)declared_groups|=g->entries[i].groups;
    if(declared_groups && !strcmp(g->game,"paper-mario-pal") && g->group_count>=4 && !strcmp(g->groups[0].id,"merlow")) {
        unsigned manual=GUIDE_GROUP_MAX;
        for(unsigned i=0;i<g->group_count;i++)if(!strcmp(g->groups[i].id,"manual_check"))manual=i;
        if(manual==GUIDE_GROUP_MAX && g->group_count<GUIDE_GROUP_MAX){manual=g->group_count++;strcpy(g->groups[manual].id,"manual_check");strcpy(g->groups[manual].name,gs(GS_MANUAL_CHECK));}
        if(manual<GUIDE_GROUP_MAX)for(size_t i=0;i<g->count;i++) if(!auto_query || !auto_capability || !auto_capability(g->entries[i].id)) g->entries[i].groups|=1u<<manual;
    }
    /* Every MM row has a read-only detector. */
    option_count=guide_filter_options(g,options,&available);
    guide_apply_locale(g,tsv,guide_language);
    error=progress_load(g,progress)<0;
    for(size_t i=0;i<g->count;i++)g->entries[i].checked=0;
    if(error)progress_writable=0;
    for(size_t i=0;i<g->count;i++) g->entries[i].auto_done=(auto_mark(g->entries[i].id)=='+');
    { int open; guide_settings_load(cfg->settings,guide_settings_package,&g->hidden_groups,&open,&g->exclusive_group);guide_filter_sanitize(g,available); if(open){filter=1;guide_set_filter(g,1,"","");} else if(!guide_visible(g,g->selected))guide_move(g,1); }
    scroll=list_keep_visible(g,0,370);
    f=(GuideFont *)1;
    if(guide_last_save(cfg,guide_settings_package))error=1;
    char auto_status[GUIDE_MAX]={0};
    while (running) {
        /* Refresh only the volatile automatic result; checked is manual progress. */
        int auto_changed=guide_refresh_auto(g,auto_status);
        if (auto_changed) {
            if (!guide_visible(g,g->selected)) guide_move(g,1);
            scroll=list_keep_visible(g,scroll,370);
            dirty=1;
        }
        if (close_requested && close_requested()) break;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type==SDL_QUIT) { result=-1; running=0; break; }
            if (e.type==SDL_KEYUP) { if (key) key(e.key.keysym.sym,0); continue; }
            if (e.type!=SDL_KEYDOWN) continue;
            SDLKey k=e.key.keysym.sym;
            if ((k==SDLK_F1 || k==SDLK_F2 || k==SDLK_F3) && key) { key(k,1); dirty=1; continue; }
            if (k==SDLK_ESCAPE || k==SDLK_q) { running=0; break; }
            if (k==SDLK_RCTRL && port_image_action) {
                int decision=0;
                ui_notice(surface,f,gs(GS_IMAGE_TITLE),gs(GS_GENERATE_IMAGES),gs(GS_IMAGE_DECIDE));show();
                while(!decision) {
                    SDL_Event ie;
                    if(close_requested && close_requested()){running=0;break;}
                    while(SDL_PollEvent(&ie)) {
                        if(ie.type==SDL_QUIT){result=-1;running=0;decision=-1;break;}
                        if(ie.type==SDL_KEYUP && key)key(ie.key.keysym.sym,0);
                        if(ie.type==SDL_KEYDOWN && (ie.key.keysym.sym==SDLK_SPACE||ie.key.keysym.sym==SDLK_RETURN)){decision=1;break;}
                        if(ie.type==SDL_KEYDOWN && (ie.key.keysym.sym==SDLK_LCTRL||ie.key.keysym.sym==SDLK_ESCAPE||ie.key.keysym.sym==SDLK_RCTRL)){decision=-1;break;}
                    }
                    if(!decision)SDL_Delay(15);
                }
                if(decision==1) {
                        int ack=0;
                        ui_notice(surface,f,gs(GS_IMAGE_TITLE),gs(GS_CREATING_IMAGES),NULL);show();
                        int code=port_image_action(port_image_context);
                        if(detail) {
                            image=detail_image(image,tsv,g,detail);
                            detail_scroll[g->selected]=0;
                        }
                        ui_notice(surface,f,gs(GS_IMAGE_TITLE),image_port_status(code),gs(GS_CONFIRM));show();
                        while(!ack) {
                            SDL_Event ie;
                            if(close_requested && close_requested()){running=0;break;}
                            while(SDL_PollEvent(&ie)) {
                                if(ie.type==SDL_QUIT){result=-1;running=0;ack=1;break;}
                                if(ie.type==SDL_KEYUP && key)key(ie.key.keysym.sym,0);
                                if(ie.type==SDL_KEYDOWN && (ie.key.keysym.sym==SDLK_SPACE||ie.key.keysym.sym==SDLK_RETURN||ie.key.keysym.sym==SDLK_LCTRL||ie.key.keysym.sym==SDLK_ESCAPE)){ack=1;break;}
                            }
                            if(!ack)SDL_Delay(15);
                        }
                }
                dirty=1;continue;
            }
            int visible=guide_visible(g,g->selected); size_t previous=g->selected; int save=0, old_choice=choice, old_menu=menu;
            if (menu) {
                if (guide_filter_back(k)) menu=0;
                else if (k==SDLK_UP) choice=(choice+option_count-1)%option_count;
                else if (k==SDLK_DOWN) choice=(choice+1)%option_count;
                else if (k==SDLK_LALT && options[choice]>=3 && options[choice]<3+GUIDE_GROUP_MAX) {
                    unsigned selected=(unsigned)(options[choice]-2);g->exclusive_group=(g->exclusive_group==selected)?0:selected;
                    if(!guide_visible(g,g->selected))guide_move(g,1);
                    if(guide_settings_save(cfg->settings,guide_settings_package,g->hidden_groups,filter==1,g->exclusive_group))error=1;
                    save=g->selected!=previous;
                }
                else if (k==SDLK_SPACE || k==SDLK_RETURN) {
                    int option=options[choice];
                    if(option<3){filter=option;menu=0;guide_set_filter(g,filter==1,"",filter==2?"core":"");}
                    else if(option==4+GUIDE_GROUP_MAX){filter=3;menu=0;guide_set_filter(g,2,"","");}
                    else {if(option==3+GUIDE_GROUP_MAX){g->hidden_groups=0;g->exclusive_group=0;}else g->hidden_groups^=1u<<(option-3);if(!guide_visible(g,g->selected))guide_move(g,1);}
                    if(guide_settings_save(cfg->settings,guide_settings_package,g->hidden_groups,filter==1,g->exclusive_group))error=1;
                    save=g->selected!=previous;
                }
            } else if (k==SDLK_LCTRL) {
                if (detail) { detail=0; if (image) { SDL_FreeSurface(image); image=NULL; } } else { running=0; break; }
            } else if (k==SDLK_UP || k==SDLK_DOWN) {
                if (detail && visible) {
                    int h=guide_font_lineskip(f); if (h<1) h=23;
                    #ifdef GUIDE_HOST_HINTS
                    int max=detail_content(surface,f,&g->entries[g->selected],0,0,0,0,image!=NULL)-326;
#else
                    int max=detail_content(surface,f,&g->entries[g->selected],0,0,0,0,image ? image->h+(image_is_symbol?36:12) : 0)-370;
#endif
                    if (max<0) max=0;
                    int v=detail_scroll[g->selected]+(k==SDLK_DOWN?h:-h);
                    detail_scroll[g->selected]=v<0?0:v>max?max:v;
                } else if (!detail) { guide_move(g,k==SDLK_DOWN?1:-1); save=g->selected!=previous; }
#ifdef GUIDE_HOST_HINTS
            } else if (detail && (k==SDLK_m || k==SDLK_LSHIFT)) {
                hint_expert=!hint_expert; if (!hint_expert) hint_stage=1; detail_scroll[g->selected]=0;
            } else if (detail && !hint_expert && (k==SDLK_LEFT || k==SDLK_RIGHT)) {
                hint_stage+=k==SDLK_RIGHT?1:-1; if (hint_stage<1) hint_stage=1; if (hint_stage>3) hint_stage=3;
                detail_scroll[g->selected]=0;
#endif
            } else if (!detail && (k==SDLK_LEFT || k==SDLK_RIGHT)) {
                list_jump_chapter(g,k==SDLK_RIGHT?1:-1); save=g->selected!=previous;
            } else if (k==SDLK_SPACE || k==SDLK_RETURN) {
                if (visible && !detail) {
                    detail=1; hint_stage=1; detail_scroll[g->selected]=0;
                    image=detail_image(image,tsv,g,detail);
                }
            } else if (k==SDLK_LSHIFT && !detail) { menu=1; choice=0;for(int i=0;i<option_count;i++)if(options[i]==filter)choice=i; }
            else if (k==SDLK_LALT && visible) {
                detail=!detail;
                image=detail_image(image,tsv,g,detail);
#ifdef GUIDE_HOST_HINTS
                if (detail) hint_stage=1;
#endif
            }
            group_marquee_selection(old_menu,old_choice,menu,choice,SDL_GetTicks(),&marquee_start,&marquee_last);
            scroll=list_keep_visible(g,scroll,370); dirty=1;
            if(save && progress_writable) pending_save=1;
            if(getenv("MM_MENU_KEYS")) break;
        }
        Uint32 now=SDL_GetTicks(),elapsed=now-marquee_start;
        int list_visible=running && !menu && !detail && g->selected<g->count && guide_visible(g,g->selected);
        if(!list_visible || !list_active || list_selected!=g->selected) {
            list_start=now; list_last=-1; list_selected=g->selected;
        }
        list_active=list_visible;
        if(list_visible) {
            int width=0; guide_font_size(f,g->entries[g->selected].title,&width,NULL);
            if(width>570) {
                int offset=list_marquee_offset(width,570,now-list_start);
                if(offset!=list_last){list_last=offset;dirty=1;}
            }
        }
        if(running && menu && options[choice]>=3 && options[choice]<3+GUIDE_GROUP_MAX){
            int width=0;guide_font_size(f,g->groups[options[choice]-3].name,&width,NULL);
            int offset=group_marquee_offset(width,515,elapsed);
            if(offset!=marquee_last){marquee_last=offset;dirty=1;}
        }
        if (running && dirty) { if(getenv("MM_MENU_KEYS"))fprintf(stderr,"UG %s %d %d %d %d %c\n",g->entries[g->selected].id,guide_language,detail,hint_stage,menu,auto_mark(g->entries[g->selected].id)); draw(surface,f,g,scroll,error,detail,detail_scroll[g->selected],filter,menu,choice,options,option_count,image,elapsed,now-list_start,game_name); show(); dirty=0; }
        if (running) SDL_Delay(15);
    }

done:
    if(pending_save && progress_save(g,progress)) fprintf(stderr,"MM guide: cursor write failed\n");
    /* Discard queued presses even on an opening error; preserve releases and quit. */
    { SDL_Event pending; while (!getenv("MM_MENU_KEYS") && SDL_PollEvent(&pending)) {
        if (pending.type==SDL_QUIT) result=-1;
        else if (pending.type==SDL_KEYUP && key) key(pending.key.keysym.sym,0);
    } }
    if (image) SDL_FreeSurface(image);
    free(g); return result;
}

/* Packages are directories under a fixed root; paths and IDs never come from manifests. */
#include <dirent.h>
#include <sys/stat.h>
#include "guide/strings.h"
#include <ctype.h>
#define GUIDE_PACKAGE_MAX 32
struct guide_package { char id[64], name[128], tsv[1024]; int automatic; };
static int plain_path(const char *p, int directory) {
    struct stat st; return !lstat(p,&st) && (directory ? S_ISDIR(st.st_mode) : S_ISREG(st.st_mode));
}

static int package_id(const char *s) {
    return *s && strlen(s)<64 && strspn(s,"abcdefghijklmnopqrstuvwxyz0123456789-_")==strlen(s);
}
static int package_read(const char *root,const char *id,const char *game_id,struct guide_package *p) {
    char dir[1024], manifest[1024], line[256], *v; int gotid=0,gotname=0,gotauto=0; char localized[4][128]={{0}}; unsigned gotlocalized=0;
    if (!package_id(id) || !strcmp(id,"paper-mario-standard")) return 0;
    if (snprintf(dir,sizeof dir,"%s/%s",root,id)>=(int)sizeof dir || !plain_path(dir,1)) return 0;
    if (snprintf(manifest,sizeof manifest,"%s/manifest.ini",dir)>=(int)sizeof manifest || !plain_path(manifest,0)) return 0;
    FILE *f=fopen(manifest,"rb"); if(!f)return 0;
    memset(p,0,sizeof *p);
    while(fgets(line,sizeof line,f)) {
        if(!strchr(line,'\n')&&!feof(f))goto bad;
        line[strcspn(line,"\r\n")]=0; if(!*line||line[0]=='#')continue;
        v=strchr(line,'='); if(!v)goto bad; *v++=0;
        if(!strcmp(line,"id")) { if(gotid++||strcmp(v,id))goto bad; strcpy(p->id,v); }
        else if(!strcmp(line,"name")) { if(gotname++||!*v||strlen(v)>=sizeof p->name)goto bad; for(const unsigned char *q=(const unsigned char*)v;*q;q++)if(*q<32||*q==127)goto bad; strcpy(p->name,v); }
        else if(!strncmp(line,"name_",5)) { const char *codes[]={"en","de","fr","es"}; int idx; for(idx=0;idx<4;idx++)if(!strcmp(line+5,codes[idx]))break; if(idx==4 || (gotlocalized&(1u<<idx)) || !*v || strlen(v)>=128)goto bad; for(const unsigned char *q=(const unsigned char*)v;*q;q++)if(*q<32||*q==127)goto bad; strcpy(localized[idx],v); gotlocalized|=1u<<idx; }
        else if(!strcmp(line,"auto")) { if(gotauto++ || (strcmp(v,"none")&&strcmp(v,"paper-mario-pal-v1")))goto bad; p->automatic=!strcmp(v,"paper-mario-pal-v1"); }
        else goto bad;
    }
    if(ferror(f)||!gotid||!gotname)goto bad;
    fclose(f);
    if(localized[guide_language][0])strcpy(p->name,localized[guide_language]);
    if(snprintf(p->tsv,sizeof p->tsv,"%s/guide.tsv",dir)>=(int)sizeof p->tsv || !plain_path(p->tsv,0))return 0;
    struct stat st; if(lstat(p->tsv,&st) || st.st_size<0 || st.st_size>2097152) return 0;
    Guide *g=guide_load_new(p->tsv); if(!g)return 0; int match=!strcmp(g->game,game_id); free(g); return match;
bad: fclose(f);return 0;
}
static int package_cmp(const void *a,const void *b) { return strcmp(((const struct guide_package *)a)->id,((const struct guide_package *)b)->id); }
static int scan_packages(const char *root,const char *legacy,const char *game_id,struct guide_package *p) {
    int n=0; Guide *g;
    if(legacy && !strcmp(game_id,"paper-mario-pal") && plain_path(legacy,0) && (g=guide_load_new(legacy))) {int match=!strcmp(g->game,game_id);free(g);if(match){ memset(&p[n],0,sizeof p[n]);strcpy(p[n].id,"paper-mario-standard");{ const char *names[]={"Standard","Standard","Standard","Estándar"};strcpy(p[n].name,names[guide_language]); } if(strlen(legacy)>=sizeof p[n].tsv)return 0;strcpy(p[n].tsv,legacy);p[n++].automatic=1;}}
    if(!plain_path(root,1))return n;
    DIR *d=opendir(root); if(!d)return n; struct dirent *ent;
    while(n<GUIDE_PACKAGE_MAX && (ent=readdir(d))) {if(!strcmp(ent->d_name,"standard") && !strcmp(game_id,"paper-mario-pal"))continue;struct guide_package candidate;if(package_read(root,ent->d_name,game_id,&candidate))p[n++]=candidate;}
    closedir(d); if(n>1)qsort(p+(p[0].automatic && !strcmp(p[0].id,"paper-mario-standard")),n-(p[0].automatic && !strcmp(p[0].id,"paper-mario-standard")),sizeof *p,package_cmp);return n;
}
int miyoo_guide_packages(SDL_Surface *surface, void (*show)(void),void (*key)(int,int),int (*close_requested)(void),const MiyooGuideConfig *cfg,const char *legacy) {
    if(!cfg || !cfg->game_id || !*cfg->game_id || !cfg->root || !cfg->progress || !cfg->settings)return 1;
    const char *root=cfg->root,*progress=cfg->progress;
    struct guide_package p[GUIDE_PACKAGE_MAX]; int count,selected=0,result=0,force_selection=0;
    int (*saved_query)(void *,const char *)=auto_query;void *saved_context=auto_context;
again:
    count=scan_packages(root,legacy,cfg->game_id,p);selected=0;
    char last_id[64];int has_last=guide_last_load(cfg,last_id),last_match=0;
    if(has_last)for(int i=0;i<count;i++)if(!strcmp(last_id,p[i].id)){selected=i;last_match=1;break;}
    if(!count) {
        return 1;
    }
    int show_selection=force_selection || !count || (count>1 && !last_match);
    if(show_selection) {
        GuideFont *f=(GuideFont *)1; int running=1,dirty=1;
        while(running) {
            if(close_requested&&close_requested()){result=2;break;}
            SDL_Event e;while(SDL_PollEvent(&e)) {
                if(e.type==SDL_QUIT){result=-1;running=0;break;}
                if(e.type==SDL_KEYUP){if(key)key(e.key.keysym.sym,0);continue;}
                if(e.type!=SDL_KEYDOWN)continue;
                SDLKey k=e.key.keysym.sym;
                if(k==SDLK_ESCAPE||k==SDLK_q||k==SDLK_LCTRL){result=2;running=0;break;}
#if !defined(MIYOO)
                if(count && k==SDLK_LALT && p[selected].automatic && getenv("GUIDE_HOST_IMAGE_PREVIEW")) {
                    static const char *const msg[]={"Device required for image generation.","Bilderzeugung benötigt das Gerät.","Appareil requis pour les images.","Se necesita el dispositivo para imágenes."};
                    ui_notice(surface,f,gs(GS_IMAGE_TITLE),msg[guide_language],gs(GS_CONFIRM));show();
                    int ack=0;while(!ack){SDL_Event preview_event;if(close_requested&&close_requested()){result=2;running=0;break;}
                        while(SDL_PollEvent(&preview_event)){if(preview_event.type==SDL_QUIT){result=-1;running=0;ack=1;break;}
                            if(preview_event.type==SDL_KEYUP&&key)key(preview_event.key.keysym.sym,0);
                            if(preview_event.type==SDL_KEYDOWN&&(preview_event.key.keysym.sym==SDLK_SPACE||preview_event.key.keysym.sym==SDLK_RETURN||preview_event.key.keysym.sym==SDLK_LCTRL||preview_event.key.keysym.sym==SDLK_ESCAPE)){ack=1;break;}}
                        if(!ack)SDL_Delay(15);
                    }dirty=1;continue;
                }
#endif
                if(count && k==SDLK_LALT && port_image_action) {
                    static const char *const waitmsg[]={"Creating images...","Bilder werden ergaenzt...","Creation des images...","Creando imagenes..."};
                    ui_notice(surface,f,gs(GS_IMAGE_TITLE),waitmsg[guide_language],NULL);show();
                    int code=port_image_action(port_image_context);
                    ui_notice(surface,f,gs(GS_IMAGE_TITLE),image_port_status(code),gs(GS_CONFIRM));show();
                    int ack=0;while(!ack){SDL_Event ie;if(close_requested&&close_requested()){result=2;running=0;break;}while(SDL_PollEvent(&ie)){if(ie.type==SDL_QUIT){result=-1;running=0;ack=1;break;}if(ie.type==SDL_KEYUP&&key)key(ie.key.keysym.sym,0);if(ie.type==SDL_KEYDOWN&&(ie.key.keysym.sym==SDLK_SPACE||ie.key.keysym.sym==SDLK_RETURN||ie.key.keysym.sym==SDLK_LCTRL||ie.key.keysym.sym==SDLK_ESCAPE)){ack=1;break;}}if(!ack)SDL_Delay(15);}dirty=1;continue;
                }
                if(count&&k==SDLK_UP)selected=(selected+count-1)%count;
                if(count&&k==SDLK_DOWN)selected=(selected+1)%count;
                if(count&&(k==SDLK_SPACE||k==SDLK_RETURN)){running=0;break;}dirty=1;
            }
            if(dirty&&running){
            int ox=(surface->w-640)/2,oy=(surface->h-480)/2,start=selected>7?selected-7:0;
            const char *extra="";ui_frame(surface);ui_title(surface,f,count?gs(GS_CHOOSE):gs(GS_NO_GUIDES));
            for(int i=start;i<count&&i<start+8;i++){int y=oy+52+(i-start)*42;ui_row(surface,ox+15,y,610,38,i==selected);text(surface,f,ox+24,y+7,590,p[i].name);}
#if !defined(MIYOO)
            if(count && p[selected].automatic && getenv("GUIDE_HOST_IMAGE_PREVIEW"))extra=gs(GS_IMAGE_PREVIEW);
#endif
            if(count && port_image_action){static const char *const label[]={"Y: Add images","Y: Bilder ergaenzen","Y: Ajouter images","Y: Anadir imagenes"};
              extra=label[guide_language];
            }
            ui_footer(surface,f,count?gs(GS_CHOOSE_KEYS):gs(GS_CHOOSE_EMPTY_KEYS),extra);
            show();dirty=0;}
            if(running)SDL_Delay(15);
        }

        if(result) {
            SDL_Event pending;
            while(SDL_PollEvent(&pending)) {
                if(pending.type==SDL_QUIT) result=-1;
                else if(pending.type==SDL_KEYUP && key) key(pending.key.keysym.sym,0);
            }
            return result==2?0:result;
        }
    }
    if(!count)return 0;
    char save[1200];
    if(!strcmp(p[selected].id,"paper-mario-standard")){if(snprintf(save,sizeof save,"%s",progress)>=(int)sizeof save)return 1;}
    else if(snprintf(save,sizeof save,"%s.%s",progress,p[selected].id)>=(int)sizeof save)return 1;
    miyoo_guide_set_auto((p[selected].automatic || (auto_game && auto_guide && !strcmp(cfg->game_id,auto_game) && !strcmp(p[selected].id,auto_guide)))?saved_query:NULL,saved_context);
    snprintf(guide_settings_package,sizeof guide_settings_package,"%s",p[selected].id);
    snprintf(guide_display_name,sizeof guide_display_name,"%s",p[selected].name);
    result=miyoo_guide_screen(surface,show,key,close_requested,cfg,p[selected].tsv,save);
    miyoo_guide_set_auto(saved_query,saved_context);if(result==3){force_selection=1;result=0;goto again;}return result;
}

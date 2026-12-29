#ifndef GUIDE_HINTS_H
#define GUIDE_HINTS_H
/* Host-only optional hints: bounded rows keyed by the existing stable ID. */
typedef struct { char id[64], intro[512], hint[512]; } Hint;
static Hint hints[GUIDE_MAX] SAVESTATE_EXCLUDE;
static size_t hint_count;
static int hint_expert, hint_stage=1;
static const Hint *find_hint(const char *id) {
    for (size_t i=0;i<hint_count;i++) if (!strcmp(hints[i].id,id)) return &hints[i];
    return NULL;
}
static void load_hints(const char *tsv) {
    char path[1024], line[1200]; const char *slash=strrchr(tsv,'/');
    hint_count=0; if (!slash) return;
    if (snprintf(path,sizeof path,"%.*s/hints.tsv",(int)(slash-tsv),tsv)>=(int)sizeof path) return;
    struct stat st; if (lstat(path,&st) || !S_ISREG(st.st_mode)) return;
    FILE *f=fopen(path,"rb"); if (!f) return;
    while (fgets(line,sizeof line,f)) {
        if (!strchr(line,'\n') && !feof(f)) { int c; while ((c=fgetc(f))!='\n' && c!=EOF) {} continue; }
        line[strcspn(line,"\r\n")]=0;
        char *a=strchr(line,'\t'); if (!a) continue; *a++=0;
        char *b=strchr(a,'\t'); if (!b) continue; *b++=0;
        if (!*line || !*a || !*b || strchr(b,'\t') || strlen(line)>=64 || strlen(a)>=512 || strlen(b)>=512 || find_hint(line) || hint_count>=GUIDE_MAX) continue;
        Hint *h=&hints[hint_count++]; strcpy(h->id,line); strcpy(h->intro,a); strcpy(h->hint,b);
    }
    fclose(f);
}
#endif

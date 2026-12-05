#ifndef MIYOO_UTF8_H
#define MIYOO_UTF8_H
/* Shared UTF-8 decoding and fixed-font width. */
static inline unsigned miyoo_utf8_next(const char **pp) {
    const unsigned char *p=(const unsigned char *)*pp; unsigned c=p[0], n=0, v;
    if (!c) return 0;
    if (c<0x80) { *pp+=1; return c; }
    if ((c&0xE0)==0xC0) { n=1; v=c&31; } else if ((c&0xF0)==0xE0) { n=2; v=c&15; } else if ((c&0xF8)==0xF0) { n=3; v=c&7; } else { *pp+=1; return '?'; }
    for (unsigned i=1;i<=n;i++) { if (!p[i] || (p[i]&0xC0)!=0x80) { *pp+=1; return '?'; } v=(v<<6)|(p[i]&63); }
    if ((n==1&&v<0x80)||(n==2&&v<0x800)||(n==3&&v<0x10000)||v>0x10FFFF||(v>=0xD800&&v<=0xDFFF)) { *pp+=n+1; return '?'; }
    *pp+=n+1; return v;
}
static inline int miyoo_utf8_width(const char *s,int k) { int n=0; while (*s) { (void)miyoo_utf8_next(&s); n+=8*k; } return n; }
#endif

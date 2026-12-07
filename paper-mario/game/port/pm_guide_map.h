#ifndef PM_GUIDE_MAP_H
#define PM_GUIDE_MAP_H
typedef int (*PmGuideRead)(void *ctx,int kind,int value);
typedef struct { PmGuideRead read; void *ctx; } PmGuideSource;
enum { PM_GUIDE_FLAG=0, PM_GUIDE_BADGE=1, PM_GUIDE_QUIZ=2, PM_GUIDE_KOOT=3, PM_GUIDE_CHEATO=4 };
int pm_guide_query(void *ctx,const char *id);
int pm_guide_supported(const char *id);
int pm_guide_live_query(void *ctx,const char *id);
#endif

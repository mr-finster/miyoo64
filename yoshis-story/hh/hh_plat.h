/* hh_plat.h: the platform side (display, audio output, input, files) as seen by the
 * port layer. hh_os.h has the kernel hooks (hh_plat_rsp_task, hh_plat_vi). */
#ifndef HH_PLAT_H
#define HH_PLAT_H

#if defined(TARGET_MIYOO)
/* data/ next to the executable (App/BanjoKazooie/data: every launcher in the Miyoo release hands
 * over to App/BanjoKazooie/launch.sh, which sets BK_DATA) -- notes/miyoo.md */
const char *hh_miyoo_home(void);
#define HH_CARD_ROOT "/mnt/SDCARD"
#if defined(MP3)
#define HH_DEFAULT_ROM "data/mp3.z64" /* unused: hh_card_setup always names the ROM */
#elif defined(MM64)
#define HH_DEFAULT_ROM "data/mm64.z64" /* unused: hh_card_setup always names the ROM */
#elif defined(DRM)
#define HH_DEFAULT_ROM "data/drm.z64" /* unused: hh_card_setup always names the ROM */
#else /* Q64 */
#define HH_DEFAULT_ROM "data/ys.z64" /* unused: hh_card_setup always names the ROM */
#endif
#define HH_DEFAULT_SAVE_DIR hh_miyoo_home()
#else
/* the desktop proxy runs in the build container, repo root at /work (dev.sh) */
#define HH_DEFAULT_ROM "baserom.us.z64"
#if defined(MP3)
#define HH_DEFAULT_SAVE_DIR "mp3_save"
#elif defined(MM64)
#define HH_DEFAULT_SAVE_DIR "mm64_save"
#elif defined(DRM)
#define HH_DEFAULT_SAVE_DIR "drm_save"
#else /* Q64 */
#ifdef YS_PAL
#define HH_DEFAULT_SAVE_DIR "ys_pal_save"
#else
#define HH_DEFAULT_SAVE_DIR "ys_save"
#endif
#endif
#endif

void hh_plat_init(void);
const char *hh_plat_save_dir(void);

extern unsigned int hh_frames;
extern unsigned int hh_vicount; /* the last VI tick (BK_EXIT_AT, BK_PADSCRIPT) */

/* strerror(errno): for files that cannot include <errno.h> (its errno macro breaks
 * libultra's OSContPad.errno member). */
const char *hh_last_error(void);     /* gfx tasks presented */

#endif

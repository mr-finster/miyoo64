/* Exercise the real PAL language setter and the Miyoo adapter together.
 * Language bank loading and multiplayer team renaming are outside this test. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "miyoo_i18n.h"

extern int32_t g_LanguageId;
extern void langSetEuropean(uint32_t selection);
uint8_t g_LoadType;
uintptr_t align32(uintptr_t p) { return (p + 31) & ~(uintptr_t)31; }
uint32_t fileGetInflatedSize(int32_t file, uint32_t type) { (void)file; (void)type; abort(); }
void *fileLoadToAddr(int32_t file, int32_t method, uint8_t *p, uint32_t size) {
    (void)file; (void)method; (void)p; (void)size; abort();
}
void mpGetTeamsWithDefaultName(uint8_t *mask) { *mask = 0; }
void mpSetTeamNamesToDefault(uint8_t mask) { (void)mask; }
const char *port_save_path(const char *name) {
    static char path[512];
    snprintf(path, sizeof(path), "%s/%s", getenv("M7_TEST_DIR"), name);
    return path;
}
int main(void) {
    /* mainmenu.c: English, French, German, Italian, Spanish. */
    const int expected[] = { ML_EN, ML_FR, ML_DE, ML_IT, ML_ES };
    assert(getenv("M7_TEST_DIR"));
    assert(menu_language_manual() == ML_AUTO);
    for (unsigned i = 0; i < 5; ++i) {
        langSetEuropean(i);
        assert(menu_language() == expected[i]);
    }
    for (int manual = ML_EN; manual < ML_COUNT; ++manual) {
        assert(menu_language_choose(manual));
        for (unsigned i = 0; i < 5; ++i) {
            langSetEuropean(i);
            assert(menu_language() == manual);
        }
    }
    return 0;
}

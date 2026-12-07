/* ARM test for the real, read-only save_file.c startup adapter. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game/save_file.h"
extern int port_sm64_saved_language(void);
static char directory[512];
const char *port_save_dir(void) { return directory; }
const char *port_save_path(const char *name) {
    static char path[640];
    snprintf(path, sizeof path, "%s/%s", directory, name);
    return path;
}
static void sign_menu(struct MainMenuSaveData *m) {
    unsigned sum = 0;
    m->signature.magic = 0x4849;
    for (size_t i = 0; i < sizeof(*m) - sizeof(m->signature.chksum); ++i)
        sum += ((unsigned char *)m)[i];
    m->signature.chksum = sum;
}
static void put(const char *name, const struct SaveBuffer *b) {
    FILE *f = fopen(port_save_path(name), "wb"); assert(f);
    assert(fwrite(b, 1, sizeof *b, f) == sizeof *b); assert(!fclose(f));
}
int main(void) {
    struct SaveBuffer b = {0}, check;
    const char *d = getenv("SM64_TEST_DIR"); assert(d && strlen(d) < sizeof directory);
    strcpy(directory, d);
    assert(port_sm64_saved_language() == 0);
    for (int language = 0; language < 3; ++language) {
        memset(&b, 0, sizeof b); b.menuData[0].language = language; sign_menu(&b.menuData[0]);
        put("eeprom.bin", &b); assert(port_sm64_saved_language() == language);
        FILE *f = fopen(port_save_path("eeprom.bin"), "rb"); assert(f);
        assert(fread(&check, 1, sizeof check, f) == sizeof check); fclose(f);
        assert(!memcmp(&check, &b, sizeof b));
    }
    b.menuData[0].signature.chksum ^= 1; b.menuData[1].language = 1; sign_menu(&b.menuData[1]);
    put("eeprom.bin", &b); assert(port_sm64_saved_language() == 1);
    b.menuData[1].signature.chksum ^= 1; put("eeprom.bin", &b); assert(port_sm64_saved_language() == 0);
    b.menuData[1].language = 99; sign_menu(&b.menuData[1]); put("eeprom.bin", &b); assert(port_sm64_saved_language() == 0);
    b.menuData[1].language = 2; sign_menu(&b.menuData[1]); put("eeprom.bin.tmp", &b);
    { FILE *f = fopen(port_save_path("eeprom.bin"), "wb"); assert(f); fclose(f); }
    assert(port_sm64_saved_language() == 2);
    { const char *path = getenv("SM64_REAL_EEPROM"), *want = getenv("SM64_REAL_LANGUAGE");
      if (path && want) { FILE *f = fopen(path, "rb"); assert(f);
        assert(fread(&b, 1, sizeof b, f) == sizeof b); fclose(f);
        put("eeprom.bin", &b); assert(port_sm64_saved_language() == atoi(want)); } }
    puts("SM64 saved language, backup copies and read-only fallbacks: ok");
    return 0;
}

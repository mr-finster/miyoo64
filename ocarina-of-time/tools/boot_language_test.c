/* Links the actual handheld SRAM-header reader; uses only synthetic files. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char dir[128];
const char *OotPsp_ResolveRootPath(const char *name, char *out, size_t size) {
    assert(snprintf(out, size, "%s/%s", dir, name) < (int)size); return out;
}
extern int port_oot_boot_language(void);
static void write_save(const char *suffix, int lang, int valid, int full) {
    char path[256]; unsigned char data[32768] = {0};
    const unsigned char magic[] = {0x98,0x09,0x10,0x21,'Z','E','L','D','A'};
    snprintf(path, sizeof path, "%s/oot-psp-save.bin%s", dir, suffix);
    data[2] = (unsigned char)lang; memcpy(data + 3, magic, sizeof magic);
    if (!valid) data[3] = 0;
    FILE *f = fopen(path, "wb"); assert(f);
    size_t n = full ? sizeof data : 16;
    assert(fwrite(data, 1, n, f) == n); assert(!fclose(f));
}
int main(void) {
    snprintf(dir, sizeof dir, "%s", "/tmp/oot-boot-language-XXXXXX"); assert(mkdtemp(dir));
    assert(port_oot_boot_language() == 0);
    for (int i=0;i<3;i++) { write_save("",i,1,1); assert(port_oot_boot_language()==i); }
    write_save("",1,0,1); assert(port_oot_boot_language()==0);
    write_save(".tmp",2,1,1); write_save("",0,1,0); assert(port_oot_boot_language()==2);
    return 0;
}

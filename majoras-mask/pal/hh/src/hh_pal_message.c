#include "z64font.h"
#include "miyoo_language.h"
extern int port_pal_language(void);
extern const void *HhPack_Ptr(uintptr_t vrom);

typedef struct { u32 data, table, count, size; } Bank;
static const Bank banks[] = {
#include "pal_banks.inc"
};
typedef struct { u16 id; u8 type, pad; uint32_t address; } Row;
_Static_assert(sizeof(Row)==8, "PAL MessageTableEntry layout");

/* Absolute PAL VROM for DmaMgr. FFFD marks the end of the last payload.
 * Match the original game's first-entry fallback. Do not binary-search DE. */
void HhPal_FindMessage(Font *font, u16 id) {
    const Bank *bank=&banks[port_pal_language()];
    const Row *rows=HhPack_Ptr(bank->table);
    u32 i=0;
    while (i<bank->count-2 && rows[i].id!=id) i++;
    if (i==bank->count-2) i=0;
    u32 offset=rows[i].address-0x07000000;
    u32 len=rows[i+1].address-rows[i].address;
    if (len<12 || len>sizeof(font->msgBuf) || offset>bank->size || len>bank->size-offset) {
        offset=0;
        len=12;
    }
    font->messageStart=bank->data+offset;
    font->messageEnd=len;
}

#include <ultra64.h>
#include "constants.h"
#include "constants.h"
#include "game/camdraw.h"
#include "game/cheats.h"
#include "game/lang.h"
#include "game/player.h"
#include "game/savebuffer.h"
#include "game/bossfile.h"
#include "game/bg.h"
#include "game/challenge.h"
#include "game/training.h"
#include "game/gamefile.h"
#include "game/mplayer/mplayer.h"
#include "game/pak.h"
#include "game/options.h"
#include "game/utils.h"
#include "bss.h"
#include "lib/fault.h"
#include "lib/snd.h"
#include "data.h"
#include "types.h"

#if defined(PLATFORM_MIYOO) && PAL
#include <string.h>
#include <PR/os_eeprom.h>
extern int port_read_eeprom_image(void *dst, size_t size);

/* Probe the original pak filesystem with its own header layout, checksums and
 * savebuffer decoder. This deliberately does not invoke pak initialization,
 * repair or bossfileLoad(), any of which may write the player's EEPROM. */
int port_pd_saved_language(void)
{
	u8 image[EEP16K_MAXBLOCKS * 8];
	struct pakfileheader header, found = {0};
	u32 offset = 0, found_offset = 0;
	int have_found = 0, terminated = 0;
	if (!port_read_eeprom_image(image, sizeof(image))) return LANGUAGE_PAL_EN;
	while (offset + sizeof(header) <= sizeof(image)) {
		u16 sum[2];
		memcpy(&header, image + offset, sizeof(header));
		pakCalculateChecksum(image + offset + sizeof(header.headersum) + sizeof(header.bodysum),
				image + offset + sizeof(header), sum);
		if (header.headersum[0] != sum[0] || header.headersum[1] != sum[1] ||
				!header.writecompleted || header.version || header.filelen < sizeof(header) ||
				header.filelen % pakGetBlockSize(SAVEDEVICE_GAMEPAK)) return LANGUAGE_PAL_EN;
		/* The real filesystem's terminator may describe free space beyond the
		 * EEPROM end. Its header ends the scan; its body is never read. */
		if (header.filetype == PAKFILETYPE_TERMINATOR) { terminated = 1; break; }
		if (header.filelen > sizeof(image) - offset) return LANGUAGE_PAL_EN;
		if (!have_found && (header.filetype & PAKFILETYPE_BOSS) && header.occupied) {
			found = header; found_offset = offset; have_found = 1;
		}
		offset += header.filelen;
	}
	if (terminated && have_found && found.bodylen >= 4 &&
			found.bodylen <= found.filelen - sizeof(found)) {
		struct savebuffer buffer;
		struct fileguid guid;
		u8 *body = image + found_offset + sizeof(found);
		u16 sum[2];
		if (found.bodylen > sizeof(buffer.bytes)) return LANGUAGE_PAL_EN;
		pakCalculateChecksum(body, body + found.bodylen, sum);
		if (found.bodysum[0] != sum[0] || found.bodysum[1] != sum[1]) return LANGUAGE_PAL_EN;
		savebufferClear(&buffer);
		memcpy(buffer.bytes, body, found.bodylen);
		savebufferReadGuid(&buffer, &guid);
		(void)savebufferReadBits(&buffer, 1);
		switch (savebufferReadBits(&buffer, 4)) {
		case 0: return LANGUAGE_PAL_EN;
		case 1: return LANGUAGE_PAL_DE;
		case 2: return LANGUAGE_PAL_FR;
		case 3: return LANGUAGE_PAL_ES;
		case 4: return LANGUAGE_PAL_IT;
		}
	}
	return LANGUAGE_PAL_EN;
}
#endif

u8 var800a22d0[0x5b];
u8 g_AltTitleUnlocked;
u8 g_AltTitleEnabled;

void bossfileSetDefaults2(void)
{
	bossfileSetDefaults();
}

void bossfileSetAndSaveDefaults(void)
{
	bossfileSetDefaults();
	bossfileSave();
}

bool bossfileLoadFull(void)
{
	bossfileLoad();

#if VERSION >= VERSION_PAL_BETA
	langSetEuropean(g_Vars.language);
#endif

	return true;
}

void func0f1106ec(void)
{
	// empty
}

void func0f1106f4(u8 *dst)
{
	bcopy(var800a22d0, dst, sizeof(var800a22d0));
}

u32 bossfileFindFileId(void)
{
	struct pakfileheader header;
	u32 fileids[513];
	u32 candidate = 0;
	s32 i;

	if (pakGetFileIdsByType(SAVEDEVICE_GAMEPAK, PAKFILETYPE_BOSS, fileids) == 0) {
		for (i = 0; fileids[i] != 0; i++) {
			pakFindFile(SAVEDEVICE_GAMEPAK, fileids[i], &header);

			if (!header.occupied) {
				candidate = fileids[i];
				break;
			}
		}

		for (i = 0; fileids[i] != 0; i++) {
			pakFindFile(SAVEDEVICE_GAMEPAK, fileids[i], &header);

			if (header.occupied) {
				candidate = fileids[i];
				break;
			}
		}
	}

	return candidate;
}

void bossfileLoad(void)
{
	bool failed = false;
	struct savebuffer buffer;
	s32 i;
	s32 fileid;
	struct fileguid guid;

	fileid = bossfileFindFileId();

	if (fileid == 0) {
		failed = true;
	} else {
		savebufferClear(&buffer);

		if (pakReadBodyAtGuid(SAVEDEVICE_GAMEPAK, fileid, buffer.bytes, 0) != 0) {
			failed = true;
		}
	}

	if (!failed) {
		u8 tracknum;

		savebufferReadGuid(&buffer, &guid);

		g_Vars.bossfileid = guid.fileid;
		g_Vars.bossdeviceserial = guid.deviceserial;

		g_BossFile.unk89 = savebufferReadBits(&buffer, 1);

		g_Vars.language = savebufferReadBits(&buffer, 4);

		for (i = 0; i < ARRAYCOUNT(g_BossFile.teamnames); i++) {
			savebufferReadString(&buffer, g_BossFile.teamnames[i], 1);
		}

		tracknum = savebufferReadBits(&buffer, 8);

		if (tracknum == 0xff) {
			g_BossFile.tracknum = -1;
		} else {
			g_BossFile.tracknum = tracknum;
		}

		for (i = 0; i < ARRAYCOUNT(g_BossFile.multipletracknums); i++) {
			g_BossFile.multipletracknums[i] = savebufferReadBits(&buffer, 8);
		}

		g_BossFile.usingmultipletunes = savebufferReadBits(&buffer, 1);
		g_AltTitleUnlocked = savebufferReadBits(&buffer, 1);
		g_AltTitleEnabled = savebufferReadBits(&buffer, 1);
	}

	if (failed) {
		bossfileSetDefaults();
		bossfileSave();
	}
}

void bossfileSave(void)
{
	volatile bool sp12c = false;
	struct savebuffer buffer;
	struct fileguid guid;
	u32 stack;
	s32 i;
	s32 fileid;

	savebufferClear(&buffer);

	guid.fileid = g_Vars.bossfileid;
	guid.deviceserial = g_Vars.bossdeviceserial;

	savebufferWriteGuid(&buffer, &guid);

	savebufferOr(&buffer, g_BossFile.unk89, 1);
	savebufferOr(&buffer, g_Vars.language, 4);

	for (i = 0; i < ARRAYCOUNT(g_BossFile.teamnames); i++) {
		savebufferWriteString(&buffer, g_BossFile.teamnames[i]);
	}

	if (g_BossFile.tracknum == -1) {
		savebufferOr(&buffer, 0xff, 8);
	} else {
		savebufferOr(&buffer, g_BossFile.tracknum, 8);
	}

	for (i = 0; i < ARRAYCOUNT(g_BossFile.multipletracknums); i++) {
		savebufferOr(&buffer, g_BossFile.multipletracknums[i], 8);
	}

	savebufferOr(&buffer, g_BossFile.usingmultipletunes, 1);
	savebufferOr(&buffer, g_AltTitleUnlocked, 1);
	savebufferOr(&buffer, g_AltTitleEnabled, 1);

	fileid = bossfileFindFileId();

	if (fileid == 0) {
		faultAssert("fileGuid", "bossfile.c", VERSION >= VERSION_PAL_BETA ? 377 : 375);
	}

	if (pakSaveAtGuid(SAVEDEVICE_GAMEPAK, fileid, PAKFILETYPE_BOSS, buffer.bytes, NULL, 0) != 0) {
		sp12c = true;
	}
}

void bossfileSetDefaults(void)
{
	g_BossFile.teamnames[0][0] = '\0';
	g_BossFile.teamnames[1][0] = '\0';
	g_BossFile.teamnames[2][0] = '\0';
	g_BossFile.teamnames[3][0] = '\0';
	g_BossFile.teamnames[4][0] = '\0';
	g_BossFile.teamnames[5][0] = '\0';
	g_BossFile.teamnames[6][0] = '\0';
	g_BossFile.teamnames[7][0] = '\0';

	g_BossFile.tracknum = -1;
	mpEnableAllMultiTracks();
	g_BossFile.usingmultipletunes = false;
	g_BossFile.unk89 = 0;
	g_BossFile.locktype = MPLOCKTYPE_NONE;
	g_Vars.bossfileid = 0;
	g_Vars.bossdeviceserial = 0;
	g_Vars.language = (PAL ? 7 : 0);
	g_AltTitleUnlocked = 0;
	g_AltTitleEnabled = false;

	bossfileSave();
}

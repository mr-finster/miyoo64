# Add UniversalGuide for Paper Mario PAL and Ocarina of Time PAL

Adds a shared, localized UniversalGuide to the two PAL ports, with an online guide catalog, optional ROM-based image generation, per-game settings and progress, and automatic progress detection. The [UniversalGuide repository](https://github.com/SunnyBoon/universal-guide-miyoo64) hosts the catalog and guide data; its published assets are available in [UniversalGuide v0.2.0](https://github.com/SunnyBoon/universal-guide-miyoo64/releases/tag/v0.2.0). The guide data and converters are MIT licensed; the shared resource archive includes the DejaVu font and CA notices. Release packages contain no ROMs or generated game images.

## Shared resource installation

1. Download the shared resources archive from the v0.2.0 release: it contains the top-level `UniversalGuide/` directory with the font, CA bundle and license notices.
2. With the SD card unmounted from the device, inspect the destination for an existing `UniversalGuide/` directory and avoid overwriting existing files unintentionally. Extract the archive at the SD-card root so that the font is at `/mnt/SDCARD/UniversalGuide/fonts/DejaVuSans.ttf` and the CA bundle is at `/mnt/SDCARD/UniversalGuide/catalog/ca-bundle.crt`.
3. Install the regular PAL port packages according to their instructions. Open each game's guide and use its online catalog to install the standard guide and, when needed, the image converter. Image generation requires the player's own compatible PAL ROM. The two converters remain separate: `paper-mario-pal-v1` and `oot-pal-rom-output-v1`.

`GUIDE_RESOURCE_ROOT` can select an alternate root. Guide data, tools, images, progress and settings live under that root; progress and settings are separate per port. OoT images use `guides/OcarinaOfTimePAL/standard/images`. Existing app-local images are neither migrated nor deleted.

## Validation and review status

The user confirmed **14/14 hardware checks** on Miyoo Mini Plus for reference commit `8cc70d63`: six per port and two shared-architecture checks. Both installed ARM binaries were SHA-256 verified. This is user confirmation; the earlier hardware snapshot `hist-1f1e9086468c4048942d4b3fcae63e6e` independently records guide markers, binary hashes and Paper Mario image files, but does not independently establish OoT image paths or state persistence.

The subsequent OoT central-image change passed targeted offline validation, including public HTTPS first installation in an alternate root, ARM32-QEMU image generation and reuse across processes, guide-detail rendering of both mapped symbols, update preservation and symlink rejection. It has not been hardware retested. Dashboard record `hist-38e79882e9d745e5b67917b58bc6cd7a` links the existing hardware record and release validation `hist-46def791a2614411827de0cb6fa39453`.

The regular PAL release gates and package validators passed, including recipe checks and ROM-window scans. Existing automatic-progress coverage is 241/256 for Paper Mario and 127/136 for OoT: **368/392 (93.88%)**. Language checks, US menu preprocess comparisons and the three synchronization checks also passed as documented in `release-validation.md`.

The complete PR diff has not yet received a full line-by-line content review. Separate converters are intentional; possible future consolidation is deferred.

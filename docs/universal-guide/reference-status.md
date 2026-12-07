# Universal Guide integration references

Experimental baseline: PAL Unified Menu V4.1 `b96d8c28b8a16b8598bf00a7e0dfde12559511f0`. The V4.1 menus remain authoritative.

## Hardware confirmations

* Paper Mario G3.17 online fix: package `PaperMarioPALGuideG317OnlineFixTest.zip`, buildstamp `CCE41892`, package SHA-256 `f84f5d3a13d10fdc7c996e0fc332946252a032c166fc7dc385b68884e09928ac`. The user confirmed successful Miyoo Mini Plus testing of online catalogue and download on 2026-11-29. This supersedes older reports that marked that hardware test outstanding. Source reference: commit `580a0f9d54ee2fdd8f3d18d59edbc095e8fdd492`; the online-fix `miyoo_guide.c` matches that commit byte for byte.
* OoT M3.6b: user confirmed successful game start and play, localized menu and guide language switching on Miyoo Mini Plus on 2026-12-04. Package `oot-m36b/output/OcarinaOfTimePALGuideM36bTest.zip`, SHA-256 `ae1a7d31b58a890628eba0475372b4f2caee9f968937608aaf307db00e615d12`; staged packaged binary SHA-256 `91e2186db19a470c7036c027030d12908f7483d2bb05b28f3ea25bc0814a9371`. The unstripped intermediate binary has a different hash and is not the packaged binary. Editorial content review and language behavior of older save states remain open. The old M3.6b status report predates hardware confirmation.

## Retained private references

Original root: `/home/daniel/projects/paper-mario-pal-guide-g314-converter-fix`. Existing ZIP, binaries, evidence, saves and original source trees remain in place. The G3.17 commit is retained in that repository. These compact source snapshots preserve selected unversioned M3.5 sources, M3.6b overlay, M3.6a data, tests and reports without copying ROMs or old build trees:

* `/home/daniel/projects/miyoo64-resources/assets/guide-reference/universal-guide-source-reference-2026-12-04.tar.gz` — SHA-256 `2b3054695faf90109d099ada211ca43a0d0f2cd531cbd67111d2d11ba6f41914`.
* `/home/daniel/projects/miyoo64-resources/assets/guide-reference/universal-guide-port-reference-2026-12-04.tar.gz` — SHA-256 `9298e21777b9ac55a512ba4d1e0a52f01c8142c3d2ddd310cee2df0d45e0b79a`.

The M3.6b overlay used M3.5c build objects; those objects are preserved as reference only, not a future build dependency. The content repository is `/home/daniel/projects/universal-guide-miyoo64`, initial commit `25a776caa40489303f956417b0bbcb40a57a43de`. No automatic save or settings migration is authorized.

## Integration checkpoint

Experimental uses shared sources in `kit-guide` and PAL-only entry points in both port menus. OoT game-language forwarding uses the V4.1 game's language accessor. Shared guide data is versioned separately at data-repository commit `ddcd3ff`. The M3 converter source was selected after ARM/QEMU comparison of all three derived images against M3.6b; the old M2.1 source produced different symbol filenames. A central copy of the G3.17 DejaVu Sans font, SHA-256 `b4c632e3cdf9acc7f28758fb5a323c8524d7fc6660d46904d9b6cbe2809c419c`, is in `/home/daniel/projects/miyoo64-resources/assets/guide-reference/` with its licence.

Offline checks so far: shared completed/open/method/content filtering and manual-versus-automatic progress; 98 OoT GS and 29 heart flag cases; Paper Mario adapter regression; both V4.1 menu guide dispatches with SDL dummy; G3.17 online backend install/update and failure cases; Paper Mario distribution tests (10 passed); OoT's 136-ID data validator. OoT ARM binary and recipes built, and a 20-frame PAL ARM/QEMU debug boot completed. These checks do not hardware-confirm either newly integrated build and are not a complete PAL menu regression. The Paper Mario ARM build was subsequently completed; see `integration-candidates.md` for final results.

The dashboard records the user's 2026-11-29 online-fix hardware confirmation as historical test `hist-f8b744606cd3488f8253583c8c3b4e57`; the stored evidence is a copy of this reference report at import time, with its own recorded SHA-256.

The central reference directory additionally holds `OcarinaOfTimePALGuideM36bTest.zip` (SHA-256 `ae1a7d31b58a890628eba0475372b4f2caee9f968937608aaf307db00e615d12`), which contains the packaged M3.6b binary, and `PaperMarioG317OnlineFix-pm64` (SHA-256 `418748e0d10db045cd3c9ad516fdafcc66f969645e2679a74e3acd82b2867793`) from the extracted online-fix audit. The original source and evidence remain untouched. The online-fix ZIP hash above is user-supplied; the ZIP itself has not been located and independently checked during this integration.

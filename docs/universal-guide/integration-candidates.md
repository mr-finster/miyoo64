# Universal Guide: experimental integration candidates

The PAL Unified Menu V4.1 baseline is `b96d8c28b8a16b8598bf00a7e0dfde12559511f0`. Integrated code and package procedure: experimental commit `de6d17d641608df7775cbec48d53a9198190b898`. Content and dynamic group validator: `universal-guide-miyoo64` commit `ddcd3ffbda0752f108b49e0d032395f57a896273`. The documentation-only commit containing this report can follow without rebuilding. These candidates have not been tested on hardware.

| Port | Private test package under `.release-artifacts/guide-integration/` | ZIP SHA-256 | Packaged ARM binary SHA-256 |
| --- | --- | --- | --- |
| Paper Mario PAL | `PaperMarioPALGuideIntegrationCandidate.zip` | `c4092e314db9c107a513dd835c84abeccc088b58020dd923003acca3cb046a0d` | `43a8636768e39b519b6fd0f0f0b732067029934771d61a07ce256434f131ee43` |
| Ocarina of Time PAL | `OcarinaOfTimePALGuideCleanCandidate.zip` | `9d8b3945e624687b53266db989a45c8ecb81241efedc0e70d625a1fcce612079` | `538af252ffe5ee48e7047b1e9f69bc6aa4f70db8500f0281272ba1d684fe7779` |

Each package has an isolated test app, current executable and matching recipes, the shared online helpers and local bootstrap data. The launcher installs a bundled standard guide only if that standard directory does not already exist. Existing guide data, saves, progress and settings are not migrated or replaced. OoT uses the app-local M3.6b subset font, SHA-256 `cca1c0a7f18fa06228467e0a9d167d755b9d29cbca0885f0a69b6d9189d2b0a0`; Paper Mario uses the separate central font documented in `reference-status.md`. Existing other candidate ZIPs in the artifact directory are intermediate and not these final candidates.

## Offline validation

* Both ARM builds linked from the Experimental sources and current-worktree build resources. Paper Mario used a freshly configured upstream decomp at `ee321921df2debdaae4c9c00426b6ea84f26adb5`, the versioned port patch and the central PAL ROM; its recipe derivation reconstructed all 11,448,320 asset-region bytes. OoT game and asset objects were rebuilt in fresh `build/hh-guide-clean` and `build/hh-guide-assets` directories; its recipes passed round trip. Its existing generated linker script matched a freshly generated script byte for byte. No historical guide build objects or overlays were linked.
* Both packaged ARM binaries completed 20-frame game boots under QEMU with dummy SDL and their central PAL ROMs. Dummy audio was unavailable for Paper Mario; this was not an audio test. The app menus were separately exercised under dummy SDL for guide dispatch, callback/language and return. The actual shared guide modal was exercised for both datasets, including navigation, progress, quit and rejecting foreign progress files.
* The existing group/progress test passed open/completed and method/content filters, volatile automatic versus persistent manual status, and Paper Mario group behavior. The OoT adapter passed 98 Skulltula and 29 heart-flag cases, including unavailable and unknown states. The Paper Mario adapter regression passed. File paths in the OoT dispatch test stayed in its isolated app-data directory; no existing save was used.
* The online installer test passed local mixed-catalog filtering, install, update and rejection cases. It does not prove current network reachability or a published OoT catalog entry. The 2026-11-29 hardware confirmation applies to the G3.17 reference, not these new binaries.
* The data repository's existing distribution suite passed 10 tests. Its validator now accepts G3.17 dynamic group definitions, and rejects duplicate or unknown definitions/memberships; the actual packaged OoT data also passed the native package validator. Both ZIPs passed CRC, expected payload, executable-mode and ROM/save filename checks.
* Full shipped-file ROM-window scans passed: Paper Mario reported zero leaks and 2 KiB of classified source tables (48 KiB budget); OoT reported no unclassified ROM windows and 61 KiB of classified source/compiler data (80 KiB budget). For OoT, the scanner used the real tracked-source list and maps the clean build's generated-source directory to the scanner's expected generated-source prefix; a first attempt on an intermediate build using the wrong source prefix and larger font failed and is retained as `oot-leak.log`. The final clean-build scan is `oot-clean-leak.log`. A window scan is not a proof about all possible byte sequences.
* US menu preprocessing for both ports was byte-identical to V4.1. Guide source inclusion and the Paper Mario ROM callback are PAL-scoped; this is not a full US build or hardware test.

The packages and logs are private local test artifacts. Byte-for-byte binary reproducibility across environments has not been demonstrated. Full in-game progress coverage, all guide languages, network behavior on the actual device, older save-state language behavior and OoT text editorial review remain hardware/editorial work.

## Compact hardware acceptance

| Check | Paper Mario PAL | OoT PAL |
| --- | --- | --- |
| Start and V4.1 menu | Normal game start, V4.1 menu unchanged except Guide entry; open and return. | Same, including existing options, language and reset entries. |
| Guide and language | Navigate guide, details and groups; check DE/EN/FR/ES against the chosen game/menu language. | Check 136-entry guide, DE/EN/FR and game-language forwarding. |
| Progress and isolation | Toggle a manual check, reopen and restart; confirm existing saves and settings remain intact. | Check an automatically recognized entry and a manual one, filter open/completed and combined method/content groups; reopen and restart without altering existing game saves. |
| Online and images | Open catalog, download a suitable available test guide and exercise the image action with the authorized ROM. | Open catalog and exercise image action when its valid PAL ROM path is available; verify installed content is not overwritten. An OoT download requires an actual published compatible catalog entry. |
| Regression | Check guide cancellation and the pre-existing save/load and language controls. | Check guide cancellation and pre-existing save/load, language and options controls. |

Hardware installation or execution requires the user's separate approval. Stable and PR #60 were not changed.

# UniversalGuide offline: review and PR preparation

This note covers the shared engine and both PAL ports. The first PR contains
OoT PAL and the shared engine; the Paper Mario PAL PR follows the integrated
OoT PR and adds its port-specific data, adapter, converter and build changes.
If the first PR is squashed or rebased, realign the second branch to the actual
merged history and verify its resulting diff.

| PR #66 review topic | Implementation and software evidence | Remaining validation |
| --- | --- | --- |
| Port-local data, regular ZIP, no online system | `ocarina-of-time/guide/`, `paper-mario/guide/`, both PAL manifests and packers; M1.5/M3.5 package and offline QEMU reports. | Independently rebuild and inspect both final ZIPs and gates in M5.4; target install M6. |
| Converter source and regular build | `ocarina-of-time/tools/guide-converter/`, `paper-mario/tools/guide-converter/`, OoT `port/Makefile.handheld` and PM `tools/port/pal_build.py`; ARM/QEMU conversion evidence. Both use internal hash checks. | Rebuild final packages M5.4; native converter and image reuse on device M6. |
| Start without SDL_ttf | Shared bitmap engine `kit-guide/`; prior ELF dependency and QEMU checks for both PAL ports show no SDL_ttf. | Recheck rebuilt binaries M5.4 and actual Onion dependencies M6. |
| Hide GUIDE without usable data | Port menu integration and shared guide loader; missing and invalid data QEMU cases documented in M1.5/M3.5. | Confirm final package behavior and device in planned QA. |
| kit-i18n and localized text | `kit-i18n/`, port menu adapters and local guide translations; existing EN/DE/FR data checks and representative QEMU views; PM also has ES overlay. | Final synchronization and representative final-build review M5.4; target display M6. Not an exhaustive human review of every line. |
| Release documentation, packaging, version consistency | `ocarina-of-time/README_MIYOO.md`, both guide READMEs and PAL manifests, release-gate reports. | Validate documentation, versions and hashes against final rebuilt packages M5.4/M5.5. |
| Traceable text provenance | OoT `guide/PROVENANCE.md`; PM `guide/README.md` and `tools/guide-converter/UPSTREAM.md`, including owner account and preserved notices. | Existing screens and owner accounts are not legal clearance; evaluate any newly identified concrete source before publication. |

## Technical scope and limitations

The shared offline engine supplies bitmap UTF-8 text, scrolling, grouping,
filters, app-local files and synchronization through port adapters. The guide
has no online catalog or TLS dependency and no SDL_ttf runtime dependency.
Native converters validate ROM hashes internally, using no external hash program.
These are implementation and limited software-test claims, not device-wide
hardware certification.

Automatic mappings increased from 368/392 to 391/392: OoT 135/136 and Paper
Mario 256/256. Paper Mario rules use game symbols instead of opaque constants.
These counts represent implemented mappings and synthetic adapter validation,
not natural hardware verification of all entries. OoT HT010 remains manually
marked: the dig flag is set before collection, the spawned item has no
identified unique persistent acquisition flag, and the shared heart-piece
count cannot identify its source. Question for mr-finster: does PAL have an
existing persistent game state outside the examined En_Tk, EnItem00, Item_Give
and scene/save paths that uniquely proves actual collection of this piece and
also restores correctly with ordinary saves and savestates?

The original separate release candidates and their software evidence predate
later consolidation and converter changes. M5.4 requires independent clean
rebuilds, unchanged release gates, exhaustive ROM-content comparison and US
nonregression checks. M5.5 completes final review and publication preparation;
M6 retains natural rewards, save/savestate synchronization and hardware runtime
checks. No hardware results for these later changes are claimed here.

The maintainer's later split-PR sketch described OoT as a reader without a
converter. The current OoT scope includes an optional locally built converter;
call this out explicitly in the OoT PR and agree its scope with the maintainer.

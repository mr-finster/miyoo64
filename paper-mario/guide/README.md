# Paper Mario PAL offline guide

The PAL Miyoo menu opens the app-local guide when `guide/content/guide.tsv`
is usable. Interface and content language follow the effective menu language.
The progress adapter has rules for all 256 entries; natural reward sequences
still need device validation. Progress and settings are kept separately in `guide/progress/`
and `guide/settings/`.

The PAL build compiles `tools/guide-converter/converter.c` from source. Pressing **SELECT** in the guide and confirming **Add ROM images** locates the player's supported PAL ROM
using the port's normal ROM search and creates optional images under
`guide/images/`. The converter verifies the pinned recipe and normalized ROM,
preserves existing valid images, and does not require network access. The
package contains the converter and recipe, never a ROM or generated images.

## Save slots

Manual checks and selection use a `.slotN` file per guide and loaded save.
The game’s file menu starts a new or copied save with fresh checks and
archives the destination’s previous files as `.old.*`. Unassigned global
files remain untouched. Malformed files are moved to `.bad.*` so a clean
file can be written. Settings remain shared. Savestates use the restored
slot’s current manual checks. Automatic results are read from the restored
game. Replacing a save externally in the same slot cannot be detected.

## Provenance and review scope

The guide, hints, EN/FR/ES overlays, groups, recipe and image map match
SunnyBoon’s `universal-guide-miyoo64` snapshot
`2182dfba72745576d5e3daff8f0938bdd50d91e8` byte for byte. The displayed
package names in the manifest were shortened. German is the base language.

A local predecessor, `Paper_Mario_64_Guide_v4.html` (SHA-256
`54e5dc4033027bb3f9dc0421fe1206c74d2d777086d234bb07aec81d11e72c6a`),
was checked with its original `import_v4.py`. Matching by ID, all 256
entries are present. Title, location and extra text match exactly for
228 entries. Locations differ for 28 entries and the route order changed.
This comparison identifies a local source. It does not establish which
external references informed the text or provide an independent wording
or rights review.

The project owner reports writing the guide with ChatGPT, translating it
with ChatGPT and Codex and developing the converter with Codex. The MIT
notice in `guide/LICENSE` covers the project’s own contributions. Game
content and third-party material remain subject to their own rights.
See `tools/guide-converter/UPSTREAM.md` and `LICENSE.miyoo64` beside it
for converter provenance. Independent provenance review remains open.

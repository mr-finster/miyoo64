# Super Mario 64 PAL for the Miyoo Mini

This is the European (PAL) version, beside the US one. It uses the European
game's English, German and French text, a separate PAL asset recipe, and a
separate `SuperMario64PAL` application and data directory. PAL and US save
states are build-specific and must not be exchanged.

## Installation

Unzip `SuperMario64PAL-miyoo.zip` to the root of the SD card. Supply your own
Super Mario 64 (Europe) ROM on the card, as .z64, .v64 or .n64. Its SHA-1 in the
.z64 byte order must be `4ac5721683d0e0b6bbb561b58a71740845dceea9`. The game
finds and verifies the ROM, reconstructs its assets on first launch, and stores
the generated cache and saves locally. The package contains no ROM or extracted
game assets. Start **Super Mario 64 PAL** from Apps (Onion, stock OS, spruce,
Allium), from Onion's Ports list or from MinUI's home screen.

## Implementation and validation

The EU build selects its own ROM region and SHA-1 and `recipes_miyoo_eu.json`;
the US build keeps its existing ROM and recipe. The software renderer handles
`G_TEXRECTFLIP` for EU glyphs. PAL pacing targets 25 game iterations per second,
with two 50 Hz audio buffers per iteration. Each iteration is shown as two
pictures when there is time for both, the first one halfway from the one before,
so 50 pictures a second; `fps=30` in `App/SuperMario64PAL/data/sm64_display.cfg`
shows one.

On a real Miyoo Mini Plus, the game launched, music played, language selection
and controls worked, and a regular save worked. Under ARM QEMU, English,
German and French were legible in the language menu and Peach's letter; ROM
recognition and asset reconstruction worked. Asset and leak checks passed.
One QEMU run reported 66 audio underruns and 98 backstop mixes in its first
750 iterations; this observation does not establish their effect on hardware.

Longer gameplay and a complete playthrough, save states on a real Mini and
long-term audio stability remain unconfirmed. See
[README_MIYOO.md](README_MIYOO.md) for general build and asset handling
information. Never distribute the ROM or generated cache.

## Miyoo menu language

The PAL Miyoo menu offers AUTO, English, Deutsch and Français. AUTO follows the
game's current language; the startup screens use the language saved in the game.
A manual selection affects only the Miyoo interface and is stored in
`data/menu-language.cfg`, separately from saves and controls. RESET GAME in the
same menu restarts the game, after a warning that unsaved progress is lost.

Save states are tied to the exact executable that created them. Test a new build
in a separate app directory: this keeps an existing installation and its states
untouched, but the new executable cannot load states from the earlier build.

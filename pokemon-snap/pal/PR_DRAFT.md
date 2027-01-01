# Pokemon Snap: add universal PAL support (DE/FR/IT/ES)

## Summary

This adds one Onion app for the original revision 0 German (NPFD), French (NPFF), Italian (NPFI) and Spanish (NPFS) Pokémon Snap ROMs on the Miyoo Mini Plus. The existing US port is unchanged. The English PAL releases for Europe and Australia are outside the scope of this PR.

The launcher normalizes byte order and verifies the game ID, revision and full ROM hash. It starts a single valid ROM directly. When several are present, it lists the available languages and remembers the last valid choice. The native Miyoo menu follows the selected ROM. Each region has separate cartridge saves and savestates.

## Implementation

- Code differs across the four ROMs in 23 of 24 executable overlays. One recompilation pipeline and a shared runtime produce four native ARM executables, each with its own function tables. The app reads game assets from the player's ROM.
- The launcher and game use the same 640×480 32-bit display mode. The launcher respects the framebuffer pitch and clears both pages before handing off to the game. This fixes the yellow startup screen and the briefly repeated, compressed menu.

## Validation

- Scripted hardware tests covered all four languages on a Miyoo Mini Plus, including Beach gameplay, photo capture and grading, cartridge saves, savestate save/load and return to Onion.
- On a second device, active framebuffer captures confirmed the corrected selector, display handoff and localized title menus for all four ROMs.
- Beach averaged 24.72–24.80 fps across the four versions against a 25 fps PAL target, measured over nine 60-frame windows per version.
- Two build trees produced byte-identical packages. The provenance, executable identity, metadata and archive checks passed. The upstream leak scanner found zero matching blocks against all four ROMs and their 12 decompressed VPK0 streams.

## Known limitations and remaining checks

- A full playthrough with all unlocks and the ending is still pending. Eight recompiler stubs remain unimplemented. None was reached during testing.
- Savestate writes caused brief pauses of up to about half a second in the initial hardware tests.
- A direct US performance comparison requires a verified US ROM.
- Physical buttons, sleep/wake, localized voice playback and sound quality still need manual confirmation. The corrected display also needs a final visual check on the LCD.

Build instructions and test details are in `pokemon-snap/pal/README.md`, `VALIDATION.md` and `DISPLAY.md`.

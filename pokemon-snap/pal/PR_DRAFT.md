# Add a single Onion app for four localized Pokémon Snap PAL cartridges

## Summary

This adds a separate Pokémon Snap PAL app for the Miyoo Mini Plus. It accepts the original German, French, Italian and Spanish revision 0 cartridges. The launcher checks the normalized full image, chooses a single valid cartridge automatically and remembers the selected ID when several are available. English PAL cartridges are outside this change. The US build and its release tools are unchanged.

Each cartridge has its own save directory and state identity. The native menu follows the cartridge language using the existing Miyoo64 translations and glyphs. The launcher leaves the current CPU clock alone.

## Implementation

23 of the 24 code overlays differ between at least two of these cartridges. One shared recompiler pipeline generates four ARM programs and their matching dispatch tables. The app reads game data from the player's ROM at runtime. No cartridge data, generated source, reconstruction files or captured game media are included in this change.

The PAL runtime combines the existing recompiler services with Snap's input and renderer in a private build directory. It handles the 50 Hz clock, FlashRAM and audio length reads. The renderer accounts for the recompiler's memory layout and keeps the camera detector and scoring targets separate from display buffers.

## Test coverage

* Verified the four original IDs, revisions, normalized hashes and overlay layouts. Exercised byte swapping, corruption rejection, selection across several cartridges and remembering the last valid ID.
* Reproduced both launcher display faults on a second Mini Plus. Verified the [32-bit menu and game handoff](DISPLAY.md) with active display page captures for all four cartridges.
* Ran fresh starts, Beach gameplay, photos, grading, state save/load and cartridge writes on a Miyoo Mini Plus for all four languages. The [validation notes](VALIDATION.md) identify the builds and separate test input from physical key presses.
* Ran 24 short direct course starts in an ARM proxy for the other six courses. Passed independent rebuild, ROM and VPK0 leak, metadata and archive checks.
* [Build and install instructions](README.md) include the supported hashes and exact private build inputs.

The packaged build reopened the four matching cartridge saves on hardware and presented the localized native menus. Nine 60-frame sample windows per language on Beach averaged 24.72–24.80 fps against a 25 fps game target. Scripted savestate writes in the earlier series produced visible pauses of up to about half a second. Two independently linked builds yielded identical payloads and ZIPs. The upstream scanner found zero ROM blocks against all four cartridges and their decompressed streams.

## Remaining review

Please verify spoken language, sound quality, the physical MENU and POWER keys, sleep and wake on the device. Long playthroughs, all unlocks and the ending remain open. The US port's documented timing is the reference. A same-device US regression and performance comparison still needs an original USA cartridge. Native PAL presentation currently targets 25 game frames per second in courses without intermediate frames.

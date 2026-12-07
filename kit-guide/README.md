# Universal Guide shared source

Both PAL ports use the shared engine; guide text remains in the separate `universal-guide-miyoo64` repository. US builds exclude the guide. The normal PAL menu uses its existing bitmap font.

The resource root is `GUIDE_RESOURCE_ROOT`, defaulting to `/mnt/SDCARD/UniversalGuide`. It contains `fonts/DejaVuSans.ttf`, `catalog/ca-bundle.crt`, `guides/PaperMarioPAL/standard`, `guides/OcarinaOfTimePAL/standard`, `tools/PaperMarioPAL/guide-pal-rom-converter`, and separate files under `settings/` and `progress/` named with the game ID. Online packages are installed below the relevant game's guide directory. Existing data in the old App resource root is never migrated. Guide data can be updated independently of the binaries.

The final-test launchers set the root to `/mnt/SDCARD/UniversalGuideFinalTest`. `tools/package_resources.py` creates that separate shared ZIP; `tools/package_candidate.py` creates the two app ZIPs without a font or bundled guide data. Install the resource ZIP once, then both app ZIPs, only after inspecting destination conflicts. The test resources include the newly built Paper Mario converter; the prior published converter has hard-coded legacy paths and is incompatible. The converter checker never replaces an existing tool. Guide settings and manual progress are separate from regular app saves and from the other game; automatic progress remains volatile.

The online installer validates the game-specific path against the resource root and the port map, and retains its transactional package checks. Missing resources leave the normal game available. Reference provenance is in `docs/universal-guide/reference-status.md`.

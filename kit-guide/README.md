# Universal Guide shared source

Paper Mario PAL and Ocarina of Time PAL use the shared guide engine. Guide data and the public catalog are maintained in the [UniversalGuide repository](https://github.com/SunnyBoon/universal-guide-miyoo64); the published assets are available in [v0.2.0](https://github.com/SunnyBoon/universal-guide-miyoo64/releases/tag/v0.2.0). US builds exclude the guide. The normal PAL menu retains its bitmap font.

The shared resource root is `GUIDE_RESOURCE_ROOT`, defaulting to `/mnt/SDCARD/UniversalGuide`. Install the published resource archive at the SD-card root to provide `UniversalGuide/fonts/DejaVuSans.ttf` and `UniversalGuide/catalog/ca-bundle.crt`, including their notices. The online catalog installs guides under `guides/PaperMarioPAL/standard` and `guides/OcarinaOfTimePAL/standard`; settings and progress are stored separately per game under `settings/` and `progress/`.

The two published converters remain separate: `paper-mario-pal-v1` and `oot-pal-rom-output-v1`. They are installed under their respective `tools/PaperMarioPAL` and `tools/OcarinaOfTimePAL` directories. OoT generates and reads images under `guides/OcarinaOfTimePAL/standard/images`; Paper Mario keeps its existing central image path. Existing app-local images are not migrated or deleted. Guide content can be updated independently of the binaries.

The older `package_resources.py` and `package_candidate.py` produce historical isolated FinalTest packages; their paths and bundled contents do not describe the current published v0.2.0 distribution. The online installer validates the game-specific path against the resource root and port map. Missing resources leave the normal game available. Reference provenance is in `docs/universal-guide/reference-status.md`.

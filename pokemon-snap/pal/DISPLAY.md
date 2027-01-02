# PAL launcher display validation

## Reproduction on a second Miyoo Mini Plus

The reference at `648e9f74` includes the package built at `3a6aa127`. Its preserved ZIP has SHA-256 `91a95ef5e0a75be3723a4a425f115217e12731b6f21f070dc30a1ee68129da3e`. The two reported images appeared in sequence on Onion 4.6.0-b2-20261204 with four verified cartridges present.

| Active display page | Pixel format | Bytes per line | Offset in fb0 | Image |
|---|---|---:|---:|---|
| Reference selector waiting for A | RGB565 | 1280 | 614400 | Yellow stripes and repeated text |
| Reference immediately after SDL_Quit | ARGB8888 | 2560 | 0 | Blue, repeated selection across half the screen |
| Updated selector | ARGB8888 | 2560 | 0 or 1228800 | One full-size menu |
| Updated handoff | ARGB8888 | 2560 | 0 | Black |
| Game | ARGB8888 | 2560 | 0 or 1228800 | Normal intro and localized title menu |

Both symptoms came from the selector. The old code drew rectangles directly on a 16-bit hardware surface. SDL reported two bytes per pixel, RGB masks F800/07E0/001F and an unexpected FF000000 alpha mask. The active page contained just three repeated four-byte patterns. The background was `e6 10 00 ff`, so adjacent RGB565 pixels alternated between 0x10e6 and 0xff00. This explains the yellow pattern. Pressing A accepted the selection. SDL restored 32-bit page zero while all 614400 bytes of the earlier image remained in its second half. Those bytes matched the original page exactly. The panel's 180-degree mounting put that half at the top.

## Fix in db56b889

The launcher uses the same 640×480 32-bit mode as the game. It validates the surface geometry, pitch and masks, draws the complete panel into software memory and copies each row with the appropriate source and destination pitch. The single rotation is applied during that copy. The launcher flips on selection changes and clears both pages before returning control to SDL. The single-cartridge path still skips video setup entirely.

## How to verify

1. Use an isolated app directory. Validate the four cartridges with `./selector --list`. Start through Onion with an idle MainUI and leave the CPU clock unchanged.
2. While the selector waits for input, record the active Gwin address, color format, visibility, line length and stretch rectangles from `/proc/mi_modules/fb/mi_fb0`. Cross-check with the variable and fixed fb0 ioctls. Read the visible page at Gwin physical address minus framebuffer base for exactly 480 lines. Decode with its actual format and rotate 180 degrees for viewing. Both stretch rectangles measured 640×480. Do not assume the SDL drawing surface is visible.
3. Check all four highlights, localized controls, accents, last choice, wrap and cancel. Capture the page immediately before and after SDL shutdown and again during the game. The two handoff captures must contain only opaque black. Check each region's flash path and title menu.
4. On the physical LCD check the edges of the frame, accents and highlight. Use the D-pad and A to launch, then reopen and use B to return to Onion. A display memory capture cannot verify optical output or physical switch operation.

The private evidence includes raw pages, display records, lossless PNGs, launch logs and exit statuses. None of these files are packaged.

## Results on the replacement device

Two launches per cartridge started from the same four-ROM list. One ran the unskipped intro to VI 780. The second sent Start at VI 170 and 420 and A at VI 250 and 330, then exited at VI 630. The selector input and game input were scripted. The hardware captures were read from the active display page. A private instrumentation library recorded SDL mode changes and the pages bracketing SDL shutdown. A separate process captured the game.

| Cartridge | Selector | Fresh title menu | Handoff black | Normal exits |
|---|---|---|---|---|
| NPFD | Deutsch | Neues Spiel | Both runs | 2/2 |
| NPFF | Français | Nouveau jeu | Both runs | 2/2 |
| NPFI | Italiano | Nuovo Gioco | Both runs | 2/2 |
| NPFS | Español | Juego Nuevo | Both runs | 2/2 |

After the first launch, each launch restored the preceding selection. Moving down from Spanish wrapped to German. The same choice produced identical display bytes across launches. The device returned to MainUI each time. The existing MI_AO_SetPubAttr warning appeared in both the reference and the updated logs. Audio quality was outside this display test.

A final run used the installed launch script without the instrumentation library. Two independent fb0 reads one second apart matched the German selector capture byte for byte. An injected Linux B key press and release returned to MainUI with exit status 0. No cartridge was selected and no save was created. Physical button feel and optical LCD confirmation remain open.

Two existing clean build trees were reused for the unchanged inputs. Each rebuilt the selector and relinked the four programs. The executable code and data sections matched the reference. Only the eight version characters changed in each game's read-only data, with all four state stamps preserved. Both packaging runs yielded identical ZIPs with SHA-256 `caf6166710e448043ea7ff2f0b77ffe71dc61c11b8a464ebbc70fcf71e84e439`. All eight payload hashes matched after extraction and on the device. The metadata, allowlist, provenance and leak gates passed with zero matching blocks against each cartridge and its three decompressed VPK0 streams.

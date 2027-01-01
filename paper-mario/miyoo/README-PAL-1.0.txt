Paper Mario PAL 1.0.0
=====================
Unofficial native port for the Miyoo Mini family (Mini, Mini Plus, Mini v4,
Mini Flip).
The European PAL game supports English, German, French and Spanish.

ROM
---
Supply your own Paper Mario (Europe) PAL ROM, Paper Mario (Europe) (En,Fr,De,Es).
Either dump of the cart works, in .z64, .v64 or .n64 order, under any name:
  64 MB (67108864 bytes), SHA-1 2111d39265a317414d359e35a7d971c4dfa5f9e1
  48 MB (50331648 bytes), SHA-1 1273275142b79f7443f55bd35679a19670adfe3a
Put it in App/PaperMarioPAL/, in Roms/ or one of its folders (for example
/mnt/SDCARD/Roms/N64/PaperMarioPAL.z64), or up to two folders deep on the card.
The ROM is not included. The game checks its identity on first discovery.

INSTALL AND START
-----------------
Back up your saves first. Extract the ZIP to the root of the SD card,
then place your own ROM on the card as above. Start Paper Mario PAL in Apps or
Ports on Onion, from the home screen on MinUI, or in Apps on Allium. All of
them launch the same App/PaperMarioPAL installation and save data.
The first launch builds an asset cache from the ROM and can take longer.

MENU in the game has RESUME, SAVE STATE, LOAD STATE, CONTROLS (to move any
button), LANGUAGE (the menu's own language), GUIDE (when available), RESET GAME
(which warns before unsaved progress is lost) and EXIT GAME.

UPDATING AND SAVES
------------------
The app folder is App/PaperMarioPAL/ and its data folder is
App/PaperMarioPAL/data/. These names are intended to stay the same for future
releases. The package contains no saves, and installation does not automatically
import, delete, or replace existing data.

To bring a regular in-game save from an older alpha or test app, first keep a
backup, then manually copy its pm64.sav to App/PaperMarioPAL/data/ before
playing. The published 0.9-alpha app used App/PaperMarioPALv09Alpha/data/;
other test apps use their own folders. If the destination already has a save,
do not overwrite it: preserve both copies and decide which one to use. Save
states are tied to their build stamp; compatibility between different builds
is not promised. Regular in-game save migration still needs hardware verification.

NOTES AND CREDITS
-----------------
The PAL work includes improvements to star pieces, texture sampling and
caching, foliage edges, depth comparison, wall-fire combining and other game
scenes. An earlier ARM32 build passed release gates including binary/recipes
pairing, build stamp and ROM/asset leak checks. Earlier Miyoo Mini Plus testing
covered Apps and Ports launch, languages, menus, regular save/load,
savestates and many renderer and gameplay scenes. Texture-edge/coverage artefacts
and some visual differences in Dry Dry Ruins remain. The overlay runtime host
test remains blocked by eight unlinked asset symbols; test coverage is not complete.
Made by SunnyBoon, on the miyoo64 project and the Paper Mario decompilation.
Source: https://github.com/mr-finster/miyoo64
Unofficial community software; Nintendo and Paper Mario belong to their owners.

OFFLINE GUIDE
-------------
The PAL game menu includes the offline Universal Guide in English, German,
French and Spanish, following the menu language. Press SELECT in the guide
and confirm Add ROM images to create optional images locally from your
verified PAL ROM. The game and guide work offline without these images.
Manual checks are stored per save slot in App/PaperMarioPAL/guide/progress/.
Loading a state restores automatic progress and keeps the slot's current
manual checks. Guide settings are shared across slots.
No ROMs or generated images are distributed in this package. Guide text and
converter provenance are described in the source repository; final independent
provenance review remains outstanding.

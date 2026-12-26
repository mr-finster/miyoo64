# Perfect Dark PAL: Miyoo menu languages

The PAL Miyoo menu has English, German, French, Spanish and Italian text. Its
rows are RESUME, SAVE STATE, LOAD STATE, CONTROLS, LANGUAGE, RESET GAME and EXIT
GAME. RESET GAME starts the game again; it first warns that unsaved progress
will be lost and asks you to press A again. On the LANGUAGE row, LEFT/RIGHT or A
changes the choice. AUTO follows the active Perfect Dark language; before the
game has loaded its language, it uses the game's initialized English value. A
manual selection changes only the Miyoo menu and is kept in
`data/miyoo-menu-language-pal.cfg`. The selection is excluded from savestates.
If the file cannot be written the previous choice is kept and an error appears
as a notification after closing the menu.

This applies to the PAL build only. It does not change the original game menus
or the game's language setting. A full save/load cycle and display legibility
still require testing on the device.

The PAL and USA ARM builds use the commands in README_PAL_M0.1.md and
README.md respectively. `tools/miyoo/menu_i18n_test.c` exercises the catalog,
UTF-8 decoder, automatic mapping and persisted selection. The small
`tools/miyoo/menu_smoke.c` driver uses the actual menu and controls sources with
SDL's dummy video driver for QEMU; it does not start the full game or use a ROM.

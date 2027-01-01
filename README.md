<h1 align="center">Miyoo64</h1>

<p align="center"><b>30 N64 games running natively on the Miyoo Mini family, built from the decompilation projects and, for 13, by static recompilation.</b></p>

<p align="center">
  <a href="https://github.com/mr-finster/miyoo64/releases/latest"><img src="https://img.shields.io/github/v/release/mr-finster/miyoo64" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-blue" alt="Licence: MIT"></a>
  <img src="https://img.shields.io/badge/device-Miyoo%20Mini%20%7C%20Mini%20Plus%20%7C%20Mini%20Flip-lightgrey" alt="Device: Miyoo Mini, Mini Plus, Mini Flip">
</p>

<p align="center">
  <a href="https://github.com/mr-finster/miyoo64/releases/latest">Download</a> ·
  <a href="#status">Status</a> ·
  <a href="#controls">Controls</a> ·
  <a href="CHANGELOG.md">Changelog</a> ·
  <a href="https://github.com/mr-finster/miyoo64/issues">Report a bug</a>
</p>

<p align="center"><img src="https://miyoo-n64.pages.dev/img/montage.jpg" alt="Screenshots of the games running on a Miyoo Mini" width="800"></p>

> [!IMPORTANT]
> No ROMs or game data are included, here or in the downloads. Bring your own ROM: each game reads a copy of a game you own and builds what it needs on the Miyoo itself.

## About

Native ports of 30 N64 games to the Miyoo Mini family (Mini, Mini Plus, Mini v4, Mini Flip). No emulation: each game's C code, rebuilt by its decompilation community (for Dr. Mario 64, Mario Party 3, Mega Man 64, Quest 64, Wave Race 64, Kirby 64, Yoshi's Story, Cruis'n USA, Star Wars Episode I: Racer, Rush 2: Extreme Racing USA, San Francisco Rush: Extreme Racing, Pokemon Stadium and StarCraft 64, recompiled from your own ROM by N64Recomp), runs on the Mini's ARM CPU and is drawn by a software renderer that uses both of its cores. Every game has save states (9 slots and an auto save), the same in-game menu (MENU: resume, save, load, controls, exit; a few games add an item of their own), and picks up where you left off after a power-off.

12 games that run at 30 frames a second on the N64 are shown at up to 60 pictures a second: Mario Kart 64, Star Fox 64, Diddy Kong Racing, Super Mario 64, Paper Mario, Kirby 64, Mario Party 3, Pokemon Snap, Mega Man 64, Quest 64, Star Wars Episode I: Racer and Pokemon Stadium. Where the Mini has time for it, each frame is drawn twice, first with everything halfway from the frame before. On our Miyoo Mini, in one short run each, it was 60 for 98 to 99% of the time in Star Fox 64 (a level), Mario Kart 64 (Kalimari Desert), Super Mario 64 (Bob-omb Battlefield), Diddy Kong Racing (Whale Bay, Pirate Lagoon) and Kirby 64 (the first stage). In Pokemon Snap it was 99% on the Beach and 83% in the Cave. Racer is at 60 when the field is spread out, about 62% of a race we measured, and at 30 otherwise. Pokemon Stadium aims for 60 in battles and mini-games. Others have less room: Paper Mario, Mario Party 3, Mega Man 64 and Quest 64 are often at 30. The game itself keeps its own speed, and scenes that are too busy stay at an even 30. `fps=30` in the game's settings file turns it off (each game's README says where).

Miyoo64 is made together with other people who port N64 games to the Mini. mr-finster started it and made the [website](https://miyoo-n64.pages.dev), and works closely with cacuracaptors (Kooky) to blend all of our improvements into this one project. [cacuracaptors](https://github.com/cacuracaptors) (Kooky), who made the first Mario Kart 64 for the Mini and their own Ocarina of Time port ([oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini)), brought Ocarina of Time's 30 fps, its modern controls and the two-core drawing ideas the other games now share. SunnyBoon brought all 7 European versions, the offline guides and many fixes, yughias Cruis'n USA and Pokemon Stadium, tbui0801 StarCraft 64, alondero AeroGauge, Automobili Lamborghini and renderer fixes, and ksielick the fix for the sound's crackle in every game. Many more people sent the reports behind the fixes. All of them are under [Credits](#credits); pull requests are welcome.

Downloads: the [latest release](https://github.com/mr-finster/miyoo64/releases/latest), or https://miyoo-n64.pages.dev. What changed in each release: [Changelog](CHANGELOG.md).

European (PAL) versions of Super Mario 64, Ocarina of Time (alpha), Diddy Kong Racing, Perfect Dark, Paper Mario, Star Fox 64 (Lylat Wars) and Majora's Mask, from SunnyBoon, are separate downloads in the release (`SuperMario64PAL-miyoo.zip`, `OcarinaOfTimePAL-miyoo.zip`, `DiddyKongRacingPAL-miyoo.zip`, `PerfectDarkPAL-miyoo.zip`, `PaperMarioPAL-miyoo.zip`, `StarFox64PAL-miyoo.zip`, `MajorasMaskPAL-miyoo.zip`). Each needs its European ROM and installs beside the US game, with the same launchers (Onion's Apps and Ports, MinUI's home screen, Allium's Apps).

## Status

| Game | State | Highlights |
|---|---|---|
| Perfect Dark | ✅ Playable | The full solo campaign, checked mission by mission against the N64; fills the Mini v4 and Flip screens; a European (PAL) version too |
| Mario Kart 64 | ✅ Playable | One-player races at up to 60 pictures a second (99% of the time in Kalimari Desert on our Mini); course fog, mirror mode and chrome reflections drawn as on the N64 |
| Diddy Kong Racing | ✅ Playable | Up to 60 pictures a second, with the game at its own 30 (99% of the time in Whale Bay on our Mini); the water of the bays as on the N64; ground lighting, fog bands and HUD icons fixed; a European (PAL) version too |
| Ocarina of Time | ✅ Playable | 30 fps and modern controls from cacuracaptors' (Kooky's) port; shop backgrounds, torch flames and Lake Hylia's water fixed (USA 1.0 ROM); a European (PAL) alpha too |
| GoldenEye 007 | ✅ Playable | Fills the screen, smooth real-time motion, about 53 fps on the Dam on a Mini; the busiest views (Jungle) are heavier |
| F-Zero X | ✅ Playable | Fills the screen; full speed with fog, sparks and the energy aura |
| Star Fox 64 | ✅ Playable | Fills the screen, at up to 60 pictures a second (99% of the time in a level on our Mini, bombs and explosions included); motion-blur warps, fog and explosions as on the N64; a European (PAL) version too, Lylat Wars |
| Paper Mario | ✅ Playable | Fills the screen, at up to 60 pictures a second in lighter scenes; battle swirls, title cards and Tidal Wave drawn; a European (PAL) version too |
| Super Smash Bros. | ✅ Playable | Hit flashes, shields and costume colours as on the N64 |
| Super Mario 64 | ✅ Playable | Up to 60 pictures a second, with the game at its own 30 (99% of the time in Bob-omb Battlefield on our Mini); Metal Mario, coloured fog and the castle window fixed, both cores drawing; a European (PAL) version too |
| Majora's Mask | 🧪 Beta (1.0.21) | The whole game, compared scene by scene against the N64; torches and lamps light a room as on the N64; 30 fps, on by default, and optional modern controls (MENU > OPTIONS) from cacuracaptors; a European (PAL) version too; known issues in its [README](majoras-mask/README.md#known-issues) |
| Harvest Moon 64 | ✅ Playable (1.0.8) | The whole game, the diary saves and the farm's days as on the N64; known issues in its [README](harvest-moon-64/README.md#known-issues) |
| Banjo-Kazooie | 🧪 Beta (1.0.8) | The whole game, the intro compared scene by scene against the N64; known issues in its [README](banjo-kazooie/README.md#known-issues) |
| Pilotwings 64 | 🧪 Beta (1.0.5) | An even 30 pictures a second; hang glider, rocket belt, gyrocopter and the bonus games, the title music and flight sounds checked against the N64 |
| The New Tetris | 🧪 Beta (1.0.4) | Every single-player mode, vs CPU, the Wonders and their 3D scenes, the music |
| Dr. Mario 64 | 🧪 Beta (1.0.3) | Every single-player mode, Vs. Computer and the 4-player game; made by static recompilation of your ROM, no decompilation |
| Doom 64 | 🧪 Beta (1.0.1) | All 32 maps, the ending and the cast, compared against the N64; passwords, Controller Pak saves, and your options remembered; known issues in its [README](doom-64/README.md#known-issues) |
| Mario Party 3 | 🧪 Beta (1.0.1) | The boards, Story Mode and the minigames, you against the computer players; up to 60 pictures a second; static recompilation, no decompilation; known issues in its [README](mario-party-3/README.md#known-issues) |
| Mega Man 64 | 🧪 Beta (1.0.1) | 93 of its 151 areas compared against the N64, the special weapons, the game's own saves; up to 60 pictures a second in the lighter places; static recompilation, no decompilation; known issues in its [README](mega-man-64/README.md#known-issues) |
| Pokemon Snap | 🧪 Beta (1.0.2) | The seven courses, Professor Oak's scoring, the report and the album; courses at up to 60 pictures a second; known issues in its [README](pokemon-snap/README.md#known-issues) |
| Quest 64 | 🧪 Beta (1.0.1) | The towns, fields, battles and spells, saves at the inns; up to 60 pictures a second in the lighter places; static recompilation, no decompilation; known issues in its [README](quest-64/README.md#known-issues) |
| Wave Race 64 | 🧪 Beta (1.0.2) | All eight courses, the championship, time trials and stunt mode; races at 30 fps where the N64 draws 20, at the game's own speed; static recompilation, no decompilation; known issues in its [README](wave-race-64/README.md#known-issues) |
| Kirby 64 | 🧪 Beta (1.0.1) | The levels, every ability and mix, the map, the mini-games and the theatre; up to 60 pictures a second in the levels (98% of the time in the first stage on our Mini); static recompilation, no decompilation; known issues in its [README](kirby-64/README.md#known-issues) |
| Yoshi's Story | 🧪 Beta (1.0.1) | The whole story, trial mode and practice; levels at 60 fps, as on the N64; static recompilation, no decompilation; known issues in its [README](yoshis-story/README.md#known-issues) |
| Cruis'n USA | 🧪 Beta (1.0.0) | New, by yughias: the whole tour of 14 races with its ending, all 14 tracks compared against the N64; races at 30 fps on a Mini v4 and on our Mini, the game's own rate; static recompilation, no decompilation; known issues in its [README](cruisn-usa/README.md#known-issues) |
| Star Wars Episode I: Racer | 🧪 Beta (0.1.0) | New: all 25 tracks, the tournament, Free Play and Time Attack, Watto's shop, the junkyard and the pit droids; 60 pictures a second when the field is spread out (about 62% of a race on our Mini), 30 otherwise; static recompilation, no decompilation; known issues in its [README](racer/README.md#known-issues) |
| Rush 2: Extreme Racing USA | 🧪 Beta (0.1.0) | New: the seven cities, the Half Pipe, Crash and the Stunt arena, circuits and records on the Controller Pak; a race at an even 30 pictures a second on our Mini; static recompilation, no decompilation; known issues in its [README](rush-2/README.md#known-issues) |
| San Francisco Rush: Extreme Racing | 🧪 Beta (0.1.0) | New: the six tracks and the hidden seventh, also backwards, mirrored and in fog, practice, the circuit and records on the Controller Pak; every track compared against the N64; played on our Mini; static recompilation, no decompilation; known issues in its [README](sf-rush/README.md#known-issues) |
| Pokemon Stadium | 🧪 Beta (0.0.1) | New, by yughias: the four cups, the Gym Leader Castle, Battle Now, the Kids Club's nine mini-games and the Gallery, with rental Pokemon; battles and mini-games aim for 60 pictures a second (the game's own rate is 30), the menus at the N64's 640x480; static recompilation, no decompilation; known issues in its [README](pokemon-stadium/README.md#known-issues) |
| StarCraft 64 | 🧪 Beta (0.9.0) | New, by tbui0801: missions, scenario maps, the Encyclopedia and the game's own saves; hints on the screen show the Miyoo's own buttons, and A twice picks every unit of a kind; static recompilation, no decompilation; known issues in its [README](starcraft-64/README.md#known-issues) |
| AeroGauge | 🧪 Its own download, by alondero | Not in this repository, its releases or the All Game Pack: get it from [alondero's page](https://github.com/alondero/aerogauge-recomp/releases/latest), with its controls and known limits. Built on this project's handheld layer; it needs your own USA ROM |
| Automobili Lamborghini | 🧪 Its own download, by alondero | Not in this repository, its releases or the All Game Pack: get it from [alondero's page](https://github.com/alondero/automobililamborghini-recomp/releases/latest), with its controls and known limits. Built on this project's handheld layer; it needs your own USA ROM |

Every game has 9 save-state slots plus an auto save, and picks up where you left off after a power-off, also when the Mini sleeps and then powers itself off ([Sleep and wake](docs/SLEEP-AND-WAKE.md)). Super Smash Bros. can take a save from an emulator or a flash cart ([how](super-smash-bros/README_MIYOO.md#bringing-a-save-from-an-emulator-or-a-flash-cart)).

On the Mini v4 and Mini Flip (752x560 screens) every game fills the whole screen (`<GAME>_FLIPFILL=0` in the game's launch.sh brings back the 640x480 picture with a border). We have not tested it on a real Flip ourselves. Players have run Majora's Mask and Super Mario 64 on one.

| Game | Folder | Built from |
|---|---|---|
| Perfect Dark | [perfect-dark](perfect-dark/) | [fgsfdsfgs/perfect_dark](https://github.com/fgsfdsfgs/perfect_dark), from [n64decomp/perfect_dark](https://github.com/n64decomp/perfect_dark) |
| Mario Kart 64 | [mario-kart-64](mario-kart-64/) | [n64decomp/mk64](https://github.com/n64decomp/mk64) |
| Diddy Kong Racing | [diddy-kong-racing](diddy-kong-racing/) | [DavidSM64/Diddy-Kong-Racing](https://github.com/DavidSM64/Diddy-Kong-Racing) |
| The Legend of Zelda: Ocarina of Time | [ocarina-of-time](ocarina-of-time/) | [zeldaret/oot](https://github.com/zeldaret/oot), with [cacuracaptors/oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini) |
| GoldenEye 007 | [goldeneye-007](goldeneye-007/) | [n64decomp/007](https://github.com/n64decomp/007) |
| F-Zero X | [f-zero-x](f-zero-x/) | [inspectredc/fzerox](https://github.com/inspectredc/fzerox) |
| Star Fox 64 | [star-fox-64](star-fox-64/) | [sonicdcer/sf64](https://github.com/sonicdcer/sf64) |
| Paper Mario | [paper-mario](paper-mario/) | [pmret/papermario](https://github.com/pmret/papermario) |
| Super Smash Bros. | [super-smash-bros](super-smash-bros/) | [VetriTheRetri/ssb-decomp-re](https://github.com/VetriTheRetri/ssb-decomp-re) |
| Super Mario 64 | [super-mario-64](super-mario-64/) | [n64decomp/sm64](https://github.com/n64decomp/sm64) |
| The Legend of Zelda: Majora's Mask | [majoras-mask](majoras-mask/) | [zeldaret/mm](https://github.com/zeldaret/mm) |
| Harvest Moon 64 | [harvest-moon-64](harvest-moon-64/) | [harvestwhisperer/hm64-decomp](https://github.com/harvestwhisperer/hm64-decomp) |
| Banjo-Kazooie | [banjo-kazooie](banjo-kazooie/) | [banjo.decomp/banjo-kazooie](https://gitlab.com/banjo.decomp/banjo-kazooie) |
| Pilotwings 64 | [pilotwings-64](pilotwings-64/) | [n64decomp/pw64](https://github.com/n64decomp/pw64) |
| The New Tetris | [the-new-tetris](the-new-tetris/) | [chris-gilmore/tnt-splat](https://github.com/chris-gilmore/tnt-splat) |
| Dr. Mario 64 | [dr-mario-64](dr-mario-64/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Doom 64 | [doom-64](doom-64/) | [Erick194/DOOM64-RE](https://github.com/Erick194/DOOM64-RE) |
| Mario Party 3 | [mario-party-3](mario-party-3/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Mega Man 64 | [mega-man-64](mega-man-64/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Pokemon Snap | [pokemon-snap](pokemon-snap/) | [ethteck/pokemonsnap](https://github.com/ethteck/pokemonsnap) |
| Quest 64 | [quest-64](quest-64/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Wave Race 64 | [wave-race-64](wave-race-64/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Kirby 64: The Crystal Shards | [kirby-64](kirby-64/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Yoshi's Story | [yoshis-story](yoshis-story/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Cruis'n USA | [cruisn-usa](cruisn-usa/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Star Wars Episode I: Racer | [racer](racer/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Rush 2: Extreme Racing USA | [rush-2](rush-2/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| San Francisco Rush: Extreme Racing | [sf-rush](sf-rush/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| Pokemon Stadium | [pokemon-stadium](pokemon-stadium/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp) |
| StarCraft 64 | [starcraft-64](starcraft-64/) | No decompilation: your ROM, statically recompiled by [N64Recomp](https://github.com/N64Recomp/N64Recomp), on the recipe of [StarCraft64-recomp](https://github.com/n0madic/StarCraft64-recomp) |

Each folder is one game and builds on its own.

## Install

1. Download the game's zip from the [latest release](https://github.com/mr-finster/miyoo64/releases/latest) or https://miyoo-n64.pages.dev, or `Miyoo64-all-miyoo.zip` for all 30 US games at once.
2. Put your Miyoo's SD card in your computer.
3. Unzip the download and copy the folders your OS needs to the root of the card, merging them with the folders already there (Onion and Red Onion: `App` and `Roms`; MinUI: `App`, `Emus` and `Roms`; Allium: `App` and `Apps`; stock and spruce: `App`). On Windows, drag them onto the card and choose to replace the files. On a Mac, don't drag folders in Finder (Replace deletes the whole folder on the card); unzip with Terminal instead: `unzip -o <zip> -d /Volumes/<card>`.
4. Put your ROM in the game's folder as `App/<Game>/rom.z64`. Any .z64, .v64 or .n64 dump works, renamed to rom.z64. The table below has the version each game needs.
5. Eject the card, put it back in the Miyoo and start the game. The first start takes a minute.

| OS | Where the game shows up |
|---|---|
| Onion, Red Onion | Apps, and Ports (with the Ports Collection) |
| Stock OS | Apps |
| MinUI, MyMinUI | the home screen |
| spruce | Apps |
| Allium | Apps |

### Which ROM

Each game checks the dump and refuses any other version (the screen says which one it found).

| Game | ROM folder | Version | SHA-1 |
|---|---|---|---|
| Perfect Dark | `App/PerfectDark/` | Perfect Dark (USA), Rev 1 (version 1.1) | `af8788ac4d1a57260eae9c53ffe851fcf2a3319b` |
| Mario Kart 64 | `App/MarioKart64/` | Mario Kart 64 (USA) | `579c48e211ae952530ffc8738709f078d5dd215e` |
| Diddy Kong Racing | `App/DiddyKongRacing/` | Diddy Kong Racing (USA), Rev 1 (version 1.1) | `6d96743d46f8c0cd0edb0ec5600b003c89b93755` |
| Ocarina of Time | `App/OcarinaOfTime/` | The Legend of Zelda: Ocarina of Time (USA), v1.0 | `ad69c91157f6705e8ab06c79fe08aad47bb57ba7` |
| GoldenEye 007 | `App/GoldenEye/` | GoldenEye 007 (USA) | `abe01e4aeb033b6c0836819f549c791b26cfde83` |
| F-Zero X | `App/FZeroX/` | F-Zero X (USA) | `5f658e88ffa9de23cba6986a8fd3d3a90d7b4340` |
| Star Fox 64 | `App/StarFox64/` | Star Fox 64 (USA), version 1.1 | `09f0d105f476b00efa5303a3ebc42e60a7753b7a` |
| Paper Mario | `App/PaperMario/` | Paper Mario (USA) | `3837f44cda784b466c9a2d99df70d77c322b97a0` |
| Super Smash Bros. | `App/SuperSmashBros/` | Super Smash Bros. (USA) | `e2929e10fccc0aa84e5776227e798abc07cedabf` |
| Super Mario 64 | `App/SuperMario64/` | Super Mario 64 (USA) | `9bef1128717f958171a4afac3ed78ee2bb4e86ce` |
| Majora's Mask | `App/MajorasMask/` | The Legend of Zelda: Majora's Mask (USA) | `d6133ace5afaa0882cf214cf88daba39e266c078` |
| Harvest Moon 64 | `App/HarvestMoon64/` | Harvest Moon 64 (USA) | `90631460f1876a14849df0541d534012b410a34c` |
| Banjo-Kazooie | `App/BanjoKazooie/` | Banjo-Kazooie (USA), version 1.0 (not 1.1 / Rev A) | `1fe1632098865f639e22c11b9a81ee8f29c75d7a` |
| Pilotwings 64 | `App/Pilotwings64/` | Pilotwings 64 (USA) | `ec771aedf54ee1b214c25404fb4ec51cfd43191a` |
| The New Tetris | `App/NewTetris/` | The New Tetris (USA) | `83fff25e82181a6993f28c91b9eeb8430396838b` |
| Dr. Mario 64 | `App/DrMario64/` | Dr. Mario 64 (USA) | `a130d3622ce40e0158db2da4247101f6e92206fc` |
| Doom 64 | `App/Doom64/` | Doom 64 (USA), version 1.0 (not 1.1) | `799a588d73da3fcce8031026a8187da92b91c817` |
| Mario Party 3 | `App/MarioParty3/` | Mario Party 3 (USA) | `6beb80ff822b96bcf85dcdb512e8b2b7969d8259` |
| Mega Man 64 | `App/MegaMan64/` | Mega Man 64 (USA) | `f24fe0aff01aec018e2dd558ec4f076cf328129f` |
| Pokemon Snap | `App/PokemonSnap/` | Pokemon Snap (USA) | `edc7c49cc568c045fe48be0d18011c30f393cbaf` |
| Quest 64 | `App/Quest64/` | Quest 64 (USA) | `91b96e938c6d91699057fad91d726ee5a23ce33a` |
| Wave Race 64 | `App/WaveRace64/` | Wave Race 64 (USA), the first version (rev 0) | `887ab588c2ecc64c52fb2065f06b0a1ee4af13dc` |
| Kirby 64 | `App/Kirby64/` | Kirby 64: The Crystal Shards (USA) | `6cea2d46b929a3bb347b060a77fccc83526fb855` |
| Yoshi's Story | `App/YoshisStory/` | Yoshi's Story (USA) | `b13072fef6c6df48c07d8822c01e5bc59036f6da` |
| Cruis'n USA | `App/CruisnUSA/` | Cruis'n USA (USA) (Rev 2), also called V1.2 | `54a875ee0b482036fa401a6bc2b242699f0259f7` |
| Star Wars Episode I: Racer | `App/Racer/` | Star Wars Episode I: Racer (USA) | `3542d5597c8a56ea8f5c63bceae97a24c4c08d58` |
| Rush 2: Extreme Racing USA | `App/Rush2/` | Rush 2: Extreme Racing USA (USA) | `01b0a31b1accc18061e8c85f6c5edf0dbd79f097` |
| San Francisco Rush: Extreme Racing | `App/SFRush/` | San Francisco Rush: Extreme Racing (USA) | `cc62539cb30b180c3c7e0aa927786ed061d8d9ab` |
| Pokemon Stadium | `App/PokemonStadium/` | Pokemon Stadium (USA), 1.0 (the first print) | `ed7bef5a306f88c0a6e96b15e71fee2ef32058f3` |
| StarCraft 64 | `App/StarCraft64/` | StarCraft 64 (USA) | `a36d91b5aac7bb95df0d7de5f9814f5270e25c2b` |

alondero's, from their own pages ([AeroGauge](https://github.com/alondero/aerogauge-recomp/releases/latest) and [Automobili Lamborghini](https://github.com/alondero/automobililamborghini-recomp/releases/latest)):

| Game | ROM folder | Version | SHA-1 |
|---|---|---|---|
| AeroGauge | `App/AeroGauge/` | AeroGauge (USA) | `77626171c35fb1a4dfebb0927280897f362225ed` |
| Automobili Lamborghini | `App/AutomobiliLamborghini/` | Automobili Lamborghini (USA) | `78b36b48040426478011caef5e11884af2e80375` |

The European versions:

| European version | ROM folder | Version | SHA-1 |
|---|---|---|---|
| Super Mario 64 | `App/SuperMario64PAL/` | Super Mario 64 (Europe) | `4ac5721683d0e0b6bbb561b58a71740845dceea9` |
| Ocarina of Time (alpha) | `App/OcarinaOfTimePAL/` | Ocarina of Time (Europe), 1.0 | `328a1f1beba30ce5e178f031662019eb32c5f3b5` |
| Diddy Kong Racing | `App/DiddyKongRacingPAL/` | Diddy Kong Racing (Europe), Rev 1 | `b7f628073237b3d211d40406aa0884ff8fdd70d5` |
| Perfect Dark | `App/PerfectDarkPAL/` | Perfect Dark (Europe) | `a663d3f4eee0b198471132db92e9639a9edd1985` |
| Paper Mario | `App/PaperMarioPAL/` | Paper Mario (Europe), the 64 MB or the 48 MB dump | `2111d39265a317414d359e35a7d971c4dfa5f9e1` or `1273275142b79f7443f55bd35679a19670adfe3a` |
| Star Fox 64 (Lylat Wars) | `App/LylatWarsPAL/` | Lylat Wars (Europe), Rev 0 | `05b307b8804f992af1a1e2fbafbd588501fdf799` |
| Majora's Mask | `App/MajorasMaskPAL/` | The Legend of Zelda: Majora's Mask (Europe), Rev 1 | `bb4e4757d10727c7584c59c1f2e5f44196e9c293` |

The SHA-1 is of the big-endian `.z64` byte order; `.v64` and `.n64` dumps of the same ROM are
converted. Besides `App/<Game>/rom.z64`, each game also looks in `Roms/N64/` and anywhere on the
card down to two folders deep, under any file name. Leave the ROM on the
card after the first start. F-Zero X and Paper Mario read it where it is while they run. Kirby 64, Mario Party 3,
Mega Man 64, Quest 64, Wave Race 64, Yoshi's Story, Dr. Mario 64, Pilotwings 64, The New Tetris, Pokemon Snap, Cruis'n USA,
Episode I Racer, Rush 2, San Francisco Rush, Pokemon Stadium, StarCraft 64, Banjo-Kazooie, GoldenEye 007 and Perfect Dark read `App/<Game>/rom.z64` where it is, or the copy they made in the
game's `data/` folder if they found the ROM anywhere else, so keep that file.

## Controls

| Button | Every game |
|---|---|
| <kbd>MENU</kbd> | Game menu, as you let go of the button: resume, save state, load state, controls, exit. Ocarina of Time and Majora's Mask also have OPTIONS there, Wave Race 64 and Yoshi's Story have FRAME RATE, the 7 European versions have LANGUAGE and RESET GAME, and Ocarina of Time's and Majora's Mask's have a GUIDE |
| <kbd>Up</kbd> / <kbd>Down</kbd> | Pick a menu entry |
| <kbd>Left</kbd> / <kbd>Right</kbd> | Change the save slot |
| <kbd>A</kbd> / <kbd>START</kbd> | Select |
| <kbd>B</kbd> / <kbd>MENU</kbd> | Close the menu |
| <kbd>Power</kbd> | Saves the auto save on the way out, and before the Mini sleeps |
| <kbd>MENU</kbd> + <kbd>Power</kbd> | On Onion, a screenshot of the game: the menu stays closed |

Each game's own button layout is in its folder's README:
[Perfect Dark](perfect-dark/README.md#controls),
[Mario Kart 64](mario-kart-64/README.md#controls),
[Diddy Kong Racing](diddy-kong-racing/README.md#controls),
[Ocarina of Time](ocarina-of-time/README.md#controls),
[GoldenEye 007](goldeneye-007/README.md#controls),
[F-Zero X](f-zero-x/README.md#controls),
[Star Fox 64](star-fox-64/README.md#controls),
[Paper Mario](paper-mario/README.md#controls),
[Super Smash Bros.](super-smash-bros/README.md#controls),
[Super Mario 64](super-mario-64/README.md#controls),
[Majora's Mask](majoras-mask/README.md#controls),
[Harvest Moon 64](harvest-moon-64/README.md#controls),
[Banjo-Kazooie](banjo-kazooie/README.md#controls),
[Pilotwings 64](pilotwings-64/README.md#controls),
[The New Tetris](the-new-tetris/README.md#controls),
[Dr. Mario 64](dr-mario-64/README.md#controls),
[Doom 64](doom-64/README.md#controls),
[Mario Party 3](mario-party-3/README.md#controls),
[Mega Man 64](mega-man-64/README.md#controls),
[Pokemon Snap](pokemon-snap/README.md#controls),
[Quest 64](quest-64/README.md#controls),
[Wave Race 64](wave-race-64/README.md#controls),
[Kirby 64](kirby-64/README.md#controls),
[Yoshi's Story](yoshis-story/README.md#controls),
[Cruis'n USA](cruisn-usa/README.md#controls),
[Star Wars Episode I: Racer](racer/README.md#controls),
[Rush 2: Extreme Racing USA](rush-2/README.md#controls),
[San Francisco Rush: Extreme Racing](sf-rush/README.md#controls),
[Pokemon Stadium](pokemon-stadium/README.md#controls),
[StarCraft 64](starcraft-64/README.md#controls).

The controls of alondero's games are on their own pages: [AeroGauge](https://github.com/alondero/aerogauge-recomp/blob/main/docs/miyoo.md#controls), [Automobili Lamborghini](https://github.com/alondero/automobililamborghini-recomp/blob/main/docs/MIYOO.md#controls).

**MENU > CONTROLS** shows that layout: each N64 button with the Miyoo button that gives it. Pick a row with A,
then press the Miyoo button you want for it; if that button already does something else, the screen offers to
swap the two. The change is saved for that game alone (`App/<Game>/data/controls.cfg`), and RESET TO DEFAULT puts
the layout above back. The game's own modes (aiming, chords such as START + L1, the menus' layout) move with the
buttons. MENU and the d-pad cannot be changed, so the menu is always reachable.

## How it's built

Each game is its decompilation project's C code (for the 13 without one, N64Recomp's C of your own ROM's code) compiled for the Mini's ARM CPU, with a port layer per game: a software renderer descended from the Super Mario 64 PC port's Fast3D (reworked to split each frame's drawing across both cores), audio through the Mini's SDL 1.2, and a shared kit for the panel, the game menu, save states and the CPU clock (which it puts back after the Mini sleeps: [Sleep and wake](docs/SLEEP-AND-WAKE.md)). On first start 9 of the games (Mario Kart 64, Ocarina of Time, GoldenEye 007, Star Fox 64, Paper Mario, Super Mario 64, Majora's Mask, Harvest Moon 64 and Pokemon Snap) rebuild their data from your ROM using recipes (numbers only, no game data) shipped in the zip. The others check the ROM and read their data from it, or from a file they make out of it.

## Build it yourself

Every game builds on the Miyoo Mini toolchain Onion and MinUI use (GCC 8.3, glibc 2.28 and the device's SDL 1.2 in
the sysroot, at `/opt/miyoomini-toolchain`). The Mario Kart 64 Docker image has it, and the images of 6 other games
start from it, so build that one first:

```sh
docker build --platform linux/amd64 -t mk64hh:build mario-kart-64/docker
```

9 games have a `dev.sh` that runs a command in Docker: Mario Kart 64, Diddy Kong Racing, Ocarina of Time,
GoldenEye 007 (with its own Miyoo image, `goldeneye-007/docker/Dockerfile.miyoo`), F-Zero X, Star Fox 64, Paper Mario,
Super Smash Bros. and Super Mario 64. Perfect Dark's `make` and the scripts in the other games' `tools/` run the
toolchain directly, in the Mario Kart 64 image or wherever `/opt/miyoomini-toolchain` is.

Mario Kart 64 and F-Zero X use the decompilations' tools as git submodules:

```sh
git submodule update --init --recursive
```

Most builds read your ROM: to extract what the decomp's build needs, to derive the recipes the
game uses to rebuild its data on the Miyoo (numbers only), and for the release gates' leak scan,
which refuses to package a zip if any file in it matches the ROM. Nothing read from the ROM is
written into this repository (each folder's `.gitignore` is an allowlist) or the public zip.
GoldenEye 007, Paper Mario, Super Mario 64, Majora's Mask, Harvest Moon 64, Banjo-Kazooie, Pilotwings 64, The New
Tetris, Doom 64 and Pokemon Snap fetch their decompilation's code or data at build time, at a pinned commit, and the
13 recompiled games fetch N64Recomp the same way. Perfect Dark fetches the PC port's asset metadata (names and IDs).
Perfect Dark, Doom 64, Pilotwings 64 and The New Tetris build without the ROM (the last three need it for the leak
scan).

The steps for each game are in its README, under "Building the Miyoo zip":
[Perfect Dark](perfect-dark/README.md#building-the-miyoo-zip),
[Mario Kart 64](mario-kart-64/README.md#building-the-miyoo-zip),
[Diddy Kong Racing](diddy-kong-racing/README.md#building-the-miyoo-zip),
[Ocarina of Time](ocarina-of-time/README.md#building-the-miyoo-zip),
[GoldenEye 007](goldeneye-007/README.md#building-the-miyoo-zip),
[F-Zero X](f-zero-x/README.md#building-the-miyoo-zip),
[Star Fox 64](star-fox-64/README.md#building-the-miyoo-zip),
[Paper Mario](paper-mario/README.md#building-the-miyoo-zip),
[Super Smash Bros.](super-smash-bros/README.md#building-the-miyoo-zip),
[Super Mario 64](super-mario-64/README.md#building-the-miyoo-zip),
[Majora's Mask](majoras-mask/README.md#building-the-miyoo-zip),
[Harvest Moon 64](harvest-moon-64/README.md#building-the-miyoo-zip),
[Banjo-Kazooie](banjo-kazooie/README.md#building-the-miyoo-zip),
[Pilotwings 64](pilotwings-64/README.md#building-the-miyoo-zip),
[The New Tetris](the-new-tetris/README.md#building-the-miyoo-zip),
[Dr. Mario 64](dr-mario-64/README.md#building-the-miyoo-zip),
[Doom 64](doom-64/README.md#building-the-miyoo-zip),
[Mario Party 3](mario-party-3/README.md#building-the-miyoo-zip),
[Mega Man 64](mega-man-64/README.md#building-the-miyoo-zip),
[Pokemon Snap](pokemon-snap/README.md#building-the-miyoo-zip),
[Quest 64](quest-64/README.md#building-the-miyoo-zip),
[Wave Race 64](wave-race-64/README.md#building-the-miyoo-zip),
[Kirby 64](kirby-64/README.md#building-the-miyoo-zip),
[Yoshi's Story](yoshis-story/README.md#building-the-miyoo-zip),
[Cruis'n USA](cruisn-usa/README.md#building-the-miyoo-zip),
[Star Wars Episode I: Racer](racer/README.md#building),
[Rush 2: Extreme Racing USA](rush-2/README.md#building),
[San Francisco Rush: Extreme Racing](sf-rush/README.md#building),
[Pokemon Stadium](pokemon-stadium/README.md#building-the-miyoo-zip),
[StarCraft 64](starcraft-64/README.md#building-the-miyoo-zip).

## How it's made

Made with the help of AI coding tools. Every change is checked before release: each game's frames are compared against the previous build in an emulator (qemu) on deterministic runs, release gates refuse a zip that contains anything matching the ROM or a host path, and builds are played on a real Miyoo Mini before they go up. More on the approach and the tooling: [How it was made](docs/HOW-IT-WAS-MADE.md).

## Reporting bugs

Open an issue: https://github.com/mr-finster/miyoo64/issues. Say which game, which OS and
version, and which Miyoo (Mini, Mini Plus ...), and attach `console.log` from `App/<Game>/data/`
(Mario Kart 64: `App/MarioKart64/console.log`). It records the last run; the logs of earlier runs
are kept next to it.

## Credits

### Contributors

- **[mr-finster](https://github.com/mr-finster)**: started Miyoo64 and made the
  [website](https://miyoo-n64.pages.dev): the ports of 27 of the 30 games, their renderers, the game menu and save
  states, and the releases; works closely with cacuracaptors (Kooky) to blend all of our improvements into this one project
- **[cacuracaptors](https://github.com/cacuracaptors)** (Kooky): the first Mario Kart 64 for the Mini
  ([mk64-miyoomini](https://github.com/cacuracaptors/mk64-miyoomini)), then Ocarina of Time's 30 fps frame interpolation, its
  modern controls and the two-core water composite, from their own port
  [oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini) (MIT, notice kept in each file); Majora's Mask's 30 fps,
  modern controls, light halos and faster sky; the idea of the two
  cores taking a frame's rows from both ends, in Ocarina of Time and Majora's Mask, and in GoldenEye 007 and Perfect
  Dark until 1.7.0; in Perfect Dark the idea for its lighter menus, the sound's turn before the drawing, the shorter
  wait of one core for the other at a picture's end (now in 14 games) and the tools to test it with; in Diddy Kong Racing
  the backdrops drawn eight pixels at a time (now in Super Mario 64 and Mario Kart 64 too)
  ([PRs #18, #20, #22, #48 to #52, #67, #68, #84, #85, #86, #91](https://github.com/mr-finster/miyoo64/pulls?q=is%3Apr+author%3Acacuracaptors))
- **[SunnyBoon](https://github.com/SunnyBoon)**: the European (PAL) versions of Paper Mario, Super
  Mario 64, Ocarina of Time, Diddy Kong Racing, Perfect Dark, Star Fox 64 (Lylat Wars) and Majora's Mask, their menus in the game's
  language, the offline guides in the European versions of the two Zeldas, and many fixes, Lava Piranha's fight, the
  save-slot fix and the black screen some Minis showed after the first start of Majora's Mask among them; the stricter check that no ROM data ends up in a download
  ([PRs](https://github.com/mr-finster/miyoo64/pulls?q=is%3Apr+author%3ASunnyBoon))
- **[yughias](https://github.com/yughias)**: Cruis'n USA ([PR #75](https://github.com/mr-finster/miyoo64/pull/75)) and Pokemon
  Stadium ([PR #80](https://github.com/mr-finster/miyoo64/pull/80)), recompilations of their own; three fixes in Kirby 64 and the clean horizon
  of Wave Race 64, from their own Kirby 64 ([PR #72](https://github.com/mr-finster/miyoo64/pull/72)); and Wave Race 64's full screen without the stretch
  ([PR #78](https://github.com/mr-finster/miyoo64/pull/78)). Racer, Rush 2 and San Francisco
  Rush are built on their Cruis'n USA
- **[tbui0801](https://github.com/tbui0801)**: StarCraft 64, a recompilation of their own
  ([PR #81](https://github.com/mr-finster/miyoo64/pull/81))
- **[alondero](https://github.com/alondero)**: AeroGauge and Automobili Lamborghini for the Mini, their own downloads
  ([aerogauge-recomp](https://github.com/alondero/aerogauge-recomp/releases/latest), [automobililamborghini-recomp](https://github.com/alondero/automobililamborghini-recomp/releases/latest)), and the
  16-colour palettes fix in the renderer 12 games share
  ([PRs #74, #77](https://github.com/mr-finster/miyoo64/pulls?q=is%3Apr+author%3Aalondero))
- **[ksielick](https://github.com/ksielick)**: the end of the sound's crackle in every game
  ([PR #11](https://github.com/mr-finster/miyoo64/pull/11))

Not in a release yet: **[imaccept2](https://github.com/imaccept2)** made a native
[Conker's Bad Fur Day for the Mini Plus](https://github.com/imaccept2/conker-miyoo-native) and offered it to this project.
They and SunnyBoon are working on it together.

### Found, tested and suggested

Most fixes start with a report. These people sent them, with logs and save states, and tried the fixes:

- [MajoraGuy](https://github.com/MajoraGuy): the Lens of Truth, the bow on horseback, Jabu-Jabu's walls and Ganon's Castle in
  Ocarina of Time, the crash in Majora's Southern Swamp, and Banjo-Kazooie's Jinjos and totals pages
- [zwillan](https://github.com/zwillan): Majora's Mask, played far: the bow's aim, the Lens of Truth, the Bombers' Notebook, the
  Goron race, the Postman's game and the Milk Bar
- [Canadadry](https://github.com/Canadadry): Majora's Mask's telescope on a Mini Flip
- [Dissocia06](https://github.com/Dissocia06): Diddy Kong Racing's mirrored tracks, Banjo-Kazooie's enemies that could not be
  beaten, and the C buttons in Super Smash Bros.
- [alessiomanai](https://github.com/alessiomanai): the crashes at Bowser's Castle's results in Mario Kart 64 and in the credits of Super Smash Bros.
- [bomberman30](https://github.com/bomberman30): the Mini Flip's sudden exits, and the test of the clock speed that ended them
- [YoShoe](https://github.com/YoShoe) and [julblais](https://github.com/julblais): Paper Mario's crash in Gusty Gulch and its softlock in Mt. Lavalava
- [TeenTin](https://github.com/TeenTin): Wave Race 64's stretched picture
- [Nighted](https://github.com/Nighted): Dr. Mario 64's auto save text
- [Lucamilne](https://github.com/Lucamilne) and [jimmkind](https://github.com/jimmkind): the Wizpig races in Diddy Kong Racing
- [Benman2785](https://github.com/Benman2785): asked for the European versions and tested the first ones
- [diegoosilveira](https://github.com/diegoosilveira): asked for Star Wars Episode I: Racer
- On Reddit: [Successful-Engine-11](https://www.reddit.com/user/Successful-Engine-11) (the CRT overlay's idea),
  [The_Shoe1990](https://www.reddit.com/user/The_Shoe1990) (the black border on the Mini v4),
  [jyamoty](https://www.reddit.com/user/jyamoty) (the squashed first start on the Mini Flip),
  [Mk4nb](https://www.reddit.com/user/Mk4nb) (bringing a save into Super Smash Bros.),
  [Mac9k5](https://www.reddit.com/user/Mac9k5) (Super Smash Bros.' credits),
  [swak77100](https://www.reddit.com/user/swak77100) (asked for the European versions),
  [kicksoda](https://www.reddit.com/user/kicksoda) (screenshots without the menu in them) and
  [disneyplusser](https://www.reddit.com/user/disneyplusser) (asked for San Francisco Rush)

And everyone else who wrote in on GitHub and Reddit. If your name is missing here, tell us in an issue.

### Upstream projects

Built on the work of the decompilation communities:

- Perfect Dark: [n64decomp/perfect_dark](https://github.com/n64decomp/perfect_dark) (MIT) and
  [fgsfdsfgs/perfect_dark](https://github.com/fgsfdsfgs/perfect_dark), its PC port
- Mario Kart 64: [n64decomp/mk64](https://github.com/n64decomp/mk64), with
  [beckerd/psp_mk64_portable](https://github.com/beckerd/psp_mk64_portable)'s portable tree
- Diddy Kong Racing: [DavidSM64/Diddy-Kong-Racing](https://github.com/DavidSM64/Diddy-Kong-Racing)
  (CC0), with Golden Balloon's ([akratch/goldenballoon](https://github.com/akratch/goldenballoon))
  asset byte-order layer (MIT)
- Ocarina of Time: [zeldaret/oot](https://github.com/zeldaret/oot), with
  [z2442/oot-PSP](https://github.com/z2442/oot-PSP), and 30 fps frame interpolation, the two-core water composite
  and the Modern controls by [cacuracaptors](https://github.com/cacuracaptors) from
  [cacuracaptors/oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini) (MIT, notice kept in each file)
- GoldenEye 007: [n64decomp/007](https://github.com/n64decomp/007)
- F-Zero X: [inspectredc/fzerox](https://github.com/inspectredc/fzerox) (CC0)
- Star Fox 64: [sonicdcer/sf64](https://github.com/sonicdcer/sf64) (CC0)
- Paper Mario: [pmret/papermario](https://github.com/pmret/papermario)
- Super Smash Bros.: [VetriTheRetri/ssb-decomp-re](https://github.com/VetriTheRetri/ssb-decomp-re)
  and [JRickey/ssb-decomp-re](https://github.com/JRickey/ssb-decomp-re), with code from
  [JRickey/BattleShip](https://github.com/JRickey/BattleShip) (MIT) and the
  [HarbourMasters/Starship](https://github.com/HarbourMasters/Starship) audio mixer (MIT)
- Super Mario 64: [n64decomp/sm64](https://github.com/n64decomp/sm64),
  [sm64-port/sm64-port](https://github.com/sm64-port/sm64-port),
  [fgsfdsfgs/sm64-port](https://github.com/fgsfdsfgs/sm64-port) and
  [DrUm78/sm64-port](https://github.com/DrUm78/sm64-port)
- Majora's Mask: [zeldaret/mm](https://github.com/zeldaret/mm), on the Ocarina of Time port's handheld layer
- Harvest Moon 64: [harvestwhisperer/hm64-decomp](https://github.com/harvestwhisperer/hm64-decomp) (CC0), on the
  Paper Mario port's handheld layer
- Banjo-Kazooie: [banjo.decomp/banjo-kazooie](https://gitlab.com/banjo.decomp/banjo-kazooie) (CC0), on the
  GoldenEye 007 port's handheld layer
- Pilotwings 64: [n64decomp/pw64](https://github.com/n64decomp/pw64) (MIT), on the Banjo-Kazooie port's handheld layer
- The New Tetris: [chris-gilmore/tnt-splat](https://github.com/chris-gilmore/tnt-splat), with
  [decompals/ultralib](https://github.com/decompals/ultralib), on the Banjo-Kazooie port's handheld layer
- Dr. Mario 64: no decompilation; the player's ROM is statically recompiled by
  [N64Recomp](https://github.com/N64Recomp/N64Recomp) (Mr-Wiseguy and contributors, MIT), on the Pilotwings 64 port's
  handheld layer
- Mario Party 3, Mega Man 64, Quest 64, Wave Race 64, Kirby 64, Yoshi's Story, Cruis'n USA,
  Star Wars Episode I: Racer, Rush 2: Extreme Racing USA, San Francisco Rush: Extreme Racing, Pokemon Stadium and StarCraft 64: no decompilation;
  [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT) on the player's ROM, as Dr. Mario 64, on its handheld layer. StarCraft 64 also takes its
  names, addresses and 2D renderer from [StarCraft64-recomp](https://github.com/n0madic/StarCraft64-recomp) (MIT)
- Doom 64: [Erick194/DOOM64-RE](https://github.com/Erick194/DOOM64-RE) (GPL-3.0), with
  [decompals/ultralib](https://github.com/decompals/ultralib), on the Pilotwings 64 port's handheld layer
- Pokemon Snap: [ethteck/pokemonsnap](https://github.com/ethteck/pokemonsnap), on the Pilotwings 64 port's handheld layer

And on these tools: [N64Recomp](https://github.com/N64Recomp/N64Recomp) by Mr-Wiseguy and contributors,
[shauninman's Miyoo Mini toolchain](https://github.com/shauninman/miyoomini-toolchain-buildroot),
[splat](https://github.com/ethteck/splat), [asm-processor](https://github.com/simonlindholm/asm-processor) and the other tools of the decompilation projects,
[minimp3](https://github.com/lieff/minimp3), [QEMU](https://github.com/qemu/qemu) for the tests on a PC, and mupen64plus with angrylion's renderer
for the pictures of the N64. [Mixtape](https://github.com/snyderman3000/mixtape) by snyderman3000 installs and updates the games on the Mini.

The renderers descend from the Super Mario 64 PC port's Fast3D, reworked for software rendering.
Where an upstream's files are in the folder, its licence and notice files are kept there (`LICENSE`, `LICENSE.md`,
`LICENSE.N64Recomp`, `NOTICE.md`). Each README's Credits section has the details.

## Licence

MIT for this project's own code: see LICENSE. Each game folder's upstream decompilation and third-party
code keeps its own licence: CC0 for the Diddy Kong Racing, F-Zero X and Star Fox 64 decompilations
(`diddy-kong-racing/decomp/LICENSE.md`, `f-zero-x/game/LICENSE`, `star-fox-64/port/LICENSE.md`), MIT for the
Perfect Dark decompilation and its PC port (`perfect-dark/LICENSE`), GPL-3.0 for Doom 64,
the whole `doom-64/` folder and its zip's program (`doom-64/LICENSE`), beckerd's
terms in `mario-kart-64/base-psp/LICENSE`, the MIT notices for BattleShip and Starship in
`super-smash-bros/port/NOTICE.md` and for Golden Balloon in `diddy-kong-racing/port/asset_swap.c`, and the
upstream projects' own terms for the rest.

Unofficial ports, not connected to Nintendo, Rare, Miyoo or any other rights holder.

## Support

If you enjoy it, you can buy me a coffee: https://buymeacoffee.com/mrfinster

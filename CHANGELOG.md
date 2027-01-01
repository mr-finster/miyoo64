# Changelog

Newest first. Downloads: the [releases](https://github.com/mr-finster/miyoo64/releases). Each game's own fixes are
also on https://miyoo-n64.pages.dev (Changelog under each game).

## 1.8.0 (2027-01-01: six new games, up to 60 pictures a second in 12 games, and pictures closer to the N64)

New games: Cruis'n USA (by yughias), Star Wars Episode I: Racer, Rush 2: Extreme Racing USA, San Francisco Rush: Extreme
Racing, Pokemon Stadium (by yughias) and StarCraft 64 (by tbui0801), which makes 30 games. 12 games are shown at up to 60 pictures a second,
Pilotwings 64 holds an even 30, Majora's Mask runs at 30 without a setting, many games look closer to the N64, the
MENU button leaves MENU+POWER to the system's screenshot, and 12 pull requests from 5 people are in. Every game is
rebuilt. Save states from the versions before may not load. The games' own saves do. These changes were checked in an
emulator on a PC; where a Mini was used, the entry says so.

- New: Cruis'n USA (USA ROM, V1.2, also called Rev 2), 1.0.0, a beta (`CruisnUSA-miyoo.zip`, `App/CruisnUSA`), made by
  yughias ([PR #75](https://github.com/mr-finster/miyoo64/pull/75)). Static recompilation of the player's ROM with
  [N64Recomp](https://github.com/N64Recomp/N64Recomp). The whole Cruise the USA, 14 races and the
  ending, at the game's own 30 pictures a second. The intro and all 14 tracks were compared against an exact N64
  renderer, and yughias played the version before these last changes on a Mini v4. We played it on a Mini, at an even
  30. On top of the pull request: the game no longer stops for good when two sounds wait for one slow picture, each
  picture stays up for the same number of the screen's refreshes, the lines on the road stay clear in the distance as on
  the N64, START goes on from the pause with the gas held, the dashboard reaches the edges of the screen, and EXIT GAME
  and RESUME GAME work as in the other new games. Its icon is new, drawn for this port. Known: no two player race (it
  needs a second controller), and the Hot Times go back to the game's own at the next start.
- New: Star Wars Episode I: Racer (USA ROM), 0.1.0, a beta (`Racer-miyoo.zip`, `App/Racer`). Static recompilation of the
  player's ROM with [N64Recomp](https://github.com/N64Recomp/N64Recomp). All 25 tracks with 12 pods, the tournament,
  Free Play, Time Attack, Watto's shop, the junkyard and the pit droids. It shows 60 pictures a second when the field is
  spread out, about 62% of a race we measured on our Miyoo Mini, and 30 otherwise. The suns and the shadows under the
  pods are as smooth as on the N64, and the speed bar moves at every step. The pictures were compared with an exact N64
  renderer on nine tracks, and all 25 tracks were driven on a PC. Known: one player only, and the long races and the
  busiest tracks were not played on a Mini yet.
- New: Rush 2: Extreme Racing USA (USA ROM), 0.1.0, a beta (`Rush2-miyoo.zip`, `App/Rush2`). Static recompilation of the
  player's ROM with [N64Recomp](https://github.com/N64Recomp/N64Recomp), on the runtime of yughias' Cruis'n USA. The
  seven cities, the Half Pipe, Crash and the Stunt arena, forwards, backwards and mirrored, circuits, and players with
  their records on a Controller Pak that is a file on the card. On our Miyoo Mini a race held an even 30 pictures a
  second. Every track was compared with an exact N64 renderer. Known: one player only, and the start of a race with all
  the cars in view may drop below 30.
- New: San Francisco Rush: Extreme Racing (USA ROM), 0.1.0, a beta (`SFRush-miyoo.zip`, `App/SFRush`), asked for by
  disneyplusser on Reddit. Static recompilation of the player's ROM with [N64Recomp](https://github.com/N64Recomp/N64Recomp),
  on the same runtime as Rush 2, the next game of the series. The six tracks and the hidden seventh, forwards, backwards,
  mirrored and in fog, practice, the circuit, and players with their records on a Controller Pak that is a file on the
  card. We played it on our Miyoo Mini and it ran well, at up to the N64's 30 pictures a second. All seven tracks were
  compared with an exact N64 renderer. Records are only kept for a player made with CREATE PLAYER: JUST PLAY saves
  nothing. The clouds in the cars' rear windows move on evenly, as on the N64. Known: one player only, and no Rumble Pak.
- New: Pokemon Stadium (USA ROM, 1.0), 0.0.1, a beta (`PokemonStadium-miyoo.zip`, `App/PokemonStadium`), made by yughias
  ([PR #80](https://github.com/mr-finster/miyoo64/pull/80)). Static recompilation of the player's ROM with
  [N64Recomp](https://github.com/N64Recomp/N64Recomp). Battles with rental Pokemon, the cups, the Gym Leader Castle, the
  nine mini-games of the Kids Club and the Gallery. yughias played the menus and battles on a Mini v4, and we played it
  on our Mini. The game's own rate is 30, and battles and mini-games aim for 60 where there is time for it. The menus
  are drawn at 640x480, as on the N64. On top of the pull request: the Gallery's "Snap photo" no longer stops the game,
  the arena's ground has its sand, which also shows through the white field painted on it, the white line around the
  arena is whole, and the menus have no borders. Known: no Transfer Pak, so no Pokemon of your own from a cartridge and
  no GB Tower, and one player only.
- New: StarCraft 64 (USA ROM), 0.9.0, an early beta (`StarCraft64-miyoo.zip`, `App/StarCraft64`), made by tbui0801 ([PR
  #81](https://github.com/mr-finster/miyoo64/pull/81)). Static recompilation of the player's ROM with
  [N64Recomp](https://github.com/N64Recomp/N64Recomp), with names and addresses from
  [StarCraft64-recomp](https://github.com/n0madic/StarCraft64-recomp). Missions, briefings, scenario maps, the
  Encyclopedia, victory statistics and the game's own saves. The hints on the screen show the Miyoo's own buttons, A
  twice on a unit picks all of its kind, and holding R2 turns the face buttons into the C buttons. tbui0801 reports
  about 30 pictures a second on a Mini Plus, and we played it for a few minutes on a Mini. On top of the pull request:
  saving in a mission is quick (it wrote the whole file 393 times), and the films have their right height. Known: the
  later missions, the Protoss and Zerg campaigns and Brood War were not played yet.
- New: a European (PAL) version of Majora's Mask, 1.0.0, from SunnyBoon ([PR
  #79](https://github.com/mr-finster/miyoo64/pull/79)), its own download (`MajorasMaskPAL-miyoo.zip`,
  `App/MajorasMaskPAL`). It needs Majora's Mask (Europe) (Rev 1) and plays in English, German, French or Spanish, and
  the Mini's menu follows the game's language. MENU > GUIDE is an offline guide with 301 entries in 12 groups (heart
  pieces, masks, stray fairies, the Bombers' Notebook and more) that ticks off what you have by your save. SunnyBoon
  played it on a Mini Plus. It has every fix of the American version below. On top of the pull request: the words on the
  A button and START, the bosses' name cards, the clock's day and the notebook follow the language.
- Up to 60 pictures a second in 12 games that run at 30 on the N64: the new Star Wars Episode I: Racer and Pokemon
  Stadium, Mario Kart 64 1.1.12, Star Fox 64 1.1.10, Diddy Kong Racing 1.1.11, Super Mario 64 1.1.11, Paper Mario
  1.1.12, Kirby 64 1.0.1, Mario Party 3 1.0.1, Pokemon Snap 1.0.2, Mega Man 64 1.0.1 and Quest 64 1.0.1, and the
  European versions of Star Fox 64 (Lylat Wars), Diddy Kong Racing, Super Mario 64 and Paper Mario. Where there is time,
  each frame is drawn twice: first with the camera and everything in the scene halfway from the frame before, then as
  the game made it. Nothing is blended, so nothing ghosts, and the game itself keeps its own speed and its own times.
  - Where: one-player races in Mario Kart 64; the levels, maps and mini-games in Kirby 64; the courses in Pokemon Snap;
    battles and mini-games in Pokemon Stadium; nearly all of the play in the others.
  - Where not: when both pictures don't fit, the game goes back to an even 30 until they do. Expect that in many
    scenes of Paper Mario, at the start of a race in Racer with many pods near, in the busier minigames of Mario Party
    3, Quest 64's villages and battles and Mega Man 64's market. Split screen, some menus, texts, faces and moving
    textures stay at 30.
  - The European versions of Super Mario 64 and Diddy Kong Racing run at 25 frames a second, as on the N64, and show
    up to 50.
  - A frame that takes a little too long costs one picture, not seconds at 30, and a level or a race begins at 60. Only
    a scene that is too heavy as a whole goes back to an even 30, and after a short heavy moment (an explosion, a crowd)
    60 is back as soon as there is room again.
    Pokemon Snap has a stricter rule of its own: two pictures only where both surely fit, because the game itself falls
    behind when a frame is late.
  - How often: on our Miyoo Mini, in one short run each (a minute or two, one place a game), it was 60 for 99% of the time in
    Star Fox 64 (a level with bombs and explosions), Mario Kart 64 (Kalimari Desert) and Super Mario 64 (Bob-omb
    Battlefield), 99% in Whale Bay and 98% in Pirate Lagoon in Diddy Kong Racing, 98% in Kirby 64's first stage, and 99% on
    the Beach and 83% in the Cave in Pokemon Snap. In Racer it was about 62% of a race. In other places, and in the
    other games, it can be less.
  - Off: `fps=30` in the game's settings file (each README says where).
- Diddy Kong Racing 1.1.11, Super Mario 64 1.1.11, Mario Kart 64 1.1.12 and Star Fox 64 1.1.10, with their European
  versions: the Mini's two cores draw at the same time for a whole picture. Before, they shared one triangle after
  another, and the second core waited while the first worked out the next one. The pictures are the same.
- Diddy Kong Racing 1.1.11, and its European (PAL) version: backdrops that are only a colour, as in Treasure Caves, Crescent
  Island and the split screen, are drawn eight pixels at a time and no longer one, and so are shadows. The idea and the code
  for the backdrops are from cacuracaptors (Kooky, [PR #91](https://github.com/mr-finster/miyoo64/pull/91)). The water of the
  split screen takes less time too: in Whale Bay with two players a picture is done about a tenth sooner in a model of the
  two cores on a PC. With one player the difference is too small to notice. The pictures are the same.
  `DKR_FILLROWS=0` in `launch.sh` turns it off.
- Super Mario 64 1.1.11, Mario Kart 64 1.1.12 and Super Mario 64's European (PAL) version: the same for triangles without a
  texture, from the same code by cacuracaptors (Kooky). In Super Mario 64 these are the fades of the whole screen and
  some shadows, in Mario Kart 64 the colours of the sky in every race. In a model of the two cores on a PC a picture of a fade
  is done about a fifth sooner and one of a race about a twenty-fifth. The pictures are the same. `SM64_FILLROWS=0` or
  `MK64_FILLROWS=0` in `launch.sh` turns it off.
- Diddy Kong Racing 1.1.11, and its European (PAL) version: the tracks, the sky and the water are drawn eight pixels at a time
  and no longer one, as in Star Fox 64 below. In a model of the Mini on a PC a picture in Whale Bay takes about a quarter less
  time. On our Mini that track was at 60 for 9% of the time before and for 99% now. The pictures are the same.
  `DKR_ROW8=0` in `launch.sh` turns it off.
- Star Fox 64 1.1.10 and Lylat Wars: explosions, smoke and smart bombs take much less time to draw. They lay sheet over
  sheet of see-through texture over the picture, up to three times the whole screen while a bomb goes off. These are now
  drawn eight pixels at a time. The pictures are the same.
- Mario Kart 64 1.1.12: the race display and the menus' flat pictures are drawn by both cores as well.
- Pilotwings 64 1.0.5: the game holds an even 30 pictures a second. Before, it changed between 30 and 60 as it went.
  `fps=60` in `data/debug.cfg` goes for 60 wherever there is time, now with a second picture for each frame at 30 as
  in the games above, but the flight then changes between the two.
- Majora's Mask 1.0.21: 30 FPS is on by default (MENU > OPTIONS > PICTURE), as in Ocarina of Time. The game's own
  speed is the same. If you have set it yourself before, your setting stays.
- Every game: the game menu opens as you let go of MENU, not as you press it. So MENU+POWER, Onion's screenshot, takes a
  picture of the game and not of the menu. MENU held with another button, as Allium has it for the brightness and the
  volume, doesn't open the menu either.
- Every game: a texture the game changes while it runs is always drawn as it is now. If two of its pixels changed by
  the same small step of colour, the program could miss it and draw the texture from before. Found in a battle of
  Paper Mario.
- Majora's Mask 1.0.21: the painted walls look as on the N64. Clock Town's murals (the green and white zigzag, the arch)
  and the town wall seen from Termina Field were made of hard blocks, and the red wall under the painted band was smeared
  into stripes. It costs no speed. Ocarina of Time, Star Fox 64, F-Zero X and Super Smash Bros. have the first of the two
  changes as well. No scene was found there that looks different. Ocarina of Time has the second one
  too. Its data calls for it mostly in the flames of Twinrova's brooms, which were not looked at.
- Majora's Mask 1.0.21 and Ocarina of Time 1.1.16 at 30 FPS: the pictures drawn between two of the game's are better.
  A rolling Goron, a wheel, an arm in a sword blow shrank in each of them. The sword's trail ran ahead of the blade.
  Snowflakes, blades of grass and footprints took each other's places for a moment when one of them left the picture.
  At a new camera angle the last one's was mixed in, and going out of first person the camera was inside Link's head
  for one picture. That is fixed, and so is a wall you could see through for one picture. Nor does a horse or a person
  flash up halfway when a cutscene puts them elsewhere (Epona in Majora's opening), and a cut to a close-up of the
  same thing is a cut (Zelda in the crystal, in Ganondorf's hall). In both games 30 FPS or its even pacing could also
  go off for the rest of the session, most likely after a heavy place. Both now stay on. The game itself runs the same
  with the option on and off.
- Ocarina of Time 1.1.16 (American and European) and Majora's Mask 1.0.21: items you can't use right now are grey in
  the pause menu, as on the N64. They were see-through and reddish. In Majora's Mask, the room you are in is blue on
  a temple's map. It was orange and green.
- Ocarina of Time 1.1.16 and Majora's Mask 1.0.21: some things made of two textures showed only the first one, where that
  one is mirrored. The Keese were yellow like the fire Keese instead of dark blue, the Like Like was striped
  purple instead of brown and yellow, and the top of the mountain over the Southern Swamp was grey and purple instead of
  pink.
- Small text keeps all of its lines. Letters drawn smaller than they are stored had rows or columns of pixels missing or
  doubled. In Majora's Mask all messages are drawn that way. In Mario Kart 64 1.1.12 it was the small slanted text: "RACE
  DATA CANNOT BE SAVED FOR GHOST", the Controller Pak message, the best records. Both now look as on the N64. The same is
  in Star Fox 64, F-Zero X, Diddy Kong Racing and Super Mario 64 for whatever they draw smaller.
- Kirby 64 1.0.1: the effects of the copy abilities (fire, ice, sparks, smoke, and the mixes of two) are about half the work
  to draw that they were. That is the effect alone: with everything else in the picture it saves about a tenth, and a
  little more in the heaviest ones. So 60 should hold better while an ability is in use. The effects are dozens of small
  pictures, each drawn smaller than it is stored and in a new size every time. This was counted on a PC, not timed on a
  Mini. The pictures are the same.
- Majora's Mask 1.0.21, from SunnyBoon ([PR #83](https://github.com/mr-finster/miyoo64/pull/83)): no more black screen after
  the first start. When the game had built its data from your ROM it started itself again, and on some Minis it then stayed
  black until you started it once more by hand. SunnyBoon found the cause: the screen was still in use by the first half
  of the start. It is now let go before the second one begins.
- Majora's Mask 1.0.21: the bark of the trees in the opening's forest is as sharp as on the N64. It was a blur, which made the
  fog look thicker than it is. The fog itself is the game's own.
- Majora's Mask 1.0.21: torches, lamps and fairies light the rooms as on the N64. The game gives such a light a place, and
  the port took the place for a direction, so walls near a torch were far too bright or lit from the wrong side. Beneath
  the Well and the Ghost Hut were bright yellow and white, and the wall to blow up in the Oceanside Spider House was white
  in a dark room.
- Majora's Mask 1.0.21 and Ocarina of Time 1.1.16: more surfaces made of two textures look as on the N64. Some showed only
  the first of the two: the ground of Mountain Village in spring, of the Road to Ikana and of Ikana Graveyard, the snow and
  the houses of Goron Village, and in Ocarina the walls of Hyrule Castle's courtyard and the granny's potion. The path in
  Milk Road ends in soft edges and stepping stones, not in a brown sheet. The ice arches in Snowhead Temple are pale, not
  dark and grainy. The cobwebs in the Swamp Spider House are thinner, and the light on the walls of the Fisherman's Hut no
  longer repeats.
- Majora's Mask 1.0.21 and Ocarina of Time 1.1.16: the ground, the walls and the people are drawn eight pixels at a time,
  and two textures that belong together are mixed eight dots at a time. The largest part of what the surfaces above cost
  is won back with it, in most places more. When the memory for textures was full, everything in it was made again within
  one picture, a jerk every now and then. It fills up much more slowly now. The pictures are the same.
- Majora's Mask 1.0.21 and Ocarina of Time 1.1.16: if you turn the Mini off or quit while the first start builds the
  game's data, the program ends at once, and the next start builds it from the beginning. Before, it went on building
  and then began the game.
- Pokemon Snap 1.0.2: the opening of every course fills the screen. The N64 draws it inside a black border that a TV hid.
- Pokemon Snap 1.0.2: things that fly right past the camera are drawn, as on the N64. They were left out for the one
  picture in which they are closest. In Rainbow Cloud a pale puff lights up the whole screen for a moment.
- Majora's Mask 1.0.21, and its European (PAL) version: the smoke of an explosion and the breath that blows at Snowhead are
  soft clouds, as on the N64. Each cloud stood in a large triangle with hard edges. Ocarina of Time 1.1.16 has the same fix.
- Ocarina of Time 1.1.16 (American and European): a texture that is mirrored and then held at its edge was mirrored once
  more beyond it. In the Forest Temple the Poe sister Amy had three eyes and Beth had four, and horses had a white spot on
  the nose. They look as on the N64 now. Majora's Mask had the same fix in 1.0.4.
- Ocarina of Time 1.1.16 and Majora's Mask 1.0.21 (American and European): the digits of the countdowns (the hot rooms,
  the minigames) have smooth edges, as on the N64. Some of their columns and rows were drawn twice.
- Ocarina of Time 1.1.16 and Majora's Mask 1.0.21 (American and European): the circle that closes at a door covers the
  four corners of the screen. The N64 leaves a small triangle of the scene in each, which a TV's frame hid.
- Super Smash Bros. 1.1.12: on the Yoshi's Story stage the white stitches round the big heart in the background are no
  longer drawn a second time across it, and Luigi's cap has one L, not two.
- F-Zero X 1.1.9: the markers over the three leading rivals (1ST, 2ND, 3RD) are hidden behind what is nearer, such as a
  gate, as on the N64. They were drawn over it. Pokemon Snap's dust goes by the same rule now.
- F-Zero X 1.1.9: the rim of a tunnel's mouth pulses in red as on the N64. It stayed black. Found through SunnyBoon's
  report on Conker's Bad Fur Day, which had the same fault.
- Pokemon Stadium: the big letters VS before a battle shine as on the N64. The light lay on them from the wrong side.
- Pokemon Snap 1.0.2: the camera's shutter darkens the picture for the same time with every photo. With 60 pictures a
  second it could be half as long now and then.
- Kirby 64 1.0.1, Mega Man 64 1.0.1, Quest 64 1.0.1, Pilotwings 64 1.0.5 (with 60 pictures a second set by hand) and
  Pokemon Snap 1.0.2: a flash that lasts one picture of the game, bright or dark, stays on the screen as long as on the
  N64. With 60 pictures a second it could be half as long where that picture took long to draw.
- Pokemon Snap 1.0.2: shiny things shine as on the N64: the crystals and the eggs in the Cave, and with the same code
  Staryu, Starmie and Magneton. Their shine moves with the camera now. Before, the colours lay on the wrong sides.
- Paper Mario 1.1.12, and its European (PAL) version: small pictures in the menus that the game draws larger or smaller
  than they are, like the choices in a battle, are filtered as on the N64. Lines of them were missing, and with them
  parts of their outlines.
- Diddy Kong Racing 1.1.11, and its European (PAL) version: the water looks as on the N64. It is made of two pictures, a
  deep blue one and a pale one where it is shallow or foams, and only the blue one was drawn. So in Timber's and Pipsy's
  scenes of the opening the sea was a flat blue up to the beach, and now the sand shows through where it is shallow. The
  water in Pirate Lagoon is paler too. Where water fills the screen a picture takes about 4 % more work.
- Cruis'n USA: the coloured bar of the rev counter in the dashboard follows the engine at every step. It stood still for
  a few steps at a time, and then jumped.
- Perfect Dark 1.0.12, and its European (PAL) version: menus are lighter. The blurred picture behind a menu was drawn
  again for every picture, three times over the whole screen, and it was the largest part of the work while a menu is
  open. It is now drawn once and kept until something in it changes. The menus look the same. The idea is from
  cacuracaptors (Kooky, [PR #67](https://github.com/mr-finster/miyoo64/pull/67)).
- Perfect Dark 1.0.12, and its European (PAL) version, from cacuracaptors (Kooky) ([PR
  #68](https://github.com/mr-finster/miyoo64/pull/68)): while the game runs, the system's sound server and the game's own
  sound thread go before the drawing, so the sound should no longer break up when the frame rate drops. On our Mini it had no
  gaps. The server gets its own priority back at every way out of the game. `PD_AUDSRV=0` and `PD_AUDPRIO=0` in
  `launch.sh` turn the two off.
- GoldenEye 007 1.1.12, Perfect Dark 1.0.12 (both versions), Banjo-Kazooie 1.0.8, Doom 64 1.0.1, Kirby 64 1.0.1, Mario
  Party 3 1.0.1, Mega Man 64 1.0.1, Pilotwings 64 1.0.5, Pokemon Snap 1.0.2, Quest 64 1.0.1, Star Wars
  Episode I: Racer, Rush 2, San Francisco Rush and Pokemon Stadium: at the end of a picture one core waits less for the other. The core
  that is done first takes over half of what the other still has to draw. It had to wait until the other was through with
  the group of triangles it was drawing, and now it gets its half after the next triangle. The pictures are the same. From
  cacuracaptors (Kooky, [PR #86](https://github.com/mr-finster/miyoo64/pull/86)), who wrote it for Perfect Dark and
  measured 49.7 to 51.6 pictures a second in its first mission on a Mini Plus. In a
  model of the two cores on a PC a picture is done up to a tenth sooner (Racer, Banjo-Kazooie, Pokemon Stadium, Kirby 64),
  and just as fast as before where there is little to draw.
  `GE_PQASK=0` turns it off in GoldenEye and Perfect Dark, the others have their own name in place of `GE`.
- For people who build it: Perfect Dark has test tools from cacuracaptors ([PR
  #85](https://github.com/mr-finster/miyoo64/pull/85)): the buttons recorded and played back frame by frame, a sum of every
  picture to compare two builds, a profiler, and pictures as files. Nothing of it runs unless its variable is set. They are
  described in `perfect-dark/README.md`.
- Kirby 64 1.0.1, Mario Party 3 1.0.1, Mega Man 64 1.0.1, Quest 64 1.0.1, Yoshi's Story 1.0.1 and Pokemon Stadium: a piece of
  the sky could be missing where a flat picture, such as a shadow, reaches past the edge of the ground it lies on. This was
  found with made-up test pictures, not in a scene of these games.
- Paper Mario PAL 1.0.1, from SunnyBoon ([PR #71](https://github.com/mr-finster/miyoo64/pull/71)): two small tables of
  the game (the sound's filter and the pieces of a breaking light bulb) are built from your ROM at the first start
  instead of coming with the program, and debug texts the game never shows are gone. A new release check compares
  every file in the zip with the whole ROM, byte by byte and in every byte order, and stops at anything that isn't on
  a reviewed list. The game looks and sounds the same. Save states from 1.0.0 do not load. The game's own save does.
- Paper Mario (USA) 1.1.12: the same clean-up of the program as in the European version, from SunnyBoon's work in [PR
  #71](https://github.com/mr-finster/miyoo64/pull/71). The two small tables are built from your ROM at the first start
  and the debug texts are gone. The game looks and sounds the same. Save states from 1.1.11 do not load. The game's
  own save does.
- Ocarina of Time PAL (alpha) 1.1.16, from SunnyBoon ([PR #69](https://github.com/mr-finster/miyoo64/pull/69)): MENU >
  GUIDE, a guide to all 36 heart pieces and 100 gold skulltulas in English, German and French, without a network. Each
  entry gives a hint first and the full answer when you ask for it, and what you already have is ticked off by itself
  from your save. Its pictures are made on the Mini from your own ROM, if you want them. The American version has no
  guide.
- Super Smash Bros. 1.1.12: Dream Land's two ponds look as on the N64. The big one was dark green and white, and the grass
  showed through the small one.
- Pilotwings 64 1.0.5: Kiwi's and Robin's hang gliders have their colours, pink and white, and blue with stripes. Their
  sails were grey.
- The New Tetris 1.0.4: in the opening, the seam in the sand behind the big letters was a row of long teeth. They are now
  half as long or gone. The N64 stores the distance of things twice as finely there, and the port does so too now.
- Doom 64 1.0.1: where the light flickers or glows, walls and floors are as bright as on the N64. They were a little too dark.
- Banjo-Kazooie 1.0.8, Doom 64 1.0.1, Kirby 64 1.0.1, Mario Party 3 1.0.1, Mega Man 64 1.0.1, Pilotwings 64 1.0.5,
  Pokemon Snap 1.0.2, Quest 64 1.0.1, The New Tetris 1.0.4 and Yoshi's Story 1.0.1 have the palettes of 16 colours
  side by side, from alondero, that Wave Race 64 1.0.1 had first ([PR
  #77](https://github.com/mr-finster/miyoo64/pull/77)). No picture that was compared changes.
- Kirby 64 1.0.1 and The New Tetris 1.0.4: a black line one pixel wide at the right edge is gone, beside Kirby's status
  panel and in Tetris' skies and scenes.
- A picture takes less work in Kirby 64 1.0.1, Quest 64 1.0.1, Pokemon Snap 1.0.2, Mega Man 64 1.0.1, Mario Party 3 1.0.1,
  Pilotwings 64 1.0.5, Wave Race 64 1.0.2, Banjo-Kazooie 1.0.8, GoldenEye 007 1.1.12, Perfect Dark 1.0.12, Doom 64 1.0.1,
  The New Tetris 1.0.4, Dr. Mario 64 1.0.3, Yoshi's Story 1.0.1 and Cruis'n USA. The pictures are the same. Counted on a
  PC it is a tenth to a fifth less in the first three and in Pilotwings 64. How much that gives on a Mini was not timed.
- F-Zero X 1.1.9, Harvest Moon 64 1.0.8, Paper Mario 1.1.12, Diddy Kong Racing 1.1.11, Mario Kart 64 1.1.12 and Star Fox 64
  1.1.10: the game no longer waits for the second core while that one enlarges the last picture to the screen.
- Every game: the processor's speed goes up in steps at the start, not in one jump, and `console.log` has a line from before
  and after it.
- Not in this repository, its releases or the All Game Pack: AeroGauge and Automobili Lamborghini for the Mini by
  alondero, built on this project's handheld layer. They are their own downloads:
  [AeroGauge](https://github.com/alondero/aerogauge-recomp/releases/latest), [Automobili
  Lamborghini](https://github.com/alondero/automobililamborghini-recomp/releases/latest).
- For people who build it: the PC builds of Yoshi's Story and Kirby 64 have the sound check they were missing
  (`tools/test/rspcheck.c`).

## 1.7.0, updated 2026-12-28 (Wave Race 64 1.0.1)

One fix for Wave Race 64, swapped into the 1.7.0 release (`WaveRace64-miyoo.zip`, and the All Game Pack
`Miyoo64-all-miyoo.zip`, which holds it). Every other zip is unchanged.

- Wave Race 64 1.0.1 (beta), from yughias ([PR #78](https://github.com/mr-finster/miyoo64/pull/78)). The picture is no longer
  stretched ([issue #76](https://github.com/mr-finster/miyoo64/issues/76), found by TeenTin). The N64's picture is wider than
  the Mini's screen, and 1.0.0 made it 15% too tall to fill it (5% with two players). It now shows a little more of the sky
  above and the water below, so it fills the screen at the right shape. `WR64_FILL=2` in `data/debug.cfg` gives the N64's own picture
  with black above and below. Save states from 1.0.0 do not load. The game's own save does.
- For the next builds of Banjo-Kazooie, Doom 64, Kirby 64, Mario Party 3, Mega Man 64, Pilotwings 64, Pokemon Snap, Quest 64,
  The New Tetris and Yoshi's Story, and in this one of Wave Race 64: palettes of 16 colours loaded side by side stay apart, from alondero
  ([PR #77](https://github.com/mr-finster/miyoo64/pull/77)). No picture that was compared changes.

## 1.7.0, updated 2026-12-28 (Pokemon Snap 1.0.1)

One fix for Pokemon Snap, swapped into the 1.7.0 release (`PokemonSnap-miyoo.zip`, and the All Game Pack
`Miyoo64-all-miyoo.zip`, which holds it). Every other zip is unchanged.

- Pokemon Snap 1.0.1 (beta). An apple or a Pester Ball thrown into the sea on the Beach can bring out Magikarp, and the
  game crashed when it did. The decompilation names Magikarp's model there by its address in the main menu's memory. On
  the N64 the Beach has loaded the model at that address, and the port took the menu's. It now takes the model. Every other name that one part
  of the game uses from another was checked, and this was the only wrong one. Save states from 1.0.0 do not load. The
  game's own save does.

## 1.7.0 (2026-12-27: eight new games, and speed and fixes for the older ones)

New: Doom 64, Kirby 64, Mario Party 3, Mega Man 64, Pokemon Snap, Quest 64, Wave Race 64 and Yoshi's Story, all first
betas at version 1.0.0, which makes 24 games. Every older game is rebuilt as well. The All Game Pack
(`Miyoo64-all-miyoo.zip`) holds the 24 US games.

The new ones have what the other games have: nine save states and the auto save, RESUME GAME after EXIT GAME or a
power-off, the sleep save's seal, MENU > CONTROLS with what each button does in that game, the Mini v4 / Flip full
screen and the Flip at 1500 MHz, sound at 48 kHz, and the launchers for Onion (Apps and Ports), MinUI, Allium, spruce
and the stock OS. EXIT GAME shows SAVING... PLEASE WAIT while it writes. Test builds of each were played on a Miyoo Mini.
Save states from the test builds do not load. The games' own saves do.

- New: Wave Race 64 (USA ROM, the first version, rev 0), 1.0.0, a beta (`WaveRace64-miyoo.zip`, `App/WaveRace64`). Static recompilation of the
  player's ROM with [N64Recomp](https://github.com/N64Recomp/N64Recomp). All eight courses were compared against an exact
  N64 renderer. Races draw up to 30 pictures a second where the N64 draws 20, at the game's own speed. No specks along the
  sea's horizon, with the fix yughias made for Kirby 64.
- New: Kirby 64 (USA ROM), 1.0.0, a beta (`Kirby64-miyoo.zip`, `App/Kirby64`). Static recompilation too. The opening and
  levels of several worlds were compared against an exact N64 renderer. Not played by hand to the end: the later levels,
  most of the bosses and the endings.
  Thanks to yughias, whose own port of this game ([pull request 72](https://github.com/mr-finster/miyoo64/pull/72)) found
  and fixed three faults this one had: a crash in the fight with Whispy Woods, black dots along the castle fountain's
  water and the broken rings of Spark + Spark.
- New: Yoshi's Story (USA ROM), 1.0.0, a beta (`YoshiStory-miyoo.zip`, `App/YoshisStory`). Static recompilation too. The
  pictures were compared against an exact N64 renderer. Not played by hand to the end: most of the levels past the first
  page, and three of the bosses.
- New: Doom 64 (USA ROM, version 1.0), 1.0.0, a beta (`Doom64-miyoo.zip`, `App/Doom64`). Built from Erick194's
  [DOOM64-RE](https://github.com/Erick194/DOOM64-RE) (GPL-3.0, so the `doom-64/` folder is GPL-3.0 as well) on the
  Pilotwings 64 port's handheld layer. All 32 maps, the menus, the text screens and the whole cast were compared against
  the N64 game with an exact renderer (angrylion). Passwords work both ways with the cartridge's, the Controller Pak's
  saves are kept, and the port remembers the Options, with Brightness at 100 to start with (the N64's 0 is very dark on
  the Mini). Movement in play is up to 60 pictures a second, with the game's own 30 steps a second as on the N64, and an even 30 where a scene is too heavy for that. Known: the demo behind the title is
  the heaviest scene and may drop below 30 fps in its busiest parts, a few thin lines at wall corners, and the attract demos drift from the N64's.
- New: Mario Party 3 (USA ROM), 1.0.0, a beta (`MarioParty3-miyoo.zip`, `App/MarioParty3`). By static recompilation of
  the player's ROM with [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT), as Dr. Mario 64, fed by this
  project's own analysis of the ROM. No decompilation is used. One player against the computer's. Boards, Story Mode and
  49 of its minigames were compared against an exact N64 renderer, and two Battle Royal games ran from power on to the
  final results on the test build. The board view moves an even step at every refresh of the screen (duel boards and
  zoom-ins at 30 fps, as on the N64). Known: small
  differences at edges, thin ropes and fades. Not checked: the Game Guy room, the results screens and the other minigames
  against the N64.
- New: Mega Man 64 (USA ROM), 1.0.0, a beta (`MegaMan64-miyoo.zip`, `App/MegaMan64`). Static recompilation too. 93 of
  its 151 areas, Roll's weapon screens and 13 special weapons were compared against an exact N64 renderer, most of them
  opened directly and not by playing up to them. Known: a few blue specks on one block of ice under water, a thin line down a
  tree faced squarely, a few dots in a dark hedge, a dotted line across a plaza's paving, a wire fence with a coarser mesh. Not played through: the shop, the story fights and the ending.
- New: Pokemon Snap (USA ROM), 1.0.0, a beta (`PokemonSnap-miyoo.zip`, `App/PokemonSnap`). Built from
  [ethteck/pokemonsnap](https://github.com/ethteck/pokemonsnap) on the Pilotwings 64 port's handheld layer. The seven
  courses, the camera check, Professor Oak's scoring, the report and the album, compared against the N64 game. The same
  photo gets the same score. The intro, title and main menu run at 60 where they can and hold an even 30 where they
  can't. Known: PKMN Report > Best Shot with an empty report stops the game (the N64 stops there
  too), and the camera check counts faster than the N64. Not checked: the gallery with photos, Rainbow Cloud's ending and
  the credits against the N64, the signs and bonus events. No Transfer Pak and no printer kiosk.
- New: Quest 64 (USA ROM), 1.0.0, a beta (`Quest64-miyoo.zip`, `App/Quest64`). Static recompilation too. A tour of the
  game's maps, the four kinds of spell and the boss Solvaring were compared against an exact N64 renderer. The inns save
  to the game's Controller Pak. Known: on one test the card took about 20 seconds to take EXIT GAME's save, which can
  happen again. Not checked: the other bosses, the shops and most of the spells.

The older games:

- Every game: MENU > CONTROLS says what each button does in that game, checked button by button against the game's own
  code. Harvest Moon 64 had no descriptions at all, and Paper Mario's Y said PARTNER where it is the spin dash.
- The New Tetris 1.0.3: R1, L2 and R2 hold a piece too. Only L1 did.
- Mario Kart 64 1.1.11: SELECT is the camera, near or far, which no button gave before. R2 is still the HUD.
- Super Mario 64 1.1.10 and Paper Mario 1.1.11: hold SELECT to walk slowly, past a sleeping Piranha Plant or Clubba. The
  D-pad alone always runs. L2 still looks around in Super Mario 64, and R2 still shows Paper Mario's status bar.
- Diddy Kong Racing 1.1.10: SELECT switches between the map and the speedometer and L2 turns the course arrows on and
  off, which no button gave before. R2 is still the camera.
- Every game: the app icon fits Onion's menu, where some were cut off at the sides.
- Banjo-Kazooie 1.0.7, Dr. Mario 64 1.0.2, The New Tetris 1.0.3 and Pilotwings 64 1.0.4: the same picture takes less work
  to draw, and each picture stays up for the same number of the screen's refreshes, so movement is smoother at the same
  frame rate. Banjo-Kazooie and Pilotwings 64 also share the drawing between the two cores as they go, about a fifth less
  time a picture in busy scenes.
- Banjo-Kazooie 1.0.7: walls close to the camera are cut as on the N64, and the picture reaches the bottom edge.
- Banjo-Kazooie 1.0.7: the ground and walls have the N64's light and dark (the stones of Mumbo's Mountain were too
  bright or too dark over half the picture), and a line of dialogue that scrolls away leaves the box at its top edge
  instead of standing over it.
- Dr. Mario 64 1.0.2: more pictures a second while a capsule falls (many went up twice). The menus' fades, shades,
  dimmed buttons and tinted frames have the N64's colours. A resume no longer crashes the game.
- The New Tetris 1.0.3: closer to the N64. The menu's stone wall falls into place stone by stone (the finished wall stood
  there at once), the falling, next and held pieces have their solid colour, and the 3D scenes' bricks, sand and ropes are
  drawn right (checkered noise in the bricks, a twist running along the ropes).
- Pilotwings 64 1.0.4: the pilot's arms, the gyrocopter's spinning rotors, clouds and smoke no longer drop out of pictures, and the picture behind
  the menu keeps its full size while the game saves.
- Pilotwings 64 1.0.4: a flight that can't hold 60 pictures a second holds an even 30 instead of hopping between the two.
- Diddy Kong Racing 1.1.10: the black picture before a level is up to half a second shorter. The last of the music fades
  out where the game waited for it to end.
- Pilotwings 64 1.0.4: the pilot and the glider no longer vanish behind the snow in the close view or after a crash.
- Pilotwings 64 1.0.4: closer to the N64. The screens fade to black, the photo album after a hang glider flight can be seen
  (it was missing), the ground close to the plane has its fine detail, the islands have no grey rim, the clouds no white
  streaks, and the title's copyright line is there at once.
- Star Fox 64 1.1.9: even pictures too, and the buttons are read just before the frame they steer, one frame fresher than
  before.
- Paper Mario 1.1.11: even pictures too, and the opening story takes about a quarter less work to draw.
- Paper Mario 1.1.11: no light outlines around leaves, branches, rocks and grass (the trees by Mario's house had them over the
  roof and the trunks), and the lamp pillars in Boo's Mansion are solid stone, as on the N64.
- Paper Mario 1.1.11: the sun's rays are as soft as on the N64 (there was one ray too many, and brighter), and a white
  wall in Peach's Castle is no longer grey at the top.
- Super Mario 64 1.1.10, Diddy Kong Racing 1.1.10 and Mario Kart 64 1.1.11: even pictures too. In Super Mario 64 and
  Mario Kart 64 the buttons are read just before the frame they steer.
- Ocarina of Time 1.1.15, and Majora's Mask 1.0.20 with its 30 FPS option on: a long load no longer holds the game at
  20 fps after a room change.
- Harvest Moon 64 1.0.7: walking, the camera and the title's scroll move at up to 60 pictures a second. The game's own
  speed is the N64's 20 steps a second, as before. Even pictures too, and letters and window edges keep every row of
  pixels.
- Star Fox 64 1.1.9: the Arwing's nose and wings stay whole close to the camera, as on the N64. No thin line flashes
  through the sky in Katina's and Corneria's intros.
- F-Zero X 1.1.8: the 3D takes about a third less work to draw in a race, and Super Smash Bros. 1.1.11 about a fifth less
  in a four-player fight. The pixels are the same. The savings were counted in an emulator. On a Mini a race in F-Zero X and
  a fight in Super Smash Bros. held 60 pictures a second.
- GoldenEye 1.1.11 and Perfect Dark 1.0.11: the two cores share the drawing as they go, as in Banjo-Kazooie. About a
  quarter less time a picture at GoldenEye's Dam and a sixth less in Perfect Dark's Chicago, with the same pixels. On a
  Mini the Dam averaged 53 pictures a second, up from 39 before, and Perfect Dark's first mission averaged 49.
- F-Zero X 1.1.8: the machines you haven't unlocked are dimmed evenly on the select screen, as on the N64. Some had bright
  stripes and fins.
- F-Zero X 1.1.8: the speed counter and the top row in a race are no longer cut off at the edge.
- GoldenEye 1.1.11: the folder menus reach the right edge of the screen, where a thin black strip stood, and the letters
  of the Rareware logo at the start are whole.
- Banjo-Kazooie, Dr. Mario 64, GoldenEye, Pilotwings 64, Super Mario 64 and The New Tetris: a resume no longer shows a
  picture of the fresh start first.
- The European (PAL) versions share one menu in the game's own languages, with a warning before a reset loses unsaved
  progress. Both from SunnyBoon ([#60](https://github.com/mr-finster/miyoo64/pull/60),
  [#65](https://github.com/mr-finster/miyoo64/pull/65)).

The speed figures come from a model of the Mini's two cores, except where they say on a Mini. Save states made with an older version of a
rebuilt game do not load in the new one. The game's own saves do.

## 1.6.1, updated 2026-12-07 (Majora's Mask 1.0.19)

Two fixes for Majora's Mask, swapped into the 1.6.1 release (`MajorasMask-miyoo.zip`, and the All Game Pack
`Miyoo64-all-miyoo.zip`, which holds it). Every other zip is unchanged.

- Majora's Mask 1.0.19 (beta). A stops the postman's 10-second timer again
  ([issue #62](https://github.com/mr-finster/miyoo64/issues/62)). On the N64 the timer reads A in a callback the pad
  manager makes after each controller read, and the port kept the callback but never called it. It is now called once
  per game frame, after that frame's controller read.
- Majora's Mask 1.0.19 (beta). No more crash after the second talk with Mr. Barten in the Milk Bar
  ([issue #63](https://github.com/mr-finster/miyoo64/issues/63)). The game asks for a talk animation that isn't there
  (a known bug of the original code), and on the N64 that read is harmless. The port now reads the same number the
  N64 does.

## 1.6.1 (2026-12-06: Dr. Mario 64 1.0.1)

A fix for Dr. Mario 64 (`DrMario64-miyoo.zip`, and the All Game Pack `Miyoo64-all-miyoo.zip`, which holds it). The
other zips are the 1.6.0 ones, unchanged.

- Dr. Mario 64 1.0.1. The save box at the end of a level reads "Now saving." again, where it showed "ow saving." on
  the Mini ([issue #61](https://github.com/mr-finster/miyoo64/issues/61)). The compiler turned strict aliasing back on
  for each recompiled function, so one drawing helper read a value back before storing it and cut the first letter.
  Every recompiled function is now built with those options named again. Save states (RESUME) from 1.0.0 may not
  load and are kept aside, and in-game saves carry over.

## 1.6.0 (2026-12-04: Dr. Mario 64, Lylat Wars PAL, MinUI and Allium for the PAL games)

New: Dr. Mario 64, the sixteenth game and the first made without a decompilation (`DrMario64-miyoo.zip`,
`App/DrMario64`). New too, Star Fox 64 in its European (PAL) version, Lylat Wars, contributed by SunnyBoon, its own
download and its own app beside the US game (`StarFox64PAL-miyoo.zip`, `App/LylatWarsPAL`). The European (PAL) zips of
Ocarina of Time, Perfect Dark and Paper Mario now start from MinUI and Allium too, as the US games and the other two
PAL games do. Star Fox 64 (US) is rebuilt with the European code beside it, as 1.1.8; the other fourteen US zips are
the 1.5.0 ones, unchanged, and so are the Super Mario 64 PAL and Diddy Kong Racing PAL zips, which already had every
launcher. The All Game Pack (`Miyoo64-all-miyoo.zip`) holds the 16 US games.

- New: Dr. Mario 64 (USA ROM), version 1.0.0, a beta (`DrMario64-miyoo.zip`, `App/DrMario64`). The first game here
  made without a decompilation: the player's ROM is statically recompiled, as the PC recompilations such as Zelda 64:
  Recompiled are, by [N64Recomp](https://github.com/N64Recomp/N64Recomp) (MIT), fed by this project's own analysis of
  the ROM, and runs on the Pilotwings 64 port's handheld layer. The zip holds the recompiled code but none of the
  ROM's data (the release gates find no 32-byte block of the ROM in it), and the repository holds nothing made from
  the ROM. Every single-player mode (Classic, Story, Vs. Computer, Flash, Marathon, Score Attack), 2P and the 4-player
  game with computer players; save states, the game menu with MENU > CONTROLS, the auto save on power-off and before
  sleep with the sleep save's seal, the Mini v4 / Flip full screen and the Flip at 1500 MHz, sound at 48 kHz, as in
  the other games. The pictures were compared against an N64 renderer (angrylion) and the sound command by command
  against a reference and against the real audio microcode's output (in an emulator). Earlier test builds were played
  on a Mini: the controls at 30 fps, the bass, the countdown and the falling capsules were fixed from those reports.
  This zip was checked under the emulator from a fresh card (first start, title, Select a Mode, Classic, Vs. Computer,
  a save state saved and loaded, the 752x560 panel); its release candidate was played on a Mini. MENU > CONTROLS
  says what each button does in this game, found in the game's own code: L or R in Marathon brings the next viruses
  up at once, and Z only counts in Z + L + R + left held at the end of a game, which shows the game's password. The
  title and menus may run at 30 fps on the Mini.
- New: Lylat Wars PAL 1.0.0, Lylat Wars (Europe) (Rev 0) ROM
  ([PR #58](https://github.com/mr-finster/miyoo64/pull/58)), contributed by SunnyBoon. The European Star Fox 64 in
  English, French or German, with the game's own EU language screen and its two voice choices (the normal voices or
  the Lylat ones); the Mini's menu follows the game's text language, or one set by hand (MENU > LANGUAGE). It starts
  from Onion's Apps and Ports, MinUI (the tag `LWPAL`) and Allium, with its own data folder
  (`App/LylatWarsPAL/data`), apart from the US game's. Any byte order of the dump works (.z64, .v64 or .n64), the
  12 MB Rev 0 cart (SHA-1 `05b307b8...` in .z64 order); other revisions are refused. Tested on a Mini Plus by
  SunnyBoon (the language screen, the three languages, both voices, the German resume prompt); this zip checked under
  the emulator from a fresh card (first start, the intro and the title screen), as the rebuilt Star Fox 64 zip was.
- Star Fox 64 1.1.8: rebuilt from the same source with the European code beside it (none of it is used by the US
  game), unchanged in play. Save states (RESUME) from 1.1.7 may not load (kept aside as `.rejected`); in-game saves
  carry over.
- Ocarina of Time PAL, Perfect Dark PAL and Paper Mario PAL: the MinUI launcher (`Roms/<Game> PAL (<TAG>)/` and
  `Emus/miyoomini/<TAG>.pak/`, the tags `OOTPAL`, `PDPAL` and `PM64PAL`, so each sits beside its US game on one card)
  and the Allium one (`Apps/<Game> PAL.pak/`), and Onion's Ports entry for the two that had only Apps (Ocarina of
  Time PAL and Perfect Dark PAL). Each still starts the one game in `App/<Game>PAL/`, with its saves where they were.
  The games themselves are unchanged, rebuilt from scratch; each zip was checked under the emulator by starting the
  game from its new MinUI launcher.

## 1.5.1 (2026-12-02: Paper Mario PAL)

New: Paper Mario in its European (PAL) version, contributed by SunnyBoon, its own download and its own app beside
the US game (`PaperMarioPAL-miyoo.zip`, `App/PaperMarioPAL`). Perfect Dark PAL takes a .v64 or .n64 dump. The other
zips are the 1.5.0 ones.

- New: Paper Mario PAL 1.0.0, Paper Mario (Europe) (En,Fr,De,Es) ROM
  ([PR #54](https://github.com/mr-finster/miyoo64/pull/54)). The European game in English, German, French or
  Spanish, picked on the title screen (LANGUAGES) as on the N64; the Mini's menu follows the game's language, or one
  set by hand (MENU > LANGUAGE). It starts from Onion's Apps or Ports, with its own data folder
  (`App/PaperMarioPAL/data`), apart from the US game's. Either dump of the cart works: the 64 MB one (SHA-1
  `2111d392...`) or the 48 MB one (`12732751...`, the same cart without the chip's mirror of its last 16 MB, which
  is read from the mirror's source instead), in any byte order; from the 48 MB dump the first start builds the same
  game data byte for byte and the same pictures. Leaf and foliage edges are drawn harder in the PAL game, without the
  blue fringe; some texture edges, and seams in Dry Dry Ruins, still differ from the N64. Tested on a Mini Plus by
  SunnyBoon; this zip checked under the emulator from a fresh card (first start, the language menu, Goomba Village,
  the menu in all four languages).
- Perfect Dark PAL: a .v64 or .n64 dump anywhere on the card is accepted and copied in .z64 order, as the US game
  does; 1.5.0 asked for a .z64. Only a ROM the game reads where it is (`App/PerfectDarkPAL/rom.z64`,
  `Roms/N64/PerfectDarkPAL.z64`) must be a .z64, and the screen says so. Found reviewing Benman's notes on
  [issue #36](https://github.com/mr-finster/miyoo64/issues/36); checked under the emulator (a .v64 in a Roms folder
  refused by 1.5.0 and accepted now, a .v64 as rom.z64 refused with the message, a .z64 as rom.z64 as before).

## 1.5.0 (2026-12-01: Perfect Dark PAL, the Mini Flip at 1500 MHz, sleep saves that survive a flat battery)

New: Perfect Dark in its European (PAL) version, contributed by SunnyBoon, its own app beside the US one
(`App/PerfectDarkPAL`) and its own download. All fifteen games run the Mini Flip at 1500 MHz instead of the Plus's
1800, and ten more get the sleep save's seal. Majora's Mask 1.0.18 (beta) no longer crashes in the Goron race and
Super Smash Bros. 1.1.10 no longer crashes in the credits; GoldenEye 007 and Perfect Dark are faster with both cores.
Every game is rebuilt, and so are the European versions of Super Mario 64, Ocarina of Time and Diddy Kong Racing (with
the Flip fix); the All Game Pack holds the fifteen US games. Save states (RESUME) from before may not load (kept aside
as `.rejected`); in-game saves carry over.

- New: Perfect Dark in its European (PAL) version, contributed by SunnyBoon, its own download and its own app beside
  the US game (`PerfectDarkPAL-miyoo.zip`, `App/PerfectDarkPAL`). It needs Perfect Dark (Europe), and plays in
  English, French, German, Italian or Spanish. It was held out of 1.4.9 for its menu text, which lost rows of
  pixels where the PAL picture is squeezed ("Deutsch" read "Dcutsch",
  [issue #53](https://github.com/mr-finster/miyoo64/issues/53)); SunnyBoon fixed it in
  [PR #57](https://github.com/mr-finster/miyoo64/pull/57), and the language screen is whole under the emulator
  and on his Mini Plus.


- Perfect Dark 1.0.10: menu titles drawn on their side (PERFECT DARK beside the file list, the side titles of the
  options dialogs) have all their rows. One row at the start of each letter was skipped and an empty one drawn
  instead, so letters lost strokes (PERFECT read PEHFEL). From SunnyBoon's
  [PR #57](https://github.com/mr-finster/miyoo64/pull/57); compared before and after under the emulator.


- Majora's Mask 1.0.18 (beta): no more crash near the end of the Goron race ([issue #56](https://github.com/mr-finster/miyoo64/issues/56)).
  Near the finish, the race's checkpoint code reads one step past the end of a list (a known slip in the original
  game). On the N64 that read lands on a harmless number and the race goes on; in the port it landed on unrelated
  data and sent the game into memory it should not touch. The port now uses the number the N64 reads there. Found
  from zwillan's log; built, not yet run to the finish line under the emulator (that needs a save from the race).


- All fifteen games: the Mini Flip runs at 1500 MHz instead of 1800 ([issue #55](https://github.com/mr-finster/miyoo64/issues/55)).
  The Flip reports itself as a Mini Plus, so the games gave it the Plus's 1800 MHz, and on bomberman30's Flip
  Majora's Mask and Super Mario 64 crashed at random places (two different crashes in Majora's Mask, through
  pointers that made no sense, and Super Mario 64 stopping without a word). At 1500 MHz both ran for an hour
  without one. The games now tell the Flip from the Plus by its 752x560 screen (the Plus's is 640x480; the Mini v4
  has the Flip's screen but is a Mini, already at 1500). `cpuclock=` (or `<GAME>_CPUCLOCK` in launch.sh) still sets
  any clock. Checked with the clock code run under the emulator for a Plus, a Flip (either way round), a Mini v4
  and an override, and with the release builds themselves: told they are on a Flip, Super Mario 64 and Majora's
  Mask from 1.4.9 set 1800 MHz and the new ones 1500; told they are on a Plus, the new ones still set 1800. Every
  game gets a new version for it: Super Mario 64 1.1.9, Ocarina of Time 1.1.14, Paper Mario 1.1.10, Banjo-Kazooie
  1.0.6 (beta) and the European versions, as well as the ten games whose seal comes in this release (below).


- Super Smash Bros. 1.1.10: no more crash in the credits after beating Master Hand (issue 17). The highlight that
  follows a name you aim at kept reading that name after it had already been removed, and the game crashed. Now the
  highlight goes away with its name. Found from the reporter's log (the crash address names this spot in the 1.1.8
  build, rebuilt byte for byte); built, not yet run through the credits under the emulator.


- All fifteen games: the auto save made as the Mini goes to sleep now survives a flat battery or a power cut while
  asleep. Super Mario 64 1.1.8, Mario Kart 64 1.1.10, GoldenEye 007 1.1.10, Perfect Dark 1.0.10, Ocarina of Time
  1.1.12, Majora's Mask 1.0.14 (beta), Paper Mario 1.1.9, Star Fox 64 1.1.7, F-Zero X 1.1.7, Diddy Kong Racing 1.1.9,
  Super Smash Bros. 1.1.10, Harvest Moon 64 1.0.6, Banjo-Kazooie 1.0.4 (beta), Pilotwings 64 1.0.3 (beta) and The
  New Tetris 1.0.2 (beta). A POWER press writes the auto save that RESUME GAME offers, but Onion freezes the game
  as the button is released, usually before that save has finished on the card (it takes 0.2 to 1 s; Onion's
  freeze comes sooner). If the Mini then woke, or Onion powered it off on its own timer, the save finished. If the
  battery ran out while asleep, or the power was cut, it never did: the new state was left as
  `state_quick.sav.tmp`, the next start deleted it, and RESUME GAME offered an older state or nothing. Each save
  now writes a small `.seal` beside its file with the file's size and checksum, and the next start keeps a cut-off
  save that matches its seal byte for byte (the log says `... is whole on the card: kept as state_quick.sav`); one
  that does not match is not used and the previous state stays. This also keeps the exit save when Onion's
  power-off cuts it short on a slow card. Harvest Moon 64 and Majora's Mask now write their own save file (`hm64.sram`,
  `mm-flash.bin`) as the other games do, with the renamed file and its folder synced, and Harvest Moon 64 no
  longer replaces its save with a short write on a full card. Checked in an emulator with Onion's sleep and
  power-off simulated ([Sleep and wake](docs/SLEEP-AND-WAKE.md#the-seal-149)). In-game saves carry over; save
  states from before may not load (kept aside as `.rejected`). Banjo-Kazooie's part is out: its 1.0.4 came
  on Nov 10 as an update to 1.4.8, below, and Super Mario 64, Ocarina of Time, Majora's Mask and Paper Mario got it
  on Nov 17. The other ten come in this release.


- GoldenEye 007 1.1.10 and Perfect Dark 1.0.10: faster with both cores, the same picture. The two cores used to cut
  the rows they share once, at an estimate (a big triangle's in the middle, a batch of triangles where half the work
  was expected), and whichever finished first waited for the other. Now they take the rows from both ends, a few
  at a time, until they meet, so the core that is ahead draws more (`stealrows`); in these two games nearly all the
  shared rows come from batches, so batches share this way too. Under qemu with both cores the 3D drawing time drops
  6 to 11% in GoldenEye 007 (the Frigate's engine room, the Jungle, the Facility's tank hall, the Dam; 1% at the
  Statue park) and 6 to 14% in Perfect Dark (Carrington Villa, a Combat Simulator arena, dataDyne Central); frames
  compared byte for byte with the old way in five and three scenes. The idea comes from cacuracaptors' Ocarina of
  Time port for the Miyoo Mini (oot-miyoomini), as in Ocarina of Time 1.1.13, written anew for this renderer.
  `stealrows=0` in GoldenEye 007's `data/debug.cfg` (Perfect Dark: `PD_STEALROWS=0` in `launch.sh`) gives the old way.


## 1.4.9 (2026-11-25: European (PAL) versions of three games, Majora's Mask at 30 fps)

New: European (PAL) versions of Super Mario 64, Ocarina of Time and Diddy Kong Racing, contributed by SunnyBoon,
each its own app beside the US one (`App/SuperMario64PAL`, `App/OcarinaOfTimePAL`, `App/DiddyKongRacingPAL`) and
its own download. They need the European ROM, checked by its SHA-1 as the US games are. Majora's Mask 1.0.17 (beta)
brings cacuracaptors' (Kooky's) 30 fps, light halos, a faster sky and modern controls. The other games and the All
Game Pack are the 1.4.8 zips, with the new Majora's Mask in the All Game Pack; the PAL games are separate downloads.

- Super Mario 64 PAL, Super Mario 64 (Europe) ROM ([PR #42](https://github.com/mr-finster/miyoo64/pull/42)): the
  European game with its English, German and French text, at its own 25 updates a second and 50 Hz sound.
  `SuperMario64PAL-miyoo.zip`.
- Ocarina of Time PAL (alpha), Ocarina of Time (Europe) 1.0 ROM ([PR #40](https://github.com/mr-finster/miyoo64/pull/40)):
  the European game with its English, German and French text. Tested on a Mini Plus by SunnyBoon.
  `OcarinaOfTimePAL-miyoo.zip`.
- Diddy Kong Racing PAL, Diddy Kong Racing (Europe) (Rev 1) ROM ([PR #44](https://github.com/mr-finster/miyoo64/pull/44)):
  the European game with its English, German and French text and its full 264-line picture. Tested on a Mini Plus
  by SunnyBoon. `DiddyKongRacingPAL-miyoo.zip`.
- Majora's Mask 1.0.17 (beta), from cacuracaptors (PRs [#48](https://github.com/mr-finster/miyoo64/pull/48), [#49](https://github.com/mr-finster/miyoo64/pull/49), [#50](https://github.com/mr-finster/miyoo64/pull/50), [#51](https://github.com/mr-finster/miyoo64/pull/51), [#52](https://github.com/mr-finster/miyoo64/pull/52)):
  - 30 fps (off by default; MENU > OPTIONS > PICTURE > 30 FPS): the frames in between the game's 20 a second drawn
    with everything that moves blended, the game's speed unchanged. Since Majora's Mask has things Ocarina of Time
    doesn't, tell us where something jumps with it on.
  - The light halos show again: the torches, Tatl, the sun's lens flare and the UFO lights. Their check read a
    depth buffer the port never draws into, so no halo ever passed; it now asks the renderer's depth.
  - A faster sky: its time-of-day tint in NEON rows, and drawn last only where nothing covers it. The same picture,
    checked frame by frame.
  - Modern controls (off by default; MENU > OPTIONS > CONTROLS > STYLE), as in Ocarina of Time: X jumps, A held
    after a roll runs faster, rolls chain and steer. For Link and the Fierce Deity.
  - Test tools for us: start in a place, frame-exact pad replay, a picture hash.

Checked under the ARM emulator from each zip on a fresh card: the PAL games' first start from the European ROM,
their titles and a level each; Majora's Mask's halos against 1.0.16, and 30 fps on. Perfect Dark PAL is not in this
release: its text loses rows in places (the lowercase e loses its bar), and it waits for that fix.

## 1.4.8 (2026-11-07: the sound at 48 kHz in all fifteen games, Pilotwings 64's demo crash)

All fifteen games are rebuilt: Super Mario 64 1.1.7, Mario Kart 64 1.1.9, GoldenEye 007 1.1.9, Perfect Dark 1.0.9, Ocarina of Time
1.1.8, Majora's Mask 1.0.9 (beta), Paper Mario 1.1.7, Star Fox 64 1.1.6, F-Zero X 1.1.6, Diddy Kong Racing 1.1.8,
Super Smash Bros. 1.1.9, Harvest Moon 64 1.0.5, Banjo-Kazooie 1.0.3 (beta), Pilotwings 64 1.0.2 (beta) and The
New Tetris 1.0.1 (beta).

Updated Nov 8: Paper Mario 1.1.8 brings the European (PAL) version's support into the code, contributed by SunnyBoon
([PR #7](https://github.com/mr-finster/miyoo64/pull/7)): the PAL ROM's own segments, text in English, German, French
and Spanish, the title, the language choice and the HUD, built as its own package (`App/PaperMarioPAL/`), an alpha.
There is no PAL zip in this release; the US zip is rebuilt from the same code (its play is unchanged; the sound is
32 kHz in both versions, so 1.1.7's 48 kHz output applies to PAL as it is). In-game saves carry over; save states from 1.1.7 may not load (kept aside as
`.rejected`).

Updated Nov 8, again: Ocarina of Time 1.1.9 and Majora's Mask 1.0.10 (beta) bring two changes. The Lens of Truth
works on fake floors and walls ([issue #12](https://github.com/mr-finster/miyoo64/issues/12)): in the Bottom of the
Well and the Shadow Temple the fake floors over holes and the fake walls stayed drawn with the lens on, and hidden
chests and platforms showed on the whole screen rather than only inside the lens's circle. The renderer now writes
the circle's depth where the N64 does, so inside the circle the holes and passages show, outside it the fake floors
and walls are still there, and hidden things show only inside it (in Majora's Mask too, such as the invisible
platforms on the path to Snowhead). The lens's look was compared with an N64 emulator (angrylion) and fixed as well:
Ocarina of Time's red tint now reaches the screen's edges with a soft edge, and Majora's Mask's red tint outside the
circle is drawn. `OOT_ZRECT=0` / `MM_ZRECT=0` in `launch.sh` give the old drawing. And an OPTIONS page in the game
menu (MENU > OPTIONS) lists settings that used to need a line in a file: fine aim (on/off, how gently it starts,
when it reaches full speed), the HUD filter, the dialog text's size and the sound's fades, and in Ocarina of Time
also the prerendered rooms' shape and the Deku Tree basement water's grain. The fine aim and the HUD filter change at
once; the others take effect the next time the game starts. The page keeps them in `data/debug.cfg`, rewriting only
the changed lines (Majora's Mask now reads these keys from its own `data/debug.cfg`,
[SETTINGS.md](majoras-mask/SETTINGS.md); the shared page, [docs/OPTIONS.md](docs/OPTIONS.md)). Checked in an
emulator on the Miyoo builds, and played on a Mini. In-game saves carry over; save states from 1.1.8 / 1.0.9 may not
load (kept aside as `.rejected`).

Updated Nov 10: Banjo-Kazooie 1.0.4 (beta) fixes the Jinjos and the VIEW TOTALS crash
([issue #15](https://github.com/mr-finster/miyoo64/issues/15)). A rescued Jinjo flew off but was never counted: its
head stayed dim on the HUD, and the fifth one of a world brought no Jiggy. The game marks a Jinjo with
`1 << (marker id + 6)`, a shift by 96 to 100. The N64's CPU shifts by the low five bits of that (0 to 4, one bit a
colour); the Mini's ARM CPU gives 0 for any shift of 32 or more, so nothing was added. The port now takes the low
five bits there, as the N64 does, and in the map flags, whose numbers also come from level data. Nothing was lost in
your save: Jinjos are counted per visit and come back when you enter the world again, so rescue the five once more
and the Jiggy appears. VIEW TOTALS in the pause menu crashed the game ("fatal error 139"): the totals pages write
their numbers into the four rows' placeholder texts (`cc999 / 999cc`), ordinary writable data on the N64 but
read-only strings here, three of the four one shared string. Each row has its own buffer now, and every world's page
and GAME TOTAL open with the notes, Jiggies, honeycombs and times as saved. This version also brings Banjo-Kazooie
the sleep save's seal: the auto save made as the Mini goes to sleep now survives a flat battery or a power cut while
asleep. Onion freezes the game as POWER is released, usually before that save has finished on the card, and a save
cut off there was deleted at the next start. Each save now writes a small `.seal` beside its file with the file's
size and checksum, and the next start keeps a cut-off save that matches its seal byte for byte
([Sleep and wake](docs/SLEEP-AND-WAKE.md#the-seal-149)). Not in Onion's Ports list? The zip does carry the Ports
shortcut, the same way as the other fourteen games, and [README_MIYOO.md](banjo-kazooie/README_MIYOO.md) now says
what to check on the card when it does not show. For builders: the PC "sanitizer" build (`SAN=`) never compiled the
game with the sanitizer; it does now, as `SAN=undefined,float-cast-overflow`, and a sweep of the game's maps with it
found no other shift of this kind. Checked in an emulator on the Mini's own binary: before the fix the five Jinjos of
Mumbo's Mountain leave the count at 0 and no Jiggy; after it the count goes 1, 2, 3, 4, 5 and the Jiggy appears;
honeycombs, Mumbo tokens, extra lives and Jiggies are counted and saved as before. Not yet run on a device. A save
made by 1.0.3 loads unchanged (the save format did not change); save states from 1.0.3 may not load (kept aside as
`.rejected`). Only the Banjo-Kazooie zip and the All Game Pack were replaced.

Updated Nov 10, again: Banjo-Kazooie 1.0.5 (beta) draws the Jinjo heads in the pause menu and on the HUD right
([issue #15](https://github.com/mr-finster/miyoo64/issues/15): "their face sprites are distorted"). The game makes
each Jinjo's colour palette itself at run time; on the Mini those colours were stored in the CPU's byte order while
the renderer reads palettes in the N64's, so every colour came out byte-swapped: wrong colours, and the see-through
bit taken from the wrong place, which tore holes into the heads. Now stored as the N64 does. Checked under the ARM
emulator in Mumbo's Mountain with all five Jinjos rescued: blue, green, orange, pink and yellow heads, as on the N64;
the other pause-menu icons were already right. Not yet run on a device. A save made by 1.0.4 loads
unchanged. Only the Banjo-Kazooie zip and the All Game Pack were replaced.

Updated Nov 12: Ocarina of Time 1.1.10 fixes two drawing bugs, both from
[issue #19](https://github.com/mr-finster/miyoo64/issues/19). The walls of Jabu-Jabu's Belly no longer vanish while
walking or Z-targeting. The room's drawing lists reset their position to the identity matrix, which the asset build
stores as a special address, and the Mini's renderer read a few bytes of the depth buffer there instead, so the next
wall's visibility check thought it was far off screen and skipped it. Found by loading MajoraGuy's own save state in
the 1.1.9 build under the ARM emulator, where the walls were missing in every frame; with the fix they are all there.
And the Triforce engraved in the floor of every Great Fairy Fountain is whole again. Its texture is mirrored both
ways, and doubled both ways it was too big for the renderer, which then dropped the mirroring altogether, so the right
half repeated the left. Now the renderer keeps the one mirror that fits. Nothing else changed: with both fixes
switched off (`idmtx=0`, `mirrorfit=0` in `data/debug.cfg`) every place tried draws exactly as 1.1.9. Not yet run on
a device. In-game saves carry over; save states from 1.1.9 may not load (kept aside as `.rejected`). Only the
Ocarina of Time zip and the All Game Pack were replaced.

Updated Nov 13: Ocarina of Time 1.1.11 and Majora's Mask 1.0.11 (beta) fix two bugs. In Ocarina of Time, drawing the
bow on horseback switches to the aiming view again, on Epona and in the Gerudo horseback archery
([issue #23](https://github.com/mr-finster/miyoo64/issues/23)). Each camera setting lists the views it allows in a
packed word written for the N64's byte order, and the Mini read that list two bits off, so every setting allowed the
wrong views and the horse's refused the bow's. Now it is read as the N64 does, which also gives pushing blocks and
following the boomerang their own camera back (`cammodes=0` in `data/debug.cfg` gives the old behaviour). In
Majora's Mask, the Astral Observatory's telescope shows Termina Field again instead of a black screen that took
seconds a frame ([issue #24](https://github.com/mr-finster/miyoo64/issues/24)). The telescope's view sits behind a
full-screen mask whose texture is too big for the renderer to keep, and since 1.0.10 that mask was worked out pixel by
pixel, so with no texture every pixel came out black. Now such a mask is drawn as before 1.0.10 (without its round
edge for now); Ocarina of Time gets the same guard. Nothing else changed in either game: every other place tried under
the ARM emulator draws exactly as 1.1.10 / 1.0.10. Not yet run on a device. In-game saves carry over; save states from
1.1.10 / 1.0.10 may not load (kept aside as `.rejected`). Only the Ocarina of Time and Majora's Mask zips and the All
Game Pack were replaced.

Updated Nov 14: Majora's Mask 1.0.12 (beta) no longer crashes in Mountain Village with the Lens of Truth on
([issue #28](https://github.com/mr-finster/miyoo64/issues/28)). One of the village's objects (object_yukimura_obj)
jumps to the game's empty display list, a list that lives in the game's code, so the data builder could not convert
that one file and left it as the ROM's bytes; the renderer ran picture data as commands and crashed. The data builder
now converts all 942 files (the game data is rebuilt from your ROM once at the first start of 1.0.12), the renderer
ends the list there as the N64 does, and a matrix outside the game's memory is dropped instead of read. Confirmed on a
Mini Plus by zwillan. Only the Majora's Mask zip and the All Game Pack were replaced.

Updated Nov 16: Ocarina of Time 1.1.12 and Majora's Mask 1.0.13 (beta) fix the bugs MajoraGuy found in Ganon's Castle
([issue #30](https://github.com/mr-finster/miyoo64/issues/30), [issue #31](https://github.com/mr-finster/miyoo64/issues/31)).
The Iron Knuckles' breastplates show again: the plate's second combiner cycle makes it solid, but the renderer baked the
first cycle's see-through value into it and cut the whole plate away (`tpecc2a=0` in `data/debug.cfg`: the old
behaviour). Ganondorf's organ plays again in the tower, the corridor and the cutscene before the fight: the sound mixer
wrote its averaged filter back into the game's own filter table, halving it with every note until the tower's music
went silent (`filterlut=0`); Majora's Mask shares the mixer and gets the same fix. The end credits' letters are whole
again: the staff roll draws its 16-pixel letters at 12 pixels and the port skipped every fourth row, taking the bottom
bar off an E; a shrunk sprite now averages the rows it covers, which also makes the HUD's hearts and item icons a touch
smoother (`hudvbox=0`). Ruto appears whole when she fades in after the Water Trial: her body's fade reads the
texture's level-of-detail fraction, full on the N64 for a texture without mipmaps, which the port took as 0
(`lodcc2=0`). Checked under the ARM emulator; every other place tried draws as 1.1.11 / 1.0.12 apart from the HUD's
smoothing. Save states from 1.1.11 / 1.0.12 may not load (kept aside as `.rejected`); in-game saves carry over. Only
the Ocarina of Time and Majora's Mask zips and the All Game Pack were replaced.

Updated Nov 17: Paper Mario 1.1.9, Ocarina of Time 1.1.13, Majora's Mask 1.0.14 (beta) and Super Mario 64 1.1.8.
Paper Mario's ten fixes come from SunnyBoon, and Ocarina of Time's 30 fps, modern controls and faster water from
cacuracaptors, from their own Miyoo Mini port of the game. These four also keep the auto save made as the
Mini goes to sleep through a flat battery or a power cut (see Next). Only these four zips and the All Game Pack were
replaced; save states from the old versions may not load (kept aside as `.rejected`), and in-game saves carry over.

- Paper Mario 1.1.9, contributed by SunnyBoon (PRs
  [#13](https://github.com/mr-finster/miyoo64/pull/13), [#14](https://github.com/mr-finster/miyoo64/pull/14),
  [#25](https://github.com/mr-finster/miyoo64/pull/25), [#26](https://github.com/mr-finster/miyoo64/pull/26),
  [#27](https://github.com/mr-finster/miyoo64/pull/27), [#29](https://github.com/mr-finster/miyoo64/pull/29),
  [#32](https://github.com/mr-finster/miyoo64/pull/32), [#33](https://github.com/mr-finster/miyoo64/pull/33),
  [#34](https://github.com/mr-finster/miyoo64/pull/34), [#35](https://github.com/mr-finster/miyoo64/pull/35)):
  - An in-game save no longer lands in a save-state file after the menu looks at the save slots (the save was lost and
    the state overwritten).
  - Lava Piranha is in her own boss fight again: her vine animations were never copied in, so the US build showed an
    empty lava pool.
  - The Spiny Tromp chase on Mt. Lavalava can no longer stall, Merlee's card ritual has a card to draw, Quizmo's quiz
    stage is drawn right, and Goombario's Tattle picture, the HP bar's rounded end, badge pictures in item popups, tree
    seams, texture reuse between different tile sizes and the partner-upgrade light fan are fixed.
  - Checked under the ARM emulator on the US version: the Lava Piranha battle, the save fix (reproduced and fixed),
    the first start's game data, and Mario's house, Pleasant Path, Toad Town, Mt. Lavalava, Dry Dry Outpost and two
    battles drawing as before. The US recipes are derived again for the Quizmo stage's data.


- Ocarina of Time 1.1.13: a CRT overlay to test (MENU > OPTIONS > PICTURE > CRT OVERLAY, `crtoverlay=1`, off by
  default). A dark scanline at the bottom of every game line, a faint line at the edge of every game pixel and
  rounded corners (no vignette, too dark on the Mini), lined up with how the picture is scaled on the Mini's 640x480
  and the Mini v4 / Flip's 752x560 panels, so the lines never drift against the picture. Suggested by Successful-Engine-11, who sent PNG
  overlays; this one is built in the game from the same idea. The overlay is applied as the picture is copied to the
  screen (the first test build read the screen back afterwards, which slowed the game to a crawl on the Mini).


- Ocarina of Time 1.1.13, contributed by cacuracaptors from their own Miyoo Mini port of the game (oot-miyoomini, MIT),
  30 fps on by default after a test on the Mini, the rest off by default or giving the same picture:
  - 30 frames a second, on by default (MENU > OPTIONS > PICTURE > 30 FPS, `fps30=0` for the N64's 20,
    [PR #20](https://github.com/mr-finster/miyoo64/pull/20)). The game still updates 20 times a second; the in-between
    pictures blend everything that moves (actors, the camera, effects, Epona, scrolling textures, the dialog box), so
    the game's speed is unchanged. Where three pictures don't fit, it steps down to 26.7, 25, 24 or 23.3 fps before 20
    (`fps30steps=0` goes straight to 20), and at 20 it shows the game's own frames, as with 30 fps off.
  - Modern controls (MENU > OPTIONS > CONTROLS > STYLE, `controls=1`, Original by default,
    [PR #22](https://github.com/mr-finster/miyoo64/pull/22)). X jumps where Link can jump and SELECT gives C-left
    (START + left still does too); no automatic jump or ledge grab off an edge; running straight on from a roll,
    rolls chained and steered, a little steering in the air. Each part also has its own `debug.cfg` key
    ([SETTINGS.md](ocarina-of-time/SETTINGS.md)). With Original the game plays exactly as before.
  - The half-resolution water composite drawn by both cores (`hfxsplit`, on, the same picture,
    [PR #18](https://github.com/mr-finster/miyoo64/pull/18)), faster where the water is (Zora's Domain, Lake Hylia).

  Checked under the ARM emulator: with 30 fps off and Original controls every place tried draws byte for byte as
  before, and with 30 fps and Modern on the game runs cleanly. 30 fps played well on a Mini.


- Majora's Mask 1.0.14 (beta): a save state made during a timed game brings its timer back
  ([issue #37](https://github.com/mr-finster/miyoo64/issues/37)). The minigame, race and bottle timers are the
  game's clock minus the time they started, and the port's clock was the Mini's own, so after a load the Deku Scrub
  Playground's timer went on from the time of the load, not of the save. The game's clock is now part of the save
  state and carries on from the saved time. Checked under qemu with a timer counting up, a save, and a load four
  seconds later (game time): 7.50 s before the load, back to 2.56 s after it (1.0.13 went on to 9.30 s).
  The sun is whole again (same issue): the game draws it from three strips of one 64x64 4-bit picture, each read
  as an 8-bit texture twice as wide, which showed a grid of small suns. The port now draws the one picture on one
  quad, as the decompilation lists it and as the PC port 2 Ship 2 Harkinian draws it, with the day and evening
  pictures blended as before (`MM_SUNWHOLE=0` in `launch.sh` draws the strips).


- Super Mario 64 1.1.8, experimental and off unless asked for: the Mini's 2D engine (SigmaStar MI_GFX) can draw
  each frame onto the panel, doubled and turned, in place of the CPU (`hwblit=1` in `data/sm64_display.cfg`, or
  `SM64_HWBLIT=1` / `MIYOO_HWBLIT=1` in `launch.sh`). The CPU then only copies the 320x240 frame for the engine
  instead of writing the whole 640x480 panel. The engine's picture is used only where a check at start finds it
  identical to the CPU's, pixel for pixel (a scaled blit, rows by stride, or two quarter turns, the first that
  matches); `hwblit=2` uses its smooth scaler instead (a softer picture, which also fills a Mini v4 / Flip panel).
  The engine's libraries are opened at run time: a firmware without them, a panel buffer the engine can't reach, or
  any blit that fails leaves the CPU drawing as before, with one `hwblit:` line in `console.log`. Not yet run on a
  device: `kit-hwblit/hwblit_test` (an Apps entry) checks and times the engine there. Under qemu, with the switch off
  or on (no engine there: the CPU draws), the frames are byte for byte those of before; against a software stand-in
  for the engine (`kit-hwblit/qemu_check.sh`) the whole path gives the same frames too.


- Paper Mario 1.1.9: the pieces of a broken brick block, wooden crate, boarded floor or bombed rock tumble on both
  axes again. Each piece's two turn angles are small unsigned numbers stepped by a float; one of the two steps goes
  below zero from the first frame, which wraps round on the N64 but became 0 on the Mini's ARM CPU (float to
  unsigned saturates there), so every piece turned about one axis only. The step now goes through a signed number
  and wraps as on the N64. Found by listing every float-to-unsigned conversion in the Mini's binary; checked by
  compiling the four files (no such conversion left in them) and with the same lines under the ARM emulator, not
  yet seen in the game.


- Ocarina of Time 1.1.13 and Majora's Mask 1.0.14 (beta): faster with both cores, the same picture. The second core
  used to help only with big triangles; the many small ones, most of what is drawn outside the sky, were drawn on the
  first core alone, and all of it waited while the first core read the game's display lists. Now every 3D triangle
  is set up as before and its rows wait in a queue: the second core draws the queue in order while the first goes
  on with the display list (`streamdraw`), and when the picture is next needed (before the sky, the menus and text,
  a depth read, the end of the frame) both cores finish what is left together, a band of rows each from both ends
  until they meet, each band in the game's order (`batchband`). Under qemu with both cores a frame's render time
  drops 8 to 33% in Ocarina of Time (about 30% in Hyrule Field, Kokiri Forest, Zora's Domain and the Deku Tree, 26%
  in Kakariko, 24% in the Market, 19% at Lake Hylia, 8% on Death Mountain Trail) and 23 to 31% in Majora's Mask
  (South Clock Town, the Southern Swamp, North Clock Town, Termina Field, Great Bay Coast, Mountain Village); frames
  compared byte for byte with the old way in thirteen Ocarina of Time scenes (the Bottom of the Well with the Lens of
  Truth among them) plus the pause menu and a cutscene, and in seven Majora's Mask scenes (the Lens of Truth on the
  Snowhead path among them) plus the pause menu. The second core drawing a queue of set-up triangles is cacuracaptors' idea in
  their Ocarina of Time port for the Miyoo Mini (oot-miyoomini), written anew for this renderer; handing it batches of
  triangles comes from GoldenEye 007 and Perfect Dark. `streamdraw=0` / `batchband=0` in `data/debug.cfg` (Majora's
  Mask: `MM_STREAMDRAW=0` / `MM_BATCHBAND=0` in `launch.sh`) give the old ways.


- Ocarina of Time 1.1.13 and Majora's Mask 1.0.14 (beta): a little faster outdoors, the same picture. The sky, drawn
  last where nothing covers it, now skips whole 16-pixel stretches the world already covers instead of testing each
  pixel (`skyruns`), and the two cores share a big triangle's rows a few at a time from both ends instead of cutting
  it once in the middle, so the core that is ahead draws more (`stealrows`). Under qemu the 3D drawing time drops
  1 to 6% in Ocarina of Time (most in Hyrule Field, Lake Hylia and Zora's Domain) and 3 to 7% in Majora's Mask
  (Termina Field, Clock Town); frames compared byte for byte with 1.1.9 in eight scenes. Both ideas come from
  cacuracaptors' Ocarina of Time port for the Miyoo Mini (oot-miyoomini), written anew for this renderer.
  `skyruns=0` / `stealrows=0` in `data/debug.cfg` (Majora's Mask: `MM_SKYRUNS=0` / `MM_STEALROWS=0` in `launch.sh`)
  give the old way. Save states from 1.1.9 / 1.0.10 may not load (kept aside as `.rejected`); in-game saves carry over.


- All fifteen games: no more crackle on loud, smooth sounds ([issue #10](https://github.com/mr-finster/miyoo64/issues/10)).
  Found and fixed by ksielick in Super Mario 64 ([PR #11](https://github.com/mr-finster/miyoo64/pull/11)): Onion's
  audioserver mixes at 48 kHz and converts whatever rate a game opens the sound at, and that conversion crackled on
  loud voices such as Mario's jumps, though the same sound recorded in the game and played on a PC is clean. The
  games opened it at 32 kHz (Perfect Dark too; Banjo-Kazooie, GoldenEye 007, Pilotwings 64 and The New Tetris took
  their own 22-36 kHz there first). Each game now opens it at 48 kHz and converts its own rate once, itself:
  Super Mario 64, Mario Kart 64, Diddy Kong Racing, Star Fox 64, F-Zero X, the four Banjo-kit games and Perfect
  Dark with the converter they already had, Ocarina of Time, Majora's Mask, Paper Mario, Super Smash Bros. and
  Harvest Moon 64 with a new one, the same kind. What each game is told is still queued counts in its own
  samples, so the music's timing and the sound's delay are as before. Checked in an emulator on the Miyoo builds:
  the converted sound is exactly the conversion of the game's own (no new clicks, the same pitch), with no new
  dropouts, at about 0.1 ms more CPU a frame or less. `<GAME>_OUTFREQ=32000` (in launch.sh, or `outfreq=32000`
  in Ocarina of Time's and GoldenEye 007's debug.cfg) goes back to 32 kHz; each game's README_MIYOO lists it.
- Pilotwings 64 1.0.2: no more crash when the title screen is left alone and the attract demo starts (about 35
  seconds in). The demo's header in the ROM is 4 bytes longer than the decompilation's header (the 4 bytes are
  always zero); on the N64 the copy spilled harmlessly, here it wiped the demo's recording and the game crashed.
  The copy now stops at the header's size, and the game's other block copies (level objects, paths, the demo's
  flight) do the same. Checked in an emulator: the demo plays, both demos loop, and every such block in the ROM
  fits (only this header was ever cut).

Updated Nov 23: Majora's Mask 1.0.15 (beta) fixes a crash.

- No more crash in the Southern Swamp as the boat goes into the next area
  ([issue #41](https://github.com/mr-finster/miyoo64/issues/41)). The swamp's grass is drawn by one grass actor that
  each patch of grass hands its blades to, and the patches remember it in a variable the N64 clears whenever their
  code is loaded again. The port links that code in and never counted how many patches were alive, so it never
  cleared it until the next scene: after the area behind the boat was unloaded, the next area's grass was handed to
  an actor that was gone, wrote over a signpost in its place, and the next actor the game added crashed it. The port
  now counts them and reloads the code as the N64 does. Found from MajoraGuy's save state: it crashes 1.0.14 under
  the emulator at that moment, and the fixed build reloads the grass code and makes a new grass actor instead.

Checked under the ARM emulator: the zip's first start from the ROM, the swamp boat ride and its area changes, and
Clock Town, Termina Field, Snowhead and one more scene draw as 1.0.14 within the emulator's run-to-run noise. Save states
from 1.0.14 may not load (kept aside as `.rejected`); in-game saves carry over. Only the Majora's Mask zip and the All
Game Pack were replaced.

Updated Nov 24: Majora's Mask 1.0.16 (beta) brings the Bombers' Notebook fix that 1.0.15 was meant to have.

- The Bombers' Notebook shows again instead of a black screen
  ([issue #38](https://github.com/mr-finster/miyoo64/issues/38)). The notebook draws at 576x454, twice the game's
  own size, into the same picture the game's depth goes to; the port took every rectangle drawn there for depth and
  skipped it. Rectangles into the screen's own picture are drawn now, scaled to the game's size.
  1.0.15 was announced with this fix but its build left it out: the renderer's compiled file from an earlier
  test build was reused (its source had an older date, so the build did not compile it again). 1.0.16 is built
  from scratch. Thanks to zwillan for checking. Checked under the ARM emulator with the notebook opened in Clock
  Town; the swamp fix of 1.0.15 is unchanged. Save states from 1.0.15 may not load (kept aside as `.rejected`);
  in-game saves carry over. Only the Majora's Mask zip and the All Game Pack were replaced.

## 1.4.7 (Banjo-Kazooie's enemies, fine aim in the Zeldas, faster GoldenEye 007 and Perfect Dark)

Rebuilt: Super Smash Bros. 1.1.8, GoldenEye 007 1.1.8, Perfect Dark 1.0.8, Majora's Mask 1.0.8, Ocarina of
Time 1.1.7 and Banjo-Kazooie 1.0.1 (beta); the other nine games are the 1.4.6 zips.

Updated Nov 6: Banjo-Kazooie 1.0.2 beta fixes a crash that could follow beating an enemy (the zip and the All Game
Pack were replaced in the 1.4.7 release). With enemies beatable since 1.0.1, the pieces a beaten enemy or a broken
object leaves behind are drawn for the first time, and their draw wrote two numbers past the end of a one-number slot
(a slip in the decompilation the N64 shrugged off); found by the stress test in Mumbo's Mountain's Lair room. Saves
carry over.

- Banjo-Kazooie 1.0.1 beta: enemies can be beaten again ([issue #9](https://github.com/mr-finster/miyoo64/issues/9)).
  In 1.0.0 every enemy shrugged off rolls, pecks, beak barges and claw swipes, and hurt Banjo even while he attacked.
  The game's table of what each attack does to each enemy (dies, changes state, bounces Banjo back, hurts him) packs
  its answers into the bits of 16-bit numbers, and the port read those bits in the opposite order, so a roll that
  should knock out a Grublin bounced Banjo off it instead. The bits are now read as the N64 reads them: checked in an
  emulator on Grublins in Mumbo's Mountain (a roll knocks one out, touching one costs one honeycomb). It was there
  from the first build, on every device; saves and save states are unaffected.

- Majora's Mask and Ocarina of Time: fine aim with the d-pad
  ([issue #8](https://github.com/mr-finster/miyoo64/issues/8)). In first person and while aiming (the C-up look, the
  bow and magic arrows, the hookshot, the slingshot, Deku bubbles, Zora fins, the boomerang), the d-pad starts as a
  small push of the stick, 20% of full tilt, for the first quarter second, then eases up to full tilt at one second. A
  one-frame tap now turns the aim 0.4 degrees, where it turned 7.9 in Majora's Mask and 1.1 in Ocarina of Time; a held
  d-pad turns about 51 degrees in its first second and the full 159 degrees a second after that, as before (measured
  on the Miyoo build in an emulator). Walking, menus and every other view are unchanged. Majora's Mask had no easing
  at all before; Ocarina of Time's started at a third and was at full tilt after 0.4 s. `MM_FINEAIM=0` in Majora's
  Mask's launch.sh, or `fineaim=0` in Ocarina of Time's debug.cfg, turns it off; `MM_FINEAIMPCT` / `fineaimpct`
  (default 20) and `MM_FINEAIMMS` / `fineaimms` (default 1000) tune it.
- Super Smash Bros.: the N64's C-down can now go on a button in MENU > CONTROLS ([issue #6](https://github.com/mr-finster/miyoo64/issues/6)).
  On the character select it gives a fighter its fourth colour (in a fight a jump). Every Miyoo button already has a
  job, so C-down has none by default: its row shows "-", and the button you give it does C-down in place of what it
  did (that row then shows "-" until it gets a button back; RESET TO DEFAULT puts everything back). A layout saved
  before still loads as it was.
- GoldenEye 007 and Perfect Dark: faster frames from Banjo-Kazooie's two-core change. When both cores share a batch of
  triangles, each triangle's set-up now counts for what it really costs, so the second core takes its share of the
  set-ups too: the game's own thread does 13-26% less work a frame in GoldenEye (Dam, Facility, Surface, Archives,
  Streets, Jungle, Control) and 8-22% less in Perfect Dark (dataDyne Central, Area 51, Chicago, Air Force One),
  measured on the Miyoo build in an emulator; the pictures are identical. Each triangle's first row is also worked out
  once instead of twice.

## 1.4.6 (Banjo-Kazooie, Pilotwings 64 and The New Tetris betas)

New games, betas: Banjo-Kazooie 1.0.0, Pilotwings 64 1.0.0 and The New Tetris 1.0.0; the other twelve games are the
1.4.5 zips. The sources of all three are in this repository.

- Pilotwings 64 (USA ROM), version 1.0.0, a beta: hang glider, rocket belt, gyrocopter and the bonus games,
  built from the [n64decomp/pw64](https://github.com/n64decomp/pw64)
  decompilation. Save states, the game menu with MENU > CONTROLS, the auto save on power-off and before sleep, and the
  Mini v4 / Flip full screen, as in the other games. The title, menus and first flights were compared against an N64
  renderer (angrylion), every test was flown under the memory checkers and on the Miyoo build (in an emulator) with
  save states made and loaded along the way, and the sound was checked command by command against a reference of the
  N64's audio microcode (a fix: the sampled sounds were read 16 samples early, a buzz heard as distorted bass).
  The first start finds the ROM anywhere on the card (any name, .z64, .v64 or .n64) and checks it.
- The New Tetris (USA ROM), version 1.0.0, a beta: Marathon, Sprint, Ultra, vs CPU (the game's own CPU players), the
  Wonders and their 3D scenes and the music, built from the [chris-gilmore/tnt-splat](https://github.com/chris-gilmore/tnt-splat)
  decompilation. Save states, the game menu with MENU > CONTROLS, the auto save on power-off and before sleep, and the
  Mini v4 / Flip full screen, as in the other games. The game draws at its own 400x300 and fills the panel. Records
  and Wonder lines are saved to the card. Two to four human players need more pads than a Miyoo has, so they are not
  offered. The first start finds the ROM anywhere on the card (any name, .z64, .v64 or .n64), checks it and keeps a
  copy in `App/NewTetris/data/`.
- Banjo-Kazooie (USA 1.0 ROM), version 1.0.0, a beta: the whole game, built from the
  [banjo.decomp/banjo-kazooie](https://gitlab.com/banjo.decomp/banjo-kazooie) decompilation on the GoldenEye 007
  port's handheld layer (Rare's engine too) and Harvest Moon 64's audio mixer. Save states, the game menu with
  MENU > CONTROLS, the auto save on power-off and before sleep, and the Mini v4 / Flip full screen, as in the other
  games. The intro was compared scene by scene against an N64 renderer (angrylion), and every world was entered under
  the memory checkers (one fix: the game rewrites its BANJOKAZOOIE cheat code in place, which crashed the port on
  entering Treasure Trove Cove's sandcastle). Every cutscene was also played on the Miyoo build itself (in an
  emulator): five of the decompilation's cutscene helpers took a number as a float on one side and as an integer on
  the other, harmless on the N64 and the PC but a crash on the Miyoo in the opening Nintendo logo scene. Fixed.
  Then every world, room, boss, minigame, transformation, Furnace Fun, the final fight and the ending were played
  with a late-game file, under the memory checkers and on the Miyoo build, plus a 35,000-frame tour of 49 of them
  with a save state made and loaded every few thousand frames. Two fixes: after a save state was loaded, the game's
  own saves were no longer written to the card and quitting hung (now fixed); and a rare triangle that made PC builds
  crash inside Clanker.
- The first start finds the ROM anywhere on the card (any name, .z64, .v64 or .n64), checks it and keeps a 16 MB
  copy in `App/BanjoKazooie/data/`. Known issues: Click Clock Wood in winter is too slow on the original Mini, and the
  molehills' shadow is darker than on the N64 ([README](banjo-kazooie/README.md#known-issues)).
- Banjo-Kazooie (RC5): Click Clock Wood's winter and most scenes faster on the Miyoo build (the pictures are
  identical): the second core takes a fairer share of each batch of small triangles (a triangle's set-up now counts as
  much as ~400 pixels when the two cores split a batch, where it counted as 12), which cuts the game thread's
  rendering by about 10-20% in the seasons; winter's snow ground under a decal bias goes through the fast pixel loop;
  each triangle's first row is solved once instead of twice.
- Banjo-Kazooie (RC4): faster frames everywhere, Click Clock Wood's seasons included (3-8% fewer instructions a frame
  on the Miyoo build, measured on replayed frames; the pictures are identical): the copy of each frame the game reads
  back is made without a divide per pixel and four pixels at a time, and the renderer's clock reads lost a slow
  64-bit divide.

## 1.4.5 (Paper Mario's and Mario Kart 64's numbers start over as on the N64)

Rebuilt: Paper Mario 1.1.6, Mario Kart 64 1.1.8, GoldenEye 007 1.1.7, Perfect
Dark 1.0.7, Super Mario 64 1.1.6 and Super Smash Bros. 1.1.7; the other six games are the 1.4.4 zips.

- Super Smash Bros.: L2 is now the N64's C-left and R2 its C-right ([issue #6](https://github.com/mr-finster/miyoo64/issues/6)).
  On the character select they give a fighter two more of its colours (X, the N64's C-up, gives the first one); in a
  fight they jump, as every C button does on the N64. Before, no Miyoo button gave C-left or C-right. Shield stays on Y
  and taunt on SELECT (L2 and R2 were their second buttons). C-left and C-right are in MENU > CONTROLS, so they can go
  on any button. A layout saved there before still loads: a button that was swapped with L2 or R2 now gives C-left or
  C-right in place of the second shield or taunt button; RESET TO DEFAULT gives the new layout.
- Mario Kart 64: every race starts as on the N64 again. The N64 reloads the race code at each race start (and the
  ceremony code at each ceremony), which puts some of its numbers back; the Mini kept them from the race before. So
  the race's random numbers (the starting grid's order) carried on from the last race, each later visit to Toad's
  Turnpike gave its box trucks other designs, Banshee Boardwalk and Moo Moo Farm took Toad's Turnpike's fog distance,
  and a second award ceremony's balloons and fireworks carried on from the first.
- GoldenEye 007: a rare broken triangle (one edge with no position) no longer makes the renderer's seam filler mark
  a stray strip from the left edge of a screen row (the same fix as Banjo-Kazooie's; on the PC test build it was a
  crash).
- Perfect Dark: the same renderer fix as GoldenEye 007's: a rare broken triangle no longer makes the seam filler mark
  a stray strip from the left edge of a screen row.
- Super Mario 64: a panned sound's right channel now fades in and out smoothly, as on the N64. When a sound off the
  centre changed volume, the Mini started the right channel's fade from the left channel's volume, so for that audio
  frame the right side's volume jumped back every 8 samples: a faint buzz on sounds moving or fading on one side. The
  left channel, and sounds in the centre, were right.
- Paper Mario: the N64 copies a map's code from the ROM each time Mario enters it (and again after every battle), the
  battle code at every battle, a move each time it is used, a partner, an action or an effect each time it is loaded,
  which puts the numbers they keep back to where they start. The Mini kept them from the last time. It now puts them
  back whenever the game loads one, as the N64 does, for every map, battle, move and effect at once
  (`PM64_OVLRESET=0` turns it off). Places where that showed:
  - after a button skipped the title screen's demo while it showed a battle, the next battle ended the moment it
    began; when that was the demo's own next battle, the game crashed;
  - Power Bounce's chance of going on was carried from one use to the next, so after a few long chains it stopped
    after the first bounce for the rest of the session;
  - the second Star Beam or Peach Beam of a session had its star spirits jump into place and leave at once;
  - a second fight against Lava Piranha in one session kept the victory song playing through its second phase;
  - the opening story, when the title screen was left alone long enough to show it a second time, showed only the
    starry sky: no storybook pages or narration, its camera moves at their ends, and it wrote past the end of an
    effect's memory;
  - in Yoshi's Village, after leaving while Mario was behind the big palm tree, the tree no longer hid on the next
    visit and covered him;
  - the title screen's demo, shown a second time, set up its scenes at once instead of after their first frames, and
    the whale ride, the inside of the whale and the chapter end scenes kept their timers from the last showing.
- Save states (RESUME GAME) from the older versions of the rebuilt games may not load: they are kept as `.rejected`.
  In-game saves carry over.

## 1.4.4 (Diddy Kong Racing 1.1.7: Adventure 2's mirrored races)

Rebuilt: Diddy Kong Racing 1.1.7; the other eleven games are the 1.4.3 zips.

- Diddy Kong Racing: Adventure 2's mirrored races are drawn again ([issue #5](https://github.com/mr-finster/miyoo64/issues/5)).
  Only the trees, the characters and the HUD showed; the track, the karts and the sky were missing. The game mirrors a
  race by turning the screen's x around and asks the N64 to cull the triangles' other side, which is then their back
  again. The Mini took that as "cull both sides" and dropped every one-sided triangle. It now culls the side the N64
  does, so a mirrored race shows the same faces as the normal one. Adventure 1 and the menus are drawn exactly as
  before. The Tracks menu's Adventure 2 races and the mirrored-tracks cheat had the same bug and are fixed with it.

## 1.4.3 (the crash sweep of Majora's Mask, Harvest Moon 64 and Paper Mario)

Rebuilt: Harvest Moon 64 1.0.4 and Majora's Mask 1.0.7 beta; the other ten games are the 1.4.2 zips (Paper Mario's
sweep found nothing to fix).

The three games the 1.4.2 sweep skipped, under the same memory checkers: Majora's Mask over all 454 entrances, Harvest
Moon 64 over the release review's runs plus the mines, winter and the festivals, Paper Mario over every map and all 563
battle formations. What they found:

- Harvest Moon 64: a new game's start cleared 64 bytes past the event flags on the Mini: the mail, album, power nut and
  recipe flags and the first tiles of the mountain field. The game clears 32 words of each flag set, which the N64
  keeps room for; the port declared 16. Three more of the game's tables are now as big as on the N64 (the map's tile
  texture list, the dialogue banks, the tile chain), so the game's own writes past their declared ends stay inside them.
- Harvest Moon 64: no crash drawing the farm's ground objects in winter (a palette at address 0, which the N64 reads
  from its memory and the Mini could not); a map cell with no tile no longer reads the tile table 786 KB past its
  end (whatever memory lies there on the Mini: a crash in a build laid out differently).
- Majora's Mask: with no field music playing, the game reads the sequence flags past their table; the Mini now reads
  the byte the N64 does there (an enemy nearby could otherwise change the music's volume scale).

## 1.4.2 (the crash sweep: Smash Bros. results screen, GoldenEye, Harvest Moon 64 1.0.3)

Rebuilt: Super Smash Bros. 1.1.6, GoldenEye 007 1.1.6, Mario Kart 64 1.1.7, Diddy Kong Racing 1.1.6 and Harvest
Moon 64 1.0.3; the other seven games are the 1.4.1 zips.

Nine of the games ran under memory checkers (a build that reports a read or write outside its variable) over their
attract modes, menus, levels and courses, multiplayer screens and results. What they found:

- Super Smash Bros.: no more crash on the results screen after a battle with a tie for a place. The game looks up the
  podium spot of a fighter behind the tie one slot before its table; on the N64 that slot held a 1, on the Mini
  whatever was there, which then picked a position far outside the screen's tables.
- GoldenEye 007: three writes past the end of a variable, each into whatever the compiler put next on the stack:
  Bond's movement wrote 8 bytes past its floor-search record on every move; setting up a prop's collision outline
  could store up to three corners past its list when two of the box's extremes are the same corner; and the game's
  own `strncpy` wrote a zero one byte past the buffer.
- Mario Kart 64: the per-camera track sections were looked up for eight cameras (there are four): the other four
  read past the cameras into a stray collision lookup. Nothing used them.
- Diddy Kong Racing: the lens flare read two bytes past its position on the stack to pick a sprite frame (the flares
  have one frame, so nothing changes on screen).
- Harvest Moon 64: `data/console.log` names the release (it said 1.0.0).
- Mario Kart 64: the first log line says 1.1.7.

### Harvest Moon 64 1.0.3

- Harvest Moon 64: a negative number turned into a colour, a tile position or a screen position now wraps as on the
  N64 instead of becoming 0 on the Mini (the same fix as Paper Mario's in 1.4.0; `HM64_F2U`). In the scenes checked
  (the intro, the title, a new game, the house, the farm with the tools, the village, a new day) no value was ever
  negative, so nothing on screen changes there; it guards the places the game could reach that were not checked.
  The diary saves carry over; a RESUME GAME save from 1.0.2 does not load (kept as `.rejected`).

## 1.4.1 (Mario Kart 64 1.1.6 hotfix)

Only Mario Kart 64 is rebuilt (1.1.6); the other eleven games are the 1.4.0 zips.

- Mario Kart 64: no more crash on the DRIVER'S POINTS screen after a Bowser's Castle race
  ([issue #4](https://github.com/mr-finster/miyoo64/issues/4)). A Thwomp's landing shook the camera of each of the
  eight racers, but there are only four cameras: a CPU racer near a landing Thwomp overwrote half of the second view's
  camera pointer, which only the four-view points screen reads. Now only the four real cameras shake.
- Mario Kart 64: no more crash at the end of a cup. The podium's YOU PLACED text wrote five bytes into a three-byte
  buffer.
- Mario Kart 64: the first line of `data/console.log` shows the real version (it said 1.1.2 since 1.1.2).
- Save states (RESUME GAME) from Mario Kart 64 1.1.5 may not load in 1.1.6: they are kept as `.rejected`. In-game saves
  carry over.

## 1.4.0 (MENU > CONTROLS in all twelve games)

Every game is rebuilt: Majora's Mask 1.0.6, Harvest Moon 64 1.0.2, Perfect Dark 1.0.6, Ocarina of Time 1.1.6, and
1.1.5 for the other eight.

- All twelve games: MENU > CONTROLS, a button remap. It lists each N64 button (and the stick and the d-pad) with the
  Miyoo button that gives it, as button pictures in each controller's colours. Pick a row, press the new button
  (a swap is offered when that button is in use), and it is kept for that game in `data/controls.cfg`; RESET TO
  DEFAULT brings back the game's layout. Every mode of the game's layout follows the buttons (GoldenEye's and
  Perfect Dark's aiming and menus, the START chords of Ocarina of Time, Majora's Mask and F-Zero X). MENU and the
  d-pad stay where they are. Without a `controls.cfg` the game plays exactly as before.
- GoldenEye 007: the weapons and gadgets list on the watch no longer races past. The d-pad reached the watch as a stick
  pushed all the way, and the game moves the list one item every frame for a stick pushed that far (on the N64 too).
  On the watch the d-pad is now the N64's d-pad: one item a press, and holding it steps on at the game's own slow
  repeat. The front-end menus keep the d-pad as a stick.
- Paper Mario: no more crash after a battle in places with ambient sounds (Gusty Gulch, [issue #3](https://github.com/mr-finster/miyoo64/issues/3)).
  The ambient sound player kept its voice state in the N64's byte order on the Mini, so restoring the voices after the
  battle read garbage. A music program change now also sets the reverb it was meant to (it set the tune instead).
- Paper Mario: the light circle in dark rooms and the screen wipes (the Mario head, the star) sit where they should;
  a negative position was clamped to 0 on the Mini instead of wrapping as on the N64, which pinned them to the
  top-left corner.
- Diddy Kong Racing: the world shading settings no longer overwrite two neighbouring variables at boot (a 48-byte
  write into a 4-byte slot on the Mini).
- Save states (RESUME GAME) from 1.3.x may not load in the rebuilt games: they are kept as `.rejected`. In-game saves
  carry over.

## 1.3.2 (Majora's Mask 1.0.5 beta)

- Majora's Mask: no more slow motion on the Mini Plus and the Mini Flip. The game waits for each frame to be shown, so
  frame pacing (since 1.0.0) that held frames too long slowed the whole game; the likely cause is a screen driver
  whose vsync wait lasts longer than one refresh, taken for the refresh itself. The vsync wait now counts only if it
  measures one refresh of a 50-70 Hz panel three times in a row, and a guard turns the pacing off for the session if it
  ever holds frames well under the game's rate (`pace: off` in `data/console.log`). `MM_PACE=0` in `launch.sh` is no
  longer needed.

## 1.3.1 (Majora's Mask 1.0.4 beta)

- Majora's Mask: voices are back (Link's and Deku Link's shouts, the townspeople, the Gorman brothers' laugh, Anju)
  and so are drums (the Bremen Mask march, drum parts in the music). The sound code refused every drum and every
  sound effect of the instrument banks as "not loaded yet" because of how memory is laid out on the handheld.
- Majora's Mask: no more extra eyes on the Keaton Mask and Deku Link; mirrored textures clamped at their edge drew a
  mirrored copy past it.

## 1.3.0 (all twelve games rebuilt)

Every game is rebuilt: Majora's Mask 1.0.3, Harvest Moon 64 1.0.1, Perfect Dark 1.0.5, Ocarina of Time 1.1.5, and
1.1.4 for the other eight.

- All twelve games: your ROM can go anywhere on the SD card, under any name. Each game looks in its own folder
  (`App/<Game>/`) first, then in `Roms/` and its folders, then anywhere on the card up to two folders deep. Any .z64,
  .v64 or .n64 dump in any byte order (and .bin/.rom where a game took them before). Each candidate's header and
  SHA-1 are checked; a wrong version, another game's ROM or a damaged dump is passed over and the search goes on, and
  a game's own data files are never taken for a ROM. The path that worked is remembered (`data/rom_path.txt`). With
  no ROM on the card, the screen says so and where to put it. The same search code in every game
  (`miyoo_romfind.h`).
- Harvest Moon 64: a data file left by an older test build (`data/hm64-pack.bin`) could be taken for the ROM and
  stop the first start; the game's own files are now never candidates.
- The eleven games other than Majora's Mask: the renderer handles the RSP's edge cases as the RSP does (Majora's Mask
  had these in 1.0.1 and 1.0.2): a matrix pop never removes the last matrix; display-list calls nest at most 10 deep
  (F3D/F3DEX) or 18 (F3DEX2); the light count, triangle indices, vertex loads and texture loads stay within their
  buffers and TMEM. The picture is unchanged (the same frames as 1.2.2 under test).
- The ten games other than Majora's Mask and Harvest Moon 64: on a Mini v4 / Flip (752x560) the in-game MENU fills
  the screen (the last game frame, dimmed, behind the menu box) instead of a 640x480 box on black. 640x480 unchanged.
- Each game honours its own `<GAME>_ROTATE=0` (MinUI), checked in all twelve executables.
- Majora's Mask: on the Mini Plus the data pack is now read ahead at every start (1.0.1 and 1.0.2 asked the kernel
  with a call the Plus's kernel doesn't have, so nothing was read ahead there); scenes and sounds load without
  waiting on the SD card. The opening and Clock Town were checked against an N64 recording again:
  no sound effect missing.
- Save states (RESUME GAME) from 1.2.x do not load in the rebuilt games: they are kept as `.rejected`. In-game saves
  carry over.

## 1.2.2 (Majora's Mask 1.0.2 beta)

A Majora's Mask fix; the other eleven games are exactly the 1.2.1 zips.

- Majora's Mask: sound effects that were missing or barely audible now play: the fairies' whoosh at the start,
  Skull Kid's noises and others. Their volume envelopes sit in the sound-effect sequence's own data, which the
  game reads in the N64's byte order; the port read them in the Mini's, so the sound rose far too slowly.
- Majora's Mask: the renderer now copes with what the N64's graphics chip shrugs off instead of crashing: vertex,
  display list, matrix and texture addresses outside the game's memory, vertex indices past the buffer,
  display lists nested deeper than the N64 allows, and a data read with a broken size.
- Save states and the auto save from 1.0.1, 1.0.0 and the test builds load; the game data is not built again.

## 1.2.1 (Majora's Mask 1.0.1 beta)

A Majora's Mask hotfix; the other eleven games are exactly the 1.2.0 zips.

- Majora's Mask: no more crash in the Astral Observatory. The room with the telescope ended one matrix pop below the
  bottom of the renderer's matrix stack; the next matrix was then written over the renderer's own state, and the
  next textured triangle crashed. The RSP never pops its last matrix, and now neither does the port.
- Majora's Mask: the first session after the game data is built runs like any later one. The game now starts again
  in a fresh process once the build is done (the ROM's cached pages dropped), and every session asks the kernel to
  read the whole data pack ahead, instead of loading it from the SD card one small page at a time as each scene,
  object and sound bank is first used. Before, the first minutes (the opening cutscenes) could run slowly, with the
  sound out of step or missing, on a Mini Plus.
- Save states and the auto save from 1.0.0 and the test builds load in 1.0.1; the game data is not rebuilt.

## 1.2.0 (Majora's Mask 1.0.0 beta, Harvest Moon 64 1.0.0)

Two new games: The Legend of Zelda: Majora's Mask (USA ROM), version 1.0.0, a beta, and Harvest Moon 64 (USA ROM),
version 1.0.0. The other ten games are exactly the 1.1.4 zips (nothing changed, RESUME GAME carries over). Perfect
Dark stays 1.0.4.

- Majora's Mask: the whole game, built from the [zeldaret/mm](https://github.com/zeldaret/mm) decompilation on the
  Ocarina of Time port's renderer and audio. Save states, the game menu, the auto save on power-off and before
  sleep, and the Mini v4 / Flip full screen, as in the other games. 20 fps, the N64's own rate.
- Compared scene by scene against an N64 renderer (angrylion): Clock Town by day, by night, on the second day and
  in the final hours, the four regions and their temples, the bosses' rooms, the pause screens, the Song of Time,
  the transformations.
- The first start builds the game data (about 49 MB) from your ROM, once; put it in `App/MajorasMask/` as
  `rom.z64`, or anywhere on the card ([README](majoras-mask/README.md#your-rom)).
- Known issues: the Astral Observatory's tunnel is drawn about twice as bright as on the N64; the picture is a
  little sharper than the N64's (no copy of the N64's video filter, as in the other games; snow and ice show it
  most); a faint second image of Link in close-ups of the Giants' Chamber cutscenes.
- Harvest Moon 64: the whole game, built from the
  [harvestwhisperer/hm64-decomp](https://github.com/harvestwhisperer/hm64-decomp) decompilation on the Paper Mario
  port's renderer and Miyoo kit. Save states, the game menu, the auto save on power-off and before sleep, and the
  Mini v4 / Flip full screen, as in the other games. The diary saves go to `App/HarvestMoon64/data/hm64.sram`.
- Compared scene by scene against two N64 renderers (angrylion and rice): the farm through the seasons, the village,
  the shops and houses, the mountain and the beach, festivals and the menus; four in-game days played through with
  diary saves, save states and the auto save.
- The first start builds the game data (16 MB) from your ROM, once; put it in `App/HarvestMoon64/` as `rom.z64`, or
  anywhere on the card ([README](harvest-moon-64/README.md#your-rom)).
- Known issues: textures are drawn sharp (the N64 smooths them); diary saves from N64 emulators don't load.

## 1.1.4 (Perfect Dark 1.0.4)

A hotfix for Ocarina of Time; the other nine games are exactly the 1.1.3 zips.

- Ocarina of Time: the diving game Zora (Silver Scale) now comes back every time you visit Zora's Domain. Before,
  he was only there on your first visit after starting the game, so if you left without the Silver Scale you
  could not win it until you quit and restarted.
- Ocarina of Time: when the Ganon's Tower escape timer runs out, you are sent back to the start of the escape
  every time, as on the N64 (before: only the first time after starting the game).
- Ocarina of Time: more of the same kind. On the N64, each character's or object's code and data are loaded
  fresh when it appears; the port keeps them all in memory, so some of them remembered things from an earlier
  visit (counters, "already done" flags). They now start fresh where the N64's would, which also fixes the
  Arwing (a cheat-only character) crashing the game when shot down. `OOT_OVLRESET=0` in launch.sh turns it off.
- Ocarina of Time is a new build, so a RESUME GAME auto save from 1.1.3 is not offered after the update (it is
  kept as `state_quick.sav.rejected`). Your in-game saves are kept.

## 1.1.3 (Perfect Dark 1.0.4)

- All ten games, Mini v4 and Mini Flip on Onion: a game started from the GameSwitcher (the recent games list)
  now fills the 752x560 screen, as it does from Ports or Apps. Before, it ran in a small 640x480 picture. Onion
  sets the screen to 752x560 only for a game that says it supports it, and puts it back to 640x480 after every
  game; the zips now carry Onion's two markers (`App/<Game>/full_resolution`, and `FullResolution=1` in the
  Ports shortcut). Nothing changes on a Mini or Mini Plus (640x480 screen).
- All ten games: on a 752x560 Mini, `data/launch.log` notes the screen mode the game found at start.
- The game builds are unchanged from 1.1.2 (the same binaries, so RESUME GAME carries over from 1.1.2); only the
  packaging changed (the markers above, the Ports shortcut and `launch.sh`).

## 1.1.2 (Perfect Dark 1.0.3)

- All ten games: the auto save is written when the Mini goes to sleep (a POWER press, or 50 s with no
  button, before Onion's idle sleep). If the Mini then powers itself off while asleep, RESUME GAME at the next
  start puts you back where you were, even when Onion's power-off is too quick for the exit save. How it works:
  [Sleep and wake](docs/SLEEP-AND-WAKE.md#the-sleep-save-112). `<GAME>_SLEEPSAVE=0` in launch.sh turns it off.
- GoldenEye 007 and Perfect Dark: a power-off with the MENU open (or at the RESUME GAME prompt) now saves the
  auto save, as in the other games.
- Perfect Dark: the game save (`eeprom.bin`) is written safely (a new file, synced, then renamed), so a
  power-off during a save can no longer empty it or roll it back. RESUME GAME is offered every time: about half
  the starts used to throw the auto save away as "from another build".
- All ten games: an auto save that doesn't match the game is no longer deleted. It is kept as
  `state_quick.sav.rejected`, and `console.log` says why.
- Super Smash Bros.: a save from an emulator or a flash cart (`.sra`, `.srm`, `.sav`, any byte order) dropped
  into `App/SuperSmashBros/data` is imported at the next start; the old save is kept as a backup. Before, the
  game always started fresh. How: [Bringing a save](super-smash-bros/README_MIYOO.md#bringing-a-save-from-an-emulator-or-a-flash-cart).
- Ocarina of Time and GoldenEye 007: the first-start screen fills the Mini Flip / Mini v4 screen instead of
  showing squashed.
- Mario Kart 64: 1.1.2 on the first line of `console.log`.

## 1.1.1 (Perfect Dark 1.0.2)

- All ten games: no more slowdown and choppy sound after the Mini sleeps and wakes. Onion's sleep left the CPU
  at 400 MHz on wake, so the game ran at a third of its speed until it was restarted. Each game now puts its
  clock back within a second of waking and logs one `wake:` line. How it works:
  [Sleep and wake](docs/SLEEP-AND-WAKE.md).
- Mario Kart 64 and Diddy Kong Racing: the stall watchdog no longer takes a sleep for a stall (it reported
  one on every wake, and could unpin the game's threads after a long sleep).
- Mario Kart 64: the version is on the first line of `console.log`.

## 1.1.0

- Perfect Dark is out: the full solo campaign, save states and resume, GoldenEye-style controls
  (Perfect Dark (USA) Rev 1). Later in the same release, Perfect Dark 1.0.1 takes the ROM in any byte order
  and finds it anywhere on the card, checked by SHA-1, with errors shown on screen.
- Every game fills the whole screen on the Mini v4 and Mini Flip (752x560), and the black border some
  Mini v4 players saw on and off is gone. A regular Mini or Mini Plus is unchanged. `<GAME>_FLIPFILL=0`
  in the game's launch.sh brings back the 640x480 picture.
- Fixes checked against a real N64:
  - Paper Mario: the glows (Star Rod, Kammy's orb, lightning), a white glow cloud for the Star Spirits,
    no white box on Bowser in the intro.
  - F-Zero X: machine decals, the attack rim, the static fade into a race and explosion debris.
  - Star Fox 64: space and fades in the N64's dark grey instead of pure black.
  - GoldenEye 007: soft shadow ovals on the Runway snow.

## 1.0.2

- GoldenEye 007: smoother and faster, a frame whenever one is ready, with motion following the real frame
  time (Dam: from 30 to about 36-50 fps).
- Diddy Kong Racing: a steady 30 fps instead of jumps to 60 in light scenes.

## 1.0.1

- All games: frames on time. A short sleep on the Mini lasts a whole 10 ms tick, so the last 12 ms of each
  frame are now waited out on the clock.
- GoldenEye 007: an optional real-time motion step (`fracstep=1`).

## 1.0

- First release: Mario Kart 64, Diddy Kong Racing, Ocarina of Time, GoldenEye 007, F-Zero X, Star Fox 64,
  Paper Mario, Super Smash Bros. and Super Mario 64.

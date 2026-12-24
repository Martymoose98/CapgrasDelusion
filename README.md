# CapgrasDelusion

A C++ reconstruction of **NieR Replicant ver.1.22474487139** (Toylogic / Square Enix, PC, 2021) that runs on your own copy of the
game, and the notes behind it: how its engine, renderer, start-up and file formats work, with tools that open its archives.

> *Capgras delusion: the belief that someone has been replaced by an identical double.*

**Status: the beginning of the story can be played.** "New Game" leads from the main menu through the opening scene into the first map and
its first fights, up to the first boss and past it. The maps run by the game's own scripts: you walk from one to the next, talk to people,
buy things, have your weapons made better, travel, save and continue. The story can't be played through yet: most magic, most enemies, all
bosses after the first temple and most scenes are missing. Every picture, text, mesh and sound comes out of your copy of the game, through the
rebuilt engine.

**Made with AI, checked against the game.** Most of the code is written by Claude (Anthropic), by strict rules, and compared with the original
program wherever that can be done: motions bone by bone, damage number by number, the save file byte for byte. What does not work yet is in
the table below.

<a href="https://martymoose98.github.io/CapgrasDelusion/">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/work_orders_dark.svg">
    <img src="docs/work_orders_light.svg" alt="Work orders: how much of the game's code is rebuilt, and what is being worked on">
  </picture>
</a>

| Works | Not yet |
|---|---|
| start-up, boot scene, archives, resource loader | |
| logos, "press any button", main menu, difficulty, questions and messages, in nine languages; the attract movie, and the films of the story | - |
| the save file, byte for byte as the game writes it: saving at the mail boxes and "Continue"; ours go into a folder of their own, and the game's is only read | the settings alone, files of earlier versions |
| the UI system: compositions, animation, sprites, texts | the UI's text effects and masks |
| effects and music with reverbs, equalisers and limits, the game's own way from one piece to the next, your volume settings; lines that people say while the game goes on, with voice and subtitle | |
| the menu's 3D scene, with the same renderer as the maps | |
| every map with the game's own shaders: meshes, materials, water and glass, lamps, sun and shadows, fog, light in the air, dark corners, mirrored light, bloom, colour curves, depth of field, shafts of light, an exposure that follows the picture, the light that surfaces pass on to each other and to characters, the sky, flames, spray and dust | |
| how a map sounds from where the camera is: music, birds, fires, water, winds, with distance and direction; steps, by the ground they fall on; blows, and what they meet | |
| "New Game", by the game's own scripts: from the title over the player's name into the first map of the story; saving at the mail boxes, "Continue", and the menu when the player has died; travelling by the places on the map; a choice of chapters (ours); the credits | the endings |
| the home menu and the book, with things, weapons, words, maps, quests and notes: healing, changing the weapon, words and magic; the small map and the large one; shops and the smith; the options, with buttons and keys of your own | the greeting in the options |
| talking to people, with voices, choices and what follows from them; information windows, captions; the marks over whatever can be used, and which button does what there; people who notice the player, turn to them and move their lips; towns whose people stay, wander and walk their ways | |
| the scripts of all 94 maps run until the map is set up, call for call as in the game's own Lua; they take the player from map to map, bring people, animals, groups of enemies, things, doors and blocks that can be pushed and pulled into them, and take life from the player who falls | what animals and enemies do by themselves, most fights, quests, most scenes of the story |
| characters and their motions, compared with the game bone by bone; hair, cloth and belts that swing, also in the wind; the weapon on the back and in the hand, the book that flies along; Kaine goes along, over walls and round them; the player walks, runs, dashes, dodges, guards, climbs ladders, opens doors, turns round, jumps, falls and strikes by the game's own numbers and lists, with the game's camera behind; the dark blast, the dark lance and the dark hand | the other magic |
| the first fights, with large and small shades that strike back, the first boss and those of the first temple, crates that break and what is in them, blood and footprints on the ground, and the game over; Kaine, who goes with the player; the cats, dogs, pigs, sheep, goats, lizards, mice and eagles | all other enemies and animals, companions who fight |
| keyboard, mouse, XInput pads, which shake | pads that only DirectInput knows |

**There are no game files in this repository** (the few pictures in the [journal](docs/journal.md) are screenshots of this program). You need your own copy of the game, and the programs only read it.

## What we know so far

- The game runs on **libtp**, Toylogic's own engine, with Cavia's 2010 NieR code still running on top of it.
- One modern actor class uses the new framework. The other **141** are Cavia's.
- The renderer is **deferred**: 39 pass objects in 21 submission entries, recorded on several threads.
- Its graphics layer is shaped like Direct3D 12 but replays everything on **Direct3D 11**.
- All **19,162** resource packs of the base game open with the readers here, and all 18,220 textures have a known format.
- The menus are animated compositions of layers, in the manner of After Effects, drawn by a system called **tanda**.
- Sound is **Wwise 2019.2**. One switch object holds all of the game's music, and an event only tells it where the game stands.
- The main menu changes with the endings you have seen: a new player gets black and silence, the last two endings a 3D scene.

| Read this | For |
|---|---|
| [Work orders](https://martymoose98.github.io/CapgrasDelusion/) | how far it has come, part by part, what is in work, and what is still open |
| [docs/journal.md](docs/journal.md) | what works, with pictures, in the order in which it began to |
| [docs/engine_comparison.md](docs/engine_comparison.md) | Replicant's engine beside NieR:Automata's: what is shared (very little) and what is not |
| [docs/renderer.md](docs/renderer.md) | a frame from start to finish: threads, pass order, what each pass reads, dynamic resolution, materials, what each pass costs the GPU |
| [docs/game_flow.md](docs/game_flow.md) | the way from the title into the game, from map to map and back |
| [docs/startup_and_entities.md](docs/startup_and_entities.md) | from `WinMain` to the first frame, the two entity systems, middleware versions |
| [docs/title_scene.md](docs/title_scene.md) | the main menu's 3D scene: when it is shown, its level, lights and camera |
| [docs/title_screen.md](docs/title_screen.md) | the logos and the main menu, step by step |
| [docs/formats/archives.md](docs/formats/archives.md) | `info.arc` and the zstd `.arc` archives |
| [docs/formats/pack_bxon.md](docs/formats/pack_bxon.md) | PACK containers and BXON documents |
| [docs/atlas.md](docs/atlas.md) | what the 43,183 functions of the program belong to, and how much of each part is rebuilt |
| [docs/formats/levels.md](docs/formats/levels.md) | levels, how a map is loaded, and what it takes to draw one |
| [docs/formats/level_cameras.md](docs/formats/level_cameras.md) | the camera rows of every map |
| [docs/formats/camera_shake.md](docs/formats/camera_shake.md) | how the camera shakes |
| [docs/formats/effects.md](docs/formats/effects.md) | `.efd` effects: emitters, particles, and what the levels use of them |
| [docs/formats/stage_environment.md](docs/formats/stage_environment.md) | sun, shadows, fog and exposure of every map and its areas |
| [docs/formats/kpk.md](docs/formats/kpk.md) | the packages of the older engine: models, motions, collision, scripts |
| [docs/formats/collision.md](docs/formats/collision.md) | collision, the older engine's: the files and how the game asks what is in the way |
| [docs/formats/actions.md](docs/formats/actions.md) | what characters do: lists of commands that play motions and wait for them |
| [docs/formats/combat.md](docs/formats/combat.md) | fighting: how a blow becomes a hit and a hit damage, the enemies counted, the plan |
| [docs/formats/scripts.md](docs/formats/scripts.md) | the scripts: which Lua, how a map's script runs, what it waits for, how much there is |
| [docs/formats/script_tables.md](docs/formats/script_tables.md) | the tables that come with the scripts: points, entrances, places, people, enemies |
| [docs/formats/motion.md](docs/formats/motion.md) | skeletons and motions, and how they are played |
| [docs/formats/swinging_bones.md](docs/formats/swinging_bones.md) | hair, cloth, belts and tails: what swings, and how |
| [docs/formats/textures.md](docs/formats/textures.md) | `.rtex` textures and their DDS conversion |
| [docs/formats/tanda.md](docs/formats/tanda.md) | `.tanda` compositions, the user interface |
| [docs/formats/save_data.md](docs/formats/save_data.md) | the save file |
| [docs/formats/meshes_materials.md](docs/formats/meshes_materials.md) | `.rmesh` meshes and materials |
| [docs/formats/asset_catalogue.md](docs/formats/asset_catalogue.md) | every file type in the game, with counts |
| [docs/formats/sound_banks.md](docs/formats/sound_banks.md) | sound packages, banks, sound in space and Wwise's Vorbis |
| [docs/companions.md](docs/companions.md) | what goes with the player: the weapon on the back and in the hand, a head that looks about, the book that flies along, and Kaine |
| [docs/sound_in_maps.md](docs/sound_in_maps.md) | what a map asks the sound engine for, and from where it is heard |
| [docs/formats/global_illumination.md](docs/formats/global_illumination.md) | Enlighten's systems and probe sets, lightmap UVs, albedo; how lightmaps and probes are solved |
| [docs/gauges.md](docs/gauges.md) | the bars for life and magic: their picture, what they show and how they move |
| [docs/formats/event_scenes.md](docs/formats/event_scenes.md) | the scenes of the story: how many, their files, the clock they run by, how far they can be seen, and the viewer |
| [docs/formats/path_scenes.md](docs/formats/path_scenes.md) | the small scenes in a running map: ways for the camera, the player and others |
| [docs/magic.md](docs/magic.md) | the magic of the book: which there are, how bullets are made, and magic power |
| [docs/menus.md](docs/menus.md) | the menus by number, the home menu, and the table of things that the player can have |
| [docs/formats/messages.md](docs/formats/messages.md) | talks, radio, information windows and captions: how much there is, the files of their texts, and how each of them goes |
| [docs/formats/audio_movies_text.md](docs/formats/audio_movies_text.md) | sound, movies and text |

## Building

Windows, Visual Studio 2026 with the C++ workload, and CMake 4.2 or newer. The first configure downloads two libraries that the game uses
as well, from their makers: zstd 1.3.8, by Yann Collet and Facebook, and Lua 5.0.2, by Tecgraf, PUC-Rio. Each has its own licence; the
texts come with the downloads. One file of Lua is changed in the build folder, the way the game has it changed: the loader of compiled
scripts reads the sizes in them from 4 bytes, not 8.

```
cmake --preset vs2026
cmake --build --preset release
ctest --preset release
```

The first line writes `build/CapgrasDelusion.slnx`, which opens in Visual Studio. Add
`"-DCAPGRAS_GAME_PROGRAM=<the game's .exe>"` to it and your build of `capgras` gets the game's icon, taken from your copy. Keep such a
build to yourself.

The game's folder, as the programs want it, is the one with the game's `.exe` and `data` in it.

## Using it

### `capgras`, the game's own program in the making

After the build it is `build/Release/capgras.exe`. The examples leave the folder out: write the whole path, or go there first.

It plays the start-up logos and comes to the main menu, and "New Game" begins the story from there; any button skips a logo.
`--start menu` goes straight to the menu, and `--language` takes another one than your save or Windows has (jp, en, fr, de, it, es, cs,
ct, kr):

```
capgras --game "<game folder>"
capgras --game "<game folder>" --start menu --language jp
```

| In the menus | Keyboard | Pad | Mouse |
|---|---|---|---|
| choose | the arrows, W, A, S and D | D-pad, left stick | point at it |
| decide | Enter | A | left button |
| back | Escape | B | right button |

| In the game | Keyboard | Pad | Mouse |
|---|---|---|---|
| walk | W, A, S and D; Alt slowly | left stick | |
| look | the arrows | right stick | move it |
| jump, once more in the air | space bar | A | |
| strike, light and heavy | | X and Y | left and right button |
| lock on to an enemy, and let go of it; held, the view goes behind the player | End | press the right stick | middle button (ours) |
| talk, open, take | F | B | |
| the home menu: things, weapons, healing | P | Start | |
| the large map | M | Back | |
| play Kaine instead, and back again, when she is there (ours) | G | press the left stick | |
| writes into the log where the player stands (ours, for reporting faults) | F9 | | |
| the parts of the picture, one by one, and the finished one (ours) | F1 to F7, F8 | | |

If you have played the game on this PC, the title takes the language, the buttons, the keys and the endings from your save. The game's own
save file is only read, never written, and `--save none` leaves it alone. What you save here goes into a folder of this program's own,
`CapgrasDelusion\save` in your local data, or into `--save-folder`.

**Chapters**, which the game itself does not have: the title's menu has an entry of ours, with a list of the parts of the story, most of
them by titles that stand in the game's own files.
The game begins there with what a player has by then. For the tasks that have no fixed order it also asks which are done, and allows only
what the game does.

**Kaine can be played**, which the game itself allows nowhere in these maps: G or the left stick changes over to her as soon as she goes
along, and back; both can be changed in the options, under "Controls". Whoever is not played follows and, if it is the player, fights by
himself. For scenes, talks and doors the player is back at once, and after them she takes over again.

**The scenes of the story** can be looked at one by one, which the game itself has nothing for. `--scenes` lists all that the archives
have, with the map and the length of each and what is still missing in it; typing filters the list, and Enter plays the chosen one in its
map, with sound, voices and captions:

```
capgras --game "<game folder>" --scenes
capgras --game "<game folder>" --scenes EID_0050_a0010
```

| While a scene plays | Keyboard | Pad |
|---|---|---|
| hold it, and go on | space bar | A |
| 5 seconds back or on | Left, Right | D-pad |
| a cut back or on | Down, Up | D-pad |
| from its beginning | R | Y |
| a camera that flies, also while the scene is held | F; then W, A, S, D, Q and E for down and up, the mouse, Shift | X; then sticks, triggers |
| ... zoom, and level it | the wheel, C | -, press the left stick |
| captions on or off | T | LB |
| hide this line of keys | H | RB |
| back to the list | Escape | B |

A new player's menu is on black and has no music, as in the game. `--ending a` to `--ending e` show it as a save sees it that has
reached that ending: A, B, C and E have their music, and D and E a 3D scene behind the menu
([docs/title_scene.md](docs/title_scene.md)).

It also shows textures: those the boot has loaded, or those of any PACK. The arrows choose one, Enter shows it alone or all of them,
Escape closes the window:

```
capgras --game "<game folder>" --textures
capgras --game "<game folder>" --texture chara/boss/tkh/tkh020/tex_tkh020
```

And it shows a map by itself, with its lamps, its sky, its sun and their shadows, but nobody in it. W, A, S, D and the arrows or a pad
fly through it, Page Up and Page Down lift the camera, Shift is faster; 1 to 6 show the parts of the G-buffer, 8 the finished picture,
with which it begins, 0 a lamp of ours:

```
capgras --game "<game folder>" --view a_mount_field_01 --camera 60,45,120,60,-15 --stage 36 --ev 13.5
```

With `--entrance` you walk through that map, from the point where the game lets the player in, 1 in most of them: W, A, S, D or the left
stick walk, Alt slowly, the space bar or A jumps, once more in the air, and the mouse, the arrows or the right stick turn the camera.
`--auto-dash` is the game's option that makes a dash of a long run.

```
capgras --game "<game folder>" --view a_center_village_01 --entrance 1
```

With `--scripts` as well the map is brought by its own script, with the people and things in it, and the game goes from map to map:
through the ways out, or with F or B at a door. `--place` puts the player somewhere else as soon as the script is ready, here in front
of the way out:

```
capgras --game "<game folder>" --view a_desert_field_02 --entrance 1 --scripts
capgras --game "<game folder>" --view a_center_village_01 --entrance 1 --scripts --place -2,,-110
```

Or a character with its motions, all of it in the picture; the space bar goes on to the next motion. With `--view` it stands in the map,
at `--place`:

```
capgras --game "<game folder>" --model snow/chara/nier010
capgras --game "<game folder>" --model snow/chara/cat010
```

`--effect` starts one of the game's effects at `--place`, by its number or its name, and again whenever it is over:

```
capgras --game "<game folder>" --view a_mount_field_01 --camera -29,72,-49 --effect 173 --place -29,71,-56
```

Or it loads maps, one after the other, and says what is in them:

```
capgras --game "<game folder>" --map a_mount_field_01,a_desert_field_02
```

What it reaches and does not have yet, it says once: `not built yet: <address in the game> <what>`. `capgras --help` lists the options
for tests.

### `capgras_files`, the file tool

```
capgras_files list    "<game folder>" "chara/boss/*"
capgras_files info    "<game folder>" chara/boss/tkh/tkh020/tex_tkh020
capgras_files extract "<game folder>" chara/boss/tkh/tkh020/tex_tkh020 tex_tkh020.pack
capgras_files levels  "<game folder>"
capgras_files materials "<game folder>"
capgras_files scripts "<game folder>"
capgras_files verify  "<game folder>"
```

`levels` reads the 69 levels, counts what stands in them and looks for everything they name.

`scripts` runs the scripts of all 94 maps until their map would be set up, and says which of their commands are not built yet. With
`--walk` it goes to every place of every map and lists the 115 ways that lead to another one.

`verify` opens every file and counts what is in them: 19,162 files and 107,735 entries in the base game, 473 files in the DLC. It
unpacks only the part that holds the tables and documents. With `--full` it unpacks every byte, which takes as long as reading the
whole game from the disk.

### What is where

| Folder | What it holds |
|---|---|
| `src/libtp/` | the engine's code, rebuilt; the folders follow its namespaces |
| `src/game/` | the game's own classes |
| `src/wwise/` | the sound engine the game licenses, rebuilt from the game's own program |
| `src/enlighten/` | the global illumination the game licenses, rebuilt the same way: it solves lightmaps and probes while the game runs |
| `src/capgras/` | our own helpers |
| `programs/capgras/` | the game's program |
| `programs/capgras_files/` | the file tool |
| `programs/icon_from_game/` | takes the icon out of the game's program when you build |
| `tests/` | checks that need no game files |

## Tools

Python 3. The archive tools need zstd: Python 3.14 has it built in, older versions need `pip install zstandard`.
`fp_rounding_scan.py` and `function_match.py` need `pip install capstone`.

```
python tools/replicant_arc.py stats    "<game folder>"
python tools/replicant_arc.py list     "<game folder>" "chara/boss/*"
python tools/replicant_arc.py extract  "<game folder>" out "chara/boss/tkh/tkh020/*"
python tools/replicant_pack.py info    out/chara/boss/tkh/tkh020/tex_tkh020.pack
python tools/replicant_pack.py extract out/chara/boss/tkh/tkh020/tex_tkh020.pack textures
python tools/replicant_movie.py        "<game folder>/data/movie" movies
```

| Tool | What it does |
|---|---|
| `replicant_arc.py` | lists and extracts the game's archives |
| `replicant_pack.py` | opens a PACK, writes its textures as `.dds`, counts every file type in the game |
| `replicant_movie.py` | turns the movie files into playable `.wmv` |
| `replicant_fmt.py` | the readers the others share |
| `rtti_names.py`, `rtti_vtables.py` | class names and virtual tables of any MSVC x64 program |
| `middleware_versions.py` | the middleware version strings a program carries |
| `function_match.py` | counts the functions two programs share |
| `work_orders.py` | brings the page of the work orders and its cards up to date |
| `fp_rounding_scan.py` | finds code that depends on the floating-point rounding mode |

## How to read the notes

Every claim carries a tag:

- **measured**: a tool counted it, so you can run it again;
- **read**: seen in the disassembly or decompiler output, usually with the address;
- **inferred**: a reading of names or structure that nothing has confirmed yet.

Each document ends with what is still unknown, or says in its status line how complete it is.

Addresses are for one build of the PC executable, linked on 2021-06-02, with image base `0x140000000`. Expect different
addresses in other copies of the game. Class names come from the program's own type information. Function names are ours
unless a string in the program gives them, and `_maybe` marks one we are not sure of.

## Other projects worth knowing

- [kaine](https://github.com/neptuwunium/kaine): a Replicant file library.
- [Replicant2Blender](https://github.com/WoefulWolf/Replicant2Blender): imports meshes into Blender.
- [NieR-Audio-Tools](https://github.com/NSACloud/NieR-Audio-Tools): audio for Replicant and Automata.
- [NieR-Text-Tool](https://github.com/lehieugch68/NieR-Text-Tool): edits the game's text.
- [Nier Together](https://github.com/CTRLDEVIL/nier-together): a mod that brings online co-op to Replicant and Automata.

## License

Licensed, not sold. You may read everything here and run the tools for your own private use. You may not redistribute,
modify or sell any of it. The full terms are in [LICENSE.txt](LICENSE.txt), written the way they wrote them in the
nineties. If you want to do more than that, open an issue and ask.

## Legal

This is an unofficial fan project. It is not affiliated with or endorsed by Square Enix, Toylogic, Cavia or
PlatinumGames. NieR and NieR Replicant are trademarks of Square Enix.

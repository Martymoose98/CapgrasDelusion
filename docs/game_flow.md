# From the title into the game and back

How sure each claim is and the naming rules: [README](../README.md#how-to-read-the-notes).
In C++: `src/game/RootScriptManager.h` (the two scripts above a map), `src/game/ScriptCommandsUpper.cpp` (their commands),
`src/game/GameMenus.h`, `src/game/LoadingScreen.h`.

## 1. Two scripts above the maps

The way through the game is itself written in Lua, in two small scripts beside those of the maps ([scripts.md](formats/scripts.md)).
`CScriptMan` runs the upper one, that one's command `_StartGame` runs the lower one, and that one's `_StartPhase` the script of a map. Each
waits in its command until the one below has ended (read).

**The upper script** is one loop over a number, which says what comes next (0x14484CF80, read):

| Number | What | Command | What it leaves behind |
|---|---|---|---|
| 1 | the title with the logos; so the game begins (0x140415CC0) | `_StartTitle(0)` | 4, 5, 3, by what the player chooses, else 2 |
| 2 | the title at "press any button" | `_StartTitle(1)` | the same |
| 8 | the title's menu | `_StartTitle(2)` | the same |
| 3 | the options | `_StartOption` | 2 |
| 4 | a new game: the player's name | `_StartInputPlayerName` | 6, or 2 if the player goes back |
| 5 | a new game's memory, then the menu with the save files | `_InitSaveData`, `_StartLoad` | 6 if one was loaded, else 2 |
| 6 | the game | `_StartGame` | what was asked for meanwhile, else 2 |
| 9 | the end of the loop | | |

Whoever sets the number while the game runs ends the game with it: that is how one gets back to the title (0x140707EF0, read). Other numbers
start the title. The title clears the memory of the game before, whatever the player chooses in it (0x1404F0EA4, 0x1404EF427, read). Two
arguments, which nothing that was read sets, would start one of two trial versions of 2010.

**The lower script** asks for the script of the next map, which stands in the save file's block ([save_data.md](formats/save_data.md)). If
there is none, a new game begins, and the first map of the story comes. When a map has ended it asks why (0x1407118F0, read): 2 is the next
map, 3 and 4 the same one again; it treats these two alike.

## 2. A change of map

What happens in which order (0x140414AE0, 0x140709BE0, 0x140415710, 0x140710980, read):

1. The script of the map names the next script and a point there, and runs no further.
2. The map goes, with all that belongs to it.
3. The loading screen comes. What is said over the radio is said to its end first.
4. The script of the new map is loaded and runs its `load`, which names the level.
5. The level comes, then the meshes, then the player at the point. Who that is, the script has written into the save file's block as a
   number: 0 `nierB`, 1 `nierT`, 2 `nierY`, 3 `nierF`, 4 `kaineE` (0x1403B0540, read). The first map's writes 1. A script whose name
   begins with X has `nierF`, whatever the number is.
6. The light between the surfaces gets six passes after its last change (0x14071A2F0, 0x1407202F8).
7. The loading screen goes, and only when it is gone does `start` run.

If there is no such script the game says so in a window and goes back to the title.

## 3. The loading screen

It has two pages (0x1400C5480, read), which take turns. After the title it is the second one's turn, so a new game begins with it:

- **Somebody who walks.** Yona, or later one of those who go with the player, and somebody else on the way to ending E. Three times in ten
  the character stands. Else it walks or runs for 3 to 50 seconds, stumbles, and goes on (0x1400C5960). Beside it are the words for "now
  loading" in the player's language, letter by letter, which move in one of three ways.
- **A page of a diary** with one of 72 texts. Which of them may come is in the save file: 23 of the old game and 49 of the new one
  (0x1400C4720). The lines are flat like all of the UI, and a camera that looks at them from a little above lays them on the page: it is
  1000 pixels away, sees one radian from top to bottom and leans by 10 degrees (0x140473A30, read).

One script, `B_CLIFF_VILLAGE_01`, asks for a page in a black book instead (`_RequestSeriousDiaryLoading`). The title's own screen shows
only a sign.

It is there for two seconds at least: one to fade in, by the picture's own marks, and one to fade out. A page of the diary stays for five,
or until a button is pressed once all is loaded. The bar knows nothing about the files: in every frame it has one chance in ten to grow by a
hundredth, up to 95 of them, and when the map is ready it is full at once. It does not move before the picture has faded in (0x1400C3CE0,
0x1400C5960, read).

The ground is black, or white if the fade before it was white. The picture is `ui/tanda/load/loading`; the characters are in `ui/system`,
whose documents lend their sprites to all others.

## 4. The name

A new game asks for the player's name (0x14047E750, 0x14047E8A0, read): an empty field with a count of its letters. A name may have ten of
them in the western languages and six in the others; the field itself takes twenty. What the game says to a decision:

- nothing written, or too much: so in a window, and back to the field;
- the name in the system data at 0x08: "for some reason" it cannot be used. That is probably the name of the save that was given up for
  ending D (inferred);
- else it asks whether the name is right, in other words if the letters of the UI lack one of it.

Escape asks whether to go back to the title. The name goes into the save file's block. The same screen also asks for new names of old save
files after a change of the language.

## 5. The mail boxes, saving and "Continue"

The PACK `snow/struct2bin/point_table` has a table of 51 places, `point_table.ctf`: a CTF of kind "g", version 102, with records of 160
bytes (measured). The object that has it is at 0x144360D70.

| Offset | Type | |
|---|---|---|
| 0x00 | i32 | number; the 18 mail boxes are 13001 to 13018 |
| 0x04 | u32 | 0: a mail box; 1 to 3: the menu for travelling; more: a list of places |
| 0x0C | i32 | text of its name; `<NAME>` in it stands for the player's |
| 0x10 | char[64] | the map |
| 0x50 | f32 × 4 | where the box is |
| 0x60 | f32 × 4 | where the player stands when the game goes on |
| 0x70 | f32 | the turn about the vertical axis, in degrees |

A place counts once the map's script has said so, with `_SetActiveWarpPoint` for both kinds. Then a mail box glows (effect 504), and the
player can use it from 1.2 m away and nearer, looking at it (0x1403B8640, read). That opens the menu of the save files: 0x1403B94C0, which
hands it to `CSaveDataMan`.

The menu (`SaveloadMenuRootSequence`, 0x1404BA850 for saving and 0x1404BA2C0 for loading, read) shows three files and begins at the newest.
It asks before it makes, replaces or loads one, shows what it does for at least 0.75 seconds, and stays open after saving. On the way to
ending E it shows three other files.

Apart from the mail boxes only the scripts of the endings offer to save (`_StartGameSave`, 12 calls in 7 scripts). Nothing was found that
saves without the player. `_BackupSaveData`, which most maps use, is a copy in memory for a restart of the map.

"Continue" loads a file and begins the game at its map. As the entrance is a mail box's number, the player stands before that box
(0x140414AE0, read).

## 6. When the player dies

The map's script decides what follows. Most of them ask for the function `LIB_GameOver` of the library when the player (number 5999) sends
the message 210. In a scene of the story it gives all life back and nothing else happens. Otherwise it fades out for five seconds, goes back
to the last copy of the progress (`_RestoreSaveData`), gives all life and magic back and opens the menu number 14 (`_StartGameOver`,
0x140708120, read).

`GameOverRootSequence` (0x1404534E0) has two buttons. "Continue" begins the same map again, "Exit" asks first and leads to the title. So
where the player goes on depends on when the script made its copy with `_BackupSaveData`: most maps do when they begin, the prologue also at
six points on its way, so that nobody has to fight all of it again.

## 7. Chapters

Ours: the game has no choice of a chapter. The title's menu has a fifth entry for it, between "Continue" and the options, and behind that a
list in the player's own language (`src/game/ChapterMenu.h`, `src/game/Chapters.h`). A chapter goes by the title that the game itself has
for that part of its story: `nier_text.txd` has them in front of the titles of the quests, and no use of their numbers was found in the
program or in the list of quests (the scripts were not searched). Which chapter one belongs to is inferred from the texts of the next
step. Where there is none, or it would tell too much, the chapter goes by the place to which it leads.

A chapter is a new game that begins further on: the block of the save file is filled as if somebody had played up to there, and then the
script above the maps goes on as after "Continue". The story keeps its place in flags that go up one after the other, and each map looks at
them when it begins. The developers did the same for their tests: many maps have functions, never called, that put on all flags from the
first to the one before the place to be tried (read). What else a player has by then comes from the functions that put on those flags, read one
by one: things, weapons, magic, keys, experience, further flags, the next step in the menu and its mark on the map.

Seven tasks of the second half have no fixed order. The scripts' library offers those whose conditions are met
(`LIB_EID3900_SELECTION_START`, read), so the list asks what is done before such a chapter and allows only what an order of the
game's own can lead to. Two of the conditions are inferred: one task follows another at once, without a choice between them, and one is
offered again only after a further task.

A guess is the strength: the experience is twice that which the story itself gives, for all that is beaten on the way, and nobody has bought
or improved anything. The name is that of the newest save file.

`--chapter 5` begins at the fifth without the title, `--chapter 21,15,16` at the 21st with the tasks of 15 and 16 done.

## 8. How far the rebuilt one is

Built: the two scripts run as they are, with the title, the difficulty, a new game, the maps one after the other, and the way back to the
title. The question for the name takes what is typed, also what Windows' own input methods write; the game's window for those and
Steam's keyboard for pads are not built. Saving at a mail box and "Continue" work, without the places for travelling and the save of
ending D. The loading screen always has Yona, whoever goes with the player, and not
the one that the new ending has for itself.

Checked by playing it with written-down keys (measured): from the title's menu over "New Game" and the difficulty into the first map of the
story, whose script runs; from there back to the title, by setting the number as the game's menus would; from the village into two of
the fields round it; at the village's mail box the game was saved, and "Continue" went on from there after a new start.

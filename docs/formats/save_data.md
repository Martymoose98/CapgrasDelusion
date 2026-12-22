# The save file: GAMEDATA

One file per player holds the settings and all save files of the PC version. Read from the PC executable on 2026-12-21 and 22. No real
save file was looked at. What this project writes was compared with what the game's own functions make of the same data, run in an
emulator: a new player's settings, a file with a save in it, and the way back; all bytes are the same (measured). How sure each claim is
and the naming rules: [README](../../README.md#how-to-read-the-notes).

In C++: `src/game/GameSaveDataManager.h`. **It never writes into a folder of the game**: ours go to `CapgrasDelusion\save` in the player's
local data, and the game's own file is only read, when there is none of ours yet.

## Where

`<documents>\My Games\NieR Replicant ver.1.22474487139\Steam\<Steam id>\GAMEDATA` (0x14007b740; the file is opened by 0x1407c5e40, on a
thread of its own). The class is `GameSaveDataManager`; `SystemTask` moves it on once a frame (0x14007bb40).

## Layout

295424 bytes, neither packed nor encrypted:

| Offset | Size | |
|---|---|---|
| 0 | 33112 | the system data: settings, endings, which save files there are |
| 33112 | 8 | filler |
| 33120 + 37472 n | 37472 | save file n, 0 to 6 |

A file of another size is taken for one of an earlier version and converted; the versions and their sizes are in a table at 0x140ee4970
(not followed). A newer one (the word at 104 above 10) is refused with a message.

## The system data

In memory at 0x1411fdf80. 0x1403b3030 makes a new one, 0x1403b3840 fills in the settings.

| Offset | Type | New | |
|---|---|---|---|
| 0x00 | u32 | 110 | version |
| 0x04 | u32 | 0 | flags: the endings that were reached ([title_scene.md](../title_scene.md), section 2) |
| 0x08 | char[32] | | a name that a new game may not take ([game_flow.md](../game_flow.md), section 4) |
| 0x28 | u32 | 1 | difficulty: 0 easy, 1 normal, 2 hard |
| 0x30 | u32 × 3 | 0 | clothes: of the player before and after the years between, and of Kaine (0x1403B04A0) |
| 0x64 | u8 | 1 | the player bleeds. No menu has it; ten places ask for it (0x1406C7B90 and others), and enemies bleed without asking |
| 0x68 | u32 | 10 | version of the layout |
| 0x6C | u8 | 0 | bit n: save file n is there |
| 0x70 | u32 | 0 | text language of the last save; 0 before the first |
| 0x74 | u32 | the system's | text language, 1 to 9 in the order of [title_screen.md](../title_screen.md), section 4 |
| 0x78 | u32 | 0 or 1 | language of the voices |
| 0x8C | u8 | 0 | 1: the pad counts while the window is not active |
| 0x8E | u8 | 1 | 1: A decides and B cancels; 0: the other way round |
| 0xF9 | u8 | 0 | dynamic resolution: the scene may be drawn at 0.75 to 1 of its size when the GPU does not keep up (0x1403b3e30) |
| 0x10C | i32 × 4 | 10 | volumes of music, effects, the system and voices, 0 to 10 (0x1403b3e30) |
| 0x121 | u8 | 0 | the player wants the music of NieR:Automata: scripts ask for it, and the title plays an ending's music |
| 0x125 | u8[15] | | the buttons of the pad for the same actions, by a number from 0 to 15 (0x1403b3360) |
| 0x134 | u8[15] | | the keys for the game's actions, by the engine's key numbers; the first two are jump and use (0x1403d1e10) |
| 0x143 | u8[11] | | the keys that stand for the sticks; the first four are forward, back, left, right |
| 0x153 | | | starts an area of 32768 bytes; the sizes of the parts of the file stand in it from 0x155 on |
| 0x8154 | u32 | | the sum of all bytes before it (0x1403b2d40) |

## The save files

- 0 to 2 are the three files of the menu. 3 to 5 are three more, which take their place on the way to ending E; while there is one, no
  new game can be started. 6 is a copy the game makes for itself: 0x1403bf700 fills it and strikes the first six from the list. That this
  is ending D, and what brings the others back, is inferred from the texts of the windows.
- The first word is the version, 200 or 132. The word at 37456 is the sum of the first 3104 bytes only (0x1403bbc50, 0x1403bd7b0): damage
  behind them goes unnoticed.

A save file is the memory in which the game works, written as it is: the block at 0x144374a20. The scripts' commands say what much of it
means (read); `src/game/GameSaveData.h` has all of it, with what a new game puts there (0x1403bc6f0, measured).

| Offset | Type | New | |
|---|---|---|---|
| 0x004 | char[32] | | the script of the map |
| 0x024 | i32 | 1 | the point where the player comes in |
| 0x028 | i32 | 0 | who the player is |
| 0x02C | char[32] | NIER | the player's name |
| 0x04C | i32 × 3 | 100 | life: of the player and two more |
| 0x058 | f32 × 3 | 0 | magic power |
| 0x064 | i32 × 3 | 0 | level, 0 for the first |
| 0x070 | i32 × 3 | 0 | experience |
| 0x088 | i32 | 0 | the weapon that is chosen |
| 0x08C | i32 × 4 | -1 | the one of each kind that was chosen last: swords, large swords, spears, and the first Nier's |
| 0x0A0 | i32 × 4 | 0, 3, 1, 2 | the magic on the four buttons |
| 0x0B0 | u8[12] | 0 | which magic is learned, by number |
| 0x0BC | i32 | 0 | money |
| 0x0C0 | u8[768] | 0 | how many of each item |
| 0x3C0 | u64 × 12 | 0 | which items were seen |
| 0x4A0 | f64 | 0 | seconds played |
| 0x4AC | i8[64] | -1, two 0 | the level of each weapon, -1 for one that is not there |
| 0x500 | u64 × 32 | 0 | flags of the story |
| 0x600 | u8[256] | 0 | counters of the story |
| 0x710 | f32 × 2 | 0 | the mark on the map |
| 0x810 | u32 | 1 | what may be shown while a map loads; more of it at 0x1248 |
| 0xB00 | u8 | 0 | the player has the book that speaks |
| 0xC30 | u64 × 32 | 0 | flags of the new version |
| 0xD30 | u8[256] | 0 | its counters |
| 0xE30 | i32 | 0 | 1 on the way to ending E, with items at 0xE44 and magic at 0x1144 and 0x1154 of its own |
| 0x117E | i16, u8 × 6 | 0xFF, 0 | when it was saved, in local time: year, month, day, hour, minute, second, day of the week |
| 0x9250 | u32 | | the checksum |

## Saving

0x1403be880 makes a save file out of the game as it stands, 0x1403bea20 then adds the sums up, and the whole file is written (read):

1. The player gets all life and magic power back.
2. The version becomes 200, the word at 0x24 the number of the mail box, and the date is set.
3. The block is copied into its place, field by field up to 0xC30, so that what lies between the fields is not taken along.
4. In the settings the file's bit is set, and for the first three files the language of the last save.
5. The sizes of the parts are written to 0x155, then the sums: of the settings, and of the first six files that are there.

Going back, 0x1403be800 takes only the first part of a file of version 132 and leaves the additions as a new game has them.

A file is saved at a mail box ([game_flow.md](../game_flow.md), section 5). Its number, 13001 to 13018, stands in the place of the entrance,
and with it the game knows where the player goes on.

## Open

- In a save file: quests, words, fishing, the garden, and what `GameSaveData.h` calls unread.
- The files of earlier versions.

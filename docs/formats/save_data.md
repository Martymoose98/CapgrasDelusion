# The save file: GAMEDATA

One file per player holds the settings and all save files of the PC version. Read from the PC executable on 2026-12-21, only as far as
the title screen needs it. No real save file was looked at; the sizes, the version and the checksums were checked by running the game's
own functions for them on files made for it. How sure each claim is and the naming rules:
[README](../../README.md#how-to-read-the-notes).

In C++: `src/game/GameSaveDataManager.h`. It only reads.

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
| 0x28 | u32 | 1 | difficulty: 0 easy, 1 normal, 2 hard |
| 0x68 | u32 | 10 | version of the layout |
| 0x6C | u8 | 0 | bit n: save file n is there |
| 0x70 | u32 | 0 | text language of the last save; 0 before the first |
| 0x74 | u32 | the system's | text language, 1 to 9 in the order of [title_screen.md](../title_screen.md), section 4 |
| 0x78 | u32 | 0 or 1 | language of the voices |
| 0x8C | u8 | 0 | 1: the pad counts while the window is not active |
| 0x8E | u8 | 1 | 1: A decides and B cancels; 0: the other way round |
| 0xF9 | u8 | 0 | dynamic resolution: the scene may be drawn at 0.75 to 1 of its size when the GPU does not keep up (0x1403b3e30) |
| 0x10C | i32 × 4 | 10 | volumes of music, effects, the system and voices, 0 to 10 (0x1403b3e30) |
| 0x121 | u8 | 0 | the title plays an ending's music |
| 0x134 | u8[15] | | the pad's buttons for the game's actions |
| 0x143 | u8[11] | | the keys for them, by the engine's key numbers; the first four are forward, back, left, right |
| 0x153 | | | starts an area of 32768 bytes; the sizes of the parts of the file stand in it from 0x155 on |
| 0x8154 | u32 | | the sum of all bytes before it (0x1403b2d40) |

## The save files

- 0 to 2 are the three files of the menu. 3 to 5 are three more, which take their place on the way to ending E; while there is one, no
  new game can be started. 6 is a copy the game makes for itself: 0x1403bf700 fills it and strikes the first six from the list. That this
  is ending D, and what brings the others back, is inferred from the texts of the windows.
- The first word is the version, 200 or 132. The word at 37456 is the sum of the first 3104 bytes only (0x1403bbc50, 0x1403bd7b0): damage
  behind them goes unnoticed. What is in the rest was not read.

## Open

- Everything in a save file but the version and the checksum.
- The files of earlier versions.

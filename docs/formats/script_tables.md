# Tables of the scripts (.settbll, .settbl, STBL)

In C++: `src/game/ScriptTable.h` (the file), `src/game/CScriptMan.h` (the tables of a map).
Status: **every one of the 531 sheets and 319,842 cells is read** (measured; 267 tables, of which 106 have no sheet); one array behind
the header is not understood. What the columns mean is known for the sheet `point` only. How sure each claim is:
[README](../../README.md#how-to-read-the-notes).

A script comes as `snow/script/<NAME>`, a `.pak` ([kpk.md](kpk.md)) with the Lua program, `<NAME>.settbll` and `<NAME>_CAMERA.settbll`;
either table may be missing. The package cuts names after 31 characters, and so does the game before it looks for them (0x140415150, read).
A few more tables belong to no map: people, enemies and what they leave behind.

## 1. The file

All numbers are 32 bits, little endian, and offsets count from the start of the table.

| Offset | What |
|---|---|
| +00 | `STBL` |
| +04 | 1 |
| +0C, +10 | how many records of 96 bytes, and where: behind this header. Not every table has any, and nothing that was read uses them |
| +1C, +20 | how many sheets, and where; +18 has the same offset once more |
| +24 | zeros up to +50 |

A sheet is 64 bytes: its name in 32, then its rows, its columns, the offset of its cells and zeros. The cells of a row stand side by side,
eight bytes each: what the cell is, and its value.

| Kind | Value |
|---|---|
| 0 | the cell is empty |
| 1 | a number |
| 2 | a float |
| 3 | the offset of a text, UTF-8 |

The game finds a sheet by its name (0x14042A9C0) and takes a cell's 32 bits as what it wants, a number (0x14042A820) or a float
(0x14042A7D0), without looking at the kind (read).

## 2. The sheets

Ten names in all (measured). Those of the maps: `point` in 157 tables, `enemy` in 154, `enemy_group` in 109, `npc_entry` in 85, and `npc`
and `npc_group` in a few.

**`point`: the places of a map** (0x14041E0F0, read).

| Column | What |
|---|---|
| 0 | a name, or empty |
| 1 | the number by which scripts ask |
| 2 to 4 | the place in metres |
| 5 | how far it is turned to the left, in degrees |

Among them are the **entrances**: `_ChangeMap("<NAME>", entrance)` names the next script and the number of the point where the player comes
in, and 0 counts as 1 (0x140414AE0, read). 156 of the 157 tables have a point 1 (measured). The player is put on the floor there: the
nearest one from 5 cm above the point to 500 m below it (0x1400E4A90, read). Without a level's collision there is no floor, and the player
stands at the point itself.

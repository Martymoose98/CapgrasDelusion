# Tables of the scripts (.settbll, .settbl, STBL)

In C++: `src/game/ScriptTable.h` (the file), `src/game/CScriptMan.h` (the tables of a map).
Status: **every one of the 531 sheets and 319,842 cells is read** (measured; 267 tables, of which 106 have no sheet), and so are the places
in front of them. What the columns mean is known for the sheet `point` only. How sure each claim is:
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
| +0C, +10 | how many places, and where: behind this header |
| +1C, +20 | how many sheets, and where; +18 has the same offset once more |
| +24 | zeros up to +50 |

**The places** are what the scripts watch: "when the player comes to number 6010". 4,719 of them are in 133 tables (measured), 96 bytes each
(0x140412300, read). Several with the same number are one place.

| Offset | What |
|---|---|
| +00 | the middle, in metres |
| +10, +14, +18 | half the width, the height and the depth; of a round place the first is the radius |
| +1C | how far it is turned to the left, in radians |
| +20 | a name, not used |
| +40 | the number |
| +44 | the shape in the low 4 bits: 0 a box, 1 a ball, 2 a cylinder, 4 a gate. Bit 0x10: the height counts, else it has no end |

Three quarters are boxes. A gate is a line from the three floats at +00 to those at +0C; it is reached by whoever goes through it. +18 is
how far it reaches up and down, and if +1C is not 0 the gate lies in the floor, with that as its width to both sides.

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

**People, animals and enemies.** A script says who is to stand where by a number, and the tables say what that means:

| Sheet | Where | Column 0 | Column 1 |
|---|---|---|---|
| `npc_entry` | the map's table | the number of a person who may come there | the name of an area, or empty |
| `npc`, `enemy` | the map's table | the number by which the script asks | a name of the sheet below |
| `unique_npc_base` | the table of all maps, in `__game__` | the number of a person, everywhere the same | the name of the model |
| `common_npc_base`, `enemy_base` | the same | the name of the model | |

**`enemy_group`: how many enemies come where** (0x140423530, read). 1,176 rows in all (measured).

| Column | What |
|---|---|
| 0 | the number of the group; several rows may have the same |
| 1 | the name of an area of this table, in which they stand |
| 2 | the name of another area, or empty: probably the one that they do not leave (inferred) |
| 3 | which enemy, by its number in `enemy` |
| 4 | how many, as a text |
| 5 | how they stand: 0 by chance, else in lines, squares or rings. No table asks for anything but 0 (measured) |
| 6 | how far they are turned to the left, in degrees |

Rows of a group that follow each other and name the same area share its places, so that nobody stands in somebody else.

Before a map begins it asks for the models of all that the first three sheets name (0x14041B8D0, read).

**`unique_npc_base`: the people** has 18 columns and 450 rows. The game takes a copy of a row for each person (0x14041F8F0, read):

| Column | What |
|---|---|
| 0, 1 | the number of the person, and the model |
| 2 | which of several parts of a kind the model shows, so that people with the same model do not look alike: 0, 1 or 2 |
| 5 | a radius: 0.8 for all but one, and without effect, since 0.5 is written over it (0x1401EE540, read) |
| 6 to 9 | how far and how wide they see, twice ([messages.md](messages.md)) |
| 10 | how near the player has to be to speak to them |
| 11 to 13 | the motion in which they stand, and two that go with talking, named without the model with which their full names begin |
| 14 | 1 for the 75 who sit or lie: they do not turn round to anybody |
| 15 | what they do by themselves: nothing for 374, 1 for 49 who wander, 2 for 23 who go between two places, 3 for 4 who circle |
| 16 | where: the point of the map in the middle of the circle, or two points of the net of paths in one number, 712 for 7 and 12 |
| 17 | the radius of the circle, 5.5 or 6 m. Of who wanders it would be the time, but no row has one |

The parts are named `pg100`, `pg200` and so on in the mesh, and only the one that column 2 counts is shown. Some models have rules of
their own beside that: the shopkeeper at the seaside never shows two of his parts (0x1401EEBC0, read).

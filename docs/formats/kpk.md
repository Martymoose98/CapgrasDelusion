# KPK, the packages of the older engine

Tool: `capgras_files verify <game folder>` opens every one of them.
In C++: `src/libtp/res/Kpk.h` (the reader), `src/game/ResKpk.h`, `src/libtp/mot/ResMotionPack.h` and `src/libtp/eft/ResEfd.h` (its users).
Status: **the container is complete** - all 2,546 files of the base game, the 3,431 packages inside them and the 182 files of the DLC open,
and in each the last part ends with the file (measured). What is in the parts is mostly not taken apart yet.

Cavia's 2010 game keeps its data in files made of numbered parts. The new engine carries them as raw files in its own PACKs. The game's
type information has no class for the format itself: wherever a part is needed the same few steps are inlined.

```
0x00 char[2] "KP"
0x02 char    'K': places of 32 bits; '2': of 64 bits (retail reads both, no shipped file is a '2')
0x03 u8      'y' (0x79) or 0x7F
0x04 u32     number of parts
0x08 u32     0; 137 in every .efd
0x0C u32[n]  where each part starts, from the start of the file; 0 for an empty one    ('2': u64[n] at 0x10)
     u32[n]  the parts' sizes
     u32     length of a name; 0 or no room in front of the first part: no names
     char[n][length]  the names
```

Read: a part by its number 0x140403A50, its size 0x140419700, a part by its name 0x140184E20, which does not look at the case of letters.
Parts lie in order, at multiples of 64 or 128 (measured).

**Two leftovers of the consoles** (measured). In 47 `.mdvl` files the sizes are in the other byte order, and turned round they fit exactly;
retail never reads the sizes of those. In 85 `.pakl` files the length of a name is; retail takes their parts by number.

## Which files, and what is in them (measured, base game)

| File | Files | Kind | Class (type information) | Parts |
|---|---|---|---|---|
| `.mdvl` | 813 | `y` | `ResMDVL` | 3: model, motions, UV motions; below |
| `.cmfl` | 684 | 0x7F | `tp::mot::ResMotionPack` | motions ([motion.md](motion.md)): 2,909 `CMF` of version 1 and 6,592 of version 3 |
| `.cmpl` | 566 | `y` | `ResCMPL` | motions: 7,203 `CMF` of version 2 |
| `.efd` | 186 | 0x7F | `tp::eft::ResEfd` | 8, see [title_scene.md](../title_scene.md), section 8 |
| `.cgol` | 107 | `y` | `ResCGOL` | up to 6 `CGOL`, [collision.md](collision.md) |
| `.pak` | 98 | `y` | - | named: `<MAP>.lub`, Lua 5.0 bytecode; `.settbll` and `_CAMERA.settbl`, tables marked `STBL` ([script_tables.md](script_tables.md)) |
| `.pakl` | 86 | `y` | `ResPAKL` | 85 as `.pak`; one has 14 `EVMT` animations |
| `.ps3l` | 4 | `y` | - | 2 or 3, two of them with a font (`TNOF`) |
| `.binl`, `.wepl` | 1 each | `y` | - | 13 parts; a weapon table (`WET`, `WED`) |

An `.mdvl` is packages in packages:

```
0 model     0 mesh       'MESH', 'NODT', 'HEAP', one without a mark, one always empty
            1 collision  'CGOL', up to 6                             in 243 files
            2 'CCF', places with a number, see below                 in 544
            3 'COMB'                                                 in 16
1 motions   0 'CJF', the skeleton                                    in 655
            1 motions, 'CMF' of version 2                            in 639
            2 tables, 'CTF', up to 3                                 in 76
2 UV motions, one 'CUF'                                              in 6
```

**`CCF`, the places of a model** (read: 0x1401547D0, 0x1403FD890, 0x140151F80). The code asks for them by number: where the head is, where a
hand holds something, where a sword begins and ends.

```
0x00 char[4]  "CCF" and 1
0x04 u32      count
0x08 u32      -> places, 108 bytes each: three points
0x0C u16[2]   for each place its number, and 0
```

A point is 36 bytes: `s16[4]` bones of the skeleton (below 0: none), `f32[4]` their weights, `f32[3]` where it is in the model at rest. The
bones move the three points as they move a vertex. The first is the place, its z axis goes to the second, and its y axis more or less to
the third. In the five models that were looked at (measured) 0 and 1 are the grip and the end of the weapon that the bone `RIGHTWEAPON`
carries, 4 and 5 the right and the left foot, 40 the head between the eyes, 200 and 201 the left and the right hand; on the model of a map
1000 to 1127 are the ends of its ladders, two for each, and their z axis points to the side on which it is climbed. Players have none:
theirs are in a table ([companions.md](../companions.md#1-the-weapon)). In C++: `src/game/ModelParts.*`.

What is drawn comes from the new engine's `.rmesh` files. The old meshes are still loaded with every map: `BgManager` gives the level's
`.mdvl` to an object that is an actor by its shape (0x1400F0BB0, read).

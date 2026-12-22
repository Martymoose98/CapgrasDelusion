# Collision (.cgol, CGOL) and how it is asked

Tool: `capgras_files verify <game folder>` reads every one of them.
In C++: `src/cgl/collision/` (the file, the shapes, the grid, the tests, `cgl::collision::CollisionManager`), `src/game/CollisionWorld.h`
(the game's side), `src/game/BgManager.h` (the level's collision).
Status: **the file is complete but for a few numbers in its header, and the three questions give what retail gives, to the last bit**
(section 4). Not built: the tests between single shapes that bullets and blows use (`cgl::collision::IntrSegmentBox` and its like).

This is the older engine's collision, a library of its own: the type information has `cgl::collision::CollisionManager`, `CgoData`,
`CollisionFile` and the `Intr...` classes. How sure each claim is: [README](../../README.md#how-to-read-the-notes).

## 1. The files

A `.cgol` is a KPK ([kpk.md](kpk.md)) with up to six `CGOL`, each place for something else:

| Place | Group | In the levels, by the names of the meshes (measured) | So, inferred |
|---|---|---|---|
| 0 | 1 | `stone`, `wood`, `grass`, `Ground` | floors; what a foot stands on |
| 1 | 2 | `wall` | walls |
| 2 | 4 | `chara` | walls only for those who walk |
| 3 | 8 | the names of 0 and 1 together, and most triangles | floors and walls as they look: shots, cameras |
| 4 | 16 | `water`, `death_sea`, `..._HIT` | water, and falls that kill |
| 5 | 32 | `AI` | walls only for those whom the computer moves |

A question is asked of several groups at once. There are 251 calls; where the groups are a constant, 1, 7 and 3 are the most common, then 8,
2 and 39 (measured). Two more groups are not in files: 64 is the box round a crate that can be pushed (0x140165E90, read), and 128 has the
first three places of everything that moves once more (0x140151910, read).

An old model, `.mdvl`, may have the same package inside. It only counts if the PACK has no `.cgol` (0x1403F9100, read). That is so in 18 of
the 63 PACKs in `snow/bg` that have collision at all; the others have a new one, made for the new graphics (measured).

```
0x00 char[4]  "CGOL"
0x04 u32      0, or a date: 0x00090C0E for 14 December 2009                                              (inferred)
0x08 u32      0, or a version: 0x01000905 and the like                                                   (inferred)
0x0C u32      0, or 0x00010305
0x10 u32      1 in the .cgol of levels, 3 in the .mdvl of levels, 0 in nearly everything else; not known what for
0x14 u32      92, the size of this header
0x18 float[6] a box round everything, min and max
0x30 float    radius of the largest mesh
0x34 float[2] 0 in new files; not known
0x3C u32      number of meshes
0x40 u32      -> u32[number], where each mesh is
0x44 u32[4]   0; where the meshes start or where the names do; 0; 0 or where the names are
0x54 u32      number of names
0x58 u32      -> names, char[32] each
```

A mesh, 104 bytes, with its corners and then its triangles right behind it:

```
0x00 u16 0, u16 104                    0x54 u32 -> corners
0x04 float[6] box, min and max         0x58 u32 -> triangles: u16[3] corners, u16 surface
0x1C float[4] sphere                   0x5C u16 number of corners
0x2C float[4] turned box: its turn,    0x5E u16 number of triangles, 21,184 at most
0x3C float[3] middle,                  0x60 u16 name; none if it is past the last one
0x48 float[3] half size                0x62 u16 bone, without the root, so 0 is the second; or 0xFFFF
                                       0x64 u16 how the corners are stored:
                                            0 float[3]                         147,371 meshes
                                            1 float[3], hang on the mesh's bone    448
                                            2 float[3], u16 bone, u16 0            129
                                            3 float[3], u16[4] bones, float[4]     234
                                       0x66 u16 part group, 0xFFFF for none
```

**Every byte of the 1,028 `CGOL` files of the base game, with 148,182 meshes, is a field, a corner, a triangle or a name** (measured). The
game uses nothing of the three volumes: it works them out again from the corners (0x140091E70, read).

**The surface** is two bytes. The upper one is a material, 0 to 14 in the levels, for the sound of a step among other things (inferred); the
lower one is 1 on water and deadly falls. Walls have 0xFFFF. By the names of the meshes 0 is stone, 1 wood, 3 bare ground, 5 grass, 6 iron
and 10 wire, but not every mesh keeps to it.

**A part group** ties a mesh to parts of the drawn model, `pg000` and so on in their names; switching the group switches both (0x14015A050,
read).

## 2. In memory

A mesh is loaded once and placed as often as needed: where it was made, for levels, or with a matrix, for things. A thing that can move gets
a copy of its own, whose corners its bones can move. Triangles without area are left out. The scripts can also place sets of spheres,
capsules and boxes. There is room for 4,096 meshes, 8,192 places of them, 1,024 sets and 2,048 places of those (0x140352650, read).

Everything placed is in **eight grids over each other**, seen from above, with cells of 5, 10, 20 to 320 metres and of 2,048 (0x1400963E0,
read). A thing goes by the longer side of its box into the grid whose cells are not smaller, and there into the cell with its smaller
corner. The cells that have something in them are in a table of 4,096 lists.

## 3. The questions

| Question | Address | Answers with |
|---|---|---|
| from one point to another | 0x140351AA0 | the first triangle that is seen from its front |
| a sphere | 0x140351D10 | the nearest triangle whose front the middle is on; touching counts |
| a sphere moved from one point to another | 0x1403516C0 | the triangle nearest to the way of the middle, not the first one that is met |
| the floor under a point | 0x140351F80 | the first question straight down, group 1 |

The grid gives everything whose box may be touched, then the sphere of each is looked at and what is left is sorted by it. The triangles of
each are tested one after the other, until the next sphere is farther away than what has been found (0x140099C80, read). There is no tree
inside a mesh: a level is cut into small meshes instead, up to 1,346 a place (measured).

The normal of an answer is the triangle's for a line. For the other two it is the way from the point that is touched to the middle, so it is
slanted at edges.

Four oddities of retail's, all kept (read, and measured by running it):

- **A moved sphere does not see shapes.** Against sets of spheres, capsules and boxes the code empties the capsule instead of copying it,
  and asks about a sphere at the middle of the world (0x1400AC460).
- **Inside a box** the nearest point is not on the nearest side: one coordinate is kept and the two others go to the far sides
  (0x1400AAD10).
- **The turned box** of a mesh follows from the rows of a matrix where its columns are meant. It holds everything but is larger than need
  be (0x1400B0810).
- **A triangle's nearest point** behind the edge opposite the second corner is found with a product that stands there twice (0x1400A5FB0).

## 4. How it was checked

Retail's own code ran in an emulator on the game's own files and was asked the same as ours. Both answers were compared bit by bit
(measured):

| What | Compared | The same to the last bit |
|---|---|---|
| questions about all 311 different packages: levels where they stand, things turned and moved, with bones | 361,800, of which 93,231 found something | all |
| the sphere, the box and the turned box of every mesh in them | 115,940 | all; see below |
| questions about sets of spheres, capsules and boxes, some in front of a level | 14,400 | all |
| each test function alone, on numbers by chance | 96,000 | all |

The turned box needs the C library's `acosf` and `powf`, and those take another way on a processor with FMA than on the emulator's. The
table is with that way switched off on our side. With it, 134 of the boxes differ, three of them by more than 0.001, as they would between
two PCs of which one has no FMA; 241,200 other questions asked with it gave the same answers as the original.

The comparison was tried on copies of our code with one small mistake each, from another order in a sum to a grid that looks at one cell
too few. It saw eight of nine. The ninth left out an early way out of the segment test, for triangles seen from behind; the next lines turn
those away too, unless the segment starts exactly in the triangle's plane, and no question did.

Two checks of another kind: in the tests, a world with many things finds the nearest of what each of them alone gives. And 195 of the 199
places for characters in the levels looked at have a floor between 1 m above them and 2 m below (asked of the original's code).

# Skeletons and motions (CJF, CMF) and how they are played

Tool: `capgras_files verify <game folder>` reads every one of them.
In C++: `src/libtp/mot/` (the formats, the channels, `tp::mot::CMotionManagerBase`, `CjfBinder`), `src/game/CModelMotionManager.h` and
`src/game/MotionBinder.h` (the older engine's side), `src/game/ResCJFS.h`.
Status: **the two formats are complete but for a flag and three floats, and poses are worked out as in retail.** All 919 skeletons and
26,840 motions of the base game read to the last track (measured). Poses were compared with the game's own code, bone by bone: section 6.
What swings is in [swinging_bones.md](swinging_bones.md), and why no foot ever holds a model on the ground.

Both formats come from Cavia's engine and are raw files without type information. Every place in them is counted from the start of the file.

| File | Count | What | Class (type information) |
|---|---|---|---|
| `.cjf` | 162 | the skeleton beside a `.rmesh` | `tp::mot::ResCJF` |
| `.cjfs` | 102 | a skeleton for a new mesh that is moved by an old model, taken in place of the one in the `.mdvl` | `ResCJFS` |
| in `.mdvl` | 655 | the skeleton of an old model ([kpk.md](kpk.md)) | `ResMDVL` |
| in `.cmfl` | 9,501 | motions: 2,909 of version 1, 6,592 of version 3 | `tp::mot::ResMotionPack` |
| in `.cmpl` | 7,203 | motions of version 2 | `ResCMPL` |
| in `.mdvl` | 10,136 | motions of version 2 | `ResMDVL` |

The type information also has `tp::mot::ResSkeleton` (`.rskl`), a BXON document with 196 bytes a bone. No shipped file is one, and nothing
in the game asks for it (measured, read), so it is not built.

## 1. CJF, a skeleton

```
0x00 char[4]  "CJF" and 1
0x04 char[32] name
0x24 u16      number of bones, 234 at most
0x26 u16      flags: 1 = a bone's size makes its children larger, too (7 files)
0x28 u32      -> bounds: float[3] box min | float[3] box max | float[3] centre of a sphere | float its radius
0x2C u32      -> names, 36 bytes each: u32 number | char[32] name
0x30 u32      -> float: the length of each bone, which is the way to its first child; 0 or less stands for 0.25
0x34 u32      -> s16: every bone's parent, then every bone's first child, then every bone's next sibling; -1 for none
0x38 u32      -> rest matrices, float[4][4] each: from the bone to the model
0x3C u32      -> their inverses
0x40 u32      -> the rest pose, 48 bytes a bone, seen from the parent: float[4] rotation (x y z w) | float[3] position, 0 | float[3] size, 0
```

Matrices are stored with the translation in the last row; the game turns them round before use (read: 0x140844810). The rest pose put
together gives the rest matrices, within 0.001 in all but 13 files (measured). In a `.cjf` every parent comes before its children and there
is one root. In 100 of the 102 `.cjfs` and in 213 `.mdvl` a parent may come later, and most `.cjfs` have 21 or 22 roots (measured).

Bones are found by name, whatever the case of the letters (read: 0x1408430A0).

## 2. CMF, a motion

```
0x00 char[3]  "CMF"
0x03 u8       version, 1 to 3
0x04 u16      number of frames; 60 make a second
0x06 u16      number of tracks
0x08 u32      flags: 2 = a loop; 1 not known (1,908 motions)
0x0C char[64] name
0x4C u8[32]   a bit for each bone that the motion moves
0x6C float[4] rotation and
0x7C float[3] position where the motion begins
0x88 float[3] 1 in all but 22 motions
0x94 u32      -> rotations
0x98 u32      -> positions
0x9C u32      -> sizes, or 0
0xA0 u32      -> names of the bones, char[32] for each track     only version 3
```

Rotations, positions and sizes are three tables: the places of the tracks, counted from the table, 0 for an empty one, then the tracks:

```
u16      number of values
u16[n]   the frame of each value
u16      a filler if n is even
values   rotation: s16[4], x y z w | position, size: float[3]
```

Versions 1 and 2 have a track for each bone, by its number. Version 3 names its bones, so one motion fits several skeletons. The frames of
all 3,743,598 tracks rise, begin with 0 and end with the last frame (measured).

Read: rotation 0x1408435F0, position 0x1408439A0, size 0x140843870, the frame 0x1408431E0. A value between two frames lies on the straight
line between its neighbours; a rotation is brought back to length 1 after that, on the shorter of its two ways. Nearer than a thousandth of
the way to a stored value, that value is taken as it is; exactly at a thousandth libtp's code goes between the two already and the older
does not. **A rotation's unit is 32,767 in libtp's code and 32,768 in the older code** (0x140CE8F40, 0x140BA2E30).

A bone without a track, or whose bit is not set, keeps its rest pose.

## 3. Channels

A model has up to eight channels, each with some slots for motions (three for characters, read: 0x140045A80). A new motion fades in over a
time and the others of its channel fade out. How it starts is the caller's choice (read: 0x1408421F0):

| | Start | What happens |
|---|---|---|
| 0 | anew | from its first frame, even if it plays already |
| 1 | anew in place | the same, but in the slot where it plays already |
| 2 | go on | a motion that plays already only takes the new speed and loop |
| 3 | from a kept pose | the pose of this moment is kept, stands still and fades out |
| 4 | carried | what sets the last pose apart from the new motion dies away on a curve of the fifth degree (inertialization), libtp only |

In a step (0x14083FBD0, 0x14083F9C0) a motion goes on by speed * seconds * 60 frames. A loop starts again at its last frame: in
133 of 145 loops that is the same as the first (measured, within 2 %, the first track aside). The weight follows a curve with an
exponent, 1 for a straight line.

Channel 0 replaces, and all above it are differences: so characters are set up (0x140045A80, 0x1400EC840, read). A model of the old kind
has one list of motions, that of its `.mdvl` and those of the `.cmfl` files that come with it (0x1403F9950, read). There are the faces: 11
of the 31 files of people have `_facial_lip_ad`, the lips of somebody who speaks, the others have none (measured).

The pose of a channel is that of its first motion that counts, then for each further one a slerp by weight / (weight + the sum so far)
(0x14083E000). Then the channels are laid over each other (0x140844AD0), each where its mask and its motion have a bone:

- the lowest gives the pose, whatever its weight;
- one that replaces goes a part of the way, its weight, on the straight line;
- one that is a difference is multiplied on from the parent's side: `turn = d * turn`, `position = d.turn * position + d.position`. Its
  bones without a track are the identity instead of the rest pose. With sizes the product is made of matrices and taken apart again.

## 4. From bones to vertices

`world[bone] = world[parent] * position * rotation * size`, and what a vertex follows is `world[bone] * inverse rest matrix[bone]`.

In libtp's code **a bone's size does not go on to its children**: it only moves them away. The size of the model itself goes to all. Flag 1
of the skeleton brings back the plain product, which the older code always makes (read: 0x14083D610, 0x140401F40).

The first bone stays where the model is. How far its track goes is given to whoever moves the model, for each step, also over the end of a
loop: `inverse(root(before)) * root(now)` (read: 0x140846240, 0x14083FDB0).

**What a skinned mesh gets.** A mesh has a list of the bones that its vertices follow ([meshes_materials.md](meshes_materials.md)), and the
bone index of a vertex counts in that list (measured: inside it in 72 of 72 meshes). `CjfBinder` finds the skeleton's bone for each entry,
by the same number or by name, and writes one matrix an entry, in the order of the list (read: 0x1408534F0, 0x140853670):

- `world[bone] * inverse rest matrix[bone]`, the inverse from the skeleton file; the mesh has the same one, which the binder does not use;
- in world space, since the root is the model's place in the world;
- 48 bytes: the first three rows, one after the other, the translation in the fourth column. A bone that is missing gets the identity.

The matrices go into a buffer of the mesh's object, `bonemtx_<mesh>`: 48 bytes an element, as many as the list has entries, identities at
first (0x1407D6D60, read). A mesh that moves has three of them and takes them in turn (`+0x188`, 80 bytes each with the buffer at +0x10, the
current one `+0x190`, their number `+0x194`). After the pose is written, 0x1407D5800 goes on to the next. It gives the materials the one
just written as `SystemBuffBones` and the one before as `SystemBuffPrevBones` (0x1407D8F50, slots 3 and 4 of the names at 0x1413A56E0,
read). Every level of detail gets the same buffer.

A mesh without a skeleton file names bones of its own table instead. No binder was seen that fills their matrices; with the identities the
mesh stays as it was made (inferred).

## 5. Two managers for the same work

The game has all of this twice: `tp::mot::CMotionManagerBase` for the new models, and an older one without a name in the type information
for `.mdvl` models. An actor has room for both. They differ in little (read):

| | libtp | older |
|---|---|---|
| unit of rotations | 32,767 | 32,768 |
| tracks go to bones | by name (version 3) or number | by number |
| a bone's size | does not go on to its children | does |
| sizes count | when a motion that plays has some | when the actor says so |
| which bones a channel moves | the motion in its first slot says | its current motion says |
| weight | a curve | a straight line |
| start 4, carried | yes | no |

## 6. What was checked

The game's own functions were run in an emulator beside ours, on motions picked by chance from every version and every kind of file: 1,480
scenes with about 4,500 motions, 1.9 million bone matrices (measured). A scene has one to three channels, starts of every kind, fades,
masks, weights, speeds also backwards, sizes, a turned and scaled root, and three to six steps of time. After every step the matrices seen
from the parent, those in the world, those for the skin and the root's step were compared. The largest differences, in a matrix's turn and
size, and in its place as a part of the largest distance in the pose:

| Motions | Turn and size | Place | With a carried start: turn and size | Place |
|---|---|---|---|---|
| version 1, `.cmfl` | 0.0000034 | 0.0000015 | 0.00069 | 0.000096 |
| version 3, `.cmfl` | 0.0000035 | 0.0000013 | 0.00028 | 0.000035 |
| version 2, `.cmpl` | 0.0000025 | 0.0000014 | - | - |
| version 2, `.mdvl` | 0.0000029 | 0.0000013 | - | - |

That is the rounding of floats. A carried start takes an angle from a cosine near 1, where the last bit of a float is 0.0007 radians. The
older manager has no such start.

Checked by reading alone: the binders, and what the managers leave out (section 5 and the head of this page).

Two differences are on purpose. When a model is given up, libtp's code leaves the motions running in their slots; ours stops them. And a
pose that is kept while no motion has sizes holds whatever was in memory for them; ours has 1.

# Global illumination: systems, probes, UVs, albedo

The light that surfaces throw on each other. The game works it out while it runs, with Geomerics' Enlighten under `tp::gi`, from data made
beforehand: which part of the level sees which. In C++: `src/enlighten/` (`SystemDataBlock.h`, `RadProbeSetCore.h`, `RadDataBlock.h`) and
`src/libtp/gi/`. Status: **all five kinds are read to their last byte**, every file of the game (measured; `capgras_files verify` repeats
it). Fields whose meaning is not known are called `m_Unknown..` in the C++. The solver is built, and its light reaches the picture
(`GiManager.h`): as lightmaps on the large parts of a level, and as textures of probes on everything else.

| File | In the game | Bytes | What it is | Class (RTTI) |
|---|---|---|---|---|
| `.system_sse` | 364 | 469 MB | a system: a part of the level that is lit together | `ResEnlightenSystem` |
| `.ps_sse` | 21,399 | 444 MB | a probe set: the light in the air of one cell | `ResEnlightenProbe` |
| `.uvlmap` | 364 | 104 MB | where a system's meshes lie in its lightmap | `ResEnlightenLightmapUV` |
| `.albedo` | 154 | 31 MB | the colours of a system's surfaces | `ResEnlightenAlbedo` |
| `.xap` | 86 | | the two objects that count them | `AssetEnlighten`, `AssetEnlightenAlbedo` |

No lighting PACK has a file for the fifth class of resource, `ResEnlightenPppi`. Of the base game's 69 levels 43 have such a PACK; the DLC
has no levels (measured).

## How a level hangs together

- The PACK of a level imports `<level>_gi` (all `.system_sse`, `.uvlmap`, `.ps_sse`), and that one `<level>_gi_albedo` (measured, all 43).
- Everything has a GUID of 16 bytes, two 64-bit halves. A system's first half is its number, 0, 1, 2 .., with the FNV-1 of the name of the
  `_gi` PACK above it; a mesh's is the same with the mesh's number. A probe set has a number of 31 bits in the second half.
  `{0, 0xFFFFFFFE}` is the sky, all bits set is nothing.
- **154 systems have a lightmap**, of up to 512 pixels a side, 4.7 million pixels together. **210 have none**: they take part in the light,
  but have to be lit by the probes (inferred). Both kinds have a surface that light falls on, cut into clusters of samples.
- A system with a lightmap names the systems whose light reaches it, 1 to 22, nearly always with itself and the sky. A probe set has such a
  list too. In the solver's lists the sky is the first, and the last has all bits set and no light: it stands for what no system covers
  (inferred).
- A probe set is a cell of 12.8, 32 or 64 units a side, on a grid through the level's origin (measured in x and z). 5,293 cells are empty.
  The other 16,106 have 491,961 probes in up to seven levels of an octree, and 890,673 virtual ones, which are made from their neighbours
  after each solve.
- The `_gi` object and the albedo object both have a key; the albedo is used only if they agree (0x1407131E0). They do, in all 43 levels.

```
tpGiEnlightenAsset 0x788F1BAA:        u32 id, 0, 0, u32 systems, u32 UV maps, u32 probe sets, u32 key
tpGiEnlightenAlbedoAsset 0x89D772FC:  u32 id, u32 key, u32 albedo maps, u32 hash, rel name ("param/level/<part>/<level>/enlighten/albedo")
```

## Data blocks

Both kinds of precomputed file begin with the magic number 0xAD105174 and consist of blocks, each with a type, and mostly a signature of
four letters. The types are the cases of 0x14072ACA0, which turns the bytes of a block around for other machines and so reads every field.
It also knows 10, 18 and 19, which no file has. The game's files are ready for the machine, so this code never runs.

| Type | Signature, version | In | Holds | Files |
|---|---|---|---|---|
| 1 | `GESG` 37 | system, core | which clusters light which pixels | 154 |
| 27 | `GERD` 2 | system, core | how the lightmap goes back onto the clusters | 154 |
| 4 | `GEIW`, with `GEDG` 12 in it | system, input | samples, clusters and the tree over them | 364 |
| 15 | | system, input | "projected points": always empty | 0 |
| 22 | none | system, input | 16 bytes for each cluster | 364 |
| 23 | none | system, input | a place and a normal for each cluster: where to look for probes | 364 |
| none | `GEVS` 5 | system | "precomputed visibility": which clusters the sun reaches, for 875 places of the sun | 364 |
| 6 | none | system, material | the material and the place in the albedo texture of each sample | 364 |
| 8 | none | system, material | the meshes of the system and their materials | 364 |
| 5 | `GESH` 40 | probe set | clusters for each probe | 21,399 |
| 24 | `GESH` 40 | probe set | clusters for a group of near probes | 21,399 |
| 17 | `GEPO` 40 | probe set | the octree | 21,399 |
| 20 | `GEPV` 40 | probe set | for each node of it, which probes see each other | 21,399 |
| 26 | `GEPD` 40 | probe set | a number from 0 to 1 for each probe, for debugging | 21,399 |

No other version occurs. The game leaves types 5 and 26 in the file (0x14071B5B0 asks for the rest), which is 62 % of all bytes of the probe
sets. In these blocks an array begins on a multiple of its element, a record on one of 16.

## .system_sse

`SystemDataBlock::Load` is 0x140794E20, 0x1407949F0 finds the parts. The stream it reads from can unpack zlib; the files are not packed.

```
u32 magic, u32 file version 2, u32 core version 37, u32 input version 17, u32 visibility version 5, u32 material version 12
guid system, s32 levels (1), s32 bytes in front of the first core (16)
s32 count, s32 size of each core                     count is 1 with a lightmap, else 0
s32 size of the input, of the visibility, of the material part
s32 count, s32 size of each texture of normals       as many as cores
s32 UV transforms, s32 dependencies                  0 without a lightmap
then, each as "u32 1, u32 size, bytes": the parts one behind the other; normals; UV transforms; dependencies
```

The parts lie in the first block, behind a table of `u32 width, u32 height` for each level. Three of them start with a header that has a
16-byte entry for each of its blocks, `u64 address, s32 length, u16 type, u16 version`. The address is left over from the tool; loading
puts the real one there. The blocks follow the header, each on a border of 16.

| Part | Header | Entries at |
|---|---|---|
| core, `RadSystemCore` | 0x70: guid, `s32` width, height, .., workspace size (+0x1C), pixels in use (+0x20), `u8` has directions (+0x28) | 0x30 type 1, 0x40 empty, 0x50 type 27, 0x60 empty |
| input, `InputWorkspace` | 0x50: guid | 0x10 type 4, 0x20 type 15, 0x30 type 22, 0x40 type 23 |
| visibility | is `GEVS` itself: guid at +8, its size is the sum of the words at +0x28 and +0x2C | |
| material, `ClusterAlbedoWorkspaceMaterialData` | 0x30: guid | 0x10 type 6, 0x20 type 8 |

- **Normals**: `u32 width, u32 height`, four bytes for each pixel, at the size of the lightmap.
- **UV transforms**: six floats for each mesh, the same as in the `.uvlmap` (measured, all 154).
- **Dependencies**: the guids of the systems whose light is needed, with itself in all but 5 of the 154 and the sky in all but 2 (measured).

### Which clusters light a pixel (type 1)

Pixels are solved in groups, 281,029 of them, the largest of 51,452 pixels. A group has a list of clusters with a factor for each, and then
**four bits for each pixel and cluster**: the root of a weight (read in 0x140751FA0).

```
header (32):  "GESG", u32 37, s32 groups, s32 systems, u16 width, height, most pixels and most quads of a group, u32 pixels, u32 quads
group (32):   u16 pixels, u16 quads, u16 copied pixels (0), u16 copied quads (0), u16 clusters, u8 shift (1), u8 0, u16 systems, u16 0,
              s32 offset from here, 12 bytes 0
guid of each system, the sky first; s32 length of each one's input lighting
a byte for each square of 2 by 2 pixels: which of its eight neighbours belong to the same surface (1 left, 2 right, 4 up, 8 down,
  16 up left, 32 down left, 64 up right, 128 down right)
for each group:
  u16 factor of each cluster, u32 number of each cluster within its system (rising), u16 clusters of each system, u16 for each system
  (clusters * quads) bytes: where the light of a cluster comes from
  (clusters * pixels) / 2 bytes: the roots of the weights, the lower half of a byte first
  u16 x of each pixel, u16 y of each pixel, 4 bytes for each quad: the normal of the surface, 0 for -1 and 255 for 1
16 bytes 0
```

A pixel's colour is the sum over the clusters of `light * factor / 65535 * (root / 15)^2`. The used pixels come in full squares of 2 by 2
("quads"), and each belongs to exactly one group (measured, all 154); a group's first pixels are one for each of its quads. The input
lighting of a system has one value for each node of its cluster tree, so a pixel can take one node far away instead of many clusters. That
of the sky has 2,047: six faces of 16 by 16, all their smaller sizes, and one for the whole sky (read in 0x1407397A0). The number of
clusters of a group is always even; where it would not be, one with the number -1 and the factor 0 is added, for a system that is none
(measured).

A direction byte stands for one of 256: 0 for none, and 255 points of a Hammersley set on the unit sphere. The table in the program, rounded
to six decimals, can be worked out to the last bit (measured; `IrradianceSolver.cpp`).

### What the light falls on (type 4)

```
header (0x48): 4 f32 lowest corner, 4 f32 highest corner, "GEIW", s32 samples, s32 clusters, s32 nodes,
               s32 offsets of: samples, clusters, blocks, starts, tree; s32 unknown
samples:       four in 16 bytes, u32 each: x, y, z from the cluster's lowest corner (0) to its highest (255); the fourth bytes of the first
               three are the normal that the four share, 0 for -1 and 254 for 1
cluster (32):  3 f32 lowest corner, 4 bytes, 3 f32 highest corner, 4 bytes: between these two the normals of its samples lie, axis by axis
blocks:        the same for every 32 clusters
starts:        s32 for each cluster and one more, counted in fours: samples are kept four and four
tree (16):     "GEDG", u32 12, s32 clusters, s32 inner nodes; then a byte for each cluster, its size in fours; for each inner node, how many
               nodes it is made of; for each node but the root, how much it counts there, of 255
```

Read in 0x14076BE80 and 0x140736CC0. The nodes that make up the first inner node are the first ones, and so on: the tree needs no pointers.

The other layouts are in `RadDataBlock.h`, one structure for each, and the order of their arrays in `RadDataBlock.cpp`.

## .ps_sse

0x14071A660. Magic, `u32 40`, 192 bytes about the set, five blocks in the order 5, 24, 17, 20, 26, each behind `u16 type, u16 version, u32
length`.

```
+0x00 guid              +0x10 s32 probes       +0x14 s32 probes with the virtual ones
+0x18 s32 coefficients of the spherical harmonics (4)      +0x1C s32 sky values for each probe (1)
+0x28 s32 workspace     +0x2C s32 persistent buffer: 4 bytes for each group of type 24, and 4
+0x3C u8[9] order of the coefficients (0 to 8)
+0x50 3 f32 corner, 1   +0x60 three edges of 4 f32          +0x90 three axes of the harmonics, 4 f32 each
```

Type 24 is type 1 over again for probes: 142,497 groups of up to 205, with their own list of clusters. Each probe is in exactly one group
(measured, all files).

Type 17 is an octree. All cells of a level have the same edge: 12.8, 32 or 64 m; they lie side by side, never two at one place, with their
corners on multiples of the edge (measured, all files).

```
header (76):  "GEPO", u32 40, u16 nodes, u16 sky values for each probe, s32 probes, s32[7] probes of each level,
              s32 virtual probes, s32[7] virtual probes of each level
f32 for each probe and virtual probe: how much of the sky it sees; filled up to a multiple of 4
node (128):   u32[27] probes, x first, all bits set for none; half a byte for each eighth: its level, 15 for one without a meaning of
              its own; u16[8] how many nodes further on each eighth is, 0xFFFF for none
s32, s32 for each virtual probe: the two that it lies between
```

10,452 of the 21,399 cells have no node (measured). In place of the nodes they have 27 numbers, of which only 0, 1, 3, 4, 9, 10, 12 and 13
count: the corners of the cell.

Type 20 has 12 bytes for each eighth of each node: a bit for each pair of its corners that see each other (0 and 1, 0 and 2, .. 6 and 7),
and for each corner how far round it nothing is in the way, of 255 steps along the longest way through the eighth (0x140765140, read).

## .uvlmap and .albedo

0x14071ABB0 and 0x14071A8A0. These are libtp's own; a guid is written with the upper 32 bits of each half first.

```
"UVLM", u32 3, guid system, u32 hash and u32 offset of the name, then count and offset of: meshes, shapes, vertices; 8 bytes 0
mesh (80):  guid, u32 hash of the geometry, s32 mesh whose UVs it shares or -1, u32 vertices, u32 first, u32 shapes, u32 first,
            6 f32 UV transform, 4 f32 a colour (inferred)
shape:      u32 vertices        vertex: f32 u, f32 v

"ALBD", u32 1, u32 hash of the PACK, u32 0, guid system, u16 width, height, row pitch, 0, u32 offset, u32 size; RGBA, 8 bits each
```

- `u' = m[0] u + m[1] v + m[4]`, `v' = m[2] u + m[3] v + m[5]`: with that, all UVs land inside the lightmap (measured, 1,208 meshes).
- The meshes are those of the system's block of type 8, one for one. In a system without a lightmap they have no vertices.
- An albedo map has the size of its system's lightmap. All 154 are there, but the game can also draw the colours itself: it makes a target
  of that size for each system, reads it back, and fills the same buffers from it (0x14071B7F0, 0x14071EEA0).

## What the game sets, and what of Enlighten it reaches

The update manager is made in 0x140717FB0, and the text of retail names each setting: solve type 1, irradiance format 0, the solver for
whole probe sets, no levels of detail. It has one thread, `EnlUpdateThread`, and a limit of 0.2 s (`FixedTimeLimiter`). So a lightmap is two
textures, the irradiance in R16G16B16A16_FLOAT and a direction in R8G8B8A8_UNORM, each with three copies in memory that are written in turns
(0x1407222E0). A probe has four coefficients for each colour, as floats.

The program has 1,247 functions of `tp::gi`, Enlighten and `Geo`, 530 KB, from 0x140712000 to 0x140795AA0. The zlib behind them and the
code that sets constants at start-up are not counted. Sorted by what calls what, with the virtual calls of the update manager and the
worker looked up one by one. "Used" is an upper bound: a small function that stands in the table of a class in use counts as used when
anything calls a function at that place.

| | Used | Bytes | Never with this set-up or these files | Bytes | Linked, never called | Bytes |
|---|---|---|---|---|---|---|
| loading and checking | 116 | 26,805 | 34 | 6,292 | 12 | 628 |
| `tp::gi`: manager, commands, lights coming in | 150 | 34,315 | | | 5 | 156 |
| albedo, emissive, transparency | 70 | 18,621 | 2 | 157 | 6 | 3,491 |
| input lighting | 73 | 61,432 | 11 | 15,232 | 1 | 143 |
| visibility | 10 | 3,646 | | | 2 | 845 |
| radiosity solver for lightmaps | 29 | 25,360 | 12 | 43,849 | 20 | 77,783 |
| bounce back into the input | 5 | 4,570 | 9 | 8,273 | | |
| probe solver | 22 | 14,681 | 15 | 22,486 | 3 | 2,221 |
| probe interpolation | 15 | 13,784 | 1 | 5,642 | | |
| PPPI, the probes as textures | 113 | 35,353 | 2 | 197 | | |
| output textures | 30 | 7,430 | | | | |
| update manager, worker, threads, objects | 273 | 66,805 | 8 | 1,950 | 152 | 21,276 |
| memory, log, arrays, guids | 43 | 6,596 | | | 3 | 47 |
| **all** | **949** | **319,398** | **94** | **104,078** | **204** | **106,590** |

- **Linked and never called**: cube maps with their twelve solvers (76 KB), dynamic objects, transparency from volumes, visibility set by
  hand, and what a tool would use to ask for a system's data.
- **Out of reach by the set-up**: the solvers without directions and with three textures of them, the probe solver with levels of detail,
  the one for single probes, "freezing" a system, which needs a period above 1 (0x140773DE0 sets 1, and nothing changes it), seven of the
  eight ways to put albedo, emission, transparency and bounce together.
- **Out of reach by the files**: the plain solvers (all lists are made for SSE), a second list for the bounce.
- What runs in the end: one function for lightmaps (0x140751FA0, 17 KB), one for probes (0x1407337B0, 7 KB), one for the light of the
  lamps (0x14076BE80), whose largest helper is as big again (0x140785D60), and one that adds up the input (0x14076F0F0).
- Interpolating probes is only used for systems without a lightmap, on the processor: it gives them the light that they throw back
  (0x1407790F0, 0x14078E2E0, 0x14073C0B0).

## What shines

Once a frame the renderer hands over what the scene has, if the solver's thread is not at work (0x1407E8710 from 0x1407EA961, and
0x1407176A0, read). The order: the sun, points and spotlights, rectangles, and at the end the points that only shine here. All of them go
into every pass; an unchanged list costs next to nothing.

- **Strength** = the light's intensity / pi / 1000, times what the stage says for its kind ([stage_environment.md](stage_environment.md)).
  The thousandth lets the light fit into half floats; the shader takes it out again (`m_GiLightEvaluateScale` in `SystemBuffers.h`: 1000
  times the stage's strength, 0x1407EE634). Below 1e-7 a light is left out.
- **Rectangles** exist for this alone: no shader of the renderer has them. Their strength is also divided by their area, times 10,000
  (0x14071E410), as if that were square centimetres (inferred).
- **Range**: every lamp keeps its strength up to 0.1 and ends at its range, but not before 0.1.
- **The sky** is one colour from all sides, from the stage (0x14071D110, 0x14071FC70). The sky that is seen has no part in it.

A pass (0x14078E5E0): the sky, the shadows of the sun if it has moved, the light on every system, then every lightmap whose light has not
settled, each with its bounce for the next pass, and every probe set in the same way. After 0.2 s it stops and goes on there the next
time. In the viewer the first pass takes 8 ms on a level with 280 sets of probes, 26 ms in the library and 83 ms in the village, which has
2,016 sets; the later ones less than 20 ms, and one with nothing to do 0.4 ms (measured).

## The sun's shadows (GEVS)

```
header (576):  "GEVS", u32 5, guid, u32 27, s32 clusters in a byte (4), s32 places of the sun (876), s32 offset of the table (576),
               u32 bytes of all blocks, u32 offset of the first (1452), s32 blocks (219), s32 places in a block (4),
               s32 rings (27), s32 places in use (875), u16 first place of each ring, for up to 128, u16 places on each ring
table:         u32 for each block: where it starts
block:         packed: a byte below 128 says how many bytes follow as they are; any other, how often the next one is meant, plus 128
```

A block unpacks to four places, the last one to the three that are left. A place has two bits for a cluster: how much of it the sun reaches,
from 0 to 3. The rings go from straight up to straight down, the places of a ring from +x by way of -z, -x and +z. For the sun's direction
the four places next to it are mixed (read in 0x140760B20, 0x140760190 and 0x14075F4F0; every block of all 364 systems unpacks to its size,
measured).

Only the sun has shadows in the bounced light. The solver can take a bit for each sample from the other lamps, but nothing in the game gives
it any (read): they shine through walls.

## How the lightmap goes back (type 27)

```
header (32):   "GERD", u32 2, s32 clusters, s32 groups of pixels and one more, s32 weighted pixels, 12 bytes 0
u16 for each cluster: how many weighted pixels it has
weighted pixels (8): u16 x, y, f32 weight; the game's settings do not use them
single pixels (8):   u16 x, y, u32 cluster: one for each cluster, sorted by the group of pixels that it lies in
u32 for each group: its first single pixel; at the end their number
```

Read in 0x1407603E0 and 0x14075E8D0.

## How a lightmap is solved

What the C++ does today. Each step gives the same as the game's program, to the last bit (measured on the ten systems of two levels, with
lamps, albedo and skies at random).

1. **Lamps** (`DirectInputLighting.h`, 0x14076BE80): the light of each lamp on each sample, and its mean for each cluster. Five kinds:
   spotlight, point, directional, rectangle and a spotlight whose cone is a pyramid. A sixth, the frustum, is in the program; the game never
   makes one. The lamps are sorted out by what they can reach, first for the system, then for 32 clusters, then for one. A hash over the
   lamps and their shadows tells whether there is anything to do.
2. **Materials** (`MaterialBuffers.h`, 0x140725FA0 and 0x140726440): the mean colour of each cluster's samples, from the albedo map.
3. **The sum** (`IndirectInputLighting.h`, 0x14076F0F0): `(bounce * scale + lamps) * albedo + emission`, then the tree above the clusters.
   The fourth channel is how much the value has changed.
4. **The sky** (`EnvironmentLighting.h`, 0x1407397A0): six pictures, and their smaller sizes.
5. **The lightmap** (`IrradianceSolver.h`, 0x140751FA0): groups whose light has hardly changed since they were solved are left alone. For
   the others, the colour of each pixel and, for each square of four, the direction the light comes from, spread over the texture with
   9/16, 3/16, 3/16 and 1/16 of the four next to a pixel.
6. **The bounce** (`BounceResampling.h`, 0x14073D340): each cluster takes the colour of its pixel, for the groups that were solved. With
   it the sum of step 3 changes, and the next solve has the light one bounce further. When the sum hardly changes any more, a system
   rests: after 2 to 11 passes in tests on three levels, and in the viewer after 7 in one level, 9 in another and 54 in the village
   (measured; the game's own functions, given the same lamps and places of the camera, take as many).

The sun's part of step 1 is dimmed by its shadow (`DirectionalVisibility.h`, 0x1407395F0).

## How the probes are solved

`ProbeSolver.h`, 0x14073B710 with 0x1407337B0, from the same sums as the lightmaps. A probe's light is kept as spherical harmonics of the
first order, twelve floats: for red, green and blue the light as a whole, and how much more of it comes from +x, +y and +z. For each cluster
in reach `(1, x, y, z)` of its direction is added, times its light and its weight. Lists of a group of type 24, one behind the other:

```
u16 for each cluster: a scale for all probes            u32 for each cluster, on a multiple of 4: which one
u16 for each system: how many clusters are its own      u16 for each system: not known
14 bytes free
half a byte for each probe and cluster: the root of the weight, filled up to whole bytes for each probe
u8 for each probe and cluster: the direction            s32 for each probe, on a multiple of 4: which one
```

A group whose light has changed by less than 1 % is left alone, as with the lightmaps. A **virtual probe** is the mean of two others. The
octree has the pairs: 890,673, and 609,575 of them name a virtual one, always one that comes before (measured), so the order matters.

## How the probes reach the picture

`PppiManager.h`; PPPI is retail's word, for "per-pixel probe interpolation". Every pixel without a lightmap finds the probes round it by
itself, in four volumes (0x140719FB0, 0x1407201B0, read):

| Volume | Size | Format | |
|---|---|---|---|
| `enl_pppi_ShAtlas_R`, `_G`, `_B` | 96 x 96 x 96 | R16G16B16A16_FLOAT | the four coefficients of a probe |
| `enl_pppi_Indirection` | 64 x 64 x 448 | R8G8B8A8_UNORM | which block of the atlas a place is in, and how wide that node is |

- **The atlas** is made of blocks of 3 x 3 x 3 texels, one for each node of an octree, so that the texture unit can blend between the
  probes. The same probe is in several blocks. The fullest level needs 13,251 nodes and has room for 32,768 (measured).
- **Voxels**: a cell is 32 of them wide, and the smallest node 2. Above the cells the tree goes on: each cell is also an eighth of a node of
  64 voxels, whose block has the corners of its cells.
- **The indirection** is seven grids of 64 x 64 x 64, one behind the other. The first has a texel for each voxel, each one after it a texel
  for twice the width. They lie round a point near the camera, in steps of 32 voxels. When it moves, a grid stays where it is, and the places
  that come in on one side take the texels of those that leave on the other. The point is 10 m from the camera along the z axis of its view
  (the stage can say otherwise). The camera looks along -z, so that is behind it (read).
- **Seams**: where cells meet, both have a probe at the same place. One of them gives its light to all texels of the place. A node can have
  places without a probe. Their texels take the nearest one of the block, and where two cells have the same gap, both take the same one.
- **When**: the light of a cell goes into the atlas after every solve that has changed it.
- **Left over**: when the camera jumps so far that a grid has no place in common with where it was, the texels of places without probes keep
  what they had (measured, with the game's own functions). Ours does the same.

Retail also notes how much of the sky each texel's probe sees, in memory that nothing reads (inferred), and can show coarser nodes far away,
which a setting turns off (0x14130B9DC).

## What the probes give back

A system without a lightmap (210 of the 364) has no pixels to take its bounce from. It asks the probes instead (`ProbeBounce.h`,
0x14073C0B0, read): each cluster has a place and a normal in type 23. The smallest eighth of the octree round the place gives up to eight
probes, each with its share. If something stands between them (type 20), only those count that the nearest one sees. Their light,
taken along the normal, is the light that comes back to the cluster. In the next pass it is part of what the cluster shines with.

## A quirk

It is kept as it is: when only the sun reaches a cluster of a system that other lamps reach too, the last one to three of its
fours take the normals of the next cluster's samples as well.

## Not known yet

- What type 22 says, and the second u16 for each system in a group of type 1.
- What sets the numbers of 31 bits of the probe sets. Two sets of one level have the same.

# Meshes (.rmesh, tpGxMeshHead) and materials

Tool: `tools/replicant_pack.py info|extract` shows and saves the header document and the raw buffers.
In C++: `src/libtp/gx/MeshHead.h`, `src/libtp/gx/ResMesh.h`, `src/libtp/gx/MaterialInstance.h`.
Status: **meshes complete, materials readable** - 74 meshes of 56 PACKs (174 shapes, 478 submeshes;
levels, characters with their levels of detail, weapons, effects) parse with the layouts below and every count adds up (measured);
all 5,770 materials of `common.arc` do too. For importing models today use WoefulWolf's Replicant2Blender (README, "Existing
tools").

## How a model is put together (measured, `chara/boss/tkh/tkh020`)

```
msh_tkh020   PACK  file tkh020.rmesh (tpGxMeshHead, 1,302,076 data bytes); imports the two materials
  mtl_tkh020_body_mt   PACK  asset only (the material is the .xap's embedded object); each material PACK imports
  mtl_tkh020_eyes_mt   PACK    tex_tkh020, material/master/master_rs_mlayer0 and system/graphic/gx_resident
    tex_tkh020         PACK  files tkh010_mt.bc / .orm / .noise / .e .rtex (2048x2048, 12 mips each)
```
Level-of-detail meshes are separate files: `lod1.rmesh` 308, `lod2.rmesh` 233, `lod3.rmesh` 56, beside 3,084 base
`.rmesh` (census). Many models also carry a Cavia-era skeleton file (`.cjf`, magic `CJF\x01` + a name such as
`NIER029_0406_02`) read by `tp::mot::ResCJF` / `CjfBinder`, and physics-bone files (`.pbc` = `tpMotPhyBoneCollision`,
`.pbs` = raw `CTFi`).

## The model: its levels of detail and when each is drawn

The PACK's `.xap` asset holds one embedded object, the model (type hash 0x8DDAB24E):

```
+0x00 u32 type | +0x04 float size on the screen below which nothing is drawn (0: never) | +0x08 u32 count, +0x0C rel -> levels
+0x10 u32 count, +0x14 rel -> materials
level (24):    u32 hash of its name | rel -> name of its .rmesh | float distance | float size on the screen | u32 count, rel -> slots
slot (16):     u32 hash, rel -> name of a material slot of the mesh | u32 hash, rel -> name of one of the materials
material (16): u32 hash, rel -> name | u32 hash, rel -> name of its PACK
```

It is a `tpGxMeshAssetV2` (the name is retail's), and `tp::gx::AssetMeshV2` hands it out. **The material of a slot** is the one that the
level names for it, and its PACK can have another name than the slot; a slot that the level does not know gets the first material
(0x1407D7250, 0x1408533B0, 0x1408532F0, read). In 12 of the levels' meshes, all of them stand-ins for shadows, the names differ (measured).

Read: `sub_1407D76D0`, which copies the sizes. Retail turns every size into a distance, for the view that is drawn
(`sub_1407D5C30`; `sub_140868010` for each place of a mesh that is drawn many times):

`distance = sqrt(pi * R * R * |P00 * P11| / (2 * (Scale * Size)^2))`

with R the length of the half diagonal of its box in the world and P the projection. The level drawn is the last one whose distance is not
greater than the depth of the box's middle in view space (`sub_1407D5200`, `sub_140868EB0`); the first has size 0 and is always the one to
start from. The whole mesh is left out when its middle is farther away, as a length, than the distance of the model's own size.
Scale is an option of the player's: 1, 0.8 or 0.5, and a fourth choice always draws the first level (`sub_1403B3DC0`). The fixed distances
of the file are 0 everywhere, and only used in a mode that `sub_1407D76D0` does not set.

Measured over the 3,085 PACKs named `msh_`, one of which has no model in it: 2,776 have one level, 75 two, 177 three and
56 four; 82 have a size below which they are not drawn, 0.01 to 0.2. The usual sizes are 0.85 and 0.5, 1, 0.6 and 0.3, or
0.2 and 0.05 for characters, and 0.1 alone or 0.5 and 0.1 for levels.

## tpGxMeshHead payload

```
+0x00 float[3]  bounding box min
+0x0C float[3]  bounding box max
+0x18 u32       vertex data size
+0x1C u32       vertex data word   bit 31 = data part, the rest = offset there (always 0)
+0x20 u32       index data size
+0x24 u32       index data word    0x8nnnnnnn: behind the vertices, at a multiple of 256
+0x28 u32       flags              bit 0: has a skin; bit 16: a piece of a level (29 of the 32 `msh_spl_*`); bit 30: always
+0x2C u32 count  +0x30 rel -> bones          (48 bytes each)
+0x34 u32 count  +0x38 rel -> skin bones     (140 bytes each)
+0x3C u32 count  +0x40 rel -> shapes         (40 bytes each)
+0x44 u32 count  +0x48 rel -> material slots (12 bytes each)
+0x4C u32 count  +0x50 rel -> submeshes      (40 bytes each)

bone (48):          rel -> name | s32 parent (-1: root; always before its children) | float[4] rotation (a unit quaternion, x y z w)
                    | float[3] scale | float[3] translation
skin bone (140):    rel -> name | s32 bone | float radius | float[4][4] rest matrix | float[4][4] its inverse
                    The vertices' bone indices count these. Beside a .cjf the word is -1 and the record goes with the skeleton's bone of the
                    same number; else it is the bone of this mesh with the name, and the rest matrix is seen from the parent (5,249 of
                    5,249 whose parent is in the list too; the others from the model). The transforms in the table of bones can be of
                    another pose. The inverse always goes from the model to the bone. Row after row, translation in the fourth column.
material slot (12): rel -> name | rel -> "" | u32 the most influences per vertex of the shapes that use it
                    The name is that of an imported material PACK without its folder and "mtl_", but for the case of the letters.
shape (40):         u64 offset of its indices (from the first index byte) | u32 bone | u32 vertex count | u32 index count
                    | u32 index size (2 or 4) | u32 influences per vertex (0: no skin) | u32 stream count | rel -> streams | pad
stream (24):        u64 offset (from the first vertex byte) | u32 semantic index | u32 stride | u8 semantic | pad
submesh (40):       u32 shape | u32 material slot | u32 first index (in the shape's list) | u32 index count
                    | float[3] box min | float[3] box max
```

Every attribute is a **stream of its own**, one value per vertex, tightly packed; retail makes one vertex buffer of each and one
index buffer per shape (read: `sub_140873DB0`). A submesh is one draw: a range of one shape's triangle list with one material.

| byte | semantic | stride | stored as |
|---|---|---|---|
| 0 | POSITION | 12 | R32G32B32_FLOAT |
| 1 | NORMAL | 4 | R8G8B8A8_SNORM, w = 0 |
| 2 | TANGENT | 4 | R8G8B8A8_SNORM, w = 1 or -1: `cross(normal, tangent) * w` points along +V; the shaders use its opposite, so green is up in the normal maps |
| 3 | COLOR | 4 | R8G8B8A8_UNORM |
| 4 | TEXCOORD (index 0 to 3) | 4 | R16G16_FLOAT |
| 5 | BONEINDEX | 4 | R8G8B8A8_UINT |
| 6 | BONEWEIGHT | 4, 8 or 12 | floats, one fewer than the influences: the last weight is what is missing to 1 |
| 7 | LIGHTMAPUV | 8 | R32G32_FLOAT; never in a mesh, it comes from the level's [.uvlmap](global_illumination.md) |

Read: the semantics in `sub_140878840` (tables 0x14151C150 and 0x14151C170, names at 0x14130DED0), the formats in `sub_140878760`
(tables from 0x140CF1028; a switch in it selects 32-bit texture coordinates). Measured over the 74 meshes: the strides, unit tangents and,
but for a few zeros, unit normals, the sign in w, which way the bitangent points (99.3 % of the triangles that have an area in UV).

**What was checked** (measured, all 74): the streams tile the vertex data with gaps of at most 7 bytes; no index reaches past its
shape's vertices; the submeshes of a shape cover its index list exactly; the header's box and every submesh's box equal the ones
computed from the positions, within 0.000001.

**The space**: right-handed, Y up, metres (inferred from sizes). Triangles wind clockwise seen from outside (99.3 %,
measured), which is what the G-buffer pass's rasterizer state keeps: cull back, front clockwise (read: the presets 0x14152BD10 and, for a two-sided material,
0x14152BCD0).

Positions are already in the mesh's own space, whatever the bone's transform says: the boxes only fit untransformed (measured).

## Materials: tpGxMaterialInstanceV2

A material PACK has no files: the `.xap` asset's `tpXonAssetHeader` carries one embedded object, a `tpGxMaterialInstanceV2`
(name and id `0x3ABE8760` read: 0x140039F00), and references to its texture PACK, its master material and `gx_resident`
(`pack_bxon.md`). `tp::gx::AssetMaterialInstanceV2` reads it in 0x140871C90:

```
+0x00 u32 0x3ABE8760
+0x04 name of the master material ("material/master/master_rs_standard")
+0x0C u32 count  +0x10 rel -> constant buffers (20): name ("CbStandard") | u32 0 | u32 count | rel -> parameters
                              parameter (36): name ("gUVScale") | float[4] value | 12 bytes, 0
+0x14 u32 count  +0x18 rel -> textures (20): name of the register ("texBaseColor") | name of the file ("wall.rtex") | u8 | pad
+0x1C u32 count  +0x20 rel -> variants (20): name ("TPUVAR_ENABLE_EMISSIVE_MAP") | u32 value | u32 0 | u32 0
+0x24 five pairs of bytes: is it set here, and to what (0x140871AC0, read): casts a shadow, distorts, two-sided, writes depth though
      transparent, blend mode: 0 opaque, 1 alpha test, 2 alpha, 3 add, 4 subtract, 5 multiply (0x1408A1E00, read)
(a "name" is a u32 FNV-1 hash and a rel -> text)
```

The values override the master's, found by name; a texture is found by its file name in the imported PACKs (read). All hashes of
all 5,770 materials in `common.arc` are the FNV-1 of their texts (measured). The blend mode: from 2 on a material leaves the
G-buffer for the transparent pass (read, `docs/renderer.md` 7); of the 1,160 with a 1, 1,046 have a `gAlphaThreshold` above 0, of the
other 4,610 one has (measured).

**A master material** is a `tpGxMaterialV2` (id `0x14C0245D`), read by the methods of `tp::gx::AssetMaterialV2`. It has every setting there is,
with its default, and says where the numbers go in the shader's constants:

```
+0x00 u32 0x14C0245D   +0x04 rel -> "rs_standard"
+0x08 u32 count  +0x0C rel -> pass programs (16): name of the pass ("gbuffer_pass") | name of the PACK ("material/program/...")
+0x10 u32 count  +0x14 rel -> constant buffers (20): name | u32 size in bytes | u32 count | rel -> parameters
                              parameter (36): name | float[4] default | u32 how many numbers | u32 offset | u8 0 float, 1 and 2 integer | pad
+0x18 u32 count  +0x1C rel -> textures, as above, with the default's file name
+0x20 u32 count  +0x24 rel -> variants, as above
+0x28 u8[5] casts a shadow, distorts, two-sided, writes depth though transparent, blend mode
```

**A pass program** is a `tpGxPassProgram` (id `0x09C6E2AC`): the table that leads from the switches to the shaders (0x1408726E0, 0x1408731D0,
read). `docs/renderer.md` 7 says how it is used.

```
+0x00 u32 0x09C6E2AC   +0x04 name
+0x0C u32 count  +0x10 rel -> switches (20): name ("TPSVAR_ENABLE_INSTANCING") | i32 default | i32 count | rel -> the values there are
+0x14 u32 count  +0x18 rel -> entries (12): u32 key | u32 number of the vertex shader | u32 number of the pixel shader
```

199 PACKs sit under `material/`, holding 32,857 precompiled shader blobs (`TPSB`, `.shbin`, most named by a 32-bit number) for the
master materials (census). The masters `master_rs_standard`, `master_rs_opaque_water` and `master_rs_xlu_tex` are the three that the
title scene uses.

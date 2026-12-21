# Meshes (.rmesh, tpGxMeshHead) and materials

Tool: `tools/replicant_pack.py info|extract` shows and saves the header document and the raw buffers.
Status: **partial** - the PACK side and the header's first fields are measured; the vertex layout and most tables are
not decoded. For importing models today use WoefulWolf's Replicant2Blender (README, "Existing tools").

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

## tpGxMeshHead payload (tkh020; offsets from the payload start)

```
+0x00 float[3]  bounding box min   (-1.134, -1.444, -6.711)
+0x0C float[3]  bounding box max   ( 1.134,  1.389,  6.717)
+0x18 u32       vertex data size   0x10CD00
+0x1C u32       vertex data word   0x80000000  (bit 31 = data part, offset 0)
+0x20 u32       index data size    0x3113C
+0x24 u32       index data word    0x8010CD00  (data part, right after the vertices)
+0x28 u32       0x40000001         (flags; not decoded)
+0x2C u32 48    +0x30 rel -> bones (48 bytes each)            measured: names + parent chain
+0x34 u32 42    +0x38 rel -> ?     (42 entries)
+0x3C u32 1     +0x40 rel -> ?
+0x44 u32 2     +0x48 rel -> ?     (2 = the PACK's material count; likely the material slots - inferred)
+0x4C u32 2     +0x50 rel -> ?
```
Vertex size + index size = 0x13DE3C = 1,302,076, the PACK's whole data part (measured), so a mesh file has exactly one
vertex blob and one index blob, sub-ranges of which the tables address (inferred).

Bone (48 bytes): `rel -> name`, `s32 parent` (-1 for the root; the first bones form a chain 0, 1, 2, 3 ...), then ten
floats. In the root and the first children they read `0 0 0 | 1 1 1 1 | 0 0 0` with the last three becoming
non-zero further down (`0 0 -1.073`), which fits rotation (3) / scale (3 + 1) / translation (3) - not confirmed.

## Materials

A material PACK has no files: the `.xap` asset's `tpXonAssetHeader` carries one embedded object and three references
(`pack_bxon.md`). The object begins `0x3ABE8760`, then the FNV-1 hash of its master material
(`0x7CA4F6EB` = `material/master/master_rs_mlayer0`), then parameter tables (not decoded). 199 PACKs sit under
`material/`, holding 32,857 precompiled shader blobs (`TPSB`, `.shbin`, most named by a 32-bit number) for the master
materials (census).

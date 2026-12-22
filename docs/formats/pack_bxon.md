# PACK (v4) and BXON (v3)

Tools: `tools/replicant_pack.py` (`info`, `extract`, `census`). Reader: `tools/replicant_fmt.py` `Pack`, `Bxon`.
In C++: `src/libtp/res/ResourcePack.h`, `src/libtp/xon/Bxon.h`.
Status: **container layouts complete** - every PACK in the game (19,162 + 473 DLC, 107,735 entries) parses with the
layouts below and 0 failures (measured, census). Payload schemas: decoded are `tpArchiveFileParam`, `tpGxTexHead`,
`tpGxMeshHead` but for its skin and the list part of `tpXonAssetHeader`; the other 88 types not yet.

Conventions used by both formats (libtp-wide):
- **Relative pointers**: an `s32` offset counted from the address of the field that holds it; 0 means null.
- **Padding** between records is made of `&` (0x26) runs followed by `@` (0x40) runs up to the next alignment; it is
  filler, not data (a debug-friendly fill: it shows up clearly in a hex view).
- Names are UTF-8, NUL-terminated, placed after the record that points at them.
- A name's hash is the FNV-1 of its text in every import, asset and file of every PACK (measured, `capgras_files verify`).

## PACK

Every file the archive index lists is one PACK. It has two parts: the **header part** (`header size` bytes from the
start: tables, names, every entry's header document) stays in memory; the **data part** (the rest: texture mips,
vertex and index buffers) is handed to the GPU and can be dropped.

```
0x00 char[4] "PACK"
0x04 u32     version (4)
0x08 u32     total size (header part + data part)
0x0C u32     header-part size
0x10 u32     data-part size
0x14 u32     import count        0x18 rel -> imports  (12 bytes each)
0x1C u32     asset count         0x20 rel -> assets   (20 bytes each)
0x24 u32     file count          0x28 rel -> files    (20 bytes each)

import (12):  u32 FNV-1 hash of the PACK name | rel -> name ("chara/boss/tkh/tkh020/tex_tkh020") | u32 flags
asset  (20):  u32 FNV-1 hash of the name | rel -> name ("msh_tkh020.xap") | u32 header-document size
              | rel -> header document (BXON) | rel -> a second blob (always "\x05error" in the shipped data)
file   (20):  u32 FNV-1 hash of the name | rel -> name ("tkh020.rmesh") | u32 header-document size
              | rel -> header document (BXON, or a raw older format) | u32 data word
              data word: bit 31 set = the file has bytes in the data part, at (word & 0x7FFFFFFF) from its start
```

- **Imports** are other PACKs this one needs loaded first: a mesh imports its materials, a material imports its
  texture PACK, the master material `material/master/master_rs_mlayer0` and `system/graphic/gx_resident`.
- An import with one of the two low **flag** bits set is not loaded: the loader hands its PACK reader the filter
  `(flags & 3) == 0` (read: 0x14086b7c0, asked in `sub_1408EDEE0`). The set ones are the shader programs of debug views that the
  master materials name (`debug_uv_pass_*`, `debug_lightmap_pass_*`, `albedo_pass_*`); of the 81 in `common.arc` 54 were
  not shipped, so a loader without the filter fails every master material (measured).
- **Assets** (`.xap`) are the PACK's public face: every PACK has exactly one, a `tpXonAssetHeader` (19,162 of them).
- **Files** carry the content: a texture (`.rtex`, `tpGxTexHead`), a mesh (`.rmesh`, `tpGxMeshHead`), a parameter
  document (`.bxon`, 92 types), a shader (`.shbin`, raw `TPSB`), or a raw older format (`.cmfl`, `.mdvl`, `.emt` ...).
  A file's data-part bytes run to the next file's data start (or the end of the part).

Example (`replicant_pack.py info` on `tex_fishs030`): header part 1,944 bytes, data part 437,040; one asset
`tex_fishs030.xap`; three files `fishs030_1.bc.rtex` (data +0x0), `.orm.rtex` (+0x2AAE0), `.n.rtex` (+0x40060).

The engine side: `tp::res::ResourcePack` (constructor `sub_1407B8720`; its name is a `tp::fnd::Text<128>`), loaded
through `tp::res::ResourceLoader` / `AssetArchive` with `tp::res::DecompressZstd` (RTTI). The magic and the version are compared
together, as one 64-bit number (read: `sub_1408EDEA0`).

**How a PACK is loaded** (read, unless marked). `ResourceLoader` 0x14086d5e0 looks the name up and hands a new pack to the thread
"ResLoad", which looks in a developer's folder first and then in the archives (0x14086d720, 0x14086d960); "ResDecompress"
threads unpack. `sub_1408EDEE0` then makes a resource of the first asset and of every file, by the last part of its name
("rtex", "bxon", 43 kinds in all), and notes the imports. Once a frame, `sub_14086DFB0` asks for the packs that a loaded one
imports, waits for them, and has "ResSetup" initialise the resources. A pack nobody holds any more goes away three frames later
on "ResRelease". The states carry the names the game's own debug print gives them (0x1407b9770): Newborn, Req_Load, LoadFile,
CreateAsset, Loaded, LoadFailed, Wait_Depend, Req_Init, Init, Complete, Ready, Req_Release, Release, Destory (sic),
Error_not_found, Error_not_found_DependResource.

## BXON

A typed document. 20-byte header, then the type name, then the payload:

```
0x00 char[4] "BXON"
0x04 u32     version (3)
0x08 u32     type id      (constant per type: tpArchiveFileParam 0x276C7934, tpXonAssetHeader 0x38FB29F0,
                           tpGxTexHead 0x2EA74106, tpGxMeshHead 0xB9470F88)
0x0C rel     -> type name ("tpGxTexHead")
0x10 rel     -> payload
```

The engine checks version and type id before reading a payload (read: `sub_14086F4C0` for `tpArchiveFileParam`,
the compare at 0x14086F4E9 for `tpXonAssetHeader` id `0x38FB29F0`, `sub_140892D20` for `tpGxTexHead`; each is a
one-line `version == 3 && id == ...` test). The type id
is **not** a hash of the type name (measured: CRC-32, inverted CRC-32, FNV-1, FNV-1a and xxHash32 of the names all
miss); a schema or layout hash is likely (inferred). `tp::xon::ResXon` / `XonIDDataClassInfo` (RTTI) are the run-time
side; XML versions of the same documents ship as `.act` files (`<xon:Document xmlns:xsi=...>`), so BXON is probably
compiled from XML authoring files (inferred).

### tpXonAssetHeader (every PACK's .xap asset)

```
payload:
  +0x00 u32 object count     +0x04 rel -> rel[object count]   each -> an embedded object (layout per object type)
  +0x08 u32 reference count  +0x0C rel -> references (12 bytes each)
reference (12): u32 FNV-1 hash of a PACK name | rel -> name | u32 0
```
For texture and mesh PACKs both counts are 0 (an empty header). A material's header has one object (it starts with
`0x3ABE8760` and the hash of its master material, `0x7CA4F6EB` = `material/master/master_rs_mlayer0`) and three
references (its texture PACK, the master material, `gx_resident`) - the same set as the PACK's imports. In a 1-in-97
sample of the game, 92 headers had both lists, 78 neither, 16 references only, 12 objects only (measured).

### The 92 payload types

The full list with counts is in `asset_catalogue.md`. Decoded so far: `tpArchiveFileParam` (`archives.md`),
`tpGxTexHead` (`textures.md`), `tpGxMeshHead` but for its skin (`meshes_materials.md`). The rest - `WeaponSpecPackage`,
`EnemySpecPackage`, `LevelData`, `WidgetParam`, `ExEnvironmentSettings` ... - are game parameters; a generic dumper
needs their schemas, which the exe holds as `XonIDDataClassInfo` registrations (not read yet).

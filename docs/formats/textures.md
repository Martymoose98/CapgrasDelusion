# Textures: .rtex (tpGxTexHead)

Tool: `tools/replicant_pack.py extract <tex PACK> <out>` writes every texture as `.dds` (DX10 header).
Reader: `tools/replicant_fmt.py` `TexHead`. In C++: `src/libtp/gx/TexHead.h`. Status: **complete for the shipped formats** - all 18,220 textures in the
census have a known format (measured); the conversion was checked by decoding `tex_fishs030`'s three maps with
Pillow and looking at them (a carp: base colour, ORM, normal).

A texture is a PACK file named `<name>.<role>.rtex`. Its header document is a BXON `tpGxTexHead`; its pixels are in the
PACK's data part at the file's data offset.

## tpGxTexHead payload

```
+0x00 u32 width
+0x04 u32 height
+0x08 u32 depth            (1 for 2D; slices for 3D)
+0x0C u32 mip count
+0x10 u32 data size        (bytes of pixel data)
+0x14 u32 data word        bit 31 = in the PACK data part; (word & 0x7FFFFFFF) = offset there
+0x18 u8  kind             1..5 = the pixels are handed over at creation (sub_1407DC580 sets usage 9, else 13)
+0x19 u8  format           -> table below
+0x1A u8  dimension        0 1D, 1 2D, 2 3D, 3 Cube  (-> tp::rhi texture type via 0x140CE2D58: 2,3,4,5)
+0x1B u8  flag             0 = the engine may drop top mips to fit its texture budget
+0x1C u32 subresource count  (= mips x array slices)
+0x20 rel -> subresources (40 bytes each)

subresource (40):
  u64 offset (from the texture's own data start) | u64 row pitch | u64 slice pitch
  u32 width | u32 height | u32 depth | u32 rows (block rows for BC formats)
```

Read in `sub_1407DC580` (the texture creation): it takes width, height, depth and mips from +0x00..+0x0C, skips top
mips while the smaller side is above the budget unless +0x1B is set, maps +0x1A through `0x140CE2D58` and +0x19 through
`0x140CE2D70`, and passes the data at `(+0x14 & 0x7FFFFFFF)` from the data part.

## Formats

`format byte -> tp::rhi format` is the table at `0x140CE2D70`; `tp::rhi format -> DXGI_FORMAT` is `sub_14079E270`
(a 66-entry table the compiler builds on the stack from 16-byte chunks; entries 64 and 65 are BC7). Joined:

| byte | DXGI | | byte | DXGI | | byte | DXGI |
|---|---|---|---|---|---|---|---|
| 0 | R32G32B32A32_FLOAT | | 9 | R8G8_UNORM | | 18 | BC2_UNORM_SRGB |
| 1 | R32G32B32_FLOAT | | 10 | R8_UNORM | | 19 | BC3_UNORM |
| 2 | R32G32_FLOAT | | 11 | B8G8R8A8_UNORM | | 20 | BC3_UNORM_SRGB |
| 3 | R32_FLOAT | | 12 | B8G8R8A8_UNORM_SRGB | | 21 | BC4_UNORM |
| 4 | R16G16B16A16_FLOAT | | 13 | B8G8R8X8_UNORM | | 22 | BC5_UNORM |
| 5 | R16G16_FLOAT | | 14 | B8G8R8X8_UNORM_SRGB | | 23 | BC6H_UF16 |
| 6 | R16_FLOAT | | 15 | BC1_UNORM | | 24 | BC6H_SF16 |
| 7 | R8G8B8A8_UNORM | | 16 | BC1_UNORM_SRGB | | 25 | BC7_UNORM |
| 8 | R8G8B8A8_UNORM_SRGB | | 17 | BC2_UNORM | | 26 | BC7_UNORM_SRGB |

In use (measured, census): BC1 5,053, BC3 sRGB 4,291, BC5 4,051, BC1 sRGB 3,336, BC3 1,243, BC6H UF16 93, BC2 61,
BC2 sRGB 31, RGBA8 sRGB 15, RGBA8 14, BGRA8 11, BC7 sRGB 6, R8 5, BC7 5, RGBA32F 3, RGBA16F 2. The DLC: BC1 96,
BC5 64, BC1 sRGB 58, BC3 24, BC3 sRGB 12.

## Roles (the part before .rtex)

`bc` base colour (BC3 sRGB or BC1 sRGB), `n` normal (BC5, two channels - rebuild Z), `orm` occlusion / roughness /
metalness packed (BC1), `e` emissive, `bm`, `cv`, `noise`, `mask` / `maskc` / `maskd`, `th`, `ao`, `lm` (light map),
`s`, `d`, `l`, `dn`; `linear` marks a non-sRGB variant (`n.linear`, `orm.linear`). Counts are in `asset_catalogue.md`.

## The DDS the tool writes

A DX10-header DDS with the DXGI format above, every subresource in D3D order (slice-major, then mips), rows repacked
tightly (the game pads rows to its pitch). texconv, RenderDoc, Visual Studio and recent Paint.NET open BC7/BC6H and the
sRGB variants; Pillow opens BC1/BC5 but not `BC3_UNORM_SRGB` (patch the DXGI id at offset 128 from 78 to 77 to view
one there, which is what the check above did).

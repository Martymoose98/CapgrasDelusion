# info.arc and the .arc archives

Tool: `tools/replicant_arc.py` (`list`, `extract`, `stats`, `hash`). Reader: `tools/replicant_fmt.py` `ArchiveIndex`.
In C++: `src/libtp/res/AssetArchive.h`.
Status: **complete for reading** - every one of the 19,162 base-game files and 473 DLC files extracts and parses as a
PACK (measured, `replicant_pack.py census`).

## The files

| File | Size | What it is |
|---|---|---|
| `data/info.arc` | 707,443 | the index: one zstd frame -> a BXON `tpArchiveFileParam` (1,790,323 bytes) |
| `data/common.arc` | 9.7 MB | archive 2, **whole**: read and decompressed in one piece at boot; 11,779 small files |
| `data/lang1.arc`, `lang2.arc` | 592 / 816 | archives 0 and 1, on demand: the per-language font/text PACK lists |
| `data/param.arc` | 504 MB | archive 3, on demand: 250 parameter PACKs |
| `data/init.arc` | 8.4 GB | archive 4, on demand: 3,533 files |
| `data/stream.arc` | 12.8 GB | archive 5, **streamed**: 3,593 files |
| `dlc/dlc01/info.arc` + `dlc01.arc` | 13 KB / 1.3 GB | the DLC's own index (one archive, 473 files) |
| `data/movie/*.arc` | | not archives - see `audio_movies_text.md` (MARC-wrapped WMV) |

The engine side (read): `sub_1408ED1F0` builds `<data>/info.arc`, loads it through `sub_1408ED730` (read the file,
`ZSTD_getDecompressedSize` of the first frame, decompress in a static workspace of 0x40000 bytes), checks the BXON with `sub_14086F4C0`
(version 3, type id `0x276C7934`), then loads an optional `directory.arc` (a second BXON checked by `sub_14086F4A0`,
type id `0x1B7BB062`; not shipped) and opens each archive by its load kind: 0 -> `sub_1408ED730` (load whole), 1 ->
`sub_1408ED8F0` (open for reads; a failure is ignored), 2 -> nothing until the first file of it is asked for. Each archive slot is 304 bytes
(`tp::fnd::Text<256>` path, kind, the entry's word at +0x04, the unpacked bytes, the open file).

One index and its archives are a `tp::res::AssetArchive` (192 bytes). A `tp::res::AssetArchiveContainer` holds one of its own
and a list of more, each added by a root folder that goes in front of every path (read: `sub_1408ECAD0`, which refuses a root
it already has). That the list is for the DLC is inferred.

## Single files instead of archives

The loader can also read a PACK as a file of its own, from a developer's folder that the program names: `../build_assets/rom/pc/`, seen from
where it was started (0x14086D720, read: the folder, the PACK's name, and the file as it is, not packed). **But not beside the archives.** The
job of the thread "ResLoad" asks once whether an `info.arc` is open (0x14086E860 with 0x1408ED720, read). If one is, every file comes out of
the archives, and one that they do not have fails without a look into the folder (0x14086D960, read); if none is, every file comes from the
folder. So a changed file cannot simply be laid beside the archives, as it can in NieR:Automata. In C++: `ResourceLoader::ReadPack`, which
does the same.

At the start the loader does not even look whether the archives could be opened (0x14086D010, read). Ours does: if the folder of single files
is missing as well, it says that the game is not there.

## tpArchiveFileParam (the BXON payload of info.arc)

All pointers are libtp relative pointers: an `s32` counted from the field's own address, 0 = null.

```
payload:
  +0x00 u32  archive count (6)
  +0x04 rel  -> archive entries (12 bytes each)
  +0x08 u32  file count (19,162)
  +0x0C rel  -> file entries (28 bytes each), sorted by hash

archive entry (12):
  +0x00 rel  -> name ("common.arc"), relative to the index's folder
  +0x04 u32  4 (always): the files' offsets count in units of 1 << this (read: sub_1408ECFF0)
  +0x08 u8   load kind: 0 = whole (loaded at boot), 1 = on demand, 2 = streamed
  +0x09 u8[3] padding ('@')

file entry (28):
  +0x00 u32  FNV-1 hash of the name
  +0x04 rel  -> name, no extension ("chara/boss/tkh/tkh020/msh_tkh020")
  +0x08 u32  offset / 16 (in the archive file; for a whole archive, in its DECOMPRESSED bytes)
  +0x0C u32  compressed size (= the size when not compressed)
  +0x10 u32  the PACK's header-part size (decompressed)
  +0x14 u32  the PACK's data-part size (decompressed; 0 for files without GPU data)
  +0x18 u8   archive index
  +0x19 u8   1 = a zstd frame in the archive; 0 = stored in a whole archive (common.arc)
  +0x1A u8[2] padding ('@')
```

**Name hash: 32-bit FNV-1** (multiply by 0x01000193, then xor the byte; basis 0x811C9DC5) over the UTF-8 path
(measured: matches every shipped entry). `replicant_arc.py hash <name>` computes it. The engine walks the sorted hashes from the
front and compares nothing else (read: `sub_1408ECFF0`); `ArchiveIndex.find` binary-searches and compares the name.

**Offsets are in 16-byte units.** The archives are 12.8 GB at most, so `u32 * 16` reaches 64 GB. Frames in
`init.arc` / `stream.arc` start on 16-byte boundaries (the 4-byte zstd magic `28 B5 2F FD` is at `offset16 * 16`).

**common.arc is different**: it is one zstd frame (measured: 31,652,080 bytes unpacked), decompressed in one go into one
blob; its entries (flag 0) are slices of that blob at `offset16 * 16`, `compressed size` bytes long. 404 of them have a
data part too (measured).

## Decompressed size

`header part + data part` = the PACK's total size (checked: `tex_fishs030` 1,944 + 437,040 = 438,984, the size in the
PACK header). `replicant_fmt.ArchiveIndex.read_header_part` decompresses only the header part, which is how the
census reads 21 GB of archives in minutes.

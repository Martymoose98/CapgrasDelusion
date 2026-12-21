# Sound, movies and text

## Sound: Wwise file packages (data/sound/*.pck)

| File | Size | Holds |
|---|---|---|
| `info.pck` | 5.3 MB | sound banks (the first bank header sits at 0xF8) |
| `media.pck` | 156 MB | in-memory media |
| `stream.pck`, `stream2.pck` | 640 MB, 596 MB | streamed `.wem` media |

Standard Audiokinetic **AKPK** packages (`41 4B 50 4B` "AKPK", header size, version 1, then the language map, the
bank table and the file tables - the first strings are UTF-16 language names such as `english`). Bank format version
**134** (measured: the `BKHD` chunk in `info.pck`), which community tables put at Wwise 2019.2. Automata ships its
banks as loose files under `data\sound` (`Init.bnk`, per-language folders, `WwiseInfo.wai` / `WwiseStreamInfo.wai` /
`WwiseVoiceInfo.wai`) with bank format **113** (measured: `Init.bnk`).

Existing tools read these: wwiser (banks, event names), vgmstream (`.wem` playback/conversion), QuickBMS Wwise
scripts for unpacking AKPK. None written here.

The engine side: `tp::sound::SoundManager` (`BankInfo`, `FileIdInfo`, `PrepareInfo`, `FilterNode`), `tp::sound::GameObject`,
`tp::fwk::SoundObjPool`, `TaskSound`; the exe exports the Wwise API (329 exports) like Automata's does.

## Movies: MARC-wrapped ASF (data/movie/*.arc)

Tool: `tools/replicant_movie.py <MOVIE_*.arc | folder> [out]` writes playable `.wmv` files (checked on
`MOVIE_EID_9400_memory.arc`: 55,063,748 payload bytes starting with the ASF header GUID).

```
0x00 char[4] "MARC"
0x04 u32     version (1)
0x08 u32     header size (0x18)
0x0C u32     0
0x10 u64     payload size (= file size - 0x18)
0x18 ...     an ASF / Windows Media file (GUID 75B22630-668E-11CF-A6D9-00AA0062CE6C)
```
Nine movies: `MOVIE_ATRACT_GESTALT`, `MOVIE_ATRACT_REPLICANT`, `MOVIE_EID_2000`, `_4430`, `_6000`, `_6000_a`,
`_6000_b`, `_9400_ending`, `_9400_memory`. Played through Windows Media Foundation (`MFReadWrite.dll`;
`tp::movie::MovieManager`, `MovieReaderWin`, `CMFByteStream` - an `IMFByteStream` over the file). Automata uses CRI
Sofdec `.usm` instead.

`info.arc` also lists one `movie/` PACK and one `sound/` PACK (metadata, not the media).

## Text

- **Captions and per-language text** are plain tab-separated UTF-8 inside PACK files: `.<lang>.cap` (captions; the
  first line starts with a version number such as `1000`), `.<lang>.tkd`, `.inw`, `.raw`, `.txd`, `.tnd`; languages
  `cs ct de en es fr it ja kr`. They open in any text editor once `replicant_pack.py extract` has written the
  `.header` blobs.
- **Text tables** live in `snow/text/` (`text_common`, `talk_all`, `radio_all`, `info_all`, `caption_all` - names the
  exe loads, measured from its strings); text ids are an enum (`xp::TextID`, RTTI).
- **Fonts**: `ui/font/<lang>_0` PACKs, imported by `lang1.arc` / `lang2.arc`'s `lang_<lang>.xap`; SDF fonts
  (`tpTandaFontSdfParam`, `tp::tanda::ResFontSdf`).
- lehieugch68's NieR Text Tool (README) is a community editor for the game's text; not tested here.

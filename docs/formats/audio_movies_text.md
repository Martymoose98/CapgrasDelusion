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
scripts for unpacking AKPK. What `capgras` plays of it is in [sound_banks.md](sound_banks.md).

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
  exe loads, measured from its strings); text ids are an enum (`xp::TextID`, RTTI). `nier_text.txd` in `text_common` has one text a
  line: its number, then Japanese, English, French, German, Italian, Spanish, Simplified Chinese, Traditional Chinese and Korean, with
  tabs between them. The class is `CTextDataMan` (0x1400d7bd0; the name is in one of its messages). It puts the player's name in the
  place of `<NIER>`, and gives `<NoText>` for a number it does not have. In C++: `src/game/TextDataMan.h`.
- **The windows' texts**: `InfoWindow.<language>.inw` in `snow/text/info_all`, one file a language. Rows end in `\r\n`, the 14 columns
  are separated by tabs, and a line break inside a text is a plain `\n`. Column 0 is the number, column 4 a name, column 12 the title,
  column 13 the text (0x140460a10). The other columns were not read. Several rows can have one number and are shown one after the
  other. In C++: `src/game/InfoWindow.h`.
- A window's text has tags, taken apart by 0x140462bf0 (read; names at 0x1412e2198):

  | Tag | What it does |
  |---|---|
  | `<ALT=n>...</ALT>` | a choice. n names the row to go on with, -1 none; instead there can be a call, `<ALT=-1,<CB=name>>` |
  | `<@ALT=n>...</ALT>` | the same, to be chosen at first |
  | `<CANCEL=n>` | the choice of the cancel button |
  | `<LIST=n>...</LIST>`, `<@LIST=n>` | as `ALT`, but in lines of the text (inferred) |
  | `<SE=n>`, `<WAIT=n>`, `<ICON=n>`, `<FONT ...>...</FONT>` | a sound, a pause, a picture, a colour (from the names) |

  A tag's own line break belongs to it. In the windows with buttons the marks of `<@ALT>` and `<CANCEL>` have no effect
  ([title_screen.md](../title_screen.md), section 2.5).
- lehieugch68's NieR Text Tool (README) is a community editor for the game's text; not tested here.

## Fonts: .bfnt (tpTandaFontSdfParam)

In C++: `src/libtp/tanda/ResFontSdf.h` (the file), `TextLayout.h` (the letters' places). Status: **decoded**, but for one number
(measured on the English font, read in 0x140838250, 0x14005bd90 and 0x1400669c0).

A PACK `ui/font/<language>_0` holds one `.bfnt` and its atlas, a `.rtex` of 8 bits a channel. A PACK `ui/lang/lang_<language>` only
imports the fonts of a language: `jp`, `en` (all European ones), `cn_s`, `cn_o`, `kr` (table at 0x140ac6180).

```
+0x00 rel       name
+0x04 float     baseline of a line that is centred or at the bottom of its box
+0x08 float     the lowest point, negative
+0x0C float     not known; twice the size
+0x10 float     baseline of the first line of a text at the top of its box
+0x14 float     how many pixels the distances reach from 0 to 1
+0x18 u16       the size all of this is measured in (52)
+0x1C table     -> glyphs (40 bytes, sorted by character)
+0x24 table     -> textures (12): u32 hash, rel name without ".rtex" | u16 width, height

glyph: u32 character | float u0, v0, u1, v1 | float offset x, offset y (from the pen on the baseline, down is positive) | float advance
       | u16 width, height | u8 texture | u8 channel | u8 1: the distance is the middle one of red, green and blue
```

Each of the four channels holds other letters. A value is the distance to the letter's edge, 0.5 on the edge. The pixel shader
`tanda_2d_p` (read in its bytecode) turns it into coverage with a smooth step that is one pixel wide: from `0.5 - w / 2` to `0.5 + w / 2`,
`w` being the sum of the distance's changes to the next pixel to the right and below. An outline moves the outer edge down to
`0.5 - width` and fills the space between with the second colour.

Behind a text's layer in a `.tanda` file (72 bytes):

```
+0x00 rel       the artist's text                  +0x04 u32, rel  the font's name ("font_0", which is no file's name)
+0x0C float[3]  colour                             +0x18 float[3]  outline colour
+0x24 float[4]  box: x, y, width, height           +0x34 float[2]  scale of the letters
+0x3C i16       tracking, in 2000ths of a letter's own advance
+0x3E i16       line height (0: 1.2 times the size)
+0x40 u8        size                               +0x41 u8        outline width in pixels
+0x42 u8        0 left, 1 right, 2 centre, 3 to 5 justified
+0x43 u8        0 top, 1 middle, 2 bottom          +0x47 u8        1: it has a box
```

The font's name matches no file, so the game takes the first font of the language's PACK that has the character (0x1400865b0, read). The
characters 1 to 9 inside a text start codes (0x14005cee0, read): 1 a picture, 2 a size, 3 colours, 4 a font, 5 another text. Ours has the
pictures, whose numbers are in [messages.md](messages.md), section 2; it leaves the others out, as well as breaking lines at the edge of the
box.

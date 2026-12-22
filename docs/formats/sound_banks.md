# Sound: packages, banks and Vorbis

How a sound's number becomes samples. In C++: `src/game/SoundMap.h` and `TaskSound.h` (the game's side), `src/wwise/` (our stand-in for
Audiokinetic's Wwise, whose code and headers are not used). Status: **enough for the title** - sounds, music with its loop, states and
volumes. The loader and the objects follow retail's functions; what plays them is still a small engine of our own. The banks are version 134 (Wwise 2019.2). wwiser documents the format far beyond what is here.

## From a number to an event

`param/xon/sound_list` holds `sound_param.bxon` (type `SoundParam`, id 0x5B51B010): three tables, music 197, effects 2,947, voices. An
effect is `u32 hash, rel name, u8 flags` (12 bytes), a piece of music `u32 hash, rel name`. The number the game uses is the one in the
name: `se000002_core_sys_decide_02` is effect 2. The hash is FNV-1 of the name, which is also Wwise's number for the event (measured:
all the title's events are found that way), so nothing has to be translated.

## Packages (.pck)

```
"AKPK", u32 header size, u32 version 1, u32 sizes of four tables: languages, banks, streams, externals
table:     u32 count, records
language:  u32 offset of its name (UTF-16) in the table, u32 id        "sfx" is the one for all
file (20): u32 id, u32 block size, u32 size, u32 first block, u32 language id
```

`info.pck` has the banks with the objects, `media.pck` those with short sounds, `stream.pck` and `stream2.pck` 17,841 single files.

## Banks

Chunks `name, u32 size`: `BKHD` (u32 version), `DIDX` (12 bytes per sound: id, offset in DATA, size), `DATA`, and `HIRC` with the objects:
`u32 count`, then `u8 type, u32 size, u32 id, record`. The loader is 0x1409ba9c0, the objects 0x1409bcc90, the part that every node has
0x1409d4490 (read). The order of the records' fields is in `src/wwise/CAkParameterNodeBase.cpp`, `CAkEvent.cpp` and `CAkMusicNode.cpp`. It
was checked on all 30,681 sounds, containers and music objects of the base game: read this way, every record ends exactly where its size
says (measured).

| Type | | Type | | Type | |
|---|---|---|---|---|---|
| 1 | state | 7 | actor mixer | 13 | music playlist |
| 2 | sound | 8 | bus | 14 | attenuation |
| 3 | action | 9 | blend container | 16, 17 | effects, shared and own |
| 4 | event | 10 | music segment | 18 | auxiliary bus |
| 5 | random or sequence container | 11 | music track | 19, 20, 22 | modulators |
| 6 | switch container | 12 | music switch | 21 | output device |

- The bank `init` comes first: its buses have to be there before a node names one, else the bank is refused. A parent may be missing; it
  comes later in the bank and names its children.
- Counts of actions, states and the numbers of RTPC properties are written in groups of seven bits, the highest first.
- An object that two banks bring exists once and is counted. A bank that goes lets go of its objects, the last first.

- An event (4) names actions (3); of these the title needs "play" 0x04, "set state" 0x12 and "post event" 0x21.
- A sound (2) names a source. Its volume in decibels is the sum along its parents and their buses.
- Music: the event `music_init` starts one switch object (12) for all of the game's music. It has a decision tree over two groups of
  states; an event such as `bgm_130230_na_title_d` only sets a state, and the tree leads to a playlist (13), whose segments (10) have
  tracks (11), which cut pieces out of streamed files. The title's pieces are an intro of 13.714 s, once, and 68.571 s forever, both from
  the same file.

## Vorbis (.wem, format 0xFFFF)

A RIFF file. The `fmt ` chunk has 66 bytes:

```
+0x00 u16 0xFFFF, u16 channels, u32 rate, u32 bytes per second, u16 0, u16 0, u16 48, u16 0
+0x14 u32 channel mask       +0x18 u32 frames            +0x1C u32 loop start, +0x20 u32 loop end (packets)
+0x24 u16, u16 loop extras   +0x28 u32 seek table size   +0x2C u32 offset of the first sound packet
+0x30 u16 largest packet, u16 extra frames of the last   +0x34 u32, u32 memory   +0x3C u32 codebook hash
+0x40 u8 short block, u8 long block (powers of two)
```

`data` holds the seek table, the setup packet and the sound packets, each with a `u16` size in front. Compared with Xiph's Vorbis I
specification:

- The setup starts with the number of codebooks and names each by 10 bits. The books are in the engine: 598 of them, 71,991 bytes, in the
  game's program at 0x140D3AD40 (measured). `capgras` reads them out of the player's copy; they are not in this repository.
- A packed book: `u4` dimensions, `u14` entries, ordered or not, for unordered ones `u3` width of the lengths, and one bit instead of the
  lookup type. A book that ends on a full byte is followed by an empty one.
- There is no time setup, floors are all type 1, mappings all type 0, and modes only have the block flag and the mapping.
- A packet starts with its mode, without the packet type and without the shapes of its neighbours, which follow from their modes.

Checked: five of the title's files decode to the same samples as ffmpeg makes of them once they are rebuilt as ordinary Ogg files, within
0.0000005 of full scale. A minute and a half of music takes an eighth of a second.

## Open

- Random and switch containers, effects, 3D positions, real-time settings (RTPCs, so also the volume sliders), transitions between
  pieces of music: ours cuts, and fades out in one second when the title is left.
- The voices' table in `SoundParam`, and the effects' flags.

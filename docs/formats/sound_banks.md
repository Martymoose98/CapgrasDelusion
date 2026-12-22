# Sound: packages, banks and Vorbis

How a sound's number becomes samples. In C++: `src/game/SoundMap.h` and `TaskSound.h` (the game's side), `src/wwise/` (the sound engine
rebuilt from the game's program; Audiokinetic's code and headers are not used). Status: **enough for the title** - sounds, music with its
loop and its changes from one piece to the next, states, volumes and fades. All of it follows retail's functions. The banks are version 134
(Wwise 2019.2). wwiser documents the format far beyond what is here.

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

- An event (4) names actions (3), see below.
- A sound (2) names a source. Its volume in decibels is the sum along its parents and their buses.
- Music: the event `music_init` starts one switch object (12) for all of the game's music. It has a decision tree over two groups of
  states; an event such as `bgm_130230_na_title_d` only sets a state, and the tree leads to a playlist (13), whose segments (10) have
  tracks (11), which cut pieces out of streamed files. The title's pieces are an intro of 13.714 s, once, and 68.571 s forever, both from
  the same file.

## Events and actions

The game only leaves messages: post this event on that object, stop what it started, register an object. Once a frame it calls
`RenderAudio`, and the engine's thread carries out everything up to that call (0x140991480). It works in steps of 1024 frames, 21.3 ms
(0x140974010), with four such buffers ahead of the device: messages, then actions whose time has come, then the mix (0x140990860).

An action's record: `u16 type, u32 target, u8 target is a bus`, properties (`u8 count`, numbers, values), properties with bounds, then the
part of its kind (0x1409ec090). The upper half of the type is the kind (0x1409eb9b0), the lower half says on what: 2 the target, 3 the
target's sounds on the event's object, 4 and 5 the same for everything. In the base game's banks (measured):

| Kind | | Number | Own part |
|---|---|---|---|
| 0x04 | play | 12,841 | `u8 fade curve, u32 bank` |
| 0x19 | set a switch of the object | 763 | `u32 group, u32 switch` |
| 0x0C, 0x0D | change a bus's volume, take it back | 434 | `u8 curve, u8 meaning, f32 value, f32 from, f32 to`, exceptions |
| 0x12 | set a state | 293 | `u32 group, u32 state` |
| 0x01, 0x02, 0x03 | stop, pause, resume | 322 | `u8 curve, u8 flags`, exceptions |
| 0x21 | play another event | 149 | |
| 0x13, 0x14 | set a value of the game, take it back | 121 | `u8 curve, u8 at once`, then as 0x0C |
| 0x10 | follow states | 16 | |
| 0x06, 0x07, 0x0E, 0x0F | mute, unmute, low pass | 6 | |

- Property 15 is a delay and 16 a fade, both in milliseconds; 17 is the chance that "play" does anything, in percent (207 actions).
- A fade takes a whole number of steps, rounded up, counted in 21 ms. There are nine curves (0x140a05e40); on the way down each but the two
  S curves is mirrored. Ours give what retail's function gives, to the last or the last but one bit (5,427 values, retail's code run in an
  emulator).
- In every step the engine takes its messages first, then moves all fades on to the next tick, and only then makes the sounds: a fade is
  one step in when it is heard first (0x140990860). One that is started later in the step, by the music, waits a step and then does two.
- "Stop" without a fade still lets the sound out over one step, "pause" and "resume" likewise.
- A stop also forgets actions that wait below its target, a pause puts them aside, and they come back with the time they had left
  (0x140993ed0, 0x140990380, 0x140993630).
- Everything that is started on a node takes the sum of the node's own properties, of all nodes above it and of the buses it goes through:
  the bank's values, a part by chance, changes by actions, states, and curves over values of the game (0x1409ed1c0, 0x1409d1570).
- An event is over when no action waits and no sound plays; then the caller is told (0x1409b5b30).

## Containers

| | Own part of the record, behind the common one | In the base game (measured) |
|---|---|---|
| random, sequence (0x1409c31d0) | `u16 rounds, u16 from, u16 to, f32 time, f32 from, f32 to, u16 avoid, u8 transition, u8 shuffled, u8 mode, u8 flags`, children, `u16` count of `u32 node, i32 weight` | 4,216; 115 play on by themselves, the others one child each time |
| switch (0x140a0b0c0) | `u8 kind of group, u32 group, u32 default, u8 continuous`, children, cases with their nodes, settings of each node | 274, none continuous |
| blend (0x140a0d440) | children, layers, `u8 continuous` | 839, none with layers |

- Flags of a random container: 1 weighted, 2 starts anew every time, 4 a sequence turns back at its end, 8 goes on by itself, 16 one memory
  for all objects.
- Random: a number below the weight of what may be chosen is drawn, and the children are gone along until it is reached. The last ones
  (usually one) may not come again. Shuffled: nothing comes twice in a round (0x1409c2a30).
- Between the children of one that plays on: 0 nothing, 1 and 2 a cross fade, 3 a pause, 4 on the sample, 5 at a fixed rate. The base game
  has 0 and 2 (six that play on, 200 ms to 2 s). When a sound begins, the next one is chosen, to start at the sound's length less the
  fade, which is at most half of it. The one then fades out while the other fades in, 1 in a line, 2 along a sine, which keeps the power
  (0x140a0ee50, 0x140a0f3f0, 0x1409f2ff0). A sound that ends in the middle of the event's own fade hands the rest on to the next one
  (0x140a0f690).
- The chance itself is `x = x * 0x5851f42d4c957f2d + 1`, of which the upper 31 bits are used.

## Values, states and global settings

The bank `init` has a chunk `STMG` (0x1409bc690): `f32` volume below which nothing plays (-80 dB), `u16` voices (256), `u16` virtual ones
(50), 16 groups of states with the time a change takes, and 45 values the game can set, with their defaults.

- `SYS_MASTER`, `BGM_MASTER`, `SE_MASTER` and `VOICE_MASTER` are the player's volumes, 0 to 1. Each is a curve over the volume of a bus.
- `BGM_Fader` ends the music: the game turns it down frame by frame and then posts `music_stop` (0x1403c7e60).
- A curve can have the scale "volume": its height h stands for 20 log10(1 + h) decibels below 0, and nothing is left at -1 (0x140981080).

## Music

One switch object holds all of it: 187 combinations of two groups of states lead to 174 playlists, 4 segments and 4 smaller switch objects
(measured). Everything counts in frames: a time in milliseconds is rounded to the nearest one when the bank is read.

- A **segment** has an entry and an exit (`u32` number, `f64` milliseconds; the first and the last marker). The next segment's entry lies on
  this one's exit; what is before the one and behind the other sounds over the neighbour, if the rule between them allows it.
- A **track** cuts pieces out of files, each with up to five curves: its volume (-1 to 0, retail adds 1), two filters, a fade in and one
  out. A piece ends on the frame, without a fade; one with a fade in begins with a tick, a little more or less of the file being taken
  (0x140a2f1d0).
- A **playlist** is a tree of groups and segments, each with a number of rounds, 0 for ever. Three segments are always known ahead
  (0x140a3fe40).
- A file is started 190 ms before it is needed, unless it is played from its start, which is in the bank (0x140a3a860). A piece that begins
  further in is therefore heard 190 ms after its event.

A **rule** says how one piece gives way to another: the last one that fits is taken, and it can name segments as well as playlists
(0x140a32150). It has a fade out and a fade in, each with a time, a curve and an offset, and

- where the old one may be left: at once (84 of the 90 rules between playlists), at the next bar (3), at its exit (3);
- where the new one is entered: at its entry, or as far in as the old one is (72 rules, all with the piece of the playlist to jump to). This
  is how the calm and the wild version of a piece change places without missing a beat.

The place where they meet is the first one that leaves time for the old one's fade, for the new one's and for the disk (0x140a41280). By
the usual rule both fades take four seconds and cross in the middle, two seconds after the change of state. The old playlist goes on while
it fades when its offset is positive; else it starts no segment behind that place. A change that leads to what is playing already leaves it
alone, and takes back a fade that is under way.

Checked: the title's music is the same to the bit for 230 s as when it was put together from the bank's numbers alone; four kinds of changes
lie on the frame that the bank's numbers give, with both fades as the rules say and nothing else in the mix; all 187 states and those of the
smaller switch objects were gone through.

## Modulators

A modulator is a value between 0 and 1 that moves by itself once a sound sets it off, and a property can follow it by a curve as it
follows a value of the game. The records (types 19, 20, 22) are settings only: a count, their numbers, then their values. The game has 26,
with 64 curves over them (measured): 43 on the volume, 14 on the pitch, 7 on the two filters.

| Type | Settings (number) | In the game |
|---|---|---|
| 19, a slow wave (0x1409e1110) | depth 2, swelling up 3, frequency 4, shape 5, smoothing 6 | 12: sines and steps by chance, 0.1 to 1.5 Hz |
| 20, an envelope (0x1409e0920) | attack 9, how high it is in the middle of it 10, decay 11, what stays 12, release 14 | 12 |
| 22, the time (0x1409e1960) | duration 16, repetitions 17, speed 18 | 2 of 3 s |

- Setting 0 says who shares a running one: every sound its own (0), all sounds of an event on an object (1; all but one), an object (2), or
  everything (3). A sound that follows another one in a container that plays on sets nothing off, but shares what is still running.
- A volume that follows a wave or an envelope is a factor on the samples, moving in a line over the tick, or worked out for every frame when
  the attack or the decay takes less than two ticks (0x1409e50a0, 0x140a00c50). The factor lies on the line between the curve's first two
  points as volumes, not as decibels. All else is taken once a tick.
- The smoothing of a wave is a filter laid out for one value per frame, but one value per tick goes through it (0x1409e3740, 0x1409e4b50):
  the steps by chance glide into each other for a second or so.

Checked: retail's own functions, run in an emulator, give the same numbers to the last bit for all 26, and for 140 with settings by chance
but for one overflow of retail that the game never meets; six events of the game played with and without them differ as the settings say.

## From a file to the speakers

The game has 28,937 sound files (measured, both languages): 26,244 of one channel, 1,026 of those at 32 kHz, 2,552 of two and 141 of six;
556 have a loop in a `smpl` chunk (its start at +44, its last frame at +48). 421 sounds are made by the engine: silence of a set length,
and a few sine tones; their settings are in an object of type 17.

1. Read, with loops: property 58 says how often, 0 forever. The last time goes on behind the loop.
2. Rate and pitch: straight lines between two samples, in steps of 1/65536 (0x140a11ee0). A new pitch is reached over 1024 frames.
3. Modulators of the volume, then the sound's own effects.
4. A low and a high pass filter of two poles each (Butterworth; 0x1409f7b10, 0x1409f7690). Settings go from 0 to 100: below 30 the low pass
   lies at 7000 + 433.3 (30 - x) Hz, above at 16.8 * 10^(0.0374 (100 - x)), at most at 21.6 kHz (0x140a18620); the high pass is the same
   counted from the other end. A new setting is reached in eight steps over one tick.
5. Volume, moving evenly over the tick, and the mix: one channel goes to both sides at -3 dB; of six the middle one too, the rear ones each
   to its side, and the one for the deepest tones is left out (table at 0x140d28750).

## Buses

135 buses, 8 of them auxiliary (measured). A bus only **mixes** when it is the highest, is an auxiliary one, has effects, sends to
others or says how many speakers it has (0x14099a1a0). All others are numbers on the way: their volume goes to the sound before the first
bus that mixes, or to a bus on its way to the next one (0x1409d2e40). What a bus does to every single sound, its filters and its voice
volume, counts for all sounds below it, whether it mixes or not.

- 45 buses have eight speakers and 3 have six, whatever the player has; the rest have as many as the bus above them. Where a speaker is
  missing, the back goes to the sides as it is, the sides and the middle to the front at -3 dB, and the deepest tones nowhere (tables from
  0x140d28750 on).
- 13 buses send a copy to auxiliary buses, which carry the reverbs, at -6 to -30 dB.
- 5 buses take back the volume of another one while something plays in them, by up to 96 dB, and for a second after that (0x14099c7d0).

## Sound in space

How much of it there is (measured, of 23,222 sounds): 10,870 are heard from a place, 9,561 of them with one channel and 781 with two; 292
only get quieter with distance; 16 are moved between the speakers by hand. They share 264 attenuations (type 14, 0x140A07900):

```
u8 cone            the game has none
i8 which curve     seven: volume, two for sends, low pass, high pass, spread, focus; -1 for none
u8 count           curves: u8 scale, u16 points, each f32 distance, f32 height, u32 shape of the way to the next
u16 count          curves over values of the game: none
```

All have a volume curve, 94 a low pass, 40 a high pass, 121 a spread and one a focus. It ends at 100 m for 204 of them, at 200 m for 50, and
nowhere beyond 300 m.

- **Distance** is that from the object to the listener. Volume curves have the scale of volumes and are turned into factors when they are
  read. The filters of distance and of the buses do not add up: the stronger one counts (0x14097E470).
- **Panning** (0x1409A0F80) has no height. The speakers lie on a circle: 45 degrees to the front, 90 to the sides, 135 to the back, or 112.5
  where there is only one pair behind. With two speakers there are two more behind, and what they get goes to the front one of their side
  (0x14099DFA0). A sound in one place goes to the two speakers it lies between, by the inverse of their directions, its power shared out.
- **Spread**, 0 to 100, makes a cloud of points out of each channel: as a point, or all around the listener. Each point is panned by itself
  and the powers are added (0x1409A4BF0). The channels of a sound with several lie side by side over the whole circle; focus draws them
  together. Without spread all channels are at one place.
- **By hand** (0x1409A01A0): right and front, from 0 to 100, and how much of what is in the middle goes to a middle speaker. For the game's
  sounds of one channel that is usually nothing, so they go to both sides at -3 dB.
- A sound can be **partly** in space: the rest goes the way of sounds that are not (property 71; one container, 40 percent).
- A new place is reached over a tick of 21 ms, like a new volume.
- **Importance** falls with the distance, by 10 at the end of the volume curve for all but six nodes (0x1409C6340), and a sound that the
  distance has made too quiet falls silent like others.
- The engine sets three **values of the game** by itself, which other curves follow: the distance (six delays use it, half a second at
  100 m), and the height of the direction (one volume). 0x1409CE1D0.
- One sound moves along a **path** of its own (type 5 of the positions). There are no cones, no directions of the sound itself.

Checked against the game's own functions in an emulator: the panning of sounds with one, two and six channels on two, six and eight
speakers, in 840 cases of place, spread and focus, is the same within 0.00004, mostly within 0.000001; what is set by hand, distances and
angles are equal. All 282 attenuations, read and followed by the game's code at 40 distances each, give the same volumes, filters and
spreads within 0.0000002 of the whole range.

## Effects

What the game's banks use (measured): 85 settings for RoomVerb, 69 for the Matrix Reverb, 29 for the parametric equaliser, 15 for the meter,
7 for the compressor, 4 for the delay and one each for the peak limiter and the guitar distortion. 57 buses and 9 nodes carry them. The
order of their settings is in the comments of `src/wwise/CAk*FX.h`.

- The highest bus has the peak limiter: from -3 dB on, 50 to 1, 10 ms ahead, and then 9 dB louder. All the game's sound is 9 dB louder than
  its files for that reason.
- The music's way leads through a high pass at 50 Hz.
- The meters measure 15 buses and set values of the game, which other curves follow: one lowers a band of an equaliser by 4 dB.
- RoomVerb's early reflections are 31 rooms of up to 64 echoes a side, in the game's program at 0x140d38f90. They are read from the player's
  copy, as Vorbis's codebooks are.

Checked: every setting of the banks, sample by sample against the game's own code in an emulator. The smaller six are the same to the bit in
one and two channels, and so is the Matrix Reverb; RoomVerb differs by 0.0000006 at most. In the title's music the equaliser and the
limiter do what their settings say (within 0.1 dB above 60 Hz).

## Limits

A node can allow only so many sounds below it, for the whole game or for each object. The flags in front of the number (0x1409ee430): 1 of
two equally important ones the newer one goes, 2 what is too much only falls silent, 4 for the whole game, 8 the limits above do not
count, 16 its own rule for what cannot be heard. The least important sound goes first, then the oldest (0x1409c5290); a new one that is
less important than all others does not begin. Importance is property 7, 0 to 100, usually 50. One that has fallen silent goes on from its
start, as if nothing had happened, or where it was, and is heard again when there is room. The whole game may have 256.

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
0.0000005 of full scale. Read in pieces and after jumps, 501 files give the same bits as read whole.

## Open

- Modulators: other shapes of waves, envelopes that end, settings that change. The game's banks have none.
- Reading long files piece by piece: ours has a whole file in memory while it is heard, and decodes it bit by bit.
- Music: segments that lead from one piece to another, short pieces on a trigger, playlists by chance. The game's banks have none.
- Space: cones, obstruction, several listeners or places, headphones. The game uses none of them.
- The effects' flags in `SoundParam`. The voices' table and what a map asks for: [sound_in_maps.md](../sound_in_maps.md).

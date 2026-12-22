# Effects (.efd): flames, dust, spray, light

In C++: `src/libtp/eft/ResEfd.h` (the file), `src/libtp/effect_lib/` (what plays it), `src/game/SnowEffectMan.h` (the level's effects).
Status: **every field that moves, sizes or colours a sprite, a stripe, a cross or a mesh is read**; what is not known is said so.
Read from the PC executable; how sure each claim is, and which executable the addresses belong to: [README](../../README.md#how-to-read-the-notes).

An effect is a small program without code: up to sixteen **emitters** that bear **particles** in intervals, and tables that say how a particle
moves, turns, grows and fades over its life. The files are the ones of the 2010 game; the library that plays them, `tp::effect_lib`, was made
anew by Toylogic around the same records (inferred from the class names and the KPK they come in).

## 1. From a level to an effect

1. The PACK `effect/<LEVEL>` holds one `.efd`, its textures, and `efd_info.bxon`. There are 186 such PACKs; besides those of the levels some
   belong to events and characters, and `effect/effect_com` to everything (measured).
2. `efd_info.bxon` (type `tpEffectResourceInfo`) is a list of names, most of them null. When the PACK is ready every name is looked up in the
   `.efd` and turned into the number of an effect, or -1 (0x1407E1590, read). In the PACK of a level the list has 903 places, the rows of the
   table `stage_effect_num_table.bxon`.
3. A record of type 12 in a level ([levels.md](levels.md)) has a **row of that list** (+28), a place, a rotation, a size and a group. `SnowEffectMan`
   keeps nine lists of at most 512 records: groups 0 to 7, and one for the records without a group (0x140356C30, read).
4. When the map's scene is made, everything **without a group** starts (0x140356CA0, called from 0x14070F310, read).
   The groups wait for the map's script: one command starts what is not started of a group (0x140706EF0), another stops a group, which
   then bears nothing more and fades (0x140707140, read). The scripts of 29 maps start some when the map begins (measured).

```
effect_num_table.bxon and its four sisters (param/effect/effect_number_table)
  u32 count, rel -> entries          entry (16)  rel name, i32 number or -1, rel a comment, u8 locked (such an effect is never made)
efd_info.bxon
  u32 count, rel -> rel[count]       each -> a name, or null
```

**Names and numbers** are how everything else is started. The player's actions ([actions.md](actions.md), types 137, 140 and 172) give a
name, 86 different ones (measured), of effects in `effect_com` that mostly have no number. Scripts and the older code give a number, 0 to
16,383 (0x1403573E0, read). Of the five tables one is for characters (1,189 effects, all in `effect_com`), one for the stages, two for
events and one for the rest. The names in a PACK's own list lead to the rows of the tables, all 2,258 of them (measured), and of two PACKs
with the same number the later one has it (inferred: what fills the table was not seen). A second function (0x140358910) can take another
effect instead, by a table of names and a switch (section 9). A script asks for a PACK by its name. In C++:
`SnowEffectMan::LoadPack`, `Create` and `CreateByNumber`, `src/game/EffectNumbers.h`.

Numbers in the tables are what the older code and the scripts use (0x1403573E0). The level's records do not use them.

**Of the 5,545 effects in the levels 4,095 can start** (measured): 549 are in six levels that have no PACK of their own name, and 901 name an effect
that the PACK does not have. Retail starts nothing for these and says nothing. Of those 4,095, 2,563 have no group.

## 2. The file

A [KPK](kpk.md) with eight parts. Parts 0 to 4 begin with 16 bytes: `CTFd`, 0, the count, 0.

| Part | Content | Size of a record | In all 186 files |
|---|---|---|---|
| 0 | effects | 240 | 5,289 |
| 1 | emitters | 1,024 | 24,273 |
| 2 | particles, what an emitter bears | 448 | 24,273 |
| 3 | curves | 132 | 56,337 |
| 4 | colours over a life | 384 | 12,019 |
| 5 | `u32` count, then texture names | 64 | |
| 6 | a KPK of `EVMT` animations | | 364 |
| 7 | `u32` count, then the effects' names | 32 | |

A number of an effect, emitter, curve, colour table, texture or animation always counts within its own file; -1 is none.

**A curve** (0x14081B490, read) is an `i32` and 32 floats. If the first is not positive, they are 32 samples over the whole life, a straight line
between two of them; the last one stays. That is so for all 56,337 (measured). If it is positive it is a number of keys, each a time from 0 to 1
and a value; retail can still play these. **A colour table** (0x1408CE9D0, read) is 32 times red, green, blue, blended the same way.

**An animation** (0x1408CBE00, 0x1408CCE30, read) has 1, 6 or 18 nodes, each with ten curves: scale, angles, place, visibility. The scale is
read and not used. A curve is one number, or samples of a byte, two bytes or a float. For 85 of 15,620 a table says after which samples the
value jumps, and for 19 of those another one which frames have a sample (measured).

"Over its life" below means: the place in a curve is `31 / life * age`.

**Time** is in seconds, lengths in metres, angles in radians, and turning in radians per frame of 1/60 second.

**Random numbers** are Microsoft's old `rand`: `seed = seed * 214013 + 2531011`, and the number is `(seed >> 16) & 0x7FFF`. "a ± b" below is
`a + number * 2b / 32767 - b`. Each effect has two seeds of its own, both taken from one global seed when it starts: one for emitters that
ask for the common seed (+2C8), one for the others. A term that is 0 mostly draws no number, and which test decides (`b > 0` or `b != 0`)
differs from field to field; the code keeps the difference, because one number too many changes everything that comes after.

## 3. The effect

```
+00 i32      its own number
+04 i32[16]  emitters
+44 float    length in seconds
+48 float    how long it takes to fade out when it is stopped
+4C i32      starts again after its length
+50 float    is added to the depth by which the effects are put in order
+54 i32      takes only the place of whoever starts it, not the rotation
+60 float[4] a push when it starts, if the first is positive and the third is not: radius, strength. It is added to the wind that particles
             and swinging bones feel, away from the effect and weaker towards the radius (0x1407F7210, 0x14081B7D0, read). None of the
             1,507 effects in `effect_com` has one (measured)
+70 i32      1 or more: it is not drawn while its sphere is outside of the picture; radius +74, middle +80
+90 i32      1 or more: nor when the camera is farther away than a distance, whose square is +94
+98, +9C     from this distance to that one from the camera it fades in      +A0, +A4  and out
+A8 i32      which of the lists it is played from
+B0 i32[4]   fixed seeds, 0 for none: one of them is taken for the common seed. By a mistake those of the file's first effect count for all
+C0, +C4     changes the ambient light; the colour table of it at +CC, its middle at +D0, ± at +E0, a curve at +E4
+C8 i32      has lights
+E8 float    ± of its speed, round 1
+EC i32      started by a particle, it still counts as one that the game started: section 7
```

## 4. The emitter

An emitter has a clock of its own, a place and rotation that may change, and a list of particles in the order of their birth.

```
        when
+04 i32      only once: its light belongs to the first start (read in 0x1408CEA70)
+08 i32      its particle record
+0C float    how long it lives; 0 or less: as long as the effect, so it goes on when the effect starts again
+10 float    unknown
+14 float    life of a particle; below 0: begins again and again; 0 with +18 = 0: as long as the effect, and begins again
+18 float    ± of it
+1C float    delay before the first
+20 i32      how many at once                          +24 i32  ± of it
+28 i32      at most so many alive                     +2C float  seconds between two births; 0: born once
+30 float    ± of it                                   +34 i32  all births that were due since the last frame, 16 at most, spread over
             the way that the emitter went; else one a frame
+38, +3C     from this distance to that one from the camera ...
+40 float    ... it bears fewer: 1 is none at all
+388 curve   number at once, over the length

        where
+44 i32      0: in a volume; else: in a row, one step for each of those born at once
+50 float[3] the middle
+60, +64     volume: inner and outer radius            row: not used
+70 float[4] volume: stretches it                      row: a step
+80 float[4] volume: from and to, angle about x, angle about y
+90 float[4] row: angles of a step, if +380
+A0 float[4] row: rotation of the particle, a step
+B0 i32      a further transform for every birth, counted since the start (n):
+C0, +D0, +E0    its rotation: a ± b + n c             +F0, +100, +110  its place, the same way
+130, +140, +150 rotation of that place, the same way  +120 i32  the rotation includes that of the place

        speed at birth
+174 float   along z                                   +178 float  ± of it
+17C, +180   angle about x, about y                    +184, +188  ± of them
+320, +324   change of these angles in a second        +328, +32C  ± of them
+210 i32     1 or 3: towards the middle (+50) plus +220; 2 or 4: away from it; 3 and 4 keep level
+250 float[3] added in the end

        rotation at birth
+1D0 float[4] angles; the fourth, whole, turns it by a quarter: 1 or 2
+1E0 float[4] ± of them                                +230 i32  looks along its speed first
+1F0 float[4] turning                                  +200 float[4]  ± of it
+37C i32     whether it turns (particles with a rotation in space)

        size at birth
+160, +164   half width, half height
+168         percent both may vary by                  +16C, +170  the same for width, for height

        what acts on it
+1A0 float[3] acceleration                             +190 float[3], +3B0 curve  a further speed over its life
+248 i32     1: stays where it was born, seen from the emitter; 2, 3: the emitter goes on a way: +260 angles, +270 turning, +39C curve,
             +390 to +398 curves of the place, +3A0 to +3A8 of the size; 3 takes that into the birth as well
             0: +390 to +398 scale the place itself, every frame
+280 float, +3AC curve  how much of the stage's wind it takes, 0.4 to 1.2 times as much by the particle; 0 in every level
+338 u8      turbulence, below                         +378 i32  fades with the distance, below
+2E0, +2F0   the emitter's turning ± (times 60: in a second)   +300, +310  its speed ±
+3D8 anim    moves the emitter                         +3DC anim  a birth at every node of it, where the node is in the first frame
+2D0 float[3]  scales the places of both
+2CC i32     the size of the effect also scales the places     +3B4 curve  speed of time over +0C

        drawing
+234 i32     puts at most so many in order
+238, +23C   from there to there it fades in, seen from the camera    +240, +244  from there to there it fades out
+330 i32     the new ones come first in the list
+334 i32     brightness of the scene: 0 unless it is lit, 1 always, 2 never
+38C curve   opacity over the emitter's life           +3F0 curve  opacity by the angle to the camera
+3F4 curve   is taken away from the opacity, over its life
+36C i32     0: while it is drawn the whole emitter turns to the camera; 1: and stays upright; -1: no
+370 i32     the kind of surface for the shaders 14 to 19: 0 or 1, which are 1 and 11 in the G-buffer
+374 i32     takes the ambient light that the effect has set up
+3B8 i32[8]  textures; one is drawn at random, two or four belong together for some shaders

        light (if the effect has +C8)
+29C float   how long, 0 for none, below 0: again and again   +2A0  range   +2A4  intensity   +2A8, +2AC  seconds of fading in, out
+2B0..+2BC   the same distances as +238..+244, if +384        +2C0 i16  begins at a random time    +2C2 i16  left out from this
             setting of the quality on    +2C4 i16  physical, +2C6 i16  for the light between surfaces: section 8
+3E0 i32     kind                                             +3E4 colour table    +3E8 curve of the intensity    +3EC of the range
```

**Turbulence** (0x1408D48E0, 0x140908AF0, read): a simplex noise in four dimensions, the place and the time, is asked three times, a little
later each time, for x, y and z. `+33C * time` moves through it, and `+340 * 0.0025` is its scale. The answer times `100 * strength` (+344,
over its life by the particle's +1B4) is added to a speed that keeps the part +348 of itself from frame to frame. Neither this nor the push of
the wind is multiplied by the length of a frame; ours are, or they would push four times as hard at 240 pictures a second as at 60. With a
+364 other than 0 a point pulls as well (0x1408CD5E0, read): it stands by +350 from the emitter, does nothing within +360, and pulls the harder
the farther a particle is, up to `100 * +368` from +364 on. A +368 below 0 pushes away, and only within +364. 20 effects have it (measured).

## 5. The particle

```
+00 i32      kind, below
+04 i32      blend, below                              +08 i32  seen: 0 always, 1 where nothing is nearer, 2 only behind something; 1 in every level
+0C i32      how it stands, below                      +10 i32  0: belongs to the emitter and goes where it goes; else stays in the world
+14 char[32] name of the mesh (kind 3)
+34 i32      takes no colour from the effect, only its opacity
+38, +3C     place in the texture                      +40, +44  size there; 0 or less is the whole
+48, +4C     step to the next picture, across, down    +50 float  seconds a picture stays
+54 float    delay before the first step               +58 i32  begins up to so many pictures later, at random
+5C, +60     length of a cycle, ± in frames (shaders 9 and 12)    +64 float  their strength
+68, +6C     mirrored across, down: 1 at random, else always      +70 i32  no steps, only the random one
+74 i32      1: mirrored at its edges, else repeated              +78 i32  after so many rounds it stays at the last picture
+7C i32      every frame new ones along the way of the effect: +80 how many, +84 how much of its last 34 places, 1 for nearly all
+88 i32      shader, below                             +8C i32  sign of the middle given to the shader
+90, +94     how far the corners of a lit one look away from its middle, up and down, to the sides, in radians
+98, +9C     seconds of fading in, fading out, if there is no curve
+A0 float[4] colour, may be far above 1                +B0 i32  takes one of the 32 colours at random
+D8 i32[4]   effects it starts                         +E8, +F8, +108  after so long, then every so long, ±; +118 they go with it
+130 float[3] the point it turns about                 +140 i32  one curve for all sizes      +144 i32  a new round begins from the first place
+148 float[3] size of a mesh                           +154 to +160  ± for all, x, y, z
+164 i32     the motion that a mesh with a skeleton plays
+174 float   a mesh with less opacity is not seen
             a stripe: section 8
+178 float   how many points it has                    +B8 i32  frames between two of them, less 1
+D0 i32      more points on a curve between them
+CC i32      all of it moves with the effect           +D4 i32  stays as it is when the effect ends   +17C float  twists it
+B4 float    how often the texture goes along it, less 1    +188 colours, +190 opacity, +194 width: along the stripe, from the newest point
+BC, +C0, +C4, +C8  wobbling: speed, waves, width, turning
+180 colours, +184 opacity, +18C brightness            +198, +19C, +1A0  size in x, y, z, if +1B8
+1A4, +1A8, +1AC  the first speed in x, y, z; -99: none of the three; +1BC: the first counts for all
+1B0 turning, +1B4 turbulence
```

**Blend** (0x14081D480, read): 0 none, and it hides what is behind; 1 over the picture by its opacity; 2 and 6 added, times its opacity; 3 taken away; 4 only
hides; 5 a further way of taking away, not looked at closer.

**Kinds:** 0 sprite, 1 cross of two sprites, 2 and 5 stripe behind a path, 3 mesh, 4 stripe between two points, 6 cloth. By size and kind there
are 18 classes: `CEffectSpriteParts` for 9, 32, 128 or 320 particles, `CEffectCrossParts`, `CEffectTraceParts`, `CEffectTwoPointTraceParts`,
`CEffectModelParts` for 1, 4, 16 or 64, `CEffectClothParts` (type information; chosen in 0x1407F9A30, read).

**How a sprite stands** (+0C, 0x1408040E0, read):

| Value | |
|---|---|
| 0, 3 | faces the camera; turned by its angle about z. 3 shades it with that rotation |
| 1 | faces the camera but stays upright |
| 2 | faces the camera, its up is the direction it flies in |
| 4 | turned in space, then about its own z towards the camera (0x140801360, read); that z is its upright |
| 5 | turned in space, as seen from the camera |
| 6, 7 | along its speed, in space |
| -1 | turned in space |

## 6. What the levels use (measured)

What the 4,095 effects reach, with those that particles start: 271 effects of 51 files with 736 emitters.

| | Emitters |
|---|---|
| kind | 731 sprites, 5 meshes; no stripes, no cloth |
| shader (+88) | 6: 489; 0: 212; 10: 30; 4: 3; 2: 2 |
| blend (+04) | 2: 456; 1: 280 |
| stands (+0C) | 0: 366; 1: 199; -1: 100; 2: 71 |
| belongs to | the world 362, the emitter 374 |
| births | in a volume 734, in a row 2; again and again 511, once 225 |
| speed towards or away from the middle | 147, all 2 |
| size over life, colours, opacity by a curve | 538, 341, 543 |
| pictures one after the other | 214 |
| starts another effect | 31 |
| turbulence | 9, without a whirl |
| lights | 85, in the 64 effects that have the switch |
| put in order; fades with the distance | 57; 298 |
| further transform for every birth; way of the emitter | 37; 36 |
| wind, animations, spread births, new ones along the way | 0 |

270 of the 271 effects start again for ever.

## 7. A frame

**An effect** (0x1408CDFA0, read): the time that passes is multiplied by its two speeds, waits for the delay, goes to every emitter in order and is
added to its clock. When the length is over it starts again, which leaves emitters with a life of 0 alone. Stopped, no emitter bears any
more, and the whole fades by `1 - t / (+48)`.

**An emitter** (0x1408193A0, read), in this order: its own transform; then every particle is moved, and those whose time is over are taken out;
then its clock; then, when its time has come, new ones are born and moved once by no time at all. The first birth of an emitter alone comes before
the particles are moved, so those are moved in the same frame, all others from the next one on.

Its transform is `effect * turning * moving * animation * way * size`, column vectors.

**Effects that particles start** (0x1408D0380, read) are played from the end of the same frame on, and one without a delay starts together with its
particle, if the game itself started the effect of that particle, or the chain that leads up to one still holds: a particle holds what goes with it (+118)
and what starts again for ever. All others are a frame late.

**A particle** (0x1408D48E0, read): speed by the curves, then plus acceleration times age - the first speed is kept and the speed calculated anew
every frame, not summed up; then the rotation, the wind, the turbulence, and the place.

## 8. The picture

**Order** (0x14080DC00, 0x1407FE7D0, read): the effects are drawn from far to near by the depth of their place, plus +50. An effect that is
not seen, or has faded away with its distance, goes on, but only its meshes are still handed to the scene (0x1408CDA90, read), which decides
for itself whether they are in the picture. The effect also knows a 2 and a 3 at +70 and +90, by which it would end or halt while it is not
seen; that has a switch which nothing that was found turns on. Within an effect the emitters come in their order, and the particles of one
in the order of its list, unless +234 sorts them: all of them, or, if there are more than twice as many as it says, only the first so many.

**A sprite** (0x1408040E0, read) is four corners and no index: a geometry shader makes two triangles of a line with its two neighbours. A corner has 80 bytes: place,
colour, two places in the texture, how far it is from the one to the other, a normal, and the middle of the four. The colour is `particle * its brightness curve * its
colour table * colour of the effect`, and that of an unlit one also `* the scene's` (a colour and a factor of the stage's surroundings). One whose opacity
is below 0.001 is left out.

**A stripe** (0x140825370, 0x1408085F0, read) is a row of quads through the last places of its particle. Every few frames a place is kept,
in between the newest one goes with the particle; a slow effect waits longer. With +D0 a curve goes through them (Hermite's, whose ends lean
into the bend and keep their lengths). It has a width across the way and across the view, or, standing in space, along an axis of the
particle. In kind 5 the texture goes once along the stripe; kind 2 has it in three parts one above the other: the head, a middle for all
quads but two, and the end.

**A stripe between two points** (0x1407FE500, 0x140830420, 0x14080BE20, read) is kind 4: the trails of enemies' blades, and bands that hold
two actors together. Nothing about its particle moves it. The game gives the two ends anew in every frame, and the stripe keeps
twice as many as +178 says, 4 to 256; the texture goes along it once. Its two edges can have colours of their own. Three functions of the
game give such points (0x14015B120, 0x140327FA0, 0x1406AA100). 11 effects are of this kind (measured). In C++: `CEffect::SetTracePoints`.

**Along the way** (in 0x1408193A0, read) three effects bear all their particles anew for every picture, +80 of them, on a smooth curve through
the places that the effect had in its last frames, the older the farther back.

**A cross** (0x140802890, read) is two sprites that share their upright and stand in space.

**A mesh** gets its place, and three constants of its materials (0x1408DDCE0, read): `gColorScale` the colour, `gAlphaThreshold` what is
missing in opacity, `gOffsetTime` the time of its birth. The curve of its opacity counts twice, once more than for a sprite. 444 of the
1,995 emitters of meshes name none (measured); those bear nothing (0x1407FCAD0, read). If a mesh that faces the camera has not moved in a
frame, drawing gives its emitter a frame of no time (0x1408033A0, read), which bears the first one a frame early.

Ten of the PACKs that they name hold no mesh but need two others (measured): a mesh with a skeleton, and motions for it. The sand on the
wells of the desert is one, six belong to the fight with Kainé. Such a mesh plays the motion with the number +164 over and over, from
its birth on and at the speed of the effect; the bones move in its own space (0x1408DE0E0, 0x1408DDEF0, read). Retail would let loose
bones swing as well, but none of the ten has any (measured).

**A lamp** (0x1408CEA70, 0x140837910, read) stands at the middle of its emitter and goes among the point lights of the level, at most 624 of
them. There are 1,046 in all files, each with three switches (measured): +0x2C4 makes it a lamp like those of the level, which four are. The
others look the same at every exposure, reach as far as they say, and fall off with the number 4 (0x140837D56, read). +0x2C6 would give it
to the light between surfaces, and +0x2C2 leave it out below a quality setting; both are 0 everywhere.

**The shaders** are not files: twenty sets of three lie in the executable. What those in use do (read in their code): all let the
opacity go down to 0.02 of itself between two distances that the stage sets: 1 and 50 km in 74 stages, 0 and 90 m in two (measured).

| Shader | |
|---|---|
| 0 | texture times colour |
| 6 | the same, and soft: near a surface behind it the opacity falls by the square of the distance over 0.5 m |
| 10 | the same, with two pictures of the texture that go over into each other |
| 2 | bends what is behind it: red and green of the texture say how far, its opacity how much |
| 4 | like 6, but lit |
| 3 | like 4, but not soft |
| 1 | like 4, with the normals of a second texture |
| 11 | like 4, with the two pictures of 10 |
| 7 | like 4, and only seen in front of a surface, neither at it nor far away from it |
| 8 | the same for 0 |
| 13 | like 10, but not soft |
| 12 | the texture flows, as a second one says |
| 9 | like 12, and soft |
| 15 | a surface for the G-buffer, with holes where the opacity of the texture is below what the colour lacks: the blood of a hit, among 147 effects |
| 17 | the same, and near a surface behind it holes in a pattern: the black magic, among 55 effects |
| 14, 16, 18, 19 | the same with other holes; seven emitters in all |

No file uses 5. All of them were compared with retail's own shaders, run on the same corners: no difference above 5e-7.

**A texture that flows** (shaders 9 and 12): red and green of the second texture say where to, its opacity how much is seen. The texture is
stretched that way for a cycle, by the strength at +0x64 of the particle, and a second picture half a cycle later covers the jump back. A
cycle lasts +0x5C seconds, a little more or less for each particle if +0x60 says so; without a length it is the particle's life
(0x1408D0790, read).

**Five lists** (0x14081B560, read) take the sprites, by blend and shader: those that only hide, those of the shaders 14 to 19, the solid
ones (blend 0), the blended ones, and those of shader 2. PassEffectParticle draws the first, the third and the fourth, one after the other:
the first two write the depth, so they hide blended ones behind them, whatever their order. A solid one whose effect fades below 0.95
becomes blended.

**The shaders 14 to 19** (read; compared with retail's own, no difference above 5e-7) write a surface into the G-buffer (0x1408A4F90),
behind the meshes, and the lamps, the sun and its shadows light it with them. They take four textures: colour and opacity; occlusion,
roughness and metal; normals; light of its own, which alone takes the particle's colour. From the probes of the map they add the light from
everywhere. The normal is turned round on what counts as the front, and that is the side from which the corners run counter-clockwise
(0x14081E5B0): so a sprite is lit on the side that one sees. The corners' normals are bent like those of shader 4; a stripe is flat between two of its points. The patterns repeat every four
pixels.

**The light of shader 4** (read; compared with retail's own shader, no difference) is the sun and everything else, each as nine functions on
a sphere, looked up with the normal. A sprite is lit as if it were a cushion: its corners look away from its middle, as it stands on the
screen, or, if it stands by 3, as the particle is turned (0x140804255). The sun has the strength that the stage gives it for particles, 0 to
1, and a shadow: with 0 at +8C the mean of five places from the middle to each corner in the maps of the sun's shadow, else for every pixel
the grid of `PassShadowVolumeTexture`. Everything else is a light of the stage's own, one colour from everywhere and two lights from the
sides ([stage_environment.md](stage_environment.md)), and without it the sun's colour with the strength of the sky's reflections
(0x1403F70E0, 0x1403F63B0). Three effects of all files bring a light of their own (+C4, +CC), which is not built.

## 9. Blood on the ground

Some of it is no effect but a **decal**: a box, along whose y axis a picture is painted on whatever lies in it. AppDecalManager
(0x14006C360, 0x14006CDB0, 0x14006DD20, read) makes them out of the PACK `effect/decal/dcl_all`; the names of the fields are ours.

- `decal_generate_param.bxon` has 16 kinds of 140 bytes: +00 and +04 how many frames one stays and fades; +08, +24, +28 half of its
  height, width and length in metres; +0C and +18 its angles and by how much chance changes them; +30 to +3C where it ends on slopes,
  and above and below its middle; +40 to +54 how it dissolves and grows when it comes and goes; +58 the pictures, +5A one of four lists;
  +5C to +88 colours, opacity, how thickly it covers, and whether it is wound round its axis.
- `decal_system_param.bxon` has the lists and the pictures. A list holds 32 or 8 decals, and the oldest gives way. The pictures are
  colour, normals, occlusion with roughness and metal, and for some a light of their own.

Kinds 0, 6, 7, 10, 11 and 13 are blood, the first of them yellow, 9 is a round shadow, 15 a film on the ground (seen). The numbers of
kinds that an actor uses are in `actor_decal_setting.bxon`.

**What makes them bleed** (0x1401920A0 for enemies, read; the finishing blows have ways of their own, which are not built):

- An action says of each of its blows whether it draws blood (+46 of the part of `DamageHit` that begins at +68), whether widely (+47, 82 of
  430 blows in one of the player's files, measured), how the spray is turned (+28 and +34, mostly as the blade was), and to which side it went (+140). A hit
  without that draws blood unless it is magic, or of the numbers 6 to 8.
- `snow_enemy_blood_offset.bxon` has a row for each of 43 models: 216 bytes, from +10 on five sets of 40. A set says from where it spurts,
  standing and lying (metres from the waist to where the blow came from, and up); then the least and the most of the stains' size (+08), the
  spray's (+10), how far from the waist the stains fall (+18) and how many (+20). Set 0 is for most blows, 3 for the wide ones, 4 for the
  deadly one. Behind the number of rows stands how fast the sprays play, 0.9.
- The effects are 148 where the blow has met, 150 for the spray (`efC_hitBlood06` for the wide ones), and 149 or 252 more when it was deadly.
  The kind of the weapon and of the enemy makes the spray larger (+18 of the rates in `player_spec_app.bxon`).
- A stain falls towards the attacker, 20 to 90 degrees to the side to which the blade went, on the ground of the level and on nothing that
  moves: a decal of kind 7 or 12, seen after 0.17 s, and the effect 213.
- The command 129 (`ReserveGroundBloodParam`, 36 bytes, 0x14067E2C0) lets an action say it instead: how many stains (+04), how large (+0C),
  how far (+14), each as the least and the most or below 0 for the table's; how many in all (+1C); to all sides (+20).
- The player bleeds with effect 202, and stains the ground when standing on it (0x1406B7820): 3 to 5 small ones for a heavy blow, 2 to 4 in
  six of ten middle ones, 2 or 3 in three of ten light ones, a tenth of a second apart. A byte of the save turns that off
  ([save_data.md](save_data.md), +64).

**Feet** that come down in blood leave prints ([actions.md](actions.md), section 4): in that of effect 379 (0x14063F3D0) and of three
kinds of decals, 6, 7 and 12 (0x14063F1E0, read).

**Other names.** A script can have effects stand in for others: `_SnowSetReplaceEffectXon` names a table of
`param/effect/effect_another_name`, `_SnowSetIsReplaceEffectName` switches it on until the map ends (0x140357810, 0x140358910, read).
Ending E replaces 139 effects of the player's that way, two maps one each (measured).

**`tp::eft::SimpleMassiveParticleMan`** is never started: the byte that would do so is 0 at the only place that sets it (0x14008175E,
read).

## 10. Not settled

- The emitter's +10.
- What shader 5 does, which no file uses.

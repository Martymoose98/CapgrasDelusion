# The main menu's 3D scene

What stands behind the title menu, where it stands, and when it is there. Read from the PC executable on 2026-12-21 and measured in
the files it names; nothing was run. How sure each claim is, and which executable the addresses belong to:
[README](../README.md#how-to-read-the-notes).

In C++: `src/game/TitleScene.h` (the whole scene for whoever draws it), `TitleBG.h`, `BgManager.h`, `ResLevel.h`, `CLightMan.h`,
`CTitleTask.h`, `CCamera.h`, `CTask.h`.

## 1. The short version

- **A new player sees no 3D scene.** The menu draws it only when the system save says that ending D or ending E was reached (section
  2). Before that the scene is loaded and stays undrawn, and the 2D menu stands alone on black (read; the menu's
  side is in [title_screen.md](title_screen.md)).
- With ending D it is **one flower**, with ending E **the three weapons**, and each has its own lights. The weapons are parts of the
  level's mesh. That mesh has a flower too, but out of sight; the one that is seen comes with an effect, which also moves it (section 8).
- The scene is the level `level/new/title_01`: **three meshes at the origin, two sets of lights, nothing else** (measured).
- The **camera does not move**. It is set to the same numbers every frame (section 4).
- No entity of either actor system takes part (section 6): the level belongs to `BgManager`, and `snow::TitleBG`, `CTitleTask` and
  `TitleCamera` do the rest.

## 2. What is shown when

`CTitleTask::Update` (0x14042CE60, read) asks the flag word at +4 of the system save (0x1411FDF80):

| Flag | Meaning | Parts shown | Parts hidden | Lights on | Lights off | Effect |
|---|---|---|---|---|---|---|
| 0x20, asked first | ending E reached | `pg002`, the weapons | `pg001` | group 7 | group 6 | 14902 |
| 8 | ending D reached | `pg001`, the flower | `pg002` | group 6 | group 7 | 14901 |
| neither | - | the scene is not drawn | | | | none |

- The meaning of the flags: the script functions `_SetAccomplishedEndingD` and `_SetAccomplishedEndingE` exist, bits 1, 2 and 4 choose the
  menu's music as endings A, B and C would, and with bit 8 alone the menu has no music (0x1404EF2B0, read). That 8 is D and 0x20 is E is
  inferred from that order; what 0x10 is was not read.
- The same two flags choose which of two 2D menu bases is shown (0x1404EF6C0, read).
- The effect comes from `effect/TITLE`, at the origin, turned by 180 degrees about y (read): section 8.
- It happens once, on the first update after the menu widget has run (0x1404EF2B0 sets a byte of the task) and the level is loaded.

**Parts by name** (0x1406DC950, read). A part of a mesh is named after its node. For group N the game looks for three texts in it:

| The name contains | Shown | Casts a shadow |
|---|---|---|
| `pg00N_shadow` | never | as the group |
| `pg00Ns` | as the group | always |
| `pg00N` | as the group | as the group |

A part with no such text is always there. In `msh_title_01` two parts are `_pg001` and the rest `_pg002` (measured).

## 3. The level

`BgManager` (a singleton) loads the PACK `snow/bg/<level>` (0x1400F2DC0, read). `snow/bg/title_01` has no files, only the import
`level/new/title_01`, whose one file is `title_01.blvl`.

### 3.1 The format: LevelData, a BXON (type id 0x493F8C60)

Three tables inside each other, then the records (0x140661750, read):

```
payload       u32 count, rel -> layers
layer  (12)   u8 layer, 3 filler bytes, u32 count, rel -> groups
group  (12)   u8 group, 3 filler bytes, u32 count, rel -> rel[count]    each -> one record
record        u32 type, u32 id, then by type
```

A table of 31 functions takes the records by type (0x140661580). `BgManager` can refuse a whole layer (0x1400F2810). Types 8, 10 and 11
are read here; all of them are in [levels.md](formats/levels.md).

**Type 8, a mesh** (0x1400F30D0):

```
+0x08 float[3]  position          +0x14 float[4]  rotation, a quaternion x y z w      +0x24 float  scale, one for all axes
+0x2C rel       name of the mesh's PACK
+0x64..0x68     bytes; the last two choose the queue it is drawn in (roles not settled)
```

**Type 10, a point light** (0x140661D30):

```
+0x08 float[3]  position          +0x14 float[4]  rotation, not used                  +0x24 float  range
+0x28 float[4]  colour, cut to 0..1                                                   +0x38 float  intensity
+0x3C u8        casts a shadow or not (inferred), +0x3D u8 chooses another kind of light
```

**Type 11, a spot light** (0x140663290):

```
+0x08 float[3]  position          +0x14 float[4]  rotation; the light points along (0, -1, 0) turned by it
+0x24 float     inner angle       +0x28 float     outer angle, both in radians        +0x2C float  range
+0x30 float[4]  colour            +0x40 float     intensity                           +0x44 float[4]  shadow settings
+0x54 u8        casts a shadow    +0x55 u8        size of its shadow map: 0 is 1024, 1 is 512, anything else 256
```

That the two numbers are range and intensity, and the angles inner and outer, is inferred: the structures the code fills have the same order
for both kinds, and the values (30 and 700 for a spot ten metres above the ground, 10 and 30 degrees) fit no other way round. The angles
are measured across the cone: the lighting pass takes the cosine of half of each (read: 0x1408B93DC, 0x1408B9524).

### 3.2 What title_01 holds (measured)

Layer 0, group 0: three meshes, all at (0, 0, 0), not turned, scale 1, so their world matrix is the identity.

| PACK in `bg/title_01/title_01_base/` | What |
|---|---|
| `msh_spl_msh_water` | the water |
| `msh_spl_wall` | the wall |
| `msh_title_01` | the flower and the weapons |

Layer 12: the lights. All are white and none casts a shadow. Group 6 has 2, group 7 has 7:

| Group | Kind | Position | Direction | Range | Intensity | Inner, outer angle (radians) |
|---|---|---|---|---|---|---|
| 6 | spot | (-2.85, 9.73, -4.43) | (0, -0.966, 0.259) | 30 | 700 | 0.175, 0.524 |
| 6 | point | (-2.90, 0.21, -1.89) | | 0.64 | 2 | |
| 7 | spot | (-2.59, 9.70, -1.99) | (0, -1, 0) | 30 | 700 | 0.262, 0.803 |
| 7 | spot | (-2.59, 9.73, -9.24) | (0, -0.819, 0.574) | 30 | 250 | 0.175, 0.506 |
| 7 | five points | round (-2.8, 0.3, -2.7) | | 1.3 to 2.6 | 2, one of them 5 | |

`gimmick/title_weapon` (another mesh of the three weapons) is not part of this level, and the executable does not name it (measured: no such
text). What uses it is not known.

## 4. The camera

`TitleCamera` (a `CFreeCamera`) replaces one virtual function, slot 7 (0x14042D310, read), which writes the same numbers every frame:

| | |
|---|---|
| point P | (-0.698, 5.0045, -21.4049) |
| yaw | 0.0740260 (4.24 degrees) |
| pitch | 0.1565270 (8.97 degrees) |
| roll | 0 |
| distance D | 0.5 |
| vertical field of view | 0.3490659 (20 degrees) |
| near, far | 0.05, 2500 |

**Matrices**: 4 x 4 floats, row after row, for **column vectors**: the translation is in the fourth column, `world = T * R * S` (read,
0x1400F19B0). Right-handed, y up.

```
R      = RotY(yaw) * RotX(pitch) * RotZ(roll)      0x1403405F0
eye    = P - D * (third column of R)
Camera = R with the translation eye
View   = inverse(Camera * RotY(pi))                0x1403F1150
```

So the camera looks along the third column of R and its right is the negated first column. In numbers (computed from the above):

| | x | y | z |
|---|---|---|---|
| eye | -0.7345 | 5.0824 | -21.8974 |
| forward | 0.07305 | -0.15589 | 0.98507 |
| up | 0.01153 | 0.98777 | 0.15546 |
| right | -0.99726 | 0 | 0.07396 |

```
Projection (0x1403F15F0), clip depth 0 at near and 1 at far, w = -z:
  [ cot(fov/2)/aspect   0            0                  0                   ]
  [ 0                   cot(fov/2)   0                  0                   ]
  [ 0                   0            far/(near-far)     near*far/(near-far) ]
  [ 0                   0            -1                 0                   ]
```

A check: the lights of group 7 stand round (-2.8, 0.3, -2.7), which this camera puts at 57% of the way from the middle to the right edge and
half way down. The middle and the left are free for the logo and the menu.

The camera manager may still blend between two cameras and lets each camera add a shake (0x140343D80); neither was seen to act here.

## 5. The surroundings

`CTitleTask`'s start (0x14042CBF0, read) asks the environment manager for the stage "TITLE". That is record 1 of the 76 in
`stage_base_environment.bxon` (type BaseEnvironmentSettings, 1,456 bytes a record, in `param/common/environment_common_param`). The order of
the 76 names is the executable's (0x1413060E0). Measured in that record; the roles are inferred from the defaults of
`tp::fwk::GraphicsSettings` (0x14003D060), which have the same numbers in the same order:

- **No fog that can be seen**: the two coloured fogs have alpha 0, and the third starts at 10,000.
- **No sky light and no cloud or fog texture is named**, and the directional lights' switch is off. The level's own lights are the
  only ones this file and the level give.
- Near 0.05 and far 2500, as above.
- **Exposure: fixed.** The byte at +364, which would switch the automatic exposure on, is 0, and the EV at +228 is 0. 0x14035A120 hands
  both to the renderer (read), so every light is multiplied by `1 / (1.2 * 2^0)`.
- **No tone curve.** The index at +396 names record 3 of `display_map_setting.bxon`, and the byte at +8 of that record, the kind of curve,
  is 0. Kind 0 is the permutation of `pfx_displaymap_p` that only applies the player's gamma (0x140900090, read), so what is brighter than 1
  is cut off. The record also has the constants of the "Gran Turismo" curve, which kind 1 would use.
- **Screen space reflections are on**, by the byte at +484, with an intensity of **7** at +480 (0x140364913 and 0x14035A120, read). The
  records next to it have them off.
- **Bloom:** the index at +316 names record 4 of `bloom_setting.bxon`; section 7 says what is done with it.

How the automatic exposure of the other stages works (read): the picture's mean luminance gives a target of `log2(8 * max(L, 1/16))`
(0x1408933C0), a curve moves the target (0x1407DFBE0), and the EV follows it by `1 - exp(-dt * speed)` a frame between two limits
(0x1408935E0). More in [formats/stage_environment.md](formats/stage_environment.md).

## 6. Who runs it

- `CTitleTask` is a `CTask` (startup_and_entities.md, section 4.2). Its start loads the environment, the menu's sounds and the effects and
  makes `TitleCamera` the active camera; its update shows the scene as in section 2 and moves the effect and the camera.
- `snow::TitleBG` is a small state machine, stepped by the Cavia part of the frame in front of the tasks' OnUpdate (0x14061FF90) and
  drawn after OnDrawUpdate (0x14061FE70):

| State | Meaning | Goes on when |
|---|---|---|
| 0 | nothing | asked to load (0x14061FEE0) |
| 1 | the level's PACK is loading | it is ready: the records are taken |
| 2 | the meshes are loading | all are ready |
| 3 | ready, not shown | `CTitleTask` shows it (0x14061FF30) |
| 4 | shown: updated and drawn | `CTitleTask` ends (0x14061FF10) |
| 5 | going away | the level's PACK is gone: 0 |

- The title's sequence (0x14070AE10) loads it: it waits for state 0, asks, waits for 3 or 4, then starts `CTitleTask`.
- Each mesh is a `BgManager::StaticMesh`, a plain object of `BgManager`'s list. It is neither a `CActor` nor a `tp::fwk::Actor`.

## 7. How it is shaded

Read from the game's compiled shaders (`rs_tile_based_deferred_c`, `gbuffer_pass_rs_*`, `tr_pass_rs_xlu_tex`, `pfx_*`):

- **Lights**: Lambert plus GGX with the joint Smith term; the reflectance of a non-metal is 0.03, the roughness is squared and never
  below 0.01. The falloff is `(1 - (d^2 / range^2)^2)^2 / d^2`, the cone's edge a squared ramp between the two cosines. A light's colour,
  to the power of 2.2 (0x1408B96D8), is multiplied by its intensity and by the exposure factor `1 / (1.2 * 2^EV)` (0x1408933F0), and
  divided by pi for a spot light, by 4 pi for a point light.
- **A light's range** is the smaller of the file's and `sqrt(intensity * exposure / 0.5)`, the distance at which it has faded to an EV of 2
  (0x140893380, 0x140893510). The title's point lights of intensity 2 end at 1.83 metres.
- **The weapons** have a white, metallic base; their painted colours are in the `texEmissive` register, times 0.2 to 0.5, so they are
  seen without any light. The texture is not an sRGB one, and the shader does not convert it.
- **The water** is `master_rs_opaque_water`: two normal maps that drift, over a flat dark violet. The master also has foam, but its
  register is called `texFoamMask` and the title's material sets `texFoamIntensity`, a name that no longer exists: the master's default,
  black, stays, and there is no foam (measured in the files).
- **Reflections** (`ssr_composite_p`, over every surface): what the ray finds, times the Fresnel term, times 1 - roughness, times the
  intensity. The water's roughness is 0 (measured), so a bright thing in it is as bright as itself or brighter. The ray leaves along the
  mean of the waves' normal and the flat surface's (`ssr_compute_q1_c`), which makes the image calmer than the waves are.
- **The wall** is black and takes no light; only its alpha grows towards the ground. It hides where the water ends.
- **The flower** of the level stands at y = -100, a hundred metres under its lights and out of the camera's sight, and no code read here
  moves it (measured, read). The one on the screen comes with effect 14901 (section 8).
- **The bloom** is `tp::gx::KawaseBloomPass` (0x1408FEF50). At half the size, `pfx_bloom_brightness_p` keeps what is brighter than 0.15, up
  to 2. Four pictures of a quarter to a 32nd of the size each blur the one before, across and then down (`pfx_gauss_5_p`). Then each is
  added to the next larger one, times 3, and 0.3 of the sum, divided by 1 + 3 + 9 + 27, is added to the picture.

`src/game/TitleSceneView.*` draws it this way (`capgras --ending d` or `e`), with the player's own copy of the settings and, for the bloom
(`src/libtp/gx/KawaseBloomPass.*`), of the shaders. The differences: one lit pass with four samples a pixel instead of a G-buffer, a
mirrored second view instead of screen space reflections, which only the water shows, and no petals round the weapons.

## 8. The effects

`effect/TITLE` holds one `.efd` (`tp::eft::ResEfd`) and four textures, and needs two mesh PACKs:
`gimmick/extra/flower010/msh_flower010` and `effect/model/efg/efg_flower010/msh_efg_flower010`, a single petal. The file is a `KPK`, a
container of numbered parts (magic, count, a version, the offsets, the sizes). Measured in this one file:

| Part | Content | Records |
|---|---|---|
| 0 | effects, 240 bytes: the number, then up to 16 emitters, -1 for none | 7 |
| 1 | emitters, 1,024 bytes: when, where, how fast | 31 |
| 2 | the look of an emitter's particles, 448 bytes: kind, mesh name at +0x14, size at +0x148 | 31 |
| 3 | curves over a life, 132 bytes: a count, then 32 floats | 36 |
| 4 | colours over a life, 384 bytes: 32 times three floats | 13 |
| 5 | texture names, 64 bytes | 4 |
| 6 | a KPK of `EVMT` animations | 1 |
| 7 | the effects' names, 32 bytes | 7 |

Parts 0 to 4 begin with `CTFd`, 0, the count, 0. The record layouts are read where an address is given below, else inferred from the sizes.

**14901, `efG_title_flower01`**, is one emitter with one particle: the mesh `msh_flower010`, five times its size, moved by the animation
`efg_title_flower01` (emitter +0x3D8, 0x1408186A9, read). That is 480 frames at 60 a second, each with a scale, three angles and a position:
the flower bobs by 7 centimetres and leans a little, once in eight seconds. That the numbers 14901 and 14902 are the effects named after
the flower and the swords is inferred.

- An `EVMT` has ten curves a node: scale, angles, position, visibility. The angles turn about x first, then y, then z, and go from frame to
  frame as quaternions; everything else goes in a straight line (0x1408CCE30, 0x1408CBC00, 0x1408CBE00, read).
- A check: the level's own flower, 100 metres below, is the same mesh. Fitting one to the other gives a size of 5.00001 and the place
  (-3.118, -1.579); the animation, turned by 180 degrees, has (-3.118, -1.579) (measured).

**14902, `efG_title_sword01`**, is one emitter without a picture that starts another effect, `efG_title_sword01_c` (inferred: its number is
at +0xD8). That has five emitters of the petal mesh, whose material glows ten times (measured). They bear one or two petals every 1, 1.5 or
6 seconds that live 13 to 17 seconds (emitter +0x14, +0x20, +0x2C; the interval is read in 0x1408CFD60, the number in 0x1408D0DE5), so
about 80 are in the air (computed). Where a petal starts and how it flies is decided by 0x1408D27D0, 8,457 bytes, and 0x1408D48E0,
3,631 bytes, of which only the beginning was read. **The petals are not built**, and capgras says so when it reaches them.

In C++: `src/libtp/eft/ResEfd.*`, `src/libtp/effect_lib/EmtPlayer.*` and `src/game/TitleEffects.*`.

## 9. Not settled

- How the petals fly.
- What the weapons mirror: in retail the reflections lie over them too.
- Record type 8's fields from +0x30 on, and the lights' shadow bytes.
- Whether the player's gamma is 1 when nothing was set (inferred).

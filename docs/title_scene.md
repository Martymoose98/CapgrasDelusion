# The main menu's 3D scene

What stands behind the title menu, where it stands, and when it is there. Read from the PC executable on 2026-12-21 and measured in
the files it names; nothing was run. How sure each claim is, and which executable the addresses belong to:
[README](../README.md#how-to-read-the-notes).

In C++: `src/game/TitleScene.h` (the whole scene for whoever draws it), `TitleBG.h`, `BgManager.h`, `ResLevel.h`, `LightManager.h`,
`CTitleTask.h`, `CCamera.h`, `CTask.h`.

## 1. The short version

- **A new player sees no 3D scene.** The menu draws it only when the system save says that ending D or ending E was reached (section
  2). Before that the scene is loaded and stays undrawn, and the 2D menu stands alone on black (read; the menu's
  side is in [title_screen.md](title_screen.md)).
- With ending D it is **one flower**, with ending E **the three weapons**. Both are parts of the same mesh; one group of parts is shown
  and the other hidden, and each has its own lights.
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
- The effect comes from `effect/TITLE`, at the origin, turned by 180 degrees about y (read). What it looks like was not looked at.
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
are read here; 6, 12, 13, 15 to 18 and 23 to 30 have a function too, the others are ignored.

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
- Tone curve: `display_map_setting.bxon`, record 3: 1, 0.22, 0.4, 1.33, 0. Those are the usual constants of the "Gran Turismo" curve
  (contrast, linear start, linear length, black tightness, pedestal), with a maximum of 1.
- Bloom: record 4 of `bloom_setting.bxon`. Automatic exposure: limits 0.01 and 100, middle grey 0.18; whether it runs is not settled.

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

Read from the game's compiled shaders (`rs_single_spot_light_p`, `gbuffer_pass_rs_*`, `tr_pass_rs_xlu_tex`, `pfx_displaymap_p`):

- **Lights**: Lambert plus GGX with the joint Smith term; the reflectance of a non-metal is 0.03, the roughness is squared and never
  below 0.01. The falloff is `(1 - (d^2 / range^2)^2)^2 / d^2`, the cone's edge a squared ramp between the two cosines. A light's colour
  is multiplied by its intensity, by an exposure factor `1 / (1.2 * 2^EV)` (0x1408933F0) and by 1 / pi. The title's EV was not found.
- **The weapons** have a white, metallic base; their painted colours are in the `texEmissive` register, times 0.2 to 0.5, so they are
  seen without any light. The texture is not an sRGB one, and the shader does not convert it.
- **The water** is `master_rs_opaque_water`: two normal maps that drift, over a flat dark violet. The master also has foam, but its
  register is called `texFoamMask` and the title's material sets `texFoamIntensity`, a name that no longer exists: the master's default,
  black, stays, and there is no foam (measured in the files).
- **The wall** is black and takes no light; only its alpha grows towards the ground. It hides where the water ends.
- **The flower** of the level stands at y = -100, a hundred metres under its lights and out of the camera's sight, and no code read here
  moves it (measured, read). `effect/TITLE` imports two flower meshes of its own, so the one on the screen comes with effect 14901
  (inferred).
- **The tone curve** works on the luminance and keeps the hue.

`src/game/TitleSceneView.*` draws it this way (`capgras --scene flower|weapons`), with these differences: one lit pass with four samples
a pixel instead of a G-buffer, a mirrored second view instead of screen space reflections, an EV of 0, the level's flower lifted by 100
metres in place of the effect's, and no bloom, automatic exposure or effects yet.

## 8. Not settled

- What moves in the picture. Nothing in the code read here moves a mesh; the water and the flower may move in their materials, and the
  effect was not read.
- Record type 8's fields from +0x30 on, and the lights' shadow bytes.
- The title's exposure value, and whether the automatic exposure runs.

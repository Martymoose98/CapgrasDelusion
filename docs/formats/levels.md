# Levels (.blvl) and how a map is loaded

Tool: `capgras_files levels <game folder>` reads every level, counts its records and looks for everything they name.
In C++: `src/game/ResLevel.h` (the records), `BgManager.h` (what is made of them), `CGameTask.h` (when), `EnvironmentAreas.h`,
`CLightMan.h`.
Status: **the layout is complete** - every byte of the 69 levels is a field, a name or filler (measured). A few fields are read by nobody,
or their use was not followed; they are called "unknown" below. Read from the PC executable; how sure each claim is, and which executable
the addresses belong to: [README](../../README.md#how-to-read-the-notes).

## 1. From a script to a map

**One map at a time.** The game holds one level. The land behind a map's edge is a few far meshes in the map's own level, and the
neighbour comes after a loading screen. Nothing is brought or let go of while the player walks (read: `BgManager` has room for one level
PACK).

1. A map is a **script**: the PACK `snow/script/<NAME>` with a Lua 5.0 program. There are 98 of them, and more than one may use the same
   level: the second half of the story has its own scripts, mostly over the levels of the first.
2. The script calls `_LoadMap("<LEVEL>")` (0x1406EDF30, read), which only keeps the name. It may leave layers out with
   `_AddProhibitedWorkId("<layer>")` (0x1406E4330) and asks for characters, effects and sounds with calls of the same kind.
3. `CGameTask` (0x140710980, read) goes through the steps below, most of them on a thread of its own.
4. The way to the next map is a script's too: `_ChangeMap("<NAME>", entrance)` (0x1406E5550) names the next script and ends the map.

| Step | Address | What happens |
|---|---|---|
| level | 0x140711660 | `BgManager` asks for the PACK `snow/bg/<level>`, in small letters (0x1400F2DC0) |
| take apart | 0x140711460 | the stage's surroundings and wind by the map's name; then `BgManager` goes through the level's records (0x140661750) |
| lights | 0x1403F5130 | scene nodes of the lights, one a group for points and spots, one each for rectangles |
| characters | 0x14041AEF0, 0x14070F8A0 | what the script asked for, the player, the weapons, the PACK `effect/<level>` |
| scene | 0x14070F310 | meshes, local sky lights, gimmicks and ladders come into the scene; all light groups go on |
| start | 0x14070FDE0 | the player is put at the entrance ([script_tables.md](script_tables.md)), the cameras start |
| play | 0x14070D9B0 | every frame, until a script asks for another map |
| let go | 0x1407103A0 | everything of the map goes; the next one starts when the loader is at rest |

`snow/bg/<level>` holds what is left of the 2010 game, an `.mdvl` model and `.cgol` collision ([kpk.md](kpk.md)), and imports
`level/<part>/<level>` with the `.blvl`. That one imports `<level>_gi`, Enlighten's data, if the level has any. Of the 64 PACKs in
`snow/bg` the scripts name 62; the others are the title's and `test`, which has no level (measured). Six levels are asked for by nobody:
early versions of the ship and forest maps, made of gray boxes, two of them empty.

## 2. The records

A BXON `LevelData` (type id 0x493F8C60): layers, in them groups, in them pointers to records (the tables are in
[title_scene.md](../title_scene.md), section 3.1). Every record starts with `u32 type, u32 id`; the id's highest byte is the layer's
number. A record is followed by filler up to a multiple of 8, and by its name if it has one. A name is a pair, `u32` FNV-1 hash and
relative pointer.

**A layer** is one kind of work on the level, and has a name (table 0x141306000, read; the type is called `xp::LevelWorkID`):

| | | | | | |
|---|---|---|---|---|---|
| 0 | `BG_Base` | 10 | `Gimmick` | 20 to 23 | `Demo0` to `Demo3` |
| 1 | `BG_Base1` | 11 | `Sound` | 24 | `Debug` |
| 2 | `BG_Base_Near` | 12 to 14 | `Lighting`, `Lighting1`, `Lighting2` | 25 | `MayaImport` |
| 3 | `BG_Base_Far` | 15 | `Camera` | 26 | `ObjDisable` |
| 4 | `Efect` | 16 | `Event` | 27 | `Sound2` |
| 5 to 9 | `Efect1` to `Efect5` | 17 to 19 | `Enemy`, `EnemyHard`, `Item` | | |

**A group** is a number that counts for lights only: it is the light group that scripts switch (0x1406E3A60).

| Type | What | Records | Levels | Goes to (read) |
|---|---|---|---|---|
| 6 | rectangle light | 1,171 | 42 | `CLightMan`, at most 128 a group |
| 8 | mesh | 32,105 | 65 | `BgManager` |
| 10 | point light | 2,319 | 43 | `CLightMan`; 51 of them only for the bounced light |
| 11 | spot light | 1,698 | 49 | `CLightMan`; 29 of them, in 5 maps, throw a shadow |
| 12 | effect | 5,545 | 57 | `SnowEffectMan`: [effects.md](effects.md) |
| 13 | sound from a place | 330 | 63 | `CAudioMan` |
| 15 | boxes in which nothing is drawn | 316 | 43 | `BgManager`, `tp::gx::SceneClipBox` |
| 16 | local sky light | 3 | 3 | `BgManager`, `tp::gx::SceneLocalSkyLight` |
| 17 | gimmick | 0 | 0 | `BgManager` |
| 18 | gimmick that an event moves | 148 | 23 | `BgManager`, only 33 of them |
| 19, 20, 21 | gray boxes: cube, cylinder, stairs | 208, 4, 5 | 3 | nobody |
| 23 | one end of a ladder | 26 | 3 | `BgManager` |
| 24, 25 | event box, event cylinder | 308, 12 | 27, 3 | the places that scripts watch, beside those of [their tables](script_tables.md) |
| 26 | environment area | 183 | 43 | the same object, and from there the stage's surroundings |
| 27, 28 | character, object | 303, 51 | 14, 10 | `CScriptMan`, as places where the script may put one |
| 29, 30 | point and spot light that are actors | 0 | 0 | `ActorMan` |

(Records and levels measured; that makes 44,735 records.) **Everything the levels name is in the archives** but for the gray boxes, ten
meshes in two of the levels nobody asks for, and one test mesh in `b_mermaid_field_03` (measured).

**Most ladders are not in the levels.** Records of type 23 exist for the ship and for two early versions of it only. Everywhere else the
ladders are still those of 2010: numbered places on the map's old model, 1000 to 1127, two for each ladder ([kpk.md](kpk.md); 0x1404091B0,
read). The northern plain has four of them, the cliffs eight (measured). `src/game/Ladders.h` has both kinds in one list, as the game does.

Angles are in degrees where a record has three of them, and quaternions x y z w where it has four numbers. Boxes are given by half their
lengths.

```
6  rectangle light    +08 position  +14 quaternion  +24 width  +28 1  +2C height  +30 colour rgba  +40 intensity
8  mesh               +08 position  +14 quaternion  +24 scale  +28 PACK name  +30 unknown, not used  +44 three floats, unknown
                      +50 fades: near, far, offset in y, half height  +60 unknown  +64 kind  +65 unknown  +66 casts a shadow
                      +67 fades, how is not known  +68 fades by +50
10 point light        +08 position  +14 not used  +24 range  +28 colour  +38 intensity  +3C shadow (0 everywhere)  +3D bounced light only
11 spot light         title_scene.md, section 3.1
12 effect             +08 position  +14 quaternion  +24 scale  +28 row of the PACK's list  +2C group, 0 to 7 or -1
13 sound              +08 position  +14 not used  +24 number  +28 volume, 1 everywhere
15 clip boxes         +08 not used  +14 quaternion  +24 middle  +30 half size  +3C count  +40 rel -> boxes (middle, quaternion, half size)
16 local sky light    +08 position  +14 quaternion  +24 PACK name  +2C brightness  +30 moves reflections  +34 place of the picture  +40 middle of the box
                      +4C quaternion of the box  +5C half size
17 gimmick            +08 position  +14 angles  +20 scale  +2C name
18 moved gimmick      +08 position  +14 quaternion  +24 scale  +28 name  +30 number  +34 three bytes  +37 kind; only 1 is taken
19 to 21 gray boxes   +08 position  +14 angles  +20 size  +2C name
23 end of a ladder    +08 position  +14 angles  +20 the ladder's number  +24 not used
24 event box          +08 number  +0C position  +18 angles  +24 half size  +30 a colour for debugging
                      +40 u8: the height counts, else it reaches up and down for ever
25 event cylinder     +08 number  +0C position  +18 angles  +24 radius  +28 half height  +2C colour  +3C u8: the same
26 environment area   +08 position  +14 angles  +20 half size  +2C colour  +3C pattern  +40 seconds  +44 u8
27 character          +08 position  +14 quaternion  +24 name  +2C group  +30 number  +34 u8: whatever the group
28 object             +08 position  +14 quaternion  +24 name  +2C group  +30 number
```

A rectangle has its width along its x axis and its height along z; it is never seen, and only the light that surfaces throw back comes from
it (0x14071E410, read). Inferred: the cylinder's two lengths, "seconds" of type 26.

**A mesh is drawn as one of many** when the table `msh_asset_param.bxon` (`param/common/mesh_asset_param`, 166 names) has it, its kind is
not 1 and it does not fade (0x1400F30D0, 0x14061B870, read; that the table is this file is inferred from its layout). That is so for
29,083 of the 32,105 (measured). All places of one mesh are one draw, up to 2,048 of them (0x14061E390). Any other mesh is a
`BgManager::StaticMesh`, and its **id is the key** under which `<level>_gi` keeps its part of the bounced light (0x1400F19B0, 0x14018FD70,
read).

**The kind of a mesh** (+64) says what it has to do with the bounced light (measured in the 43 levels that have a `<level>_gi`, without an
exception; what it means for the light is inferred):

| kind | meshes | in the `.uvlmap` of `<level>_gi` | so, inferred |
|---|---|---|---|
| 1 | 1,186 | yes, with an entry filled in | has a lightmap; never one of many |
| 2 | 1,296 | yes, with an empty entry | gives light back, but gets its own from the probes |
| 3 | 27,510 | no | probes only |
| 0 | 34 | no | probes only |

Retail only asks whether it is 1, and does not keep it (0x1400F30D0, read): 0, 2 and 3 are placed and drawn alike.

**What casts a shadow:** a mesh whose byte +66 is set, and no other (0x1400F19B0 and 0x1400498C0 for a mesh of its own, 0x14061E3F0 and
0x14086AFE0 for each place of one of many, read). In `a_center_village_01` that is 474 of 4,242 records, in `a_desert_town_01` 4 of 34
(measured). A part whose name has `shadow` in it, or `_shadow` for one of many, is not seen by the camera and only casts one (0x1406DC620,
0x14061CA20, read): the towns have simple stand-ins of that kind for whole rows of houses.

**A mesh that fades** (kind of fade +68) is there from the far distance on and gone at the near one, in between in a straight line; the
camera counts only when it is within the half height of the mesh's middle (0x1400EF720, read).

**Clip boxes:** while the camera is in the first box, or no more than 0.25 m from it, nothing is drawn that lies in one of the others with
all of its corners (0x14061FC50, 0x14086B2F0, 0x1407D4D10, read). They keep what is behind walls off the screen.

**Environment areas:** the first box of the list that has the point in it gives the pattern (0x14040F7C0, read; turned about y first, then
x, then z). Our search gives the same answer as retail's own code at all 10,980 points tried in and round the 183 boxes (measured, in an
emulator). The pattern is a number of `<LEVEL>_env.bxon`, below (inferred: the names there are those of the places). Time and weather add
10, 20, 30 or 40 to it (0x140367290, read): evening, dawn and clouds by the names of the patterns (measured).

## 3. What is needed to draw one field level

| What | From | How it is found |
|---|---|---|
| the level | `level/<part>/<level>` | imported by `snow/bg/<level>` |
| meshes, their levels of detail | the PACKs that records of type 8 name | `.rmesh`, `.lod1.rmesh` to `.lod3.rmesh` ([meshes_materials.md](meshes_materials.md)) |
| when a level of detail is drawn | the mesh's own PACK | sizes on the screen, in its `.xap` asset ([meshes_materials.md](meshes_materials.md)); the 8 presets of `mesh_lod_param.bxon` are left over from the tools: nothing in retail names them |
| materials, textures, shaders | imports of the mesh's PACK | as in the title |
| lights | records 6, 10, 11 | groups; all are on when a map starts |
| the sun, sky light, fogs, exposure, bloom, sky texture | `param/common/environment_common_param`, `stage_base_environment.bxon` | one record of 1,456 bytes a stage, by the number of the level's name in the table 0x1413060E0 |
| the same for a room, an hour or a weather | the same PACK, `<LEVEL>_env.bxon` | patterns of 1,104 bytes with only what is different |
| values that records give by number: bloom, tone curve, colour grading, light shafts, ambient occlusion | the same PACK, `*_setting.bxon` | by the number in the record |
| the sky | `bg/skydome/default/msh_skydome`, imported by that PACK, and the texture `bg/skytexture/...` the record names | |
| the sky light | the record names `bg/skylight/...` | one cube map; local ones from records of type 16 |
| bounced light | `<level>_gi`: `.system_sse` and `.uvlmap` for the meshes, `.ps_sse` for the probes; `<level>_gi_albedo` | by the mesh's id |
| water | ordinary meshes; the material's master is a water one (`master_rs_xlu_water`, `master_rs_opaque_water`) | |
| wind | `param/common/wind_param`, `<LEVEL>_wind.bxon` | plants and what swings on characters: [swinging_bones.md](swinging_bones.md) |

The two kinds of records are in [stage_environment.md](stage_environment.md). Beside that (inferred from the values and the names in them):
the PACK of the sky light at +44 (hash) and +48 (pointer), its intensity at +36; the sky texture's PACK at +1244 and +1248.

### The one to begin with: `a_mount_field_01`

| | `a_mount_field_01` | `a_stone_field_02` | `a_desert_field_02` | `a_north_field_01` |
|---|---|---|---|---|
| | proposed | smaller, indoors | next, for sand, leaves and water | the largest |
| meshes placed | 56 | 11 | 58 | 4,291 |
| - of those drawn as one of many | 24 | 0 | 49 | 4,194 |
| different meshes | 32 | 11 | 15 | 107 |
| materials, of master materials | 96 of 5 | 24 of 1 | 33 of 7 | 171 of 9 |
| textures of its own | 271 (458 MB) | 67 (60 MB) | 97 (168 MB) | 546 (836 MB) |
| vertices and indices | 29 MB | 6 MB | 10 MB | 35 MB |
| rectangle, point, spot lights | 2, 6, 6 | 10, 1, 4 | 0, 0, 0 | 44, 2, 3 |
| environment areas, clip boxes | 2, 5 | 0, 0 | 1, 0 | 9, 9 |
| Enlighten systems, probe sets | 7, 280 | 3, 26 | 4, 398 | 14, 1,120 |

(Measured. Every scene has 37 more textures, 42 MB, from `system/graphic/gx_resident`.) `a_mount_field_01`, the path up to the junk heap,
is small and still has one of nearly everything: open sky and sun, a house with an environment area of its own, far mountains drawn as one
of many with levels of detail, every kind of light in one group, clip boxes, probes and lightmaps. It has no water and no plants that
move, so it asks for neither. For a first picture without any sky `a_stone_field_02` is the shortest way: 11 meshes and one master
material.

## 4. Not settled

- The mesh's fields +44.
- 1,105 entries of the `.uvlmap` files name no mesh of their level; 97 of them have the id of a moved gimmick.
- Where the game waits for the meshes: `CGameTask` was not seen asking for them.

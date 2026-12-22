# The surroundings of a stage: `stage_base_environment.bxon` and `<STAGE>_env.bxon`

Sun, sky, fog, exposure, shadows and the settings of the picture effects of every map, in `param/common/environment_common_param`. In C++:
`src/game/StageEnvironment.h` (the records), `StageEnvironmentManager.h` (areas and the way between them),
`AppSceneEnvironmentManager.h` (the light of the sky), `src/libtp/gx/Skylight.h`, `SceneExposure.h`.

How each statement is known: **read** in the code, with the address; **measured** with a tool; **inferred**, which nothing has confirmed.

## 1. Which record a map gets

`stage_base_environment.bxon` (type BaseEnvironmentSettings) is 76 records of 1,456 bytes. The record of a map is the one whose place in the
executable's table of names (0x1413060E0) has the map's name in capitals (0x140366D40, 0x1400713C0, read). The first is called "None", the
second is the title's.

`<STAGE>_env.bxon` (type ExEnvironmentSettings) says what is different in some places of the stage. Its payload is a count and a pointer to
records of 1,104 bytes. Each holds for one or more numbers: a count at +16 and a pointer at +20 to two bytes a number, ones and then tens
(0x140362D60, read). The numbers are those of the map's environment areas ([levels.md](levels.md)), with 10, 20, 30 or 40 added for the time
of day and the weather. The game has 2,038 numbers in these files, up to 61 (measured).

Every number starts as a copy of the stage's record. A record of the second file then replaces the groups whose switch is on.

## 2. The groups

Offsets in both records, and the switch in the second. Measured: retail's own code (0x140362D60) was run in an emulator on records in
which every number was different, and with one switch at a time. Most groups lie 12 bytes further in the second record.

| Group | Stage | Area | Switch |
|---|---|---|---|
| sun: colour, lux, two angles in degrees | +4 | +24 | 1071 |
| sky light: soft and reflected brightness, reference EV, PACK, whether the EV counts | +32 | +52 | 1072 |
| second sky light | +56 | +76 | 1073 |
| the light between surfaces: see below | +88 | +100 | 1074 |
| rim light of characters | +136 | +148 | 1075 |
| reflector of characters | +168 | +180 | 1076 |
| eyes of characters | +196 | +208 | 1077 |
| fixed exposure | +228 | +248 | 1078 |
| near and far plane | +232 | +240 | 1079 |
| colour filter: contrast, hue in degrees, saturation, gain, grey, sepia, two temperatures in kelvin, a sum and a factor for each colour, two tints, switch, negative | +240 | +252 | 1087 |
| number of the table of colours (`color_grading_setting.bxon`, 41 records of 68 bytes) | +308 | +320 | 1088 |
| number of the occlusion setting (`ssao_setting.bxon`, 784 records of 24 bytes) | +312 | +324 | 1090 |
| number of the bloom setting | +316 | +328 | 1091 |
| depth of field: distance of the focus, how much round it is sharp, the ways to the complete blur before and behind it, all in metres; width of the blur, limit of the brightness, switch, kind, which sides | +320 | +332 | 1092 |
| automatic exposure | +348 | +360 | 1093 |
| number of the display map | +396 | +408 | 1094 |
| number of the row of colours (`gradation_map_setting.bxon`, 20 records of 28 bytes) | +400 | +412 | 1095 |
| gradient over the screen: angle in radians, offset, width, exponent, colour, two switches | +404 | +416 | 1089 |
| number of the light streaks (`light_streak_setting.bxon`, 3 records of 16 bytes) | +440 | +452 | 1096 |
| number of the light shafts (`light_shaft_setting.bxon`, 24 records of 32 bytes) | +444 | +456 | 1097 |
| screen space reflections | +448 | +460 | 1098 |
| heat shimmer | +488 | +500 | 1099 |
| shadows of the sun | +532 | +544 | 1080 |
| only the two distances of the shadows | +620 | +632 | 1081 |
| fog: start, end, clip distance, density, colour, switch, mode | +628 | +640 | 1082 |
| height fog: two layers of 40 bytes, a switch for both, one for each | +664 | +676 | 1083 |
| volume fog: colour, range in metres, anisotropy, scattering for each metre, sharpness of the blur, switch | +748 | +760 | 1084 |
| fog of the sky's picture: start, end, clip distance, density, switch, mode | +784 | +796 | 1085 |
| opacity of particles by distance: start, end, a second pair that counts if it is not below 0 | +1328 | +940 | 1068 |
| light on lit particles: a colour from everywhere and its strength; twice two angles in degrees (about y, about x), a colour and a strength; the share of the sun; a switch | +1344 | +956 | 1069 |
| colour of particles that are not lit, and a factor | +1428 | +1040 | 1070 |
| fog of a cube map: PACK, start, end, falloff away from the light, three angles in degrees, density, switch, mode | +804 | +816 | 1086 |
| picture of the sky: PACK, scale, angles, two colours and how bright | +1244 | +856 | 1101 |

What the picture effects do with their numbers is in [renderer.md](../renderer.md), sections 8.2, 8.3 and 9.8, with how many stages and areas
switch each of them on. The pictures of two groups are PACKs of their own, `bg/cubemap_fog/*` and those that `gradation_map_setting.bxon` names;
they are loaded when an area is entered, like the skies (0x140072530, 0x1400727F0, read).

The names of the groups are read from where the values go (0x14035A120, 0x1403617D0); for the fogs also in
AppSceneEnvironmentManager's update, 0x140073A80, and in CGameTask::Draw, 0x14070CC20. The volume fog's
numbers are those of `PassVolumeFog` by their order and values (inferred). The formulas of the fogs are in `docs/renderer.md`, section 9.3.

**Exposure:** least and greatest EV, what is taken off (more of it is brighter), speed, a byte that switches it on, the number of a curve
in `exposure_offset_curve_setting.bxon`, and six numbers for the measuring of the picture. 42 stages have it on; their limits are at
most 9.5 EV apart, in most stages 2 or less. Every curve number is 0, and that curve is empty (measured).

**The light between surfaces**, for the solver of [global_illumination.md](global_illumination.md): how strong it is in the picture, then
how much of the sun, spotlights, points and rectangles goes into it, the colour and intensity of its sky, a distance for the probes'
textures, and a byte that switches the sky on (0x140081BE0, read). That sky is one colour from all sides. It is not the sky light above.

**Shadows:** colour, four constant biases, the bias by slope, how the parts are cut (1 for even ratios, 0 for even steps), the offset along
the normal, four given distances in metres, the sharpness of the smoothing, the part of a map that mixes with the next, four biases towards
the camera, the number of parts less one, the way they are cut (0 one part, 1 at the given distances, 2 worked out), the switch of the
smoothing, and the distances between which the shadows fade.

## 3. From one area to another

0x140367100 starts a way of some seconds from what is set now to the settings of another number, 0x1403674E0 goes along it: every number on
a straight line, the sun's angles too; switches and whole numbers change at once (read). Some things are odd in retail, and ours does the
same:

- From an automatic exposure to a fixed one the limits jump at once.
- The offset along the normal of the shadows is left out, so it jumps when the way ends (0x14036BB03). So are the angles of the two lights
  on particles (measured).

Ours was compared with retail's code on all 76 stages with their own areas: all numbers, and twelve ways with changing steps in each. All
1,183,500 values agree (measured). The depth of field, the colours, the light streaks and shafts and the heat shimmer came later: that they
go the same way is read, not compared.

## 4. The exposure

- **Fixed:** the EV of the record.
- **Automatic** (0x1408935E0, read): the mean of what the last three pictures ask for, less the compensation, is the goal. A frame goes
  `1 - exp(-seconds * speed)` of the way, and the limits hold the result; no limit counts beyond -5 and 20.
- When an area is entered at once while the picture is hidden, the exposure starts at what the picture asks for (0x140367100, 0x14042B3B0).
- Under a fixed exposure two of the three values of the mean are the fixed one (0x1407DFD70). That matters for the sky's reflections, which
  follow the mean ([renderer.md](../renderer.md), section 7.1).

4,000 steps with random settings give the same values as retail's code, to the last bit (measured).

**Retail's mistake in the display map:** 0x140362D60 writes the contrast twice, the second time with the length of the middle part, and
never the length itself (0x140363A5B and 0x140365F5C, read). So the contrast is the file's middle length, and the length stays at 0.4.
Ours does the same. It does not show: only the "Gran Turismo" curve uses the two, and none of the four records of
`display_map_setting.bxon` asks for that one (measured).

## 5. The light of a sky: `bg/skylight/*`

53 PACKs, for the skies of the stages and for single rooms. The object in the .xap (type hash 0x652A18DC, `tpGxSkyLight`) has the names of
two cube maps and nine numbers a colour (0x1407F0600, read): soft light `*.d.rtex` (21 have one) and reflections `*.s.rtex` (all), whose
smaller mips are for rougher surfaces; BC6H, 64 to 1024 pixels a side (measured).

- **Which one:** the record's name. It is loaded when an area is entered, and the light changes when it is there; how bright it is
  follows the way between the areas (0x1400729B0, 0x140073A80, read). A stage without a name asks for a PACK that was not shipped, so the
  sky before it stays. The reference EV belongs to the picture and changes at once (measured).
- **Soft light** comes from the nine numbers. The shader can take it from the cube map instead, but nothing asks for that. Both give nearly
  the same picture (measured: 4 of 255 on average), and any axis turned round makes it worse.
- **Outdoors the soft light is 0** in the stages looked at, since bounced light and probes give it.
- **Rooms:** records of type 16 of a level name such a PACK, a box in which it counts, and where in it the picture was taken, so that
  reflections can be moved to where they belong. Our box is that of retail's 0x1400F13D0 for 500 random records (measured). The renderer
  takes the first of them; what is missing becomes `default.skylight.s.rtex` (0x1407E8710, read).

## 6. The picture of the sky: `bg/skytexture/*`

`PassTextureSky` (0x1408C70B0, read) draws it into the third target of the G-buffer, after the first pass over the depth and before the
materials. It takes no notice of the depth, so everything solid is drawn over it, and the lighting leaves alone what nothing was drawn
on.

- **The dome** is the mesh `bg/skydome/default/msh_skydome`, 396 vertices, 135 m wide each way before it is scaled by 3 to 5 (measured). It
  stands at the middle of the world, is turned about y, then x, then z, and does not follow the camera (read).
- **The colour** is `texture * colour * brightness + second colour * second brightness`, times the exposure (read). The textures are 4096 x
  1024; a stage without one gets `default_sky_sphere.bc.rtex`.
- The pass has two more ways: a panorama over the whole picture, by a switch that nothing was found to set, and a cube map, which no sky
  of the game is (measured). They are not built.
- A copy at a quarter of the size (target 17) is made when the scene has a fog that takes its colour from the sky (read). Ours makes it always.

500 random skies give the same constants as retail's code (measured).

## 7. Not settled

- The numbers at the end of the records (wind and rain are among them, inferred).
- The six numbers for the measuring of the picture, one by one.

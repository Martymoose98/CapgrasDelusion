# Event scenes (`EID_...`)

How sure each claim is and the naming rules: [README](../../README.md#how-to-read-the-notes).
In C++, all in `src/game/`: `CEventMan.h` (a scene from its loading to its end), `EventSceneText.h` (the timeline), `EventActors.h`,
`EventLights.h`, `EventEffects.h`, `EventCards.h` (what is in a cut), `EventPaths.h` (what moves it), `CPathCamera.h` with `src/libtp/effect_lib/EmtPlayer.h` (the camera),
`SkipMan.h` (skipping), `ScriptEventItem.h` and `ScriptCommandsEvents.cpp` (what scripts do with it).
Status: the four scenes of the first map can be seen from beginning to end, with the actors of the map. Scenes without a text do not
work yet, nor do blurs and curves. Section 7 is the plan, section 8 what is open. The small scenes in a running map are of another kind:
[path_scenes.md](path_scenes.md).

## 1. Played by the engine, not films

The scenes of the story are played by the engine: actors, motions, cameras, lights and effects in the map that is loaded, all on one clock,
which is the scene's sound. A film replaces them in few places (measured; films and scripts are counted over the whole game):

| | How many |
|---|---|
| scenes with files of their own, one folder each in `snow/event/` | 136 |
| ... with a text `event.scrl`, the older engine's timeline | 111, with 1,273 cuts |
| ... without: only lists of commands, the newer way (two chapters that are new in this version, and a test) | 25, with 186 cuts |
| all 136 together | 146 minutes; the longest has 6 |
| calls by which a map's script lets the player skip a scene that it acts out itself, with talks and paths; they have `EID` names too | 20, in 17 scripts |
| films that a script plays with `_PlayMovie` | 7, and 2 of the title that run when nobody touches it |

The first film comes at the end of the story's first half. **Everything in the first hours is played by the engine:**

| Where, in the order of the story | Scenes | Cuts | Seconds |
|---|---|---|---|
| the ruins, where a new game begins | 4 | 54 | 496 |
| the village and its library | 2 | 4 | 50 |
| the way to the temple, and the temple | 6 | 48 | 205 |
| the village at the cliff | 11 | 119 | 584 |

## 2. The files of a scene

| File | What |
|---|---|
| `event_scrl`, a PACK | the timeline: `event.scrl`, three lists of commands `event.bact`, `event_light.bact`, `event_effect.bact`, each with its source `.act` in XML beside it, and in 39 scenes `event_curve.bxon` |
| `<scene>_cNN_cam_emtl` and others | the camera of a cut, an `EVMT` (section 4) |
| `emt_*`, `eff_*` | places over time for actors and effects, also `EVMT` |
| `eventmodel/<model>_cmpl` | motions of an actor for this scene ([motion.md](motion.md)), of version 2 |
| `eventmodel/<model>_f_jp_cmpl`, `_f_en_cmpl` | motions with the face, by the language of the voices, in 107 and 23 scenes. The end of the name is misleading: the file in it is a `.cmfl` |
| `eventmodel/<model>` | models that only the scene has |

Outside of the folder there are, by the scene's name: its effects (`effect/<scene>`, 101 scenes), its captions ([messages.md](messages.md),
114 scenes), the pictures of ten scenes with written cards (`ui/tanda/rich/rich_<scene>`), the areas of its light (section 5), and its sound
(section 3). All measured.

### `event.scrl`

Text in Shift-JIS, `//` for a comment, a line `KEY=value,value,...`; a line `$` ends a block. The first block holds for the whole scene,
each further one is a cut. A block without a camera does not count. Times are frames, 60 a second, counted from the beginning of the cut, and
in the first block from that of the scene. Between the words stand spaces, tabs, `=`, `,`, `(`, `)`, `;` or quotes, as many as one likes
(read: 0x140394260 takes the lines, 0x140380470 their words, 0x140378370 makes what they say).

What a line does is inferred from its name and its numbers, unless something else is said; the counts are measured.

| Line | Count | What |
|---|---|---|
| `CAMERA=file,first,last` | 1,273 | one a cut: its camera, and from which frame to which; the cut is as long as that. 4 have a place and angles too, by which the whole path is moved (read) |
| `<MODEL>=motion,-1,0` | 5,324 | an actor of this cut; the same model again is its number 1, 2 and so on. 110 names |
| `OFFSET`, `ROTATE`, `SCALE` | 6,374 each | belong to the actor or the effect in the line before |
| `MOTION=model,number,motion,blend,loop,first,speed,start,root` | 4,184 | what the actor plays from the frame `first` on, beginning with the motion's own frame `start`; `ADD_MOTION` (53) adds one on top (read; section 6) |
| `DRAW=model,number,on,frame` | 15,938 | seen or not; also `DRAW_PARTS` (973), `DRAW_EFFECT` (219), `DRAW_WHITE_BOOK` (58) |
| `AREA=number,first,frames` | 1,722 | light and picture of the cut (section 5): from 0 on one of the scene's own areas, -n is area n of the map. A fifth value is the number of a wind (read) |
| `EFFECT=number,index,path,first,last,ahead` | 565 | an effect that is moved by an `EVMT`; `G_EFFECT` (92) |
| `EFFECT=number,index,x,y,z,first,last` | 267 | one at a point; `G_EFFECT` (56) |
| `EFFECT=number,index,model,number,part,first,last` | 81 | one at a place of an actor, by the number that the place has in the model; with a number that it does not have, at the actor |
| `FADE_IN`, `FADE_OUT` | 55, 98 | colour, first and last frame |
| `SCREEN=name,first,last` | 17 | a written card |
| `CAMERA_BLUR`, `RADIAL_BLUR`, `DIRECTION_BLUR`, `CROSS_FADE` | 50, 18, 8, 3 | picture effects |
| `TIME_CURVE` | 10 | makes the scene's own time slower or faster |
| `Z_NEAR`, `EFFECT_SPEED`, `TRANSLUCENT_SORT`, `CUT_NAME` | 1,273 each | one a cut |
| `CHARA_BONE_EXEC=model,number,on` | 5,322 | whether hair and cloth of the actor swing (read) |
| `CHARA_LIGHT_INDEX` | 5,322 | one an actor, -1 in all but one; not read |
| `OBJ_MESSAGE` | 56 | a message to an actor of the map |
| `APP_VALUE_CURVE`, `CAMERA_BLUR_CURVE`, `GRID_LIGHT_INDEX`, `LIGHT`, `END_CUT`, `DRAW_EVENT_END` | 14 in all | |

The program knows ten more keys that no scene uses. There is none for the depth of field: that comes with the area.

### The lists of commands

BXON documents of the type `ActionCommandParam` ([actions.md](actions.md)). The list `cut_00` is for the whole scene, `cut_01` for the first
cut. These commands are not carried out one after the other: each has its first and last frame (measured in the XML). Their types were found
by counting them in the `.bact` and in the XML of each file. The two agree in every file, once the commands with `rejection_command="true"`
are left out: those have been switched off, and are not in the `.bact` (measured, 405 files).

| Type | Name in the XML | Count | Type | Name in the XML | Count |
|---|---|---|---|---|---|
| 211 | EventCutBase | 186 | 226 | EventCutBGPartsVisible | 296 |
| 212 | EventCutCamera | 186 | 227 | EventCutLight | 4,886 |
| 213 | EventCutModel | 1,226 | 228 | EventCutDrawShader | 43 |
| 214 | EventCutEnd | 25 | 229 | EventCutPadViveration | 326 |
| 215 | EventAreaParam | 327 | 232 | EventObjectMessage | 99 |
| 216 | EventCutEffect | 742 | 234 | EventCutMaterial | 2,258 |
| 217 | EventCutFade | 27 | 236 | EventCutSnowRadialBlur | 15 |
| 218 | EventCutScreen | 8 | 237 | EventCutDrawBGLight | 204 |
| 221 | EventCutFilterCameraBlur | 27 | 238 | EventCutSetEffectLightPowerRate | 8 |
| 223 | EventCutFilterRadialBlur_02 | 6 | 239 | EventCutDrawWhiteBook | 4 |
| 224 | EventCutFilterDirectionBlur | 2 | 240 | EventCutCreateBloodParticle | 2 |

The lights are the bulk of it: spotlights at fixed places, with colour, radius, angles, shadow and their own frames, for one cut each.

Where the fields are in the binary form was found by comparing every command with its XML (measured, all scenes). Frames are whole numbers,
angles degrees, colours four floats from 0 to 1, and a text is an offset from its own place.

| Command | Compared | Fields |
|---|---|---|
| 227, light | 4,681 | +4 colour, +20 first and +24 last frame, +36 and +40 from where to where it fades, +52 shadow, +53 for the bounced light, +54 kind (4 spot at a place, 1 point at a place, 3 spot on an `EVMT`), +60 place, +72 radius, +76 brightness, +108 and +112 the cone's two angles, +128 offset, +140 angles, +152 to +164 biases of the shadow, +168 size of its map: 1024, 512 or 256 |
| 216, effect | 552 | +4 name, +8 number, +16 first and +20 last frame, +24 `EVMT`, +28 frames by which that is ahead, +36 size, +48 offset, +60 angles |
| 215, area | 290 | +4 number as in the text, +8 first frame, +12 frames |
| 218, card | 8 | +4 name, +8 first and +12 last frame, as a line `SCREEN` |
| 228, shader | 43 | +4 model, +8 number, +12 first frame, +16 frames that it takes, +20 seconds, +24 whether the model is seen. Its shader then goes by the time since (0x140397930, read in parts) |
| 234, material | 2,197 | +4 model, +8 number, +12 material, +20 last frame, +24 name of the number, +28 four numbers, +48 kind (3 by name, 2 the reflector's scale, 1 the rim light's) |

A light shines down its own y axis. One whose fading ends before it begins comes instead of going (0x140397930, read).

## 3. The clock

**A scene goes by its sound.** Each has one event in the sound banks, `MA_` and the scene's name (130 of the 136, measured). In 119 of them
it starts two streams: music and noises in six channels, and the voices, Japanese or English by the language that is chosen. The longer of the
two is in 101 scenes at least as long as all cuts together, in 20 up to a seventh of a second shorter, in 9 more than that (measured).

In each frame (0x140391A20, read):

1. The step is how far the sound has come since the last frame, never less than nothing (0x1403CB4F0 asks Wwise for the position). Without a
   sound it is the time of the frame.
2. A time curve multiplies it, if the cut has one. The game's clock gets the same step.
3. The time in the cut grows by it, but not beyond the cut's length. The scene's time is the cut's beginning and that.
4. If the camera came to its end in the frame before, the next cut begins with what was left over; after the last one, or one with `END_CUT`,
   the scene is finished. A camera whose file ends with its cut is at its last sample one frame before that.
5. What lies between the last time and this one is carried out, first of the block for the whole scene, then of the cut (0x140397930).
   What stands at the beginning of a block was carried out when it began.
6. The camera is put where it is at that time.

Captions and written cards go by the scene's time as well. The caption file has two pairs of times, for the Japanese and the English voices.
Other music is not in the scene: the script around it starts and stops it with timers.

**Skipping:** a button, a stick, a key or a button of the mouse brings a note into the upper belt, text 11202000, for four seconds. While it is
there, but not in its first fifth of a second, Start or Escape skips (0x1403BFF40 with 0x1403BFD40, read). The picture fades out within a
second, or less if the cut or the scene ends before; meanwhile the scene goes on. Then it is finished, and the script's function gets a 1 for
its argument instead of a 0 (read). `_SetAutoEventSkip` can forbid it, and `_SetDisableAutoEventSkipText` says what the note is then.

Checked (measured): retail's own 0x140391A20 was given the timeline of the first scene in an emulator, with even and with uneven frames, with
the positions of a sound, and with a skip, and ours the same. In 25,000 frames the cut, the times and the camera's time are the same. The camera
of its 19 cuts was compared at 19,317 times: place and field of view are the same to the last bit, the directions within a millionth.

## 4. The camera

An `EVMT` as for the small scenes of a map ([title_scene.md](../title_scene.md), section 8), but with a second table: its header has at +20
the number of curves of a camera and at +24 the cameras, where +12 and +16 have those of the nodes (0x1403CEA00, 0x1403D01F0, read). From
version 1.2 on each has its own length.

| Curve | What |
|---|---|
| 0, 1, 2 | angles about x, y, z in radians, in that order; they go from frame to frame as quaternions |
| 3, 4, 5 | place |
| 6 | field of view in radians |
| 7 to 12 | in the newer files; the player of the camera does not read them |

(0x1403CEEC0, read.) The place and the field of view go in a straight line between two frames. **A second has 60 frames whatever the file
says**: 0x1403D01F0 sets it, and many files say 30. The camera looks against its third axis: 0x140341810 turns it half round about y before
it goes to the renderer (read).

## 5. Light and picture

A scene stays in its map, but brings areas of its own: `<SCENE>_env.bxon` in the file of the surroundings
([stage_environment.md](stage_environment.md)), 134 of them with 1,867 of the 2,038 numbers of the whole game. The record of the map's stage
stays below them, and they are put behind the map's own numbers, from 64 on (0x140362D60, read); so are its winds (0x1406609A0, read). `AREA` and `EventAreaParam` choose one,
usually one a cut. **Depth of field, exposure, fog and colours of a scene are all in there**: 132 scenes set the depth of field so
(measured).

## 6. How a script plays one, and what runs it

`_LoadEventScene(name)` loads, `_ReadyMa(sound)` gets the sound ready, `_WaitLoadEvent` and `_WaitReadyMa` wait, `_StartEventScene(...)`
starts, `_PlayMa(sound, layer, volume, fade)` starts the sound. When the scene is over the script's function with the name that was given is
called (`ScriptEventItem`, 0x140429440, read).

`CEventMan` (its name is in a marker of the program) at 0x143782CA0 does the rest:

| Address | What |
|---|---|
| 0x140395810 | loads: effects, captions, cards, areas and wind, then the timeline |
| 0x140380470, 0x140389F40 | make one row of numbers out of the text, and out of the lists |
| 0x140378370 | makes the actors, lights, effects and all else out of that row |
| 0x14039C7A0 | starts the first cut |
| 0x140391A20 | each frame |
| 0x14039C2E0, 0x14039D030 | begin and end a cut |
| 0x14039D4B0 | finishes the scene: camera, actors of the map, clock, captions and effects are as before |
| 0x140396FA0 | lets go of it: the player's camera is back, and the map's light, within a second or behind a fade at once |

The last picture of the scene stays for three frames, then the scene is let go of, and one frame later the script's function is called. A
scene that could not be loaded is over at once: the function is called with a 0 (0x140429440, read). Whoever is played is hidden while a scene
runs, but for cuts that show them (0x14039C2E0, read).

No other camera is taken as long as the scene's own has not come to its end (0x140343330, read). So after a scene that was skipped it stays,
until the script's function takes another one.

**Actors.** An actor's motions for the scene are added to its own, `<model>` and then `<model>_f` (0x140378370, 0x140151D40, read), so a line
finds a motion by its name in either; if there is none, by what stands behind the first `_`. An actor stays the same from cut to cut, by its
model and its number, and is hidden where a cut does not have it. It stands at

    place of its line * EVMT, if it has one * where its motion begins

(0x140397930, read). What the last of the three is, the last number of `MOTION` says: 0 leaves it as it was, 1 (4,007 of 4,237 lines, measured)
takes the start out of the motion's header, 2 the place where an actor of the map stood before, 3 goes along with the motion, 4 is 1 and 3.
With `ADD_MOTION` the first motion moves nothing below the bone `Head` (0x14039C2E0, read), and the second one is a difference that is put on
top: the face.

An effect stands at its line's place * EVMT, point or part of the actor (0x140397930, read). The three forms of the line are from retail's
own parser (measured).

**Actors of the map.** Whoever stands there already takes part themselves, so that nobody is there twice. As the scene starts, 0x140378370
looks for each name of a cut (read):

| Name | Who |
|---|---|
| `nier013`, `nier014`, `nier025`, `kaine015` | whoever is played, as they stand |
| `kaine010`; `snow020`, `snow030` | Kaine, whether she goes with the player or not; Emil |
| with a group, the last value of the line | the actor of that group of the script's with this model, counted by the line's number |
| any other | the same among all actors of the map |

Only for those whom it does not find, the scene makes actors of its own; `nier010`, `nier011`, `nier020` and `nier030` are such players'
parts. A guest gets the scene's motions beside its own. Afterwards everybody can be seen again, and those who were in a motion of the
scene go over to `_idle_lp`, `_idle1_lp` or `_idle`; after a scene that was skipped they stand where the last cut would have left them
(0x140396140, read).

The player waits in a state of its own, `StateActionCutScene` (0x1406CBC10), and all actors get the message 1002 when a scene begins and
1003 when it is over (0x14039BB10, read). At the end the player goes on where the last one stood who played them, in the hand what the
name of the last motion says (`_sws_`, `_swl_`, `_spr_`), and an idle motion goes on at its frame. For that the last cut plays the game's
own motions instead of the scene's: `_idle_lp` for `_01_stay^lo_01` and, by the kind of the weapon, `_sws_idle_lp` for
`_01_holdstay^lo_01` (0x140378370, read).

**The weapon** goes to whoever plays the player in a cut, unless they do it themselves (0x14063D130). It hangs on the place 201 of the
model, or 200 in the hand, as `_SetWeaponPositionInEvent` says (0x14063D700, read). `DRAW_PARTS` with the group 0 shows it or hides it,
for these models.

**Cards.** `SCREEN` names a layer of the composition in `rich_<scene>`. Which layer that is says `rich_<scene>_widget.bxon` in
`ui/widget_param`; the names there are not always those of the layers (measured).

**Captions** come from the file with the scene's name, which has one entry, and are written on the board that opens with the scene.

## 7. The plan

The smallest set that shows the first scene of the game, `EID_0050_a0010`, from beginning to end: 19 cuts, 161 seconds. The first ten are
the ruins with written cards, without actors; the other nine have the player, the book, the weapon and three enemies.

| | Part | |
|---|---|---|
| 1 | reader of `event.scrl` | works, and of the lists: lights, effects, areas, materials |
| 2 | `CEventMan`: load, cuts, clock, end and the script's function; the commands of the scripts | works |
| 3 | `CEmtCameraPlayer`, and `CPathCamera`, which follows it | works |
| 4 | the position of a sound in our Wwise, and `MA_` events | works |
| 5 | the scene's areas from 64 on | works |
| 6 | actors of a scene: made and removed by the cut, placed, shown, their motions added by name | works, with those of the map but for Emil |
| 7 | the lights of the cuts | works for those at a fixed place, without curves |
| 8 | the scene's effects, by number or name, at a point, on an `EVMT` or on an actor | works; the lists beside the text have no actors yet |
| 9 | captions by the scene's clock, and the written cards | works |
| 10 | fades | works |

**The last scene of the first map, `EID_0050_a0050`**, has 11 cuts and 162 seconds. In two of them an `EVMT` moves the sister, and the names
of the makers are cards out of the lists (218). Missing in it is what comes over her skin: models of their own, `sick_yonah_...`, which the
lists bring in and move (213, `EventCutModel`), and which become visible by a number of their shader within some seconds (228,
`EventCutDrawShader`). The book that floats beside the player (`DRAW_WHITE_BOOK`) is missing, too.

The blur of one cut and the shaking of the controller are missing. No other first scene
needs a time curve. What the others add: messages to actors of the map, the book as an actor (`DRAW_WHITE_BOOK`), radial blur, single shaders.

A test for part 6: the motions in `_cmpl` and `_f_jp_cmpl` have 97 or 177 tracks, the player's model in the first scene has 177 bones. Its
skeleton is a `.cjfs`, so the older engine's manager moves it, which takes a track by its number. Five motions of both kinds, one of them with
a second one on top, give the same matrices in retail's own code and in ours, within 0.000004 (measured).

## 8. Not settled

- What `CHARA_LIGHT_INDEX` does, and the fields of the commands that are not in the table of section 2; the XML names them.
- The 7th to 12th curve of a camera.
- How far a scene may run ahead of its sound when the sound is not there yet.

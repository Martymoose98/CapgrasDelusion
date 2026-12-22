# Event scenes (`EID_...`)

How sure each claim is and the naming rules: [README](../../README.md#how-to-read-the-notes).
In C++, all in `src/game/`: `CEventMan.h` (a scene from its loading to its end), `EventSceneText.h` (the timeline), `EventSceneLists.h`
(the same out of lists of commands), `EventActors.h`,
`EventLights.h`, `EventEffects.h`, `EventCards.h` (what is in a cut), `EventPaths.h` (what moves it), `CPathCamera.h` with `src/libtp/effect_lib/EmtPlayer.h` (the camera),
`SkipMan.h` (skipping), `ScriptEventItem.h` and `ScriptCommandsEvents.cpp` (what scripts do with it).
Status: 135 of the 136 can be played from beginning to end, each in its map; the last one is a test that no script names. 104 of them lack
nothing that we know of, most of the others only messages to people of the map. Of each a small picture from its middle was looked at, of
about fifteen more than that. Only the timeline and the camera were compared with the game itself (section 3), and no picture.
Section 7 is the plan and what became of it, section 8 how to look at them, section 9 what is open. The small scenes in a running map are
of another kind: [path_scenes.md](path_scenes.md).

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
| `CAMERA_BLUR=strength,decay,first,last` | 50 | the last pictures shine through ([renderer.md](../renderer.md), 9.9) |
| `RADIAL_BLUR=x,y,z,length,strength,flag,first,last` | 18 | away from a place in the world; without `z` from one on the screen, 0 to 1 |
| `DIRECTION_BLUR=angle,length,strength,flag,first,last` | 8 | the same way everywhere |
| `CROSS_FADE=first,last` | 3 | from the picture as it is to the next ones |
| `TIME_CURVE` | 10 | makes the scene's own time slower or faster |
| `Z_NEAR`, `EFFECT_SPEED`, `TRANSLUCENT_SORT`, `CUT_NAME` | 1,273 each | one a cut |
| `CHARA_BONE_EXEC=model,number,on` | 5,322 | whether hair and cloth of the actor swing (read) |
| `CHARA_LIGHT_INDEX` | 5,322 | one an actor, -1 in all but one, and so it asks for nothing |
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
| 227, light | 4,681 | +4 colour, +20 first and +24 last frame, +28 frames by which its `EVMT` is ahead and +32 its name, +36 and +40 from where to where it fades, +44 and +48 names of curves for its brightness and its place, +52 shadow, +53 for the bounced light, +54 kind (4 spot at a place, 1 point at a place, 3 spot on an `EVMT`), +55 and +56 whether it goes by those curves, +60 place, +72 radius, +76 brightness, +108 and +112 the cone's two angles, +128 offset, +140 angles, +152 to +164 biases of the shadow, +168 size of its map: 1024, 512 or 256 |
| 216, effect | 552 | +4 name, +8 number, +16 first and +20 last frame, +24 `EVMT`, +28 frames by which that is ahead, +36 size, +48 offset, +60 angles |
| 215, area | 290 | +4 number as in the text, +8 first frame, +12 frames |
| 218, card | 8 | +4 name, +8 first and +12 last frame, as a line `SCREEN` |
| 228, shader | 43 | +4 model, +8 number, +12 first frame, +16 frames that it takes, +20 seconds, +24 whether the model is seen. Within the frames it comes or goes (its alpha), and the clock of its shaders began so many seconds before (0x140397930, read) |
| 211, cut | 186 | +8 where the picture begins, 0.05 if the XML does not say |
| 212, camera | 186 | +4 file, +8 first and +12 last frame, as a line `CAMERA` |
| 213, model | 1,214 | +4 model, +8 group of the map's actors or -1, +12 first and +16 last frame, +20 `EVMT`, +24 whether hair and cloth swing, +26 whether they begin anew, +30 shadow of the spotlights, +32 size, +44 offset, +56 angles; then five times a count and an offset: +68 motions, +76 added motions, +84 parts, +92 curves, +100 ways to dissolve |
| ... a way to dissolve, 76 bytes | 38 | +0 number of a curve in `curve_param.bxon`, for the radius of a ball in which nothing of the model is left; +4 its middle, +16 two thresholds of the noise, +24 how far the edge glows, +28 and +48 colours of that glow with their strength behind, +68 how far outside the ball it goes on, +72 whether the middle counts from the world and not from the actor. A number below 0 leaves what the material has |
| ... a motion of it, 20 bytes | 1,271 | +0 name, +4 always 1, the speed (inferred), +8 first frame, +12 the motion's own frame to begin with, +16 loop, +17 the last number of `MOTION` |
| ... parts of it, 12 bytes | 53 | +0 group, +8 seen or not |
| 214, end | 25 | nothing |
| 217, fade | 27 | +4 first and +8 last frame, +12 out (1) or in, +13 colour: 1 black, 2 white |
| 221, blur of the last pictures | 27 | +4 strength, +8 decay, +12 first and +16 last frame, as a line `CAMERA_BLUR` |
| 223, blur away from a place | 6 | +4 place on the screen, +12 length, +16 strength, +20 first and +24 last frame |
| 224, blur one way | 2 | +4 angle, +8 length, +12 strength, +16 first and +20 last frame |
| 236, blur that stays | 15 | +4 first and +8 last frame, these two as floats, +12 how it grows away from the place, +16 strength, +20 place on the screen, +28 length, +32 name of its curves in `event_curve.bxon`, +36 one way instead of away from the place, +37 whether it has curves |
| 226, parts of the map | 296 | +4 group of parts, +8 first frame, +12 seen or not |
| 232, message | 99 | +4 model, +8 number, +12 first frame, +16 message, +20 its value |
| 237, the map's lamps | 201 | +8 group, 0 for DEFAULT, +9 on or off |
| 239, book | 4 | +4 model beside whom it flies |
| 234, material | 2,197 | +4 model, +8 number, +12 material, +16 first and +20 last frame, both as floats, +24 name of the number, +28 four numbers, +44 name of its curves, +48 kind (3 by name, 2 the reflector's scale, 1 the rim light's), +49 whether it has curves |

A scene without a text has all of its timeline in these lists, one a cut, with the times counted from the beginning of the cut as in the
text. A model's last frame is the length of its cut in all but a few.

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

### Curves

`event_curve.bxon` has five lists of curves with names, each a count and an offset: +0 the brightness of a light, one curve; +8 is empty in all 39
files; +16 a blur, five: its place on the screen, how it grows, strength and length; +24 a material, four: its four numbers; +32 the place of a
light, six: x, y, z and three angles in degrees. A set is the hash of its name, the name, its first and last frame, and then the curves (measured in
all files, by the names that the commands use). What a curve is made of is in 0x1407CD690 (read): points with a slope on either side, a cubic line
between them, and for each end one of five ways to go on: hold, repeat, repeat on top of the last value, swing back, go straight on.

They go by the frames of the cut: the lights and blurs by its time, materials and the radius of a ball by whole frames, a material's from its first
frame on (0x140397930, read). A light with a curve for its brightness does not fade besides, and one with a curve for its place forgets the place that
its command says. A material has its own numbers again when the command's frames are over.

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

A file can have lights as well (measured on two): +28 is the number of their curves, 17, and +32 their table. 0 is a kind, 1 to 3 the colour, 5 to
7 angles, 8 to 10 place, 11 whether it has highlights (inferred), 12 range, 13 brightness, 15 how soft the edge of the cone is and 16 the inner angle,
both in radians: the outer angle is wider by half of the softness. Such a light shines against its third axis, where one that a command places shines
against its second (0x1403CF2F0 and 0x140397930, read).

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

**The book.** `DRAW_WHITE_BOOK=model,number,frame,place,effect` brings the game's own book, which else is not there while a scene runs, and it
flies beside that actor from then on: 0 at the left, 1 above, 2 at the right (0x14063B040, read). It is where it should be at once, keeps to the
actor's place and turn with the height of the player's waist (0x140638EA0), and never hurries: at most a fifth of the way a frame
(0x140638750). With each cut it is gone again (0x140638080, read). Two lines have two words more, which only say whether it is there.

**What else a cut switches** stands in retail in the same table as `DRAW` (0x140397930, read): `DRAW_EFFECT=number,index,on,frame` hides one of
the cut's effects, which goes on unseen; 237 a group of the map's lamps, until the cut ends (0x1403F6F90), or with the group 0 those lights that the game's own code makes (0x1403F7090, read; ours has none); 226 a group of parts of all of the
map's meshes, which stays so.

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
| 7 | the lights of the cuts | works, with those of an `EVMT` and those that go by a curve |
| 8 | the scene's effects, by number or name, at a point, on an `EVMT` or on an actor | works; the lists beside the text have no actors yet |
| 9 | captions by the scene's clock, and the written cards | works |
| 10 | fades | works |

**The last scene of the first map, `EID_0050_a0050`**, has 11 cuts and 162 seconds. In two of them an `EVMT` moves the sister, and the names
of the makers are cards out of the lists (218). What comes over her skin are models of their own, which the lists bring in and move (213), and
which become visible within some seconds (228).

The shaking of the controller is missing. No other first scene needs a time curve. What the others add: messages to actors of the map, single
shaders.

A test for part 6: the motions in `_cmpl` and `_f_jp_cmpl` have 97 or 177 tracks, the player's model in the first scene has 177 bones. Its
skeleton is a `.cjfs`, so the older engine's manager moves it, which takes a track by its number. Five motions of both kinds, one of them with
a second one on top, give the same matrices in retail's own code and in ours, within 0.000004 (measured).

## 8. The viewer

`capgras --scenes` lists all scenes, plays the one that is chosen, and can go back and on in it; the README says which keys. The game has nothing
like it, although ten functions of its scripts ask about the names in an "event viewer" (`_IsMatchEventViewerName`, measured), so its makers had one.

**The map of a scene** stands in none of its files. It is that of the script that names the scene as a text of its own: 133 of the 136 are named
so, 13 of them by two scripts (measured). Of these, 11 are in the script of a trial version as well; one is in two maps of the same place, where
only the later one fits its light; and one is in the two halves of the story, where the half that has more of the scenes beside it counts. The
other three are a test, and two that no script names, so that nobody can come to see them (inferred). Those two get the map of the scene before
them, and the log says that this is a guess.

The script brings its level with `load` and is held before `start`, where it would begin the story. So what a scene's map looks like is
what a new game has there: doors, people and weather that the story has changed by then are as they were.

**All of them, one after the other** (`--scenes all`, measured on 2026-12-22): 135 play to their end, and Direct3D's debug layer has nothing to say.
What they lack, by the number of scenes; one can lack several things:

| Scenes | What | Where it comes from |
|---|---|---|
| 104 | nothing that we know of | |
| 19 | messages to actors of the map | `OBJ_MESSAGE`, 232; there is nobody in the viewer's maps who could hear them |
| 4 | slow motion | `TIME_CURVE` |
| 4 | values on a curve | `APP_VALUE_CURVE`, the curves of 213 |
| 3 | a light of the text | `LIGHT`, `GRID_LIGHT_INDEX` |
| 1 each | blood, the light of effects, an end of its own, a shadow that is switched, a blur along a curve | 240, 238, `DRAW_EVENT_END`, `CHANGE_SHADOW_ENABLE`, `CAMERA_BLUR_CURVE` |

What the list cannot know: music that a script starts beside the scene is not heard, and actors who stand in the map in the game are missing, or
stand still where the scene leaves their motion to them (two models in two scenes). Three models of six scenes bring no skeleton that we find, so
their motions are not played.

**Going back and on.** A cut does not take back all that it does. Whoever comes to a cut without the ones before has to make up for it
(`EventPast.h`, ours): the parts of actors and of the map that were switched, the last motion of everybody and how far it has come, where those of
the map stand, who has the weapon, the last light and the last fade. Effects, lamps, cards, the book, materials and added motions end with their
cut. Checked: a cut that was gone to shows the same picture as the same cut played to, 5 seconds after its beginning (a difference of 0.07 of 255,
where the next frame differs by 2.7 to 4.4). Not made up for: the swing of hair and cloth, which begins anew, and the motion that somebody of the
map had before their first cut.

## 9. Not settled

- What `CHARA_LIGHT_INDEX` does in the one line where it is not -1, and the fields of the commands that are not in the table of section 2; the XML names them.
- The 7th to 12th curve of a camera.
- How far a scene may run ahead of its sound when the sound is not there yet.

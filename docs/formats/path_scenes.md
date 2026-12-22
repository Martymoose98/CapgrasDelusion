# Scenes along a path (`CPF`)

How sure each claim is and the naming rules: [README](../../README.md#how-to-read-the-notes).
In C++, all in `src/game/`: `PathFile.h` (the file, and somebody on a way), `CPointPathCamera.h` (the camera), `ScriptPathScenes.h` (a scene
from its loading to its end), `StateActionCutScene.h` (the player meanwhile).
Status: they play, with camera, player, enemies, effects and sounds. The blur and the camera's shake are missing (section 5).

Besides the scenes of the story ([event_scenes.md](event_scenes.md)) the game has a smaller kind, which a script plays in the running map:
the camera flies through a temple, or the giant of the first map comes down. No timeline, no captions: a few ways, and at the points of each
way what begins there. Retail's part for it is called `PathPointMan` in a marker of the program (0x1447C3890).

## 1. How many

`snow/path/<level>_path000_scrl`, a PACK with one file. 34 of them with 219 ways that have points, and 768 points (measured). Six scripts
start such a scene, at 74 places, 70 of them in the two scripts of the stone temple (measured).

| Ways | Count | |
|---|---|---|
| for the camera | 182 | 13 look at whoever goes another way, 5 of these a little beside them |
| for somebody | 7 | the player, somebody whom the script knows from then on, or somebody for this scene only |
| for nobody | 30 | only what begins at their points, at their place |

## 2. The file

All read in 0x14040DAC0, and the fields that a scene uses measured in the files. `CPF`, a byte 2 for the version, the number of ways, an
offset to names of models, then an offset for each way, the number of scenes and an offset to them. Offsets count from the beginning of the
file. Retail takes 32 ways at most.

**A way**, 0x6C bytes, its points behind it, then the number of its motions and 36 bytes for each: a number and a name.

| Offset | What |
|---|---|
| +0x00 | 0 the camera, 1 somebody, 2 nobody |
| +0x04 | above 0 the player looks at whoever goes there |
| +0x08, +0x0C, +0x10 | whether it goes on the floor, how far up and down that may be, and how far over it |
| +0x14, +0x18 | the way of whoever is looked at, or -1, and an offset to that |
| +0x24 | the row of an enemy in the map's table, who stays afterwards; below 0 somebody only for the scene |
| +0x28 | the model, `*PLAYER*` or `*NO*` |
| +0x68 | the number of points |

**A point**, 176 bytes: three axes and the place, then 16 whole numbers and 16 numbers.

| Offset | What |
|---|---|
| +0x30 | the frame, of 60 a second |
| +0x34 | whether it goes to the next point along a curve |
| +0x38, +0x3C | the motion that begins, and whether it goes on and on |
| +0x40 | three effects: -1 nothing new, -2 the last one ends |
| +0x4C, +0x50 | the pad; a sound, -1 and -2 as above |
| +0x54 | the picture: 1 and 2 a blur away from its middle, 3 it turns black, 4 white |
| +0x58 | an area of the map's light, [stage_environment.md](stage_environment.md) |
| +0x60 | leaves the floor |
| +0x70 | field of view in degrees; +0x74 the motion's first frame, +0x78 its blend in seconds, +0x7C its speed |
| +0x80 | the camera's shake; +0x84 the sound's volume; +0x88 the power of the blur; +0x8C seconds until the picture is gone |
| +0x90 | the size of the effects; +0x94 the speed of the game's time; +0x9C the frames in which the light changes |

Of the numbers one below 0 is as in the point before, and they go evenly to the next (0x14040B7A0, read).

**A scene**, 56 bytes: something unread, its speed, and up to 12 ways, -1 for none.

## 3. On the way

Between two points it goes straight, places evenly and turns as quaternions. Where the first of them asks for a curve and the way has three
points or more, it is a Catmull-Rom curve through the points around, and **the place goes evenly by the curve's length**, which is measured
in 64 steps. The direction is that of a second curve, one metre ahead of the first (0x14040A760 with 0x140409B10 and 0x140409750).
Checked: retail's own function in an emulator and ours give the same at 128 places, within 0.0000003 (measured).

The camera looks at whoever goes the other way with its head up (0x14033EF20; the same check, within 0.0000002). It shows where the way was
before the frame's step, as all others do (0x14033C530, 0x14040CB20, read).

Of two maps retail changes points of the camera in its code while it reads the file (read): in the first map the fifth is turned up by two
degrees and the sixth comes 15 frames later, in the castle the third is moved to the side.

## 4. A scene

`_LoadPathScene(file)` asks for a file, and `_StartPathScene` starts (0x140709920, 0x14041D060, 0x140428800, 0x14040E6E0, read):

| Value | What |
|---|---|
| 1, 2 | the file and the scene in it |
| 3 | one of eight lists for the item that waits for the end |
| 4, 5 | the script's function that is called at the end, or so many seconds earlier |
| 6, 7 | the seconds in which the picture goes to the camera and back |
| 8 | whether it goes on and on |

**It is over when all of its ways are at their ends** (0x14040C950, read). The camera's is so, too, once another camera has taken over. Then
the camera before is back, the player has their hands free, and actors that the scene has brought are gone, but for those with a row in the
table: they stay where their way has ended. **The script knows these by the number 1001** (0x1404259C0, read).

**Time.** The number +0x94 at the camera's last point is the speed of the whole game, so also of the actors, effects and the other ways. The
camera has a clock of its own that this does not touch, and so the same number becomes the speed of its way: all go on together (0x14040C950
and 0x14070D9B0, read).

**The player** stands in `StateActionCutScene`. In two maps they do not play the motions in the file but one of their actions,
`kt_path_event_tokyo` and `kt_path_event_castle`, which begins with the first point that has a motion. While that action takes them along
itself, the way does not place them (0x14040CB20, read).

**The giant of the first map** is scene 0 of its file: seven ways of 250 frames. The camera slows time down to a fifth from frame 70 to 81
and to four fifths until 94, so that it takes 5 seconds. The giant is the row 3 of the enemies, falls 19 metres in the first 60 frames, and
stands there as 1001 when `Boss_Battle_Start` is called (measured in the file, and in a run).

## 5. Missing

- The blur away from the middle of the picture (0x1403598E0), and the shake: motions of the camera that are in the program itself
  (0x1403466D0). One place each in the log.
- The pad, which no file asks for.

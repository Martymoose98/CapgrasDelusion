# Shakes of the camera

`param/camera/camera_shake_param`, one file: `camera_shake_param.bxon`, of the type `CameraShakeParamPackage`. Read at 0x14063FF00; the
class that has it is `camera_shaker`.

```
0x00 u32, ptr   the older rows, 23 of 44 bytes
0x08 u32, ptr   the rows, 100 of 76 bytes
0x10 u32, ptr   9 of 12 bytes: which shake goes with a step or a blow of an enemy (not read further)
0x18 f32        10: a camera further than this from what it looks at is not shaken, but by the rows that always do
```

A pointer counts from its own place. Rows are looked for by the hash of their name, first among the 100, then among the older ones.

```
a row                                     an older row
0x00 u32   hash of the name               0x00 u32   hash of the name
0x04 ptr   name                           0x04 ptr   name
0x08 u32   0, twice                       0x08 u32   0, twice
0x10 f32   near  \ metres from what       0x10 f32   amplitude to the sides, up and down
0x14 f32   far   / shakes the ground      0x14 f32   speed
0x18 u8    always                         0x18 f32   seconds
0x1C       how the place shakes           0x1C f32   bend
0x34       how the turn does              0x20       1250 and 300 in all, and a byte; not used
```

How something shakes, 24 bytes: seconds (0 or less: until it is stopped), speed in radians a second, bend, and three amplitudes. For the
place they are metres to the side, up, and ahead; for the turn half turns to the side, up and down, and over the shoulder.

**What the camera does with it** (read: 0x140349690, 0x14015E5F0, 0x140348440). Each of the three axes has a sine whose phase goes by the
speed times a random number between a half and two, new in every frame, all three forwards or all backwards. The amplitude goes down with
the time that is left; a bend above 1 keeps it high until shortly before the end. The camera turns first and then moves along its own axes.
There are five layers, and a new shake takes the place of the last of its own: 0 a blow that hits, 1 `_ShakeSelfCameraSnow`, 2 command 188
of an action, 4 `_ShakeCameraWithParamKey`.

Who says where the shake comes from gets it weaker with the distance: whole up to the near one, nothing from the far one on.

Two things that surprise: a shake that is told to stop within a time, and is over before that time, leaves the rest of the fading to the
next one of its layer. And with a bend of 0 the game's camera has no number in it for the last frame of a shake; ours has.

*Measured*: 5,400 frames with 290 random shakes in the game's own code in an emulator and here, no difference above 2e-5 but for that one
frame.

`_ShakeCamera` is something else: it plays a motion that the program itself holds (0x1403466D0), and is not built.

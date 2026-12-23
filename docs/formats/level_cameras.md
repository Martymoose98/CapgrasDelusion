# The camera rows of a map

`snow/struct2bin/<map>_camera`, in small letters, is a PACK with one file, `<map>_camera.ctfl` or `.ctf`, a table of the older engine: 16 bytes
of head (`CTF` and a fourth letter that is 0 or `g`, a version, 102 here, the number of rows, and one number more), then the rows of 60 bytes.
The game does not look at the fourth letter (0x1403460C0, *read*). 72 maps have one. In C++: `src/game/CameraStatus.h`, read by
`LevelCameras`. *Read* in 0x140346B30, where a row is used; the names are ours. Angles are in degrees, lengths in metres.

| Offset | | |
|---|---|---|
| 0x00 | i32 | which camera: 0 the one behind the player, 1 one that stands somewhere and looks at the player, 2 the same along a direction |
| 0x04 | i32 | 0 in all rows that were looked at |
| 0x08, 0x0C | f32 | how far the pitch may go to either side, and of what; half a turn and more is no limit |
| 0x10 | f32 | not known: 0 or 20 |
| 0x14, 0x18 | f32 | the same for the yaw. For kind 2 pitch and yaw are where it looks |
| 0x1C | f32 | not known: 0 or 20 |
| 0x20 | f32 | how far the camera is from what it looks at; 0 leaves it as it is |
| 0x24 | f32 | how much higher it looks; for kind 1 over the player's feet |
| 0x28 | f32 | how much it sees from top to bottom; 0 leaves it as it is |
| 0x2C | i32 | goes to +0x384 of the camera, 1 for kind 0; what it does was not seen |
| 0x30 | f32[3] | where a camera of kind 1 or 2 stands |

A row that is not there counts as kind 0, 6.5 m away, 50 degrees, without limits (0x14116DD38).

A yaw outside of its range is not thrown into it: the camera goes there by a rate of 0.08 in a sixtieth of a second (0x14064BA70). In the
last six tenths of the range the hands turn it more and more slowly.

`<map>_rail` beside it has the ways on which a camera can go through a map. Not read yet.

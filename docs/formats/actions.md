# Actions (.bact, ActionCommandParam)

In C++: `src/libtp/fwk/ResActionCommand.h` (the file), `src/libtp/fwk/ActionCommandExecutor.h` (how a list is carried out),
`src/game/ActionCommands.h` (the commands).
Status: every list and command of the player's two files is found; about 90 of the 241 types do something here, the rest say so in the log.
How sure each claim is: [README](../../README.md#how-to-read-the-notes).

What a character does, from standing to a blow with a spear, is a named **list of commands**: play this motion, wait for its 24th frame,
make a sound, let the player jump again. The lists lie in `param/action/<name>`, one `.bact` each, a BXON document
([pack_bxon.md](pack_bxon.md)) of the type `ActionCommandParam`. The player's are `player_default` with 1,199 lists, `player_default_attack`,
`player_default_magic`, and one for who it is: `player_boy` has 148 (measured). The seed of a player names them
(`player_seed_app.bxon`, 0x1406CC840, read), and **a list of the file that comes last wins** over one of the same name (0x14004D4C0, read).

## 1. The file

The payload is a count and a relative pointer to the lists, sorted by hash. A list is 24 bytes: hash and name, hash and name of a list for
its end (which none in these two files uses), a count, and a relative pointer to as many relative pointers to commands. A command is a type of
32 bits and the fields of that type; texts in it are relative pointers.

## 2. Carrying out a list

0x14004D8D0 (read). The commands run one after the other, all in the same frame, until one of them says that it has to wait; then the same
command is asked again in the next frame. A command can call another list, which is carried out in full before the next command. When the
last list is at its end the action is over, and what the character does next is for its state to decide
([startup_and_entities.md](../startup_and_entities.md#43-the-player)).

Commands leave things behind: a factor for the speed, a message, a flag. Retail makes an object for each, of a class named after it
(`snow::command::SpeedControl::Work` in the type information), and it takes back what it did when it is deleted: either when the next action
begins, or when the state changes.

## 3. The commands

A type is the number of a handler in the table that 0x140696390 fills. The built ones (read; class names from RTTI in bold):

| Type | What it does |
|---|---|
| 7 | calls a list |
| 16, 18 | waits for good; until the list has gone on for so many frames |
| 20 | calls one of five lists by who is played: the first Nier, the second, the one of the end, the one of the beginning, Kaine |
| 21, 22, 23, 24 | by the kind of weapon that is chosen; by whether one is in the hand; by the very weapon; by which kind is in the hand |
| 26, 27 | by whether no enemy is there, one is near, or there is a fight; by whether the weapon may be drawn and put away, which a script can forbid |
| 29 | by how long the character has stood, walked or run like now |
| 30 | by where the body looks, seen by the camera: away from it, towards it, to its left, to its right |
| 32 | by where the stick points: ahead, behind, left, right, or not at all |
| 36 | by whether the player has locked on to somebody; nobody can yet |
| 39, 40 | by whether the book is there and knows any magic; by the side on which it is |
| 41, 43 | by whether a script moves the player; by the map |
| 44 | by the colour over the picture: gone, there, coming, going (0x140679070) |
| 45 | by the first flag of the game, out of a few, that is on; else another list |
| 48, 49 | the list that was left for a message by this state, or by the one before, or else another one |
| 50, 51 | leaves one, for this state or the next (**ReserveCallCommandList**) |
| 53, 55 | plays one of three motions, by the weapon that is chosen, or of four, by what is in the hand: start frame, frames of blending, bend of the blending |
| 56, 63 | plays the motion that a 63 has left under a name, or its own; leaves one, for this action or for the state |
| 60 | how fast the motion goes (**MotionSpeed**) |
| 62 | how the next action blends in, by its name |
| 67, 68, 72, 73 | waits for a frame; for one by the kind of weapon; for so many frames before the end; until the motion is blended in |
| 74 | how much of the motion's own way the character goes (**MotionNALL**). Without it: none |
| 78 to 81 | the walk on guard: motions for eight ways and three weapons, whether the walk begins, goes on or ends, which foot is ahead from which frame on, and how long it takes from one way to another (section 7) |
| 82 | a factor for top speed, acceleration, braking, the stick, turning, and how turning grows and shrinks (**SpeedControl**) |
| 87 | holds the stick: a direction by an angle to where the body looks, and a length; always, or only while the player lets the stick go. A second one lets it go again, and can make what the stick asks for next count as if it had for a second (**ForceInputDirection**) |
| 91 | whether the speed goes where the character looks or where the stick points, on the ground and in the air (**RunnerMoveType**) |
| 92 | walks, runs or dashes whatever the stick says (**ForceMoveType**) |
| 93 | what the body turns to: to where it goes (0), to nothing (1), or with the camera (2) (**BodyRotateType**) |
| 97, 99, 101 | pushes the character, by an angle to where it looks (97 and 99 are the same), or towards its target (**OuterPower**, section 5) |
| 108 | a foot comes down at a frame: dust or a splash, a sound, and a print, by the ground under it (**FootStepReserve**; section 4) |
| 114, 115 | whether the head may turn, and how fast (**NeckRotationActive**, **NeckRotationSpeedRate**; [companions.md](../companions.md)) |
| 116 | whether the head turns to the book (**NeckRotationToWhiteBook**) |
| 118 | how much of the motion a swinging joint keeps, in how many seconds, until the end of the action or of the state (**SetBonePhysicsRate**; [swinging_bones.md](swinging_bones.md)) |
| 119, 120 | the hands that the book has made become one; that one strikes, with hits of its own ([magic.md](../magic.md), section 2) |
| 121 | two other bones for the weapon while the action lasts, for when it is away and when it is in the hand (**ChangeWeaponAttach**) |
| 134, 135 | lets the edges of the player, the weapon or the book light up, by a name, until the end of the action or of the state, or for good (**ModelRimFlash**); ends that by a number |
| 137, 139, 172 | starts an effect: by its name; the one that a set has for the ground; for the book that flies along (**Effect**; section 4) |
| 140 | ends effects by the number that the command before gave them, or all |
| 149 | lets the last pictures shine through: seconds, strength and how fast that fades, until the end of the action or of the state, or for good (**CameraBlur**; [renderer.md](../renderer.md), 9.9) |
| 152 | nothing that is seen: it asks for a motion blur that the game does not draw |
| 153, 154 | the game stops for a moment, as if a blow had met; goes slower or faster within a time (**GameSpeed**), until the action is over |
| 164 | raises a flag; two numbers go with some of them. 34 and 35: from now on walking may cut the action short; 45 and 46: jumping is allowed, is not; 127: a run may become a dash here, 49: no dash; 80 and 79: no leaning, leaning again; 81: upright. In a chain of actions 2 leads on to the next `_exec`, 3 to the `_end`, 26 and 27 to the `_end` when the stick is out by so much, or is not, 14 and 15 the same to the `_exec`, 4 ends the state, and 36 turns the body round in so many frames. 73 and 74: the action draws the weapon, puts it away, also when it is cut short; 75 and 76: that is done now; 77: the weapon goes to its other place within a time |
| 165, 166, 167 | plays a motion of the book's; waits for one of its frames; for its end |
| 181, 183, 186 | nothing in this version: their handlers end in empty functions (**CameraDistance**, **CameraTargetOffset**) |
| 188 | shakes the camera, by the name of a row ([camera_shake.md](camera_shake.md)) |
| 129 | how the blows of the action stain the ground with blood (**ReserveGroundBloodParam**; [effects.md](effects.md), section 9) |
| 191 to 195, 200 | change the camera for a while (section 6) |
| 168, 169, 170, 171 | leads the book to a place (**BookForceChaseParam**), and no longer; which side it is on (**BookLocationType**); how far it goes with its place along each of three axes (**BookDeltaLimitAxis**) |

Not built (names from RTTI): 59 MotionSpeedOnMagicCharge, 109 FootIKType, 123 ActionFacialType,
157 PadVibration, 199 CameraAngleYaw, 207 TargetCamera; and 150, a picture that breaks up, and 151, a blur away from a place. 14 is a text for debugging: its handler is empty.

**The motions' names do not fit the character.** The lists say `NIER020_run_lp` for all of them. The game compares only what follows the
first `_`, in small letters, and takes the character's own (0x140674ED0, 0x140676030, read): the first Nier's `NIER013_run_lp`.

## 4. Effects and steps

**Where an effect is** (88 bytes in 137, 139 and 172; read in 0x140619A00, and 1,800 made-up places compared with it: no difference above
1e-6). A place and a turn, each from a base of its own: the actor, its waist, or a bone by its name. Both follow the base or stay as they
began.

| Offset | |
|---|---|
| +00, +0C | metres along the axes of the base; the same for players, times the size that the weapon gives to effects |
| +18, +20, +21 | the bone; 1: the place stays; the base: 0 actor, 1 waist, 2 bone |
| +24, +28, +2C | the floor counts instead of the base's height: from so far above, so far down; 1: yes |
| +2D, +2E | 1: on the water, whose height the map's script says (`_SetWaterHeight`); 1: where there is no floor, the last height does not stay |
| +30 | degrees about x, y and z |
| +3C to +3E | take pitch, yaw or roll of the base away |
| +40, +48, +49 | the same three as at +18, for the turn |
| +4C, +50, +54 | the turn follows the slope of the floor |

**What it looks like** (72 bytes in 137 and 172, and in `ground_material_app.bxon`; read in 0x1401532D0): +04 the effect's name, +08
colour and opacity, +18 speed, +20 size along the three axes, +2C what the size of the weapon's effects does to them if +3E is set. All
the colours in the players' files are white (measured).

**Its end.** The byte at +08 of the command says whether it goes with the action (0), with the state (1) or by itself (2). An effect that
has to go bears nothing more, and fades. The number at +04 is for command 140.

**The ground.** Command 139 names a set instead of an effect, `nier010_foot_eff_land` for example. `ground_material_app.bxon` has 37 of them
with a look for each of 15 materials (0x14063C980, read): smoke on stone, sand, grass, splashes in water, snow.

**Sounds.** 142 starts one by its name (+64), 148 ends those of a number (+64; 0x14067F100, read), 147 the one that a set (+74) has for the
ground (0x14067DD90, 0x14067BF30, read). Number and end are at +04 and +08 as for effects. The byte at +09 is where it is heard: 0 at the
actor, 1 at the weapon, 2 at the head, everything else at the waist; these four go with the actor (0x1406C6F20, read). The place in the
command does not count, but for finding the ground. 173 is the same for the book (0x1406788B0, read). Most names are not those of sounds but
of actions, `CCL_run_f_default_1`: what is worn and carried makes a noise of its own in each of them. The shared file of the players has 281
of 142 and 91 of 147 (measured).

**Steps.** Command 108 has the frame at which a foot comes down, the last frame at which that still counts, the foot, and sets for
effect, sound and print. When the motion is there, a ray from half a metre over the foot finds the ground (0x1406C3100, 0x140556700,
read). The players' files have 838 of them (measured). `_SetPlayerFootEffectEnable` switches the effects off, but for those commands
that say otherwise.

**Prints** are effects as well (0x14063F530, 0x14063E8E0, read). `foot_step.bxon` has two sets, for the left and the right foot, each
with three looks for every ground (84 bytes: an offset in metres and a look): bloody, wet, and plain. Only sand and snow keep a plain
print, and no wet one has a name. A foot is bloody for five steps after it came down in blood ([effects.md](effects.md), section 9); the
pool of effect 379 grows from 0.1 to 1.1 m within 5.5 seconds. A print stays for 3 seconds. The names of the fields are ours.

## 5. Pushes

A blow takes the character along with a push (read: 0x140562460, 0x14066DEA0, 0x14066F480, 0x140672C50). Its fields: speed at +4, rate at
+8, whether it replaces the pushes before at +12, scope at +13 (0 until the action is over, 1 until the state is, 2 until it has faded),
and at +16 the angle (97) or whether it stays level (101).

The numbers are for thirty frames in a second: a frame of 1/60 s moves the body by half the speed, and in every second frame the speed
loses its rate. Below a square of 0.0005 the push is gone. So one of speed v and rate r goes about v / r metres. Both steps are scaled by
the length of the frame, so the way does not depend on it. A character keeps eight pushes at most; the oldest goes first.

Measured: 4,500 steps of random pushes in an emulator with the game's own functions, no difference above 1e-6. The third quick blow of the
small sword pushes by 0.15 and 0.2: 18 frames, 0.65 m. The first two have no push.

## 6. What an action does to the camera

Six commands have the same head (read: 0x140564AD0, 0x140564E10):

| At | What it is |
|---|---|
| +4 | 1: the layer begins; 0: it goes back now |
| +5 | 0: until the action is over, 1: until the state is |
| +6 | 1: the way back of this command counts, although one before has said another |
| +8 | the way in: seconds, bend, from which part on the rate takes over, rate, and at +24 whether it goes by the rate (1) or in time (0) |
| +28 | the way back, the same five |
| +48 | the value |

| Type | Class (RTTI) | Value |
|---|---|---|
| 191 | CameraFov | degrees; +52: added to the view (1) or instead of it; +53 |
| 192 | CameraDistanceOffset | metres further away; +52 |
| 193 | CameraTargetLerpRate | how fast it comes after the player, 0 to 1; +52 |
| 194 | CameraTargetYLerpRate | the same for the height alone; +52 |
| 195 | CameraTargetPosOffset | three metres past the player, as the camera has been turned; +60: added (1); +61 |
| 200 | CameraAnglePitch | radians downwards; +52: in the world (1), or from where the body looks |

The last byte of the first five says whether the layer goes as soon as the player's hands turn the camera. 191 and 192 do nothing while the
view or the distance is outside of what the camera's own file allows for them (0x140653200). A layer that the hands have ended goes back
once more when its action ends, from where it was then: so does the game.

**What turns the camera has an order** (read: 0x140125260, 0x140658900). There are nine places for it, and all that are on are added up.
One that begins is refused while a higher one is on, and ends those below. Known are 0, the swing behind a player who walks, which begins
anew when any other has been on; 5, command 200; 6, a script's turn to behind the player; 7, a script's turn to a direction. The player's
hands end 0 and 5, but not what a script does.

## 7. The walk on guard

Whoever holds the weapon up keeps looking where they looked (93), and walks in any direction. The motions have an end for each way: `_f`,
`_r`, `_b`, `_l`, and four in between, `_rb`, `_br`, `_lf`, `_fl`. These are two diagonals, each once with the feet of either side of it:
back to the right at 45 degrees from the side, and ahead to the left at 50 from ahead; the other two corners have none (read: 0x140592020).
Two motions for the whole body play at once at the same frame, the ways on both sides of where the stick points, each with its share of the
angle between them; closer than 1 degree to a way, or 5 to a diagonal, it counts alone. Another pair has to be asked for during three
frames. The way that the body goes is that of the motions, by the same shares (inferred from what calls it).

| Command | Fields |
|---|---|
| 78 | names for the sword, the large sword and the spear at +4, +8, +12; frames of blending at +16; frames until the shares are there at +24; +28: goes on at the frame of the motion before |
| 79 | +4: 1 begins, 2 goes on, 3 ends; 4: the next motions begin with their first frame |
| 80 | for `_f`, `_b`, `_l`, `_r`, `_rb`, `_br`, `_lf`, `_fl` a count and a pointer to as many feet: from which frame on, frames of blending, whether the motion for the other foot follows, whose name has a `2` at its end |
| 81 | 24 pairs of floats, the first of each the frames from one way to another |

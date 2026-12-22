# Bones that swing (PBS, PBC, chains in an MDVL, the table that overwrites them)

Tool: `capgras_files verify <game folder>` reads every one of them.
In C++: `src/libtp/mot/` (`Pbs`, `Pbc`, `PhysicsBone`, `PhysicsBoneSet`, `CPhysicalBoneCollision`) for libtp's bones;
`src/game/PhysicalChainTables.*`, `CPhysicalChainModelBase.*`, `CChainCollision.*` for the older engine's chains;
`src/game/SnowBonePhysicsBinder.*`, which lets the first kind swing on a model that the older engine moves; `src/game/ActorPhysics.*`,
which decides in every actor when they swing; `src/game/PhysicsBoneParam.*`; `src/game/WindAreaSettingMan.*` and `StageWind.*`.
Status: **the files are complete but for one number that is 1 everywhere. Both systems step as in retail**, compared with the game's own
code: section 9.

Hair, coats, belts, straps and tails are not in the motions. The game has two systems for them, one for each of its engines, and a table
that corrects both.

| Where | Count | What | Class (type information) |
|---|---|---|---|
| `.pbs` | 28, 19 more in the DLC | the bones of a new model that swing: 941, of which 388 in the 16 files that differ | `tp::mot::ResPBS` |
| `.pbc` | 16, 19 more in the DLC | spheres and capsules that keep them out: 126, 59 in the 11 that differ | `tp::mot::ResPBC` |
| in `.mdvl` | 68 of 655 with a skeleton | chains of an old model: 531; 20 of the models also have shapes, with those of one without chains 53 | `CPhysicalChainModelBase` |
| `param/xon/physics_bone_overwrite` | 1 | other values for 11 models with chains and 27 with a `.pbs` | `snow::app_physics_bone_manager` |

All counted by reading the files (measured). A `.pbs` lies beside the mesh of the three heroes, one boss and the weapons with straps; the
others have chains.

## 1. PBS

A CTF, the older engine's table: a head of 16 bytes and records of one size. Here the fourth letter is `i` and a record has 108 bytes.

```
0x00 char[4]  "CTFi"
0x04 u32      version, 0 (not looked at)
0x08 u32      number of records
0x0C u32      0
```

```
0x00 char[32] joint; one that the skeleton does not have is left out
0x20 i32      its axis along the bone: 1 to 3, -1 to -3 for the other way round     1 in all files
0x24 f32      1 in all files, not read
0x28 i32      1: at rest it points along that axis, as the motion turns it; 0: straight down
0x2C f32      how much of the motion stays, 0 to 1
0x30 f32      stiffness: 1 for a pull of three times the earth's gravity to where it rests
0x34 f32      what is left of its speed after 1/60 s
0x38 f32[2]   how far it may lean along the next axis, as sines, -1 to 1
0x40 f32[2]   and along the one after that
0x48 i32      1: it may not turn back beyond its axis
0x4C f32      how much of its speed a limit gives back
0x50 f32[3]   how much longer or shorter it may become, the spring for it, its damping   the first 0 in all files
0x5C i32      what a longer bone does: 0 its child goes along, 1 it becomes thinner, 2 thicker   0 in all files
0x60 f32      the power for that
0x64 f32      length, 0 for the skeleton's                                           0 in all files
0x68 f32      how far its joint may go in 1/60 s before the bone is taken along; 0 for any way   0 in all files
```

The length of a bone is in the skeleton ([motion.md](motion.md), `0x30`). The bones are stepped in the file's order, so one that hangs on
another comes after it.

## 2. PBC

A BXON ([pack_bxon.md](pack_bxon.md)) of the type `tpMotPhyBoneCollision`, id 0x2A37DEC9. `ptr` counts from its own place.

```
0x00 f32      what is left of the speed of a bone that touches a shape, for each 1/60 s
0x04 i32, ptr points:  ptr to the name of a joint | f32[3] place seen from it
0x0C i32, ptr shapes:  ptr each
0x14 i32, ptr joints whose bones are tested once more after their limits:  ptr to a name each
```

A shape begins with the id of its type. The four ids have no names in the game.

| Id | What | Behind it |
|---|---|---|
| 0xAE11DEC7 | sphere | f32 radius, u8 point, 3 bytes of filler, list |
| 0x2D6D1064 | capsule | f32 radius, u8[2] points, 2 bytes of filler, list |
| 0x177CD1DC | sphere | u8[2]: its middle and a point on it, 2 bytes of filler, list; in no file |
| 0x12F97743 | capsule | u8[3]: the two ends and a point at the radius from the first, 1 byte, list; in no file |

The list, `i32` and `ptr` to names, are the joints whose bones go through the shape. All others are held out.

## 3. Chains in an MDVL

The second part of an `.mdvl` ([kpk.md](kpk.md)) ends with a KPK of up to three tables, each a CTF with 0 as its fourth letter and version
102. The first is about feet (section 6). The second has the chains, 104 bytes each:

```
0x00 char[32] first joint; each further one is the first child of the one before
0x20 i32      number of joints, 1 to 9
0x24 i32      1: at rest it is where the motion has it; 0: it hangs straight down
0x28 f32      the share of the way to its rest that a point goes at once in each step
0x2C f32      a spring that pulls it there besides, with the square of the way
0x30 f32      damping: the share of its speed that is lost in 1/60 s, in hundredths
0x34 f32      how much too long or short a link may look, only if the next is above 0
0x38 f32      how far what is seen stays behind: 0 not at all
0x3C f32      how much it answers to the wind
0x40 i32[4]   shapes that keep it out, by number, or none
0x50 f32[6]   the least and the largest share of a link along each axis of the joint before it, -1 and 1 for any
```

The third has the shapes, 96 bytes each, 16 at most:

```
0x00 char[32] joint
0x20 char[32] other joint: the shape is half way between the two, and points from one to the other
0x40 f32[4]   place along the axes of the first joint, and 0
0x50 i32      0 sphere, 1 capsule, 2 box
0x54 f32[3]   radius | radius, length | half the sides
```

If the last chain of a model cannot be made because its joints are not there, retail drops all of them (read: 0x1401563DC).

## 4. The table that overwrites

`physics_bone_param.bxon`, type `physics_bone_param_package`, id 0x424CB6C1: three lists, `i32` count and `ptr` each. Their entries begin
with the hash and the name of a model in small letters, or of a joint or a motion, and are sorted by the hashes.

- **Models with chains** (32 bytes): shapes of 48 bytes, which take the place of the model's own with the same number; chains by their
  first joint, 40 bytes, with pull, spring, bounce and wind (below 0 for the model's own) and four shapes; motions.
- **Models with a `.pbs`** (24 bytes): how much a joint, and below it always the first child, answers to the wind, 12 bytes; motions.
- **Sheathed weapons** (72 bytes): three records, for a sword, a large one and a spear on the player's back. The one of the chosen weapon
  takes the place of the `.pbs` record of the bone `RightSheathe`, but for its axis (read: 0x1406C2AC0, 0x140623FB0).

An entry for a motion, 44 bytes, says how strongly the bones swing while it plays, for the model or joint by joint. One model has some.
`src/game/PhysicsBoneParam.h` has all fields.

A model with a `.pbs` looks into the second list. One with chains looks into the first, but only if the second had nothing or if the older
engine moves it (read: 0x1401564B0). The two Niers of the older engine have the names of the newer models there: a list of eight pairs in
the program turns `nier010` into `nier013` and `nier020` into `nier025` (read: 0x1403B05C0).

## 5. A step of libtp's bones

A bone is a point on a string: the origin is where its joint is in the pose of the motion, the length never changes. For each bone, in the
file's order (read: 0x140843E70, 0x14084A120, 0x140848490, 0x140848250; `t` is the step in seconds, `n` the same in 1/60 s):

1. The shapes go to where their joints are, once for all bones, before the first.
2. The origin goes to the joint. The end stays, so a model that moves leaves its hair behind. If the model was put somewhere else on purpose
   (one flag for all bones) the end goes along and the wind is forgotten.
3. A force pulls the end to where it rests: `9.8 * 3 * stiffness * size of the joint`, plus the wind's force times `n`. What of it goes
   along the string is taken away. `speed += force * t`, `end += speed * t`.
4. The end is pushed out of the first shape it is in, and up to the floor, which is as high as the model stands. The part of the new speed
   that goes into the shape is lost. The friction is that of the file, and 0.5 for the floor.
5. The direction from the origin is held within the limits, which are sines along the two axes beside the bone's. The end goes to its length
   along it. Its speed keeps its size and turns into the direction in which the end has really moved. At a limit the part against it is
   lost, and the bounce gives some of it back.
6. For the joints in the last list of the `.pbc` step 4 once more, and the length again.
7. `speed *= (friction * damping)^n`. The wind's force dies away by 1 % in 1/60 s.
8. The joint is turned on the shortest way so that its axis points at the end. After a contact in step 6 it also turns its back to the
   shape, less and less for ten steps. Then a part of the way back to the motion, as large as the file says.

So nothing is divided into smaller steps, whatever the length of a frame; a frame of 0 seconds only turns the joints. A size of the joint
makes the bone longer. A joint shrunk below 0.0001 is left alone.

**Wind** adds `response * strength * 0.01` to the force, with a fifth of chance in its direction and its strength. Along a chain it grows
from its value at the first bone to that at the last with the square of the place (read: 0x14084B170).

**A reset** hangs the bones up where the motion has them: first one step in the motion alone, then they are hung up in that pose, then they
swing again. If the caller asks for it twelve steps follow at once, from 0.512 down to 0.016 seconds, so that they have come to rest before
they are seen (read: 0x14015A4A0, the table at 0x140AF3DB0).

## 6. A step of the older chains

Points on strings again, but worked out one after the other along the chain, each from the new place of the one before (read: 0x1403FBFB0):

1. The first point goes to the first joint.
2. A point goes on by its speed (metres in 1/60 s) times `n`, and a share of the way to its rest (in retail so much a frame, in ours so much
   in 1/60 s, or cloth would be stiffer the more frames there are). The link before it gets its direction from
   that. If it leaves the limits, along all three axes of the joint before, it is brought back and the speed is lost.
3. The end of the link is brought out of up to four shapes, one after the other, so that the link keeps its length: round a sphere, along a
   capsule or the side of a box. A speed into the shape is mirrored at 0.65 of its size, or multiplied with the table's bounce.
4. If the point is not where it rests: `speed += way^2 * 0.005 * spring * n` in that direction.
5. At the end all speeds lose `damping * n` hundredths, and the joints are turned to the points, from the first to the last.

A model that goes more than two metres in one frame holds its chains still for that frame: they are hung up anew in the motion's pose
(read: 0x140157A50, 0x140153A50). Libtp's bones have no such rule.

**Two mistakes of retail's** that are kept, because the shapes were placed with them. The test of a link against a capsule turns it with the
matrix out of the capsule's space instead of the one into it, so a capsule that lies aslant is felt beside its place (read: 0x1400A3530).
And the question whether a chain has limits at all leaves out the least one of the third axis (read: 0x1403FCF90).

**The first table** of an `.mdvl`, 44 bytes a record, is about something else: `char[32]` motion, `f32` first and last frame, `i32` foot. While
that motion is between those frames the foot is to stay where it is on the ground, and the model to move over it. **It never does.** 17
files have the same two records, for a walk of one enemy. Retail looks for the motion with its letters as they are, and the file has them
in small ones; and for bones called `LTOEBASE` and `RTOEBASE`, which no such skeleton has. Its own code finds neither in any of the 17
(measured: 0x140404740 in an emulator). The lists of feet that the two motion managers could choose from by themselves are never filled
(read: 0x140400B60, 0x140845980). So this is not in our code.

## 7. In the actors

`CActorModelBase` makes what swings with the model and steps it once a frame (read: 0x140155BE0, 0x140157350, 0x140157A50, 0x140153A50,
0x14015A4A0):

| The model is moved by | and has | Then |
|---|---|---|
| libtp (`.cjf`) | a `.pbs` | its manager steps the bones, once the model is at its place |
| the older engine | a `.pbs` | `SnowBonePhysicsBinder` takes over the pose, steps them and gives the joints back |
| the older engine | only chains | they are stepped after the motion, before the actor moves |

What an actor or a script can ask for: to hang them up anew, and if it wants with the twelve steps of section 5; to put them where they rest
(libtp only); to take them along when the model is put somewhere else; to hold chains for some frames; to switch them off. A model that
is placed more than two metres away has them hung up anew by itself (read: 0x14015C010).

A new chain hangs straight down, even one that rests in the motion's pose, until it is hung up anew. While chains are held the joints stay
as the motion has them. A chain that hangs straight down is not taken along, though it is asked for:
the place it would go to is worked out from where it is (read: 0x1403FD810, 0x1403FC8A0).

An action can take the swinging away joint by joint (`SetBonePhysicsRate`, command 118; read: 0x14067EB70, 0x1406D09F0, 0x1406212D0,
0x140621C00): a joint keeps a share of the motion, 0 to 1, and goes there in some seconds. When the action or the state is over, the share
goes back to 0 by a tenth in each sixtieth of a second. So Nier's coat hangs quieter while he walks than while he runs. The weapon at his
back has all of the motion from the start (0x1406C40A0), so it hangs still until his first action lets it swing.

Not built: the same for single motions, which one model has (0x1401594A0).

## 8. The wind

`param/common/wind_param` has a `<STAGE>_wind.bxon` for 161 stages, type `WindEnvironmentSettings`, id 0x61D9A959: `i32` count and `ptr` to
records of 36 bytes, 814 in all (measured).

```
0x00 u8[16]   not known, not read
0x10 i32, ptr numbers of areas: two bytes each, ones and tens
0x18 f32      angle about y in degrees     the wind blows along z, turned about x first and then about y
0x1C f32      angle about x
0x20 f32      strength
```

These areas are the wind's own: the player's place does not change them, only a script (`_SetActiveArea`) or a film does. A map begins with
number 0 (read: 0x140711460, 0x1406609A0, 0x1406613D0). On the way from one to another the strength goes along a straight line, while the
angles run ahead of it, because each step begins where the last one ended (read: 0x1406608E0).

What blows is that direction with 0.4 of a random one added, times twice the strength, times 0.2 to 1.8 by chance, times a gust. The gust
changes about twice a minute: mostly 0.6 to 1.4, seldom 0.05 to 0.15 or 5 to 8 (read: 0x1403C15C0). Swinging bones get 0.02 of it, and half
of that at the root (read: 0x1403C1850, 0x140158270); particles take all of it ([effects.md](effects.md)). Winds that blow out of a point,
from effects and bullets, are not built.

## 9. What was checked

The game's own functions ran in an emulator beside ours, on the files of the game with its own motions, 200 to 300 steps for each model.
The script was the same for both: steps of 0 to 0.1 seconds, a model that walks and turns and is sometimes put somewhere else, wind, resets,
motions that fade. All measured:

| What | Compared | Ends of the bones: median, worst |
|---|---|---|
| libtp's bones | the 16 `.pbs` files that differ, 4,939 steps | 0 to 8e-6 m; 1.5e-5 to 2e-4 m, in two files 7e-4 and 1.1e-3 m |
| the same on the older engine's skeleton | 5 models | worst 1.2e-4 m |
| the older chains | all 68 models | 1e-6 m; 65 below 1e-3 m, the others 3e-3, 6e-3 and 1.6e-2 m in one step |
| the older chains in an actor (section 7), with the overwriting table's values and shapes and the wind | all 11 models with such values, 6,600 steps | not the ends but the joints' matrices: 6e-5 or less; 2e-5 to 6e-2 in single steps |
| the wind | two stages, 800 frames | the same to the last bit but one: 3e-7 of its strength |

The worst are single steps in which a bone just touches a shape or just does not. They die away, because every bone is pulled back to where
it rests: no run ended apart from retail's.

Not compared, only read: the rules of section 7 for models with a `.pbs`, and what the overwriting table says about their wind.
`tests/bones_tests.cpp` checks those rules, but from the same reading.

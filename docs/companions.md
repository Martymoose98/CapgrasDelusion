# What goes with the player: the weapon, a head that looks about, and the book

What hangs on the player, what the head turns to, and what flies along. The bones that swing are in
[formats/swinging_bones.md](formats/swinging_bones.md), the player's own steps in
[startup_and_entities.md](startup_and_entities.md#43-the-player), the lists of commands that draw a weapon in
[formats/actions.md](formats/actions.md). In C++: `src/game/WeaponMan.*`, `CActorWeapon.*`, `WeaponSpec.h`, `PartPlace.*`,
`PlayerNeckController.*`, `HeadLook.*`, `LerpParameter.h`, `ActorWhiteBook.*`, `BookSpec.h`, and `ScriptCommandsCompanions.cpp` for the scripts' commands.
How sure each claim is: [README](../README.md#how-to-read-the-notes).

`capgras --view A_CENTER_VILLAGE_01 --entrance 1 --book` shows all three, `--weapon 21,drawn` with another weapon. Not built yet: those
who go along.

## 1. The weapon

**Four actors** of the class `CActorWeapon` stand in a row at 0x1443CF100 (0x1403C0400, read): one for each kind of weapon and a fourth for
the first Nier, who has swords only. All four are moved in every frame, and only the one that is chosen is seen (0x1403C11B0, 0x1403C1160).
Ours has three, because the fourth is a second one of the first.

| | Where |
|---|---|
| which weapon is chosen | the save, +0x088; for Kaine always number 14 (0x1403BBF60) |
| which one of each kind is carried | the save, +0x08C, four numbers |
| its level | the save, +0x4AC |
| its row | `weapon_spec.bxon` in `param/xon/weapon_param`: 38 rows of 380 bytes, sorted by the hash of the name; numbers from 0 to 50 (measured) |
| its model | the PACK `snow/weapon/<name>`, whose last digit is the level: 0 to 3 (0x1403C09B0) |

What an inventory calls a weapon is 1000, a hundred for each level, and the number (0x1403B6830, 0x1403B6880).

Of a row these are known (read; places behind the hash and the name, as in the code):

```
0x08 ptr      title                      0x60 f32[3]  the same for the first Nier
0x0C ptr      model                      0x6C f32[3]  from the hand to the grip
0x10 i32      number                     0x78 f32[3]  the same for the first Nier
0x54 f32[3]   from the back to the grip  0x16C u8     kind: 0 sword, 1 large sword, 2 spear
```

**Where it is** (0x14063D700, 0x1406BBF20, read): on one of the player's parts, 200 in the hand and 201 on the back, moved by the weapon's
own way along the axes of that part. The parts are lists in `player_spec_app.bxon`, 36 bytes each: a number, a bone, a way, three angles in
degrees (about x first, then y, then z), whether it stays upright, and whether the bone is the player's, the weapon's or the book's. Clothes
may have a list of their own, which goes first (0x1406B9110).

The bone on the back, `RightSheathe`, is one of those that swing. How it does depends on the kind of the weapon: three records of
`physics_bone_param.bxon` take the place of the bone's own values when another weapon is chosen (0x1406C2AC0, 0x140623FB0).

**In the hand or on the back** is one byte of the player, and the actions change it: a list draws the weapon at a frame of its motion.
While no enemy is near the lists put it away again, the one for walking after two seconds, the one for standing when its motion has gone
round once, which takes twelve; most make no difference between an enemy near by and a fight (measured: 22 of 25). A flag of the list says what the action is about, so that a drawing that is cut short leaves the weapon in the
hand, and one for putting it away on the back (0x1405542B0). From one place to the other it can take some time (command 164, flag 77): then
its place is worked out between the two, in a straight line and with each of three angles the shorter way round, slowly at first and at the
end (`lerp_parameter<float>`, 0x14015CB00).

Not built: how a weapon follows the back of one of the clothes while doors are pushed open (0x1406BC8E0), and what a scene does with it.

The place of a part, the way in between and the turn of the neck were compared with the game's own code (measured): 200 places and 200 ways
at random differ by 3e-6 at most, 10,000 steps of the neck by 1e-7.

## 2. The head

While nothing keeps it (a scene, a script, an action) the head turns to what there is to look at (0x1406C0120, 0x140622280, read). Once in a
frame the player chooses that (0x140622B70). The first four of these go before all others. The rest is searched for, one kind in a frame,
the nearest first, and after a find not again for a second.

| | What | Up to | To either side |
|---|---|---|---|
| 0 | a point that a script gives; whom the player has locked on to | 5 m, not for a point | 100 |
| 1 | the book, when an action asks for it | | 160 |
| 2 | whom the player speaks to | 5 m | 100 |
| 3 | the camera | | 160 |
| 4 | whom the player fights | 50 m | 170 |
| 5 | an enemy | 25 m | 170 |
| 6 | a point of the map that a script has registered | 5 m, or its own | 90 |
| 7 | people | 3 m | 120 |
| 8 | those who go along | 3 m | 90 |

The numbers are the first Nier's (measured), from his row in `player_spec_app.bxon` (+0x850: ten numbers and nine limits). Something is
seen when it is near enough, in front of the face, and no wall is between; what is looked at already may be a metre and five degrees further
away (0x140623540). Others are looked at where their head is (slot 203, 0x140155120).

The neck itself goes less far than the eyes: 25 degrees to the left and 60 to the right (45 to either side while walking), 10 up or down.
In each sixtieth of a second it goes a tenth of the way, and back at half that rate. To the sides that tenth itself has to grow, so a turn
begins softly. The turn is about two axes of the bone `HEAD`, z for up and down and then x for the sides (0x1401599E0).

Not built: 2 and 4, for which there are no talks and fights yet; 3; the body that turns after what is locked on to (0x1406C0FF0), the
feet that find the ground (0x1406C02A0) and the first Nier's collar, which gives way to his head (0x1406C1530).

**The heads of people** (`HeadLook`, +0x15720 of a person) are another thing, without a class name. Somebody whom a talk or a script leads
looks at the other one or at a point; everybody else looks at whom they notice, and after a talk for 0.3 s and on at whom they spoke with,
until they do not see them, if the head is let go in the same frame (0x1401989D0, 0x14019C720). What is more than 100 degrees to the side or
80 up or down is not looked at, unless the head is led. The turn ends at 55 degrees to the side; up and down at 50, and at 10 for what is 40
degrees to the side or more (0x1401EE540, 0x1401EC5E0). In each sixtieth of a second it goes a tenth of the way (0x14015F550). The way is measured from the head as it is
already turned (0x140197710, 0x140151F80), so it comes to rest half-way there: at somebody 60 degrees to the side a head turns by 30.

Compared with the game's own code (measured): 7,500 steps in five runs, with random heads, places, ranks and rates. The greatest difference is
1.2e-7 radians, and whether they look at a place at all is the same in every step.

Not built: whom they notice; that they nod (+0x15860); the state in which they turn faster and the angles are measured from the body
(0x1401F0D60); the kinds of people who never turn (0x1401EE540).

## 3. The book

`snow::ActorWhiteBook` (vtable 0x140C7EA48, made by 0x140636F40, read) belongs to `PlayableManager`, like the player, and has its turn after
player and weapons. Its model is in the row of the player's seed: `bookw011`, and `bookb012` for the prologue. It is there when the save
says so (+0xB00) and the player is to be seen, or when a script wants it (0x140639000).

**Where it wants to be** is in `book_spec_app.bxon` (`param/xon/player_param`, 4,473 bytes, type `WhiteBookSpecPackage`, id 0x81933FF4):
nine sets of five places, one set for the usual flight, others for scenes and spells. A place is a way from the player's waist along the
player's axes: 0.8 m to the side, 0.8 up, 0.2 back, and another one above the head. Of the five the first counts, unless the map's script
has said that the map is played in another way (`_SetShootingMode`), or the player rides.

```
0x00 f32[2]   rate, least and greatest      0x28 f32[2]  how far it is turned, beside and above
0x08 f32[2]   for a way so short, so long   0x30 f32     least rate for a rigid one
0x10 f32[3]   beside                        0x34 u8      looks for room
0x1C f32[3]   above                         0x35 u8      rigid: goes to the place, not after it
```

**Left or right** (0x140639450, 0x1406377C0, 0x140637CE0). At first the nearer one. It changes when a wall is between the player and the
place or within 0.7 m of it, and when the book would be in the way: between the camera and the player, in the middle quarter of the picture,
and at least a fortieth of the picture wide. With walls on both sides it flies above.

**The way there** (0x140638750) is smooth in two steps. The way from the waist goes a tenth of what is left in each sixtieth of a second: so
the book swings round the player when it changes sides, instead of flying through. The book itself goes after that by a share that grows
with the distance, 0.07 up to 1 m and 0.42 from 1.5 m on; and it turns by the same share to where the player looks (0x1406380D0).

**What it does there.** Closed (`_idleClose_lp`), except for spells. At ease, which a script says of a place (`_SetPlayerRelaxMode`), it
plays one of two motions every 15 seconds, never the same one twice (0x14063B780). An action of the player's can lead it:
`BookForceChaseParam` (command 168) gives a place of its own and a turn, 165 to 167 play a motion of the book's and wait for it, 169 lets it
go. So it flies in front of the player's face in `book_playful_001`, and the head turns to it (`NeckRotationToWhiteBook`, 116). 170 chooses
the side, 171 holds it back along some axes, as when the player dodges.

With `_ForceActivateMagicBookModel(1, 1)` it appears out of the effect `efP_wBook_warpEn`; the other one is for vanishing.

With `--scripts` the map's own script decides, and without the flags of the story it takes the book away.

The flight was compared with the game's own code (measured): 18,000 frames in six runs, with a player who runs, jumps to other places and
turns, walls, a camera, changes of sets and places, actions that lead it, and a book that comes and goes. The greatest difference is 0.02
mm, and the side is the same in every frame. Whether there is a wall was answered for both by the same rule, so the questions to the level
are read only.

Not built: `StateActionPlayful` and `StateActionRelax` (0x1406B3B10, 0x1406C9F30), which begin those actions of the player; the light of
spells; the places that a scene (0x14063AE30) or a spell (0x14063B2F0) gives; the flight of a book that cannot any more (0x14063B600).

## 4. The scripts' commands

`_SetPlayerWeapon` and `_SetPlayerWeaponWithLoad` choose by the number of the inventory, `_SetWeaponLevel` sets a level, `_SetWeaponAppear`
and `_SetWeaponAppearInAir` put the weapon in the hand or away, `_SetWeaponDraw` hides it, `_PlayerWeaponAppearActionEnable` keeps the
actions from drawing it. For the head: `_SetNeckRotateActive`, `_SetPlayerProhibitNeckControl`, `_SetNeckRotateForcePoint` and
`_ResetNeckRotateForcePoint` for one point before all else, `_SetNeckRotateTargetPoint`, `_EraseNeckRotateTargetPoint` and
`_ClearNeckRotateTargetPoint` for the points of a map. `_SetUniqueActorNeckRotateTargetPoint` and `_EraseUniqueActorTargetPoint` give a
person of the story a point to look at. `_SetUniqueActorResetPhysicalBone` hangs up anew what swings.

For the book: `_SetHaveWhiteBook`, `_ForceActivateMagicBookModel` and `_ResetActivateMagicBookModel` say whether it is there,
`_SetWhiteBookLocation` and `_SetWhiteBookChangeLocationDisable` on which side and whether it may change it,
`_SetWhiteBookChaseControlParam` names a set of places, `_SetWhiteBookDefaultMode` calls it back.

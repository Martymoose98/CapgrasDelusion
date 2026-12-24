# Fighting: how a blow becomes a hit, and a hit damage

Status: the numbers, the hits, the player's blows and whom they are meant for are built (sections 2, 3 and 5), and the large shade, which fights back, with what its hits do to
the player (section 4). The guard is built (section 5). The other enemies and magic are not (the plan is section 6). How sure each claim is:
[README](../../README.md#how-to-read-the-notes).
The addresses are read unless it says otherwise; the names of functions are ours, those of classes from RTTI.

## 1. How much there is

| Part | Functions | Bytes |
|---|---|---|
| damage, bullets, magic | 837 | 322,320 |
| enemies | 2,944 | 1,086,447 |
| bosses | 2,199 | 802,242 |
| player and companions | 1,843 | 582,406 |
| commands of actions | 804 | 167,636 |

By the [atlas](../atlas.md) (measured). The arithmetic in the middle is small: a list of hits, one test and four functions, about 10 KB. Nearly all
the rest is behaviour: 42 classes `StateAction...` of the player, and 49 classes that belong to one small shade alone (measured).

## 2. A hit

**`DamageMan`** (0x1411AF350) has room for 1,024 hits. The list is emptied before the actors begin their frame. Whoever strikes puts a hit in
(0x1403713C0), and `Execute` (0x140372570) tries them all once actors and bullets have decided what to do, but before the models follow
(`CGameTask::Update`, 0x14070D9B0). Who strikes for longer makes a new hit in every frame, with the number of the same blow.

| Offset | What |
|---|---|
| +0x00 | matrix: how the shape is turned, with the attacker or, by flag 0x10000, in the world |
| +0x40, +0x48, +0x50 | handles: who strikes, who is meant, who is spared |
| +0x58, +0x5C | kind, 1 to 3 (3 is magic); whom it is tried on: 0 only who is meant, 1 and 3 all, 2 those near by |
| +0x60 | the number of the blow, counted for each kind by itself (0x1411AF340) |
| +0x64, +0x68, +0x6C | strength against life, endurance, guard |
| +0x70, +0x74 | how hard it throws, with the flags 0x80 and 0x100; a bonus. Both up to 1 |
| +0x80, +0x90 | the middle, always in the world; where it pushes, by flag 0x20 |
| +0xA0, +0xA4 | flags; whom it can meet, a bit for each kind of actor (slot 48) |
| +0xA8, +0xB0, +0xC0 | size; half of each axis as a part of it; thickness of a ring, below 0 for none |
| +0xC4, +0xD0 | how many are tried at most; what kind of blow, a number of the game's |
| +0xF0, +0xF8 | what the weapon's action says of the blow; a factor by weapon and enemy |

What happens with it (0x14036F9B0), first with who is meant and then with the others:

1. **Left out** are who is spared, the attacker (slot 78) and those of another kind. Whoever is meant may be of any kind.
2. Slot 39 says whether it can be hit at all: not when it is dead.
3. **The shape** against the actor's balls (slots 82 to 84: how many, how large, where; most have one round the waist). A ball against a ball (slot 212)
   when the three axes are alike, else an ellipsoid that the ball's radius makes larger (slot 214). With a thickness it is the shell of a ball, cut off on each
   axis (slot 213); there an extent below 0 is in metres.
4. **Walls**: nothing of the groups floor, wall and box may stand between the attacker's waist and the ball, but for things of the attacker's own. Flag 0x800000
   takes that away, and leaves the boxes for magic.
5. **Once per blow** (slot 186): each actor remembers the last number of each kind. While the time at +0x270 runs, nothing hits it, except with flag 0x1000. The
   player has such a time only after an electric hit: 0.9 s, and a tenth of it after one that broke the guard (0x1406C7B90; the row is the setup's second one in
   `player_spec_app.bxon`). After all others it is the action of reeling that keeps the next hit away (section 4).
6. Slot 171 takes the hit, and slot 173 tells the attacker about everybody whom the shape has touched, also when nothing came of it. With flag 0x80000000 the
   first one who was hit ends it.

A hit pushes away from the attacker, level with the ground; by flag 0x40 to the attacker's left or right, whichever is nearer (0x140372670).

*Measured*: 1,500 random scenes with two to six actors and up to six hits, run through the game's own function in an emulator and through ours: the same
actors, balls, order and results each time (1,473 meetings). 6,000 random shapes: no difference. Not covered by that: walls (read, and tested with ours only).

33 functions make hits (measured: those that call one of the six which build one). The player's come from the action command 126, `snow::command::DamageHit`
(0x14067B1D0), which has shape, place, times, effect and sound of the hit in its fields.

**An enemy's blows are not in files.** `CAttacker` (0x1402A8560) asks the actor in every frame which of up to four hits its motion makes (slot 331),
and every kind of enemy has its own function for that. The small shade with the sword (0x140242A70):

| Motion | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|
| hits in frames | 53 to 58 | 45 to 52 | 43 to 50 | 40 to 44 | 46 to 54, 65 to 72 | 91 to 98 |
| flags | 0x200 | 0x200 | 0x204 | 0x204 | 0x200, 0x204 | 0x308 |

*Measured*: that function run in an emulator for motions 0 to 119 and every eighth of a frame up to 120. The first and the last frame count, and no other motion strikes.

The large shade (0x1401FC870, read): 120 to 130, 83 to 104, 83.6 to 105, 123 to 128.5 with 167 to 174, 60 to 140 while it runs, and 190 to 248 for the great blow, which is worth half
as much again and throws whoever it meets far away. A hit is a row of balls, each touching the next, from one numbered place of the model to another: for most blows the
grip and the end of the weapon (0x1402A7A20). As long as the class answers with a hit it is one blow; the frame without one ends it.

## 3. Damage

0x14016B5E0, 0x14016BB00, 0x14016B900 and 0x14016B7D0, for everybody alike:

```
steps  = whole part of (defence / attack * 100)
damage = attack * f ^ steps  -  attack * 0.1 * chance  +  attack * 0.1 * bonus^2 * chance
```

- `f` is 0.984. It is 0.987 and 0.99 for hits with the flags 4 and 8, and 0.98 to 0.99 by the force for those that throw somebody off the feet (0x80 or 0x100).
- `chance` is a new random number from 0 to 1 each time. The result is a whole number, at least 1, then times a factor of the one who is hit.
- Flag 0x10: no defence. Flag 1: the second defence, against magic (inferred).
- Guard and endurance lose their number as it is, at least 1. The guard counts only when slot 298 says so, for the side the hit comes from. As long as
  something of it was there, life and endurance are safe, even when that hit empties it; only one of at least one and a half times the full guard goes
  through (0x1400FBCC0). An endurance of 0 staggers, and is full again after that.
- A hit that costs one and a half times the full life marks the dead one (0x40000).
- An empty guard is full again at once. An object's flags (+0x08, 7 at the start: alive, one that is not known, and this) can turn that off, and keep life, guard or
  endurance from falling, or from falling below 1.
- The player's guard may stop at a step: a hit that takes it from above the one to below the other leaves the other (slots 24 and 25).
- The player's endurance is always 100. Nothing lowers it, so the player never staggers by it.

*Measured* against the game's functions in an emulator, with random numbers: the formula (3,000), a whole hit on an enemy's numbers (4,000) and on the player's (1,500),
all levels of all seven tables (693), all 1,196 enemies of the maps at random difficulties. No difference in any of them.

**The player** (`CPlayerParam`). A weapon's number is a percentage of the player's own: attack = level's attack * weapon / 100 * (1 + words / 100)
(0x140407ED0). Attack with magic starts from the same number, and takes the weapon's second percentage. The level's numbers are in `status_spec.bxon`: seven
tables of 99 levels, 116 bytes each, the first one for whoever is played, the weapons in `weapon_spec.bxon` (38 of 380 bytes, four levels each, with what the
smith wants for the next one), magic in `magic_spec_app.bxon`, how life and magic come back in 0x140544150.

**An enemy** has 40 numbers. They come from the sheet `enemy_base` of the scripts' table of all maps (157 names), and the map's own sheet `enemy` replaces
what it gives ([script_tables.md](script_tables.md); 0x140420050).

| Column of `enemy` | What | From level 2 on |
|---|---|---|
| 0, 1 | the number by which scripts ask; the model | |
| 3 | level | |
| 18, 19 | how often it leaves something behind, and what (inferred) | |
| 20 | life | * 1.2457 for every level above the first |
| 21, 22 | endurance, guard | * (1 + 0.375 * level) |
| 23, 24 | attack with magic (inferred), attack | * 1.2457 for every level above the first |
| 25, 26 | against endurance, against guard | * (1 + 0.375 * level) |
| 27, 28 | the two defences | * (1 + 0.375 * level) |

What the map gives itself does not grow with the level.

**The difficulty** (`snow::GameDifficult`, `game_difficult.bxon`): 112 bytes each for easy, normal and hard, and a fourth block that is multiplied on top
in one case. 28 small functions from 0x14065F2D0 to 0x140660270 ask for one number each, 23 of them floats (measured).

| Offset | What | Easy | Normal | Hard |
|---|---|---|---|---|
| 0x00 | the player's full life | 1.5 | 1 | 0.7 |
| 0x04 | how fast magic comes back | 3 | 1 | 1 |
| 0x08 | in slot 119 of the player, not read yet | 0.5 | 1 | 1.2 |
| 0x0C, 0x10, 0x14 | enemies: life, attack, endurance | 1, 1, 1 | 1, 1, 1 | 3, 1, 3 |
| 0x18, 0x1C, 0x20 | the same once flag 918 of the story is on (0x144374F90, 0x400000) | 1, 1, 1 | 1, 1, 1 | 15, 5, 15 |

## 4. The enemies

A model's name gives the kind of actor (289 names, a table that 0x140005AA0 fills), the kind its class (142 factories at 0x14110AC40). 81 of 84 tables of
maps have enemies, 1,196 rows (measured); 470 of them are boxes to break. A row is a kind of enemy in a map; how many stand there the scripts say, by
`enemy_group` too (55 tables, 1,176 rows).

| Class | Rows | Maps | |
|---|---|---|---|
| `CActorSmallmanSword`, `Grapple`, `Archer` | 59, 34, 32 | 25, 15, 23 | small shades |
| `CActorNormalmanSword`, `Archer` | 47, 22 | 18, 14 | shades as large as people |
| `CActorMachomanLeader` | 45 | 23 | large shades |
| `CActorPortal010` | 53 | 10 | machines that make others |
| `CActorDemon` | 24 | 13 | robots |
| `CActorAnimal` | 38 | 13 | animals |
| `CActorBossBaseModel` | 37 | 19 | parts of the great bosses |

**The first of the story**: prologue (`A_TOKYO_FIELD_01`): `MachomanLeader`, small shades with sword, bow and magic, `GiantCycrops`, `Priest`.
A script asks for a row of `enemy_group`, which names rows of `enemy` and how many of each. The game's own reader (0x140423530), run in an emulator on the
map's table, says that the first group is **three large shades** (`MML011`, level 25, 2,000 of life before the difficulty). The small shades begin with group 10,
twenty at once. The plains in the north
(`A_NORTH_FIELD_01`): the small shades and the leader, a boar, sheep. The first temple (`A_STONE_TEMPLE_01`): four more models of the small shade with the
sword, and the leader. So **`CActorMachomanLeader` comes first**, then `CActorSmallmanSword`: with these two the first hours stand.

**Being hit** (0x14019A230 with 0x14019B5B0). The hit's result becomes ten flags at +0x15888 that live for one frame, and a message to the shade's own states: 1 for
lost life, 2 for a guard that held, 3 for one that broke, 4 for no endurance left. What the states make of it is the same code for all shades with two legs:

| | When | What |
|---|---|---|
| nothing to be seen | below 0.7 % of the full life | it only loses life |
| flinches (`CStateDamageNormal_Human`) | else | a small or a middle motion, from behind, the left or the right |
| falls (`CStateDamageDown_Human`) | a heavy blow of at least 5 % | falls, lies, gets up; it lies only with half its life or less, then for 1 to 4 s times the difficulty's factor |
| is thrown (`CStateDamageTumble_Human`) | flag 0x80 or 0x100, or in the air | not built |
| dies (`CStateDead_Human`) | no life left | the last motion, 0.8 to 1.2 s, then 3 s of fading |

A shade leaves its group's list when it loses its last life (0x1401990B0), not when it is gone, so a script that waits for the end of a group goes on at once.

All shades number their motions alike: 0 to 8 for standing and walking, 10 to 15 for blows, 16 to 22 for the guard, 23 to 52 for being hit and dying (measured on the list that
0x140005AA0 fills).

*Measured* in a run from the title to the first fight, played by a test that only strikes: the first large shade that reaches the player takes 809 of 14,580 life with one blow, and the player reels. Then
the shades flinch more than they strike. Three die, three more, and five with 3,000 of life each after that. A player who only stands
loses about 800 with each blow, dies, and the map's script ends the game and begins the fight anew. Whether that is what the game itself takes was not compared; only the formula was (section 3).

**What it does by itself** (`CStateBattle_MML`, 0x1401E4A00). It thinks again whenever a deed is over (0x1402D9070): further away than 40 m it waits; after a blow, when the player is out of
reach, and when it does not want to strike, it pauses; otherwise it strikes, or does what has to come before that. It turns until it looks at the player to within ten degrees, comes to within
4 m, and takes one of four blows by chance (three for a model whose number ends in 1). Its class sets the distances (0x1401FBD30), its row in the map's table the rest:
how far and how wide it sees (columns 4 and 5, inferred), how eager it is to run (6; below 0 it does not fight at all) and to strike (7). The chance to strike is the sum of the last two in percent, times
a factor of the difficulty (0x1402A41F0).

**As long as it knows of nobody** (`CStateBattlePatrol_Human`, 0x1401E5F80, 0x1401A5750 and 0x1401EA5E0; 25 classes have this state) it stands for 2 to 5 s or wanders for 3 to 10 s, and the more eager
it is to run, the more it wanders. It comes to know of somebody in four ways:

- It sees them: in front of it, within the distance and the angle of its row in the table, and no wall between (0x1402B0500). The fight begins at once.
- They come near, from any side and without being seen: within 12.5 m of a small shade, 15 m of the large one. That is five times the distance at which it otherwise notices who is near (+0x14BC: 2.5 and 3 m).
- Once in twelve seconds on average it looks twice as far as otherwise.
- They strike it.

In the second and third case it turns to them first, for 1 s, or for 1 to 3 s if they are further away than half its longest distance. It also calls its group then (message 0x3B, 0x14019BFA0), but nothing in the
program does anything on that message (*measured*: of all handlers only the one of whoever goes along a path knows its number, and that one drops it).

Once in twelve seconds on average it also looks whether its way is free, with three feelers from its shins: 3 radii straight ahead, 1.5 radii to each side at 45 degrees. From a wall it goes back like a ball that
bounces off (0x1402AF3B0, run in an emulator for 24 pairs of a feeler and a wall); before an edge it turns round, or away from the side where the edge is. When it comes within 3 radii of another shade right ahead
of it, it turns by a quarter to the side where that one is, and passes behind it.

*Measured* in runs at 60 and 240 pictures a second: shades that stand and wander for as long as said above, turn away from each other, and notice a player who comes from behind at 13.2 m from middle to middle.

Outside of the area that its row in `enemy_group` names (third column) it forgets the player and runs home, for 3 to 5 s: to where it was put, or to the
middle of the area if that is outside of it (0x1401E7C80, 0x1401E6190). That is how the waves of the prologue come: they are put far away, and their area is the place of the fight.

Between two blows the large shade waits 150 / ((0.7 to 1.3) * eagerness) seconds, times 1 to 2; the small ones 100 / ((1.2 to 2) * eagerness) and 0.5 to 1.5 more.

**The small shades** have sizes and speeds in common (0x14022A0B0) and the same thoughts as the large one, each with something of its own:

- With a sword (`CStateBattle_SMS`, 0x1402FA840): six blows, which reach 2, 1.5, 4, 4, 2.5 and 1 m, each times 0.8 to 1.2. Of those that reach the player the dice choose. Every hit that costs life makes it flinch.
  A seventh (0x1402F9870) begins with a step, back or aside, and stops for a moment with a flash before it comes down with a wave; its chance is column 10, which is 0 for this kind in every table (measured).
  Class 21 is this one once more, with four other models and a slower turn (0x140146350 makes both).
- With bare hands (`CActorSmallmanGrapple`, class 18, `CStateBattle_SMG`, 0x1402F7110): six blows, one as likely as another, within 3 m. On each of the first four a second one may follow before it has ended (0x1402F65C0): 10 goes on in 11 from frame 58, 11 in 14 from 56, 12 in 13 from 64, 13 in 12 from 60, with the chance in percent of column 10 of the table of enemies. Which frames hit was run in an emulator for each eighth of a frame (0x140234FD0).
- **Between two blows** those two keep away (`CStateAttackInterval_Smallman`, 0x1402F50E0 and 0x1402F6150): who has just struck and is still within reach jumps back, or to the free side, if there are
  4.5 m of floor without a wall. Then it stands and turns with the player; from twice its distance (4 m with a sword, 6 m with bare hands) it may follow. While it watches and the player strikes within 4 m, it
  sees that after half a second on average, and jumps with the chance of column 9 (40 for class 21, 100 for the one with the sword); if the dice say no, it does not try again for 0.8 to 1.2 s.
  It strikes before the pause is over if the player lies there (half of the time), or turns their back (half of its eagerness and its wish to strike).
- While it strikes, every shade goes on turning to the player, at 0.4 to 0.6 of its speed (0x1401E56E0, 0.6 to 0.8 with bare hands).
- With a bow (`CStateBattle_SMA`) and with magic (`CStateBattle_SMM`): within 25 m they throw, from further than 15 m away they may come nearer, and whoever is within 2 m gets one blow with what they hold (motion 68).

**When the player is hit** (0x1406C7B90). The action that is on says what a hit may do, with 14 bits (command 131, `DamageHitStatus`): whether it meets at all, takes life or guard, lets the
player reel lightly, middling or heavily, throws or pushes. The class `snow::StateActionDamage` then plays an action that it finds by name (0x14058A220):

```
damage_reel_s_l
|      |      |
|      |      from where: f front, b back, l left, r right; and _a behind that in the air
|      reel_s, reel_m, reel_l for a light, middle and heavy hit; blow thrown, hblow thrown far; then _down, _standup, _cancel
damage, or dead
```

The motion, the sound, the shake of the camera, and that nothing hits the player meanwhile are all in that action. Who is thrown can catch themselves in the air or roll over on the ground with the
buttons for jumping, guard and dodge, once the action lets them. Without life the state sends the map's script message 210, and the script ends the game; after a hit that hurt it sends 213 and 470.
The player's body is seven balls for a hit: hips, chest, head, knees and feet.

Nearly all common enemies take a hit in the same function (0x14019A230), and share 75 KB of `CActorVehicle` and `CActorHuman`. The small shade has 67 KB of its
own and with its family.

**What the player gets for it** (message 3 of 0x1406C4E60, read). Columns 17 and 18 of the table of enemies are magic power and experience. The experience counts at once, a level that is reached with it comes in the next frame (0x1406726C0). The magic flies to the player in balls, 5 to 7 times the size of the enemy (slot 66), or 16 to 24 after a finishing blow, which is worth 2.5 times as much (0x140353A90); here it comes at once. Both are more after many blows without a pause and while certain things work on the player (not built). Then scripts hear of it: message 212, and the functions that wait for the death of a class (`_AddKillEnemyCallback`, 0x1404112E0).

**The giant with one eye** (`CActorGiantCycrops`, class 22, models `GMC010` and `GMC020`; read unless something else is said). The first enemy that is no shade
with two legs in the sense of the classes: `CActorGiant` lies between it and `CActorVehicle`, 25 functions are its own, about 11 KB with its states.

- **How it is hit.** No ball fits it. Slot 98 answers 0x100, and then `DamageMan` asks whether the ball of the hit touches the collision of its model (group 7), and
  keeps the point (+0x10 of the result), where blood and sparks begin. Ellipsoids and rings meet three other balls that it could have (+0x16A10), but for this class
  nobody sets them. Walls do not shield it (slot 18). The player aims at its spine; bullets that ask for a ball get a numbered place of its model by chance.
- **What a hit does.** It bleeds and cries out (34016; of magic one hit in five), and nothing else: it neither flinches nor falls. There is a counter of 30 blows
  after which it would lie down (`enemy`, column 30), and a second one, but nothing sends it the messages that count (0x32 to 0x35)
  (measured: of the 268 calls that send one, a single one has such a number, and it belongs to `CActorBeamCycrops`). Its guard never goes, and with the counter above 0 its life never goes below 1: the end is a mark that has to be broken.
- **How it ends** (0x1401BBFC0, 0x1401BA5F0). At 1 it falls (motion 32) and lies (33), and a mark comes up 0.4 m from place 40 of its model, 0.6 m wide and with a fifth of
  its full life. Broken within 8 s, it dies: motion 35, dust at frame 152, and it fades within 8 to 10 s. If not, it gets up (34) with a fifth of its life, and all begins again.
- **How it moves.** 36 motions with numbers of its own. It walks 0.49 m and turns 30 degrees a second.
- **What it decides** (0x1402D55D0). Beyond 50 m it waits, or comes on slowly. After each blow it pauses: 100 / (1.2 to 2 times its eagerness) + 0.5 to 1.5 s, in which
  it follows the player or turns to them. Within 3.5 m it strikes with its hands if it wants to. From afar, up to 45 m, if the player is ahead of it, it strikes, too, and
  throws something; between 13 and 40 m it roars three times in ten. From 25 m on it comes nearer instead, one time in four. These numbers are in
  `param/enemy/snow_enemy_spec`, from 0x2C of the payload on.
- **Its blows** (0x1402D4E60 chooses, 0x1402D2870 does what happens at certain frames): the right hand round (motion 6) and back (8), the left hand round (10) and
  back (11), the left hand down (7), both down (9, which it never chooses). At frame 130 or 136 the next blow follows out of the same motion if somebody is still
  near, and from the fourth in a row on it is faster, up to 1.4 times. The hits themselves (0x1401BA950) were run in an emulator for each eighth of a frame, and
  `combat_tests` compares ours with that: balls of 1.2 m at the hand and up to two more along the arm that belong to the same blow. They push along the way of the
  hand, the further round the later.
- **What it throws**: bullet 396, one for each blow from afar; 398, twenty a second for 1.3 s while it roars, by chance round the player, and one of them straight at
  them; 311, a ring on the ground under the hand that comes down. All as strong as its magic, 300.
- **Not built**: the armour of `GMC020`, the half turn in one motion, wandering about without a target (its state is a kind of its own), being led by a script, and the shake of the camera when it
  strikes the ground, which is a motion that the program itself holds.

**The two with the spears** (`CActorHansel`, classes 41 and 42, models `HANSEL010` and `GRETEL010`; read unless something else is said). One class for both, below
`CActorHuman`, with 38 functions of its own and 20 states. Each knows the other one, and the script leads the fight: message 301 says who the other one is, 302 which part
of the fight it is, 0 to 4.

- **0: statues.** Nothing hurts them, nobody can aim at them, and their motion stands still.
- **1: both.** One fights, the other holds its guard, a ball of light in which nothing hurts it, and a blade is thrown back as by a guard at the right moment. Whenever the one
  that fights has lost 17 hundredths of its life more, its life stops there however hard the blow was, and at the next thought it raises its guard and tells the other one (message
  69), which lets its own fall. Numbers for that stand in the table of enemies, columns 34 to 36: 0.17, 0.67, 0.333.
- **2: the first one rages, 3: the second one alone, the first lies dead.** Then their time runs 1.3 times as fast, else 1.1 times, their eyes burn, and their blows are heavier.
- **How a part ends.** What the gauge shows is the mean of both lives. At 0.67 of it, then at 0.333, and in the end when a life would be gone, whoever was hit is blown away, lies there,
  and a mark comes up at its waist with 15 hundredths of its life, for 9.6 s. Broken in time the script goes on (it hears 299 when the mark is there, 241 when it is broken, 242 when the time is
  over); if not it gets up with a fifth of its life, in the first part with a fifth more than it had.
- **What they do** (0x1402B8070 chooses by the part). Within 8 m, or 12 in a rage, they come nearer to 4 m and strike: down (motion 10), round (11), a thrust (12). Not both at once.
  In a rage the blow down raises pillars of magic from the ground (bullet 213), seven in a row to the player or in two rings when they are near, and a blow round or a thrust that has
  missed goes over into it at frame 100 or 120. From afar: the dash, one time in four in a rage and else only while the other one holds its guard; and shots, for 2 s: five balls
  round the player every half second (212) or one at them every fifth (211).
- **The dash** (0x1401D84F0): a cry, 1.5 s in which it gathers strength, and then 0.7 m in each frame, until the player is within 3 m or no longer ahead. The spear is a second ball for hits
  meanwhile: whoever meets it with a blow that throws turns it back. If the other one stands in the way with its guard up, the dash ends there, and it staggers.
- **Being hit.** Of the hits that are left half are held by its own guard (column 9), and only a middle or heavy blow from behind makes it flinch. After a second blow on its guard it strikes
  back four times in ten, with its free hand and then the spear (motion 13). It never bleeds: 0x1401920A0 leaves the classes 41 to 43 out.
- Its hits (0x1401D9950) were run in an emulator for each eighth of a frame, for both, calm and in a rage, and `combat_tests` compares ours with that. Seen in runs, at 60 and at 240 pictures a second: all parts from the first to the last,
  the three blows, the pillars, both kinds of shots, the dash, the changes of the guard, marks broken and not, the player's death and the part begun again. Not seen: a hit that it guards itself,
  with the blow (motion 13) that can follow, and a dash that the player turns back.
- *Measured*, three times: a test that strikes whoever has no guard, breaks the marks with magic and steps aside when a blow is a sixth of a second away wins all of it at level 3 with the first
  weapon, 200 life and an attack of 14. Each part takes it 90 to 145 s, and it dies once on the way, in the second or third part, which then begins anew with all of its life. The marks break 2 to
  7 s before their time is over.
- **Not built**: that one makes room for the other one (messages 33, 36, 61 and 62), the camera's motion when it strikes the ground, and the direction that the shots
  keep for a while.

**The third with a spear** (`CActorGretel`, class 43, model `GRETEL020`; read) fights alone, with the same states. In its first part it holds its guard, and shoots as soon as somebody is 12 m
away, until the script lets it fight (message 303, 0x1401D1B40). From then on it also jumps at somebody from afar, and its head is what hits (0x1401C4B00); it falls at 0.4 of its life, for the player's
hits only, and gets up with 0.6. In the second part it rages, 1.4 times as fast, and spins after somebody for ten seconds (0x1401C6BE0): two metres round its elbow, a new blow by chance about every 0.2 s, and a
wall throws it back. In the third it lies there with a mark of 2000 that has no time, in the fourth it is dead. Its hits (0x1401C94E0) are those of the others but for the thrust in a rage, the spear in
motion 13, the spin and the jump (run in the emulator; `combat_tests` has the differences). Seen in runs: the guard, the script's word, its blows, the shots, the spin with its hits, and a mark in the second
part. The jump only shows in the log so far, not in a picture, and the third part was not run.

**What is seen of a blow** (0x1402A88E0, read). Slot 332 says for each motion up to four effects, each with a numbered place of the model and the frames from which and to which it is
there; `CAttacker` keeps them. With a second place it is a stripe between the two, mostly effect 227 from one end of the blade to the other (`BladeTrail` here, 0x1406AA100): in each 1/60 s a curve
of 15 points from the last place to the new one, the last piece once more now that it is known where the blade has gone, and one more with a guess. All classes that are built have
theirs (the seven functions were run in an emulator); the priest and the shade with bare hands have none. The stripe 227 has no colour of its own: it bends the picture behind it. That
it gets its points and goes to the pass for that was checked in a run; in the pictures nobody could tell it, and it was not compared with the original.

**Something pushes an actor** (0x1400E3920, 0x1400DBCC0; read): so many metres in 1/60 s, and a part of it less in each frame, until it is below 0.022 m. The dash and being
blown away are made of it.

**Marks that have to be broken** (the object at 0x1411A4240, `ActionMarkers` here; read, seen for the giant and the two with the spears). Whoever bears them says where they are on its model, how
large and with how much life, and for how many seconds, longer on easy (`GameDifficult`, +0x34).

- An actor of its own takes the hits, `CActorCADummy` (class 164), whose balls are the marks. Only the player's hits count (0x14036CC70), those by command 127 half. A mark
  that is hit shakes for a tenth of a second. Its bearer hears of each hit (message 1007), of the last mark broken (1009) and of the end of the time (1010).
- While they are there their bearer is no target, for magic neither: a lock on it goes over to the marks, and back to it afterwards, to the point that is nearest to where the
  mark was (0x140545F80). The first mark within 10 m of the player counts 80 in the choice of a target (0x1406CC210).
- On the screen a ring lies round each (0x1404336F0): a clock whose hand goes round once until the time is over, and twelve letters, one for each twelfth of the life, which
  break one after the other. The ring grows faint where it hides the player.
- Not built: marks that only blows or only magic can break, several that end together, marks on a ball of their own, and the time that stands still while somebody holds the
  marks (messages 71 and 73).

## 5. The player's blows

**Which one.** Slot 448 (0x1406CDEC0) looks at the buttons once a frame: magic, the light blow, the heavy one, the finisher, evading, guarding; the first that
the action lets in wins, and only then comes moving. What the four shoulder buttons do is in the save. A blow is eight numbers, and together they are the name of
a list in the action files (0x1405385C0):

```
sws _ spd _ trg _ def _ g _ c01  _begin
 |     |     |     |    |    |
 |     |     |     |    |    step of the combo
 |     |     |     |    g on the ground, a in the air
 |     |     |     def usual, dsh out of a dash, ddgf and ddgb out of a dodge, jup and jdg at a jump, jgd out of a guard at the right moment
 |     |     trg pressed, hld held (16 frames), crg charged
 |     spd light, hvy heavy, and ten kinds of magic
 sws one-handed, swl two-handed, spr spear
```

The next press leads to the next step if the weapon, the button and the way of pressing are the same. What the player has no list for becomes simpler: no variant, a dash
instead of a dodge, then the usual one (0x1406ABC10).

**When.** A new state lets nothing in. Command 105 (`snow::command::ActionCancel`) opens and shuts 16 things, each pressed or held, for the action or for the
whole state. Flags 50 and 51 keep a button that came too early until it can be used.

**The hit.** Command 126 (`DamageHit`) starts a hit and 130 ends it: a place (the actor, its middle, a bone or a part, with an offset, and one in lengths of the
weapon), what it is worth as parts of the player's own strength, shape, flags. Hits of one group are one blow, so whoever is touched by the hand's ball and by the
blade's is hit once.

**How fast.** The level's power (level row +0x68) by the weapon's weight (+0x14 of its strength) gives one of ten steps (`weapon_swing_app.bxon`), and command 61
has a speed for each of them. At level 1 the pipe of 27 is step 4 of 0 to 9.

**Hit stop.** When a blow has cost life, actors and camera stand still or go slowly for the time that the blow says, times two factors by the kind of weapon
(0x1406A8B00; `player_spec_app.bxon`). The same place has the factor on life of 0x1400E34B0.

**What is seen and heard where it meets** (0x1406A6D60, read). Only of a hit that costs life, and nothing of it when a guard has held. The hit's own
record has three effects and three sounds: for anybody (+0xB0, +0x224), for a soft body (+0x12C, +0x228) and for a hard one (+0x1A8, +0x22C; slot 218 of
who is hit), and at +0x20 the shake of the camera. They are on the skin of the ball that was hit, towards the middle of the hit, and look to whoever has
struck. An effect is 124 bytes: offset, angles, by how much both may differ by chance, and then a look as in [actions.md](actions.md#4-effects-and-steps).
The factors by weapon and enemy change size and speed. What a hand of the book hits goes the same way.

**Whom it is meant for** (0x1405469D0, the part of the player at +0x64038). Every hit ball of everybody that the player can strike is a candidate, if it is within 12 m of a point
9 m before the camera and nothing stands between. The best one wins:

```
score = ((pitch + side) / 2 + distance) * height + reason
```

Pitch and side are 1 straight ahead as the camera looks and fall to 0.1, distance is 1.35 up to a metre and 0.1 from 7 m on, height is 0.1 when only one of the two is in the air.
The reason is worth more than all of them together: 200 for the one that is locked on, 100 for who has just hit the player, 80 for where the stick points or a mark is, 60 for who was just
hit, 40 for the one of the last half second. Command 88 (`RotateToActionTarget`) turns the body to the winner while the blow begins, unless the stick points 60 degrees elsewhere.

The right stick, pressed, locks on to the first one or lets go; held for 14 frames it turns the camera behind the player. When the locked one dies, the best one for the body is locked instead.

**Evading** (`snow::StateActionDodge`, 0x14058D640) is a chain of actions like a blow: `dodge`, or `dashdodge` out of a dash, with `_f`, `_b`, `_l` or `_r` for the side of the body to which the stick
points, and `_n` without the stick, which goes back. The front is narrower than the other three (common spec +0x60). That nothing hits the player meanwhile is in the actions.

**Guarding** (`snow::StateActionGuard`, 0x140592D30) is one more chain, in the save's third slot at first, which is the left trigger: `guard`, `stay_guard` for who stands,
`dash_guard` out of a dash, `dodge_f_guard` and so on out of a dodge, each with `_a` at the end in the air if there is one. Most of it is flags of these actions (command 164,
0x14069AAB0):

| Flag | What |
|---|---|
| 54, 55 | the guard is up, or down |
| 58, 59 | from now on a blow is guarded at the right moment, or no longer |
| 56, 57 | who still holds the button after a blow goes on in the middle of the chain, or begins again. A guard that goes on is never at the right moment |
| 60 | the next blow of the player no longer counts as one out of such a guard |
| 61, 62 | after a guard at the right moment: time stands still, and the attacker is pushed back (this last one is not built) |

A guard that is up holds what comes from no further aside than half an angle of the player's row in `player_spec_app.bxon` (+0x10; 0x140670F30), and takes from the guard what the
blow is worth against it (section 3). Then an action called `guard_hit_s_f` or the like follows, or `guard_break_f` when nothing is left; one and a half times the full guard
throws the player far. How it sounds goes by the strength of the blow and by how much of the guard is left.

At the right moment (0x1406B2620, another angle, +0x14) nothing is lost at all. That works against blows of enemies with the flag 0x200, which nearly all have, and against others of the
second kind that do not throw, but not against those with 0x1000. The player plays `just_guard` (`snow::StateActionJustGuard`), aims at the attacker, and a blow out of it has lists of its own (`jgd`). An attacker
with the flag 0x200 is sent message 1001: a shade then staggers for one motion (`CStateFlick_Human`, 0x1401CDD90). While a script allows only quick blows there is no right moment.

In the middle of a guard the player stands and walks as always, only with other actions: command 75 (0x14067CFD0) names a word, and as long as the state's action goes on, `guard_stay` and
`guard_walk_f` are played instead of `stay` and `walk_f`. Retail has two lists of commands at work for that, the state's and that of standing and walking, on two layers of motion. Letting go of
the button is a flag of these (24). *Measured*: no action of `player_default.bact` raises the flag 123, for legs that go in eight directions under the arms (0x140592020).

Not built: that second layer, so that an action for the arms alone (command 75 with a 2) takes the legs, too; the guard that the game raises by itself for who has chosen that; that the attacker is
pushed back; and flash and sound of a blow that throws somebody out of the right moment.

*Measured* in a run from the title into the first fight, played by a test that holds the button: a blow of the large shade takes 311 of the guard's 520 and no life, and the next one breaks it. In another, on the northern plains,
the button went down 0.1 s before the blow of a small shade: nothing is lost, the shade staggers, and the light blow after that is `sws_spd_trg_jgd_g_c01`. Not measured: any of it beside the game itself.

**Whether there is a fight** (0x14065D630, `battle_status_app.bxon`): an enemy in a ball before the camera and in sight, 16 m round a point 12 m ahead for "near", 8 m round
one 6 m ahead for "fight", or one that has hit or was hit. It ends 5 s after the last one. Command 26 picks a list by it.

*Measured* in a run on the game's data: the pipe's first light blow makes 1, 3, 6 and again 1 hits a frame from its frame 7 on, its second and third step follow
the button, and the motion takes the player along. Not measured: any of it beside the game itself.

## 6. The plan

1. **Numbers** (built): the tables of weapons, levels, magic and difficulty, an enemy's 40 numbers, and the four functions of section 3, equal to the game's own.
2. **Hits** (built): `DamageMan`, the shapes, whom a hit meets, once per blow, the times when nobody can be hit. How somebody is pushed back and reels belongs to
   the states of 3 and 4: an enemy only writes down what has happened and sends itself an event (0x14019B5B0), and its state moves it; the player's blow moves the
   player by three numbers of the action (length, time, angle; slot 409).
3. **The player's blows** (built, section 5). The one-handed sword has 27 lists, which reach 218 lists by the names in their fields and 82 types of commands (measured).
   Reeling and dying are built, too (section 4), evading and guarding. Still to come: RoundDodge, which goes round an enemy.
4. **The large shade** (`CActorMachomanLeader`), which the story begins with: it comes to the player, strikes, is hit and killed. Not built: the attack in which it rolls, going round the player
   between two blows, and the bullets of two of its blows. Then the small ones, and the giant (built, section 4).
5. **Magic**: `snow::ActionMagicBlackBullet` and the player's bullets, `BulletMan` (built, [magic.md](../magic.md)).
6. With 2 and 3: the blurs, the glitch and the loss of colour ([renderer.md](../renderer.md), section 9.9), which hits and little life ask for.

Not settled: what slot 119 does with the difficulty (it says how much life the electric hits of some bosses take, numbers 257 and 258);
what `snow_enemy_spec.bxon` (104 KB) says beside the giant's numbers; how the enemies find each other
and take turns; what a hit does with the flags above 0x200.

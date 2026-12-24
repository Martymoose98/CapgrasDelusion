# The game's scripts (.lub)

In C++: `src/game/ScriptManager.h` (the machine), `src/game/ScriptState.h` (what goes in and out of a command), `src/game/CScriptMan.h`
(a map's script), `src/game/ScriptCallbacks.h` and `ActionTargets.h` (what scripts wait for), `src/game/GameProgress.h` (the memory of the
story), `src/game/ScriptCommands.h` (the commands).
Tool: `capgras_files scripts <game folder>` runs every script until its map is set up and says what is not built yet; with `--walk` it
goes through every place of every map and lists the ways out.
Status: **the machine is complete, the commands are a beginning** (section 7). How sure each claim is:
[README](../../README.md#how-to-read-the-notes).

Everything that happens in a map apart from fights is decided by its script: who stands where, which doors open, what is said, when the
music changes and what map comes next. The scripts are Cavia's of 2010, with additions for the new version.

## 1. The machine

**Lua 5.0.2** (read: the version is in the program), with `double` numbers. The scripts are compiled: every one of the 98 files that the
game loads is bytecode, none is text (measured). They come as a part `<NAME>.lub` of a package ([kpk.md](kpk.md)), beside the tables of
[script_tables.md](script_tables.md).

All chunks have the same header (measured): version 0x50, little endian, `int` 4 bytes, `size_t` **4 bytes**, instructions of 4 bytes with
6, 8, 9 and 9 bits, numbers of 8 bytes. Names of source files and line numbers were taken out.

An untouched Lua 5.0.2 for 64 bits refuses these files, since its `size_t` has 8 bytes. What the game changed (read):

| Where | What |
|---|---|
| 0x1403EC660, the header | wants 4 for the size of a `size_t` |
| 0x1403ECE10, a text | reads its length from 4 bytes |
| 0x1403F0690 and 0x1403F0640 | Lua's memory comes from the game's own heap; Lua has two macros for that |

The rest was held against an untouched Lua, compiled for the purpose: 189 functions have the same instructions, and those of the rest that
were looked at differ in what the compiler put inside them. That nothing else was changed is therefore likely, not proved (inferred).

**Of Lua's libraries only `math` is open** (0x1403F03A0, read). The others are in the program, but nothing refers to the functions that
would open them (measured). So a script has no `print`, `type`, `pairs`, `tostring`, no `string` or `table`, and no coroutines of its own.
The scripts keep to that: `math` is all they use (measured).

## 2. How a script runs

Three machines stand above each other (RTTI): `RootScriptManager` has the way from the title to the game, `GameScriptManager` the way from
map to map, `PhaseScriptManager` the script of the map that is there. Each upper one waits in a command until the one below it has ended. The
upper two: [game_flow.md](../game_flow.md).

One function of a script runs at a time, as a coroutine (0x1403F04E0, 0x1403EFF30). A command is one of two kinds:

- 917 commands of a map's 965 are done at once (0x1403EFD80);
- 48 wait (0x1403EFD00): the coroutine sleeps, and the game asks the command once a frame whether it is done.

Arguments, answers and what a waiting command remembers are lists of 13 values, each a number, a text of up to 126 bytes or something of the
game's own.

A map's script goes through these steps (0x140415150 and 0x140415710, read):

1. The map's chunk runs, then the one that all maps share, `__lib__`. They only define functions. All 94 maps have `load` and `start`.
2. `load` runs to its end at once. It names the level; most scripts have the name of theirs.
3. When the level is there, `start` runs, over as many frames as it needs.
4. From then on the script runs only when something happens that it has asked for: section 3.
5. A command names the next script and the point where the player comes in. This script runs no further, and the map goes.

## 3. What scripts wait for

A script gives the game the name of one of its functions, a number to take the wish back by, whether it holds once or always, and what it
is about. There is room for 256 of these (0x14122D440, read). In each frame the game looks which have come true, and then calls one function
a frame until none is left. While a function runs nothing new counts, unless the script has switched that on.

| Kind | What happens | Built |
|---|---|---|
| 0, 1 | a time has passed; kind 0 stands still in a pause | yes |
| 2, 3 | so many enemies of a group, or of several, are dead | |
| 4, 5 | the player comes to a place, or leaves it | yes |
| 7, 8 | the same for the camera | |
| 9, 10, 14, 15, 18 | the player dies or moves; the life or level of somebody | |
| 12 | a button is pressed | |
| 16 | another part of the game sends a message, one of 1,024 numbers | yes |
| 17 | the player presses the button at a place that offers it | yes |
| 20 | so many of an item are there | |

If several have come true, the kind with the higher number is served first.

The places are in the tables ([script_tables.md](script_tables.md), section 1) and in the levels ([levels.md](levels.md)), known by number.

A place with a button (0x14035CF90, 0x14035FB20, read) has a point, a reach and a height, and may want the player to look at it. Of all that
can be used at the moment the nearest one is offered.

## 4. From map to map

A map is left through its script. The player comes to a place or uses a door, the function that waited for it lets the picture go dark and
names the next script and one of its points, and the next map comes up there (0x140414AE0, read). What is kept in between is the memory of
the story, which is the save file's block ([save_data.md](save_data.md)).

`--walk` goes to every place of every map and uses everything that can be used, each time in a new game. Measured that way:

| What | Count |
|---|---|
| ways from one map to another | 115: 94 through a place, 21 by the button |
| pairs of a map and the one it leads to | 88, between 58 maps |
| ... for which there is a way back as well | 72 |

The other maps are probably reached, or left, only when the story has come that far (inferred).

## 5. What a script puts into a map

**People, animals and enemies** come by a number of the tables ([script_tables.md](script_tables.md), section 2) and a place. The script
gives each a second number, which several may share, and speaks of them by it: move all with the number 100, take them away. A person also
keeps the number of the tables. A few numbers are always somebody: -1 is the player, -2 and -3 are the two who go along (0x140419730,
read).

**Enemies come in groups** (0x140425BA0, read). The map's table says for a group which kinds, how many of each and in which of its places.
The place is cut into cells, at least four for each enemy; the cells are shuffled, and everybody gets the middle of one, on the nearest
floor (0x140423EB0 and 0x14041ED60, read). All of them get the group's number, and a script waits until no more than so many of it are left:
that is how a fight ends. Who loses the last life does not count any more, even while they still fall (0x1401990B0, read).

What people and common enemies do by themselves is not in any script: they are state machines in C++ (`CStateMachine<CActorVehicle>` and
the like, from RTTI). One says what they want, such as to stay, to wander or to talk, another how they move for it. What a person wants
is in the table of people (0x1401EFDC0, read):

- **Staying**: one motion, each time a little faster or slower and from another place in it, so that neighbours do not move alike. Whoever
  has been turned away turns back to where the script had them look.
- **Wandering**: they stand for 3 to 5 seconds, or walk for some more, by chance. The way is Reynolds' wandering: a goal on a small
  circle far ahead, moved a little in each frame. Every 16 frames they feel for walls and drops with three lines, one of 2.5 m ahead and
  two of 1.25 m to the sides, and step aside. A script can give them an area, and once outside they go home (`_SetUniqueActorMoveArea`).
- **Going between two places** on a net of paths: the shortest way, A* (0x1402ACBC0, read), from the nearest stretch that they can see. In
  the net's points they cut the corner, and more than 2 m beside the line they go back to it. There they turn round. Four levels have such a
  net, `<level>_ai_path001.scrl` ([sound_in_maps.md](../sound_in_maps.md) has the format). Both places of all who walk in the village or at
  the seaside hang together in the net of their own town (measured), which confirms how the number is read.
- **Circling** round a point of the map, always at the same distance: two children in the village.

A script tells somebody more with `_SendActorMessage` and `_SendUniqueActorMessage`, a number and a value (slot 181: 0x14019ABF0 and
0x1400FCB80, read): 204 and 205 show and hide a group of the model's parts, 206 is as if the player had pressed the button there, which is how
the script begins a talk that depends on something, 310 lets it die. The others say in the log that they are not built.

`_AddActorRangeCallback` waits for two actors to come near to each other: twice a distance and a function, which is called with 1 when they
cross it to the inside and with 2 to the outside, but never for how they stand at first (0x1402AB430, read). Eight pairs can wait at once.

A script can take over:
then somebody is in the state `CStateScript`, walks where they are told, turns round, plays a motion, and the script goes on when that is
done (0x1401D1340 and 0x1401A69A0, read). Who has not arrived after twice the time that the way takes is put there. For enemies there
are commands of the same kind, which take the first one with the script's number (0x1407073E0, read).

**Small scenes** hold what is always in the same place. They are `EVMT` files in one PACK, `snow/scene/emt_all`, 315 in all, most of them
named `<map>_emt<number>.emtl`. A scene is a list of nodes, and a node's name says what stands there: `actor_<model>_<number>`,
`effect_<number>_...`, `sound_<number>_...` or `light_...` (0x14041C860, read). Measured: 2,601 effects, 1,189 sounds and 636 actors, none
of which moves. 489 of the actors are doors; the rest are flags, mill wheels, gears, curtains and the like. A script loads a scene, puts it
up as a part of one of eight groups, and takes the group away again.

**Doors** (0x14010C9D0, 0x14010C2D0, 0x14010D250, read). The last letter of the model's name says how one opens:

| Letter | |
|---|---|
| a | one leaf, by the player's hand from 0.9 m; it closes by itself |
| b | the same with two leaves |
| others | by itself, when the player is nearer than 6.5 m, and it closes at 20 m |

A script can lock a door, open and close it, at once or with its motion, and hide it. When the player opens one or it has closed, the door
calls `PlayerActionDoor` or `PlayerCloseDoor` in the script, with its number and the side on which the player stands. That is how a door
leads to another map.

**Scenes of the story** are asked for with a number and the name of a function, which is called when the scene is over (0x140428470, read).
None is built yet: each is over at once, and the script goes on with that function. So the story goes from the first scene to the first
fight without a picture of what happens between.

**Scenes along a path** are short ones in the map itself: `snow/path/<level>_path000_scrl`, one file each. It begins with `CPF`, a byte 2, the
number of nodes and where each begins. A node is a camera, the player or a model; it has the number of an enemy at +0x24 (below 0 for
none), the model's name at +0x28, the number of its keys at +0x68, and from +0x6C on the keys with 176 bytes each, which begin with a
matrix of nine numbers and a place. An enemy of such a scene stays when it is over, and the script knows it as 1001 (0x14040C5F0 and
0x1404259C0, read). That is how the giant of the first map comes. The scenes themselves are not built.

**Walls that nobody sees**: boxes, capsules and spheres in eight groups, in the way of the player, of those whom the computer moves, or of
all (0x1406E6680, read). When a script says so, the air ripples where the player runs into one, an effect for each wall that goes out as
soon as nobody touches it (0x1406F4CD0 and 0x1406C3F60, read).

## 6. How much there is

Measured over the 98 files that the game loads:

| What | Count |
|---|---|
| scripts of maps | 94 |
| functions in all scripts | 25,687 |
| instructions | 1,561,202 |
| calls of commands | 277,558 |
| commands a map's script can call | 965, of which **791** are called |
| ... of the two scripts above it | 25 and 40 |

Ten commands make 58 % of the calls, a hundred 91 %. 27 of the 965 do nothing in this version: what they did in 2010 was taken out.
What a command reads of its arguments, taken from its code, agrees with what the scripts give it for 758 of the 792 names that were
compared; nearly all of the others take fewer than they are given.

| Commands about | Names | Called | Calls |
|---|---|---|---|
| the player | 162 | 137 | 50,290 |
| messages, radio and talk | 80 | 71 | 49,943 |
| the makers' own log, which is empty | 4 | 2 | 40,644 |
| what the script waits for | 78 | 66 | 35,956 |
| flags and counters of the story | 50 | 36 | 32,550 |
| people and enemies | 147 | 124 | 18,512 |
| sound and music | 33 | 26 | 10,934 |
| the camera | 124 | 102 | 8,812 |
| items, shops and quests | 29 | 20 | 6,771 |
| pauses and speed | 6 | 6 | 6,734 |
| waiting | 13 | 13 | 4,425 |
| doors and parts of the level | 11 | 8 | 4,169 |
| maps and saving | 22 | 19 | 2,310 |
| effects | 28 | 18 | 1,905 |
| light, fog and picture | 16 | 15 | 687 |
| fades, films and events | 26 | 20 | 492 |
| everything else | 136 | 108 | 2,349 |

The groups were made from the commands' names, so their borders are rough.

**The story's memory** is two sets of 2,048 flags and 256 counters of one byte: the one of 2010 and one for the new version (0x1403B0B90,
0x1403B0CF0, 0x1403B03F0, 0x1403B06A0, read).

**A leftover:** the game's files also have an older state of 85 scripts, packed another way. Only one of them is the same as today's, and
one belongs to a map that is gone (measured). Nothing that was read loads them.

## 7. How far the rebuilt one is

**The machine was compared with the game's own** (measured): the game's Lua ran in an emulator, with the scripts of all 94 maps, each from
`load` to the end of `start`. A hundred commands ran there as the game's own code (waits, flags, counters, items, fades, pauses, chance),
and the others answered 0. The rebuilt machine makes the same 16,897 calls in the same order with the same arguments. That goes for a
mistake in one script too: with no flag of the story set, it calls a function that does not exist, and its `start` ends there in both.

Compared in the same way (measured):

- the places that scripts watch: 9,366 random points round 669 of them, no difference;
- the places of the enemies in a group: 9,956 in 819 areas of the maps, each with one to 24 of them, no difference;
- the fades: 11,673 steps, no difference;
- how people turn, arrive and slow down when a script leads them: 3,000 and twice 4,000 cases, no difference over 0.000001;
- how they wander: 3,000 steps with the game's own random numbers, no difference over 0.000001;
- the ways through the four nets of paths: 240 from places by chance, all the same;
- the memory of a new game: of its 37,472 bytes 2 differ, which the game itself leaves as they were.

The places with a button were only read, not compared.

Up to the end of `start` the maps' scripts reach **276** different commands, and **204** of them are built, which make 96 of 100 calls
there. That is the measure of progress; the tool prints it, together with what the scripts do in the ten seconds after that.

## 8. tagscript, the language of the actors

Animals, bosses and bullets have programs of their own, in a language of Cavia's that the program calls `tagscript` (`tagscript::Machine`
in RTTI). Four classes have the machine through `CActorHasScript`: `CActorAnimal`, `CActorAnimalHasTwoSequencer`, `CActorBossBaseModel` and
`CActorBoss_Tool`; beside them `CScriptBullet` and `ActorDataBall`. People and common enemies have none. Rebuilt are
the machine and what the cat needs (`src/tagscript` and `CActorHasScript`).

**The file** is a `.binl` in a PACK beside the bullets', one for each model that has a program. It is made of chunks: a mark of four
letters, the number of bytes, the bytes. The whole is `sall`; in it are `strd` (names and programs), `dstd`, `extd`, `info`, and `sary`,
the list of the programs with 12 bytes each, sorted by name (0x140116C80, read). A program has its code (`sone`), a list of functions with
20 bytes each (`smtb`), names (`dict`) and what a debugger wants (`debg`) (0x14010F340, read).

**The machine** (0x1400FD210, read) has a stack of 4-byte values, floats as a rule, and 56 instructions. Each is two bytes for what it is,
two for the length of what follows, then that. One of them (0x24) calls a function of the game by its number, and gives it values off the
stack. The programs use 28 of the 56. Ours was held against the game's own machine in an emulator, with made-up answers from the game: all
functions of all 153 programs called and left the same, but for 36 that never end without the game, and so did a program of our own with
all 56 (measured).

**How a program lives** (0x140117030 and 0x140116A40, read). `%startup%` runs once, then `Initialize`. `Execute` runs over many frames: a
function of the game says how many seconds it waits, and until then nothing of it runs. `Sync` is called each frame before it. To do
something else, a program names another pair of such functions, and values for the second. Others of its functions hear when something
happens, such as `OnMessage`, or `OnScriptEventMode` when a script leads the actor.

**The cat** lies there. Every 15 to 60 seconds it stirs or yawns, and it turns its head to the player when they are near (read). It calls 36
different functions of the game; the others that were counted for it below are in code that comes with every program and that nobody calls.

The files are there in two sets, which have 39 of 46 names in common, but no file with the same content. The game loads those of
`conv_resource`: it asks for one PACK, `snow/bullet/actor_script` (its name is in the program), which has no program itself and names 39
files of that set that it needs (measured). Measured, too, all 5,699,824 bytes of code can be read this way:

| What | `conv_resource` | `old_resource` |
|---|---|---|
| files | 43 | 42 |
| programs | 153 | 237 |
| functions in them | 9,850 | 13,166 |
| instructions | 308,900 | 391,386 |
| calls of the game | 38,515 | 42,787 |
| different functions called | 538 | 562 |

The functions that they call are in four places of the program with 115,000 bytes of code between them (0x14011A440, 0x1401277A0,
0x140330FA0 and 0x140104E50, read). Simple programs need few: that of an animal between 57 and 88 different ones, the one called `none` 46.

## Not known yet

- What most of the pause bits stop.
- Which program somebody without one of their own has, and what most of the 610 functions do.

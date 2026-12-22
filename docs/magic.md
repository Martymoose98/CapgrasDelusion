# The magic of the book

What the player does with the four shoulder buttons beside guarding and evading. Built so far: which magic lies on which button, magic
power that is spent and comes back, bullets, the dark blast, the dark lance and the dark hand (section 5 has what comes next). How sure
each claim is: *measured* (counted or computed, can be done again), *read* (seen in the code, at the address), *inferred*.

## 1. Which there are

Eight, each a class under `snow::ActionMagicBase` (vtable 0x140C19E70, 22 functions), made by `snow::ActionMagicController` (+0x67CA0 of the
player, 0x14053D860) when a button asks for it. Four can be on at a time, one of each kind. There are two orders of numbers: that of the
save and of the scripts, and that of the [wishes](formats/combat.md) (0x14063DB30, 0x14063E5D0). All read but for the names in brackets,
which are the ones that players know.

| Number | Wish | Class | What it makes | Charge | Cost, and for each step more |
|---|---|---|---|---|---|
| 3 | 5 | `ActionMagicBlackBullet` (dark blast) | bullets | 1 step | 2, 1 |
| 6 | 6 | `ActionMagicBlackLance` (dark lance) | `BlackLance`, a bullet | 7 | 20, 12 |
| 5 | 7 | `ActionMagicBlackHand` (dark hand) | `ActorBlackHand` | 4 | 24, 16 |
| 4 | 8 | `ActionMagicBlackZSlash` (dark phantasm) | `ActorBlackZSlash` | 1, 3 s | 12, 0 |
| 10 | 9 | `ActionMagicBlackGLance` (dark execution) | `BlackGLance`, a bullet | 2 | 24, 16 |
| 9 | 10 | `ActionMagicBlackWall` (dark wall) | `ActorBlackWall` | 3 | 8, 0 |
| 7 | 11 | `ActionMagicBlackRound` (dark whirlwind) | `BlackRoundBlade`, a bullet | 2 | 8, 12 |
| 8 | 12 | `ActionMagicBlackDrain` (dark gluttony) | `ActorBlackDrainLaser` | 3 | 20, 0 |

1 and 2 are guarding and evading, 11 and 12 are Kaine's. A step takes a second, but for the phantasm's. The numbers are at the head of each
part of `magic_spec_app.bxon` (measured); the player has 50 at the first level and 417 at the last.

**When the story gives them** (measured, from the scripts). In the prologue, `A_TOKYO_FIELD_01`, tutorials put four of them on the buttons,
one after the other: the hand, the blast, the execution, the lance; meanwhile the magic power stays full. Then all are taken away. Later the
library's script teaches the blast, the lance and the hand, and events in other maps the rest: `A_CLIFF_VILLAGE_01` the phantasm,
`A_SOUTH_FIELD_01` the whirlwind, `A_MOUNT_ROBOT_10` the gluttony, `A_DESERT_TOWN_01` the wall, `C_FOREST_FIELD_01` the execution.

## 2. A magic's life

`ActionMagicBase` has four states (+0x24, read):

| | |
|---|---|
| 0 | the button is held: it charges, a step for each second, while the magic power is enough for one more |
| 1 | let go: it waits for the message 136 out of the action of the player |
| 2 | it shoots |
| 3 | it ends, and the book goes back to the player's side |

The blast shoots in state 0, too, one shot after the other for as long as the button is held. It needs no action of the player: let go, it
goes to state 2 at once, and there a charged one goes off. The others ask for an action when the button is let go and what the player is
doing lets them in: "blance_trg_def_g_c01_begin" for a button that was only touched, less than +0x08 of the head (0.25 s), "crg" for one that
was held (0x1406CDEC0, read). When that action begins the magic is in state 1, and when it ends in state 2 (0x140587580, 0x140587430, read).

What a charge costs is set aside while the button is held (0x1405673C0, 0x1405670D0) and paid when it is let go (0x140566B90, read). The blast
pays for each shot: 2 for the first, 1 for the others, 15 for the charged one. While it is held magic power comes back as if nothing were
held (0x14053BFB0, read). The flag that stands for "nothing is left" (+0x2C of the recovery) is asked for, but the only place that writes
it by its address is the constructor (measured): whoever has no power left goes on shooting with what comes back.

**The dark lance** (0x140574870, 0x140575F40, 0x140574270, read). A lance for the start and one for each second, eight at most, wait in half a circle a
metre round a middle by the book, the first behind it and looking ahead. The flag 139 of the player's action lets them fly: the circle turns,
a full one in 1.1 s, and each lance flies when it has come to the front, 140 m/s for 0.3 s, through everybody up to a wall. Their hits are
blows like those of a weapon, by the row at +0x1A8 of their part of the spec, with the attack for magic. Where they wait is the same as in
the game's own code in an emulator (measured).

**The dark hand** (0x1405713F0, 0x140571D40, 0x1406277B0, read). One hand comes out of the book when the button is held for longer than a touch,
and one more with each step, five at most. Each is an actor with a model of its own (`snow/obj/blackhand020` for the right side of the player,
`030` for the left) and stands where the book is. The rest is in the action that begins when the button is let go:

| Command | What happens |
|---|---|
| 119 | the last hand is drawn into the one before it, and so on until one is left. Its size is 1.2, 1.4, 1.6 and 1.8 for two to five, and the game stops for 0.12 s each time |
| 120 | that one strikes: which of nine blows it is, how fast, and up to four hits with the frames in which they count, each as command 126 has it |

A blow of a hand is one of the player's hits: magic, worth 3 to 9 times the attack with magic by how many there were, and one that breaks it off
lets the hand vanish. Somebody who is hit twice in a row by hands sees the second one come from the other side. In the air the book rises until
the hand has 2.8 m or more over the floor. How a hand comes and goes is in its materials: each has a number that goes from one end to the
other (`gAlphaThreshold` or `gColorScale`, 0x1406A5310). As long as it is held an arrow in front of the book shows where it will go (0x1406B8570).

**The pose** (`StateActionMagicCharge`, 0x1405969D0, 0x140596AA0, read). Whoever stands and charges plays `bhand_charge_begin`, then `_stay`, and
`_rotate_l` or `_r` while the body turns by more than 0.1 radians a second; for the lance the names begin with `blance`.

*Seen* in runs: touched, held, in the air, with two hands, at 60 and at 240 pictures a second. Not seen: more than two hands, for which the first
level has not enough power.

## 3. Bullets

A bullet is an actor: `CBulletCtrl` (vtable 0x140AE36D0) comes from `CActor`, and `CNormalBullet`, `CTraceBullet`, `CPanBulletCtrl` and
`CScriptBullet` from it, beside three of the player's magics. A manager (0x141164D80) has a list of its own of them (+0x78) and goes through
it twice in a frame: before the hits count, and after the actors have moved. What they do is a state, as with the player's actions: twelve
ways to fly, from straight on to homing, a parabola and a sine (`bullet_state::*`).

One function makes them for everybody (0x140312C90, 60 callers). It takes a number, who shoots, from where, and at whom, and finds the rest
in three tables of `snow/struct2bin/struct_2_bin` (measured):

| Table | Rows | |
|---|---|---|
| `ShootAbilityOrigin` | 231 of 60 bytes | how many, how long after each other, in which pattern, at whom, and which bullet |
| `BulletAbilityOrigin` | 222 of 236 bytes | what one is: how it flies, how large and fast it is, how long it lasts, its effects |
| `BulletAbilityEffectOrigin` | 224 of 544 bytes | how it looks |

**Shots** (0x140312C90, read). A row of `ShootAbility` says whom the bullets may hit (+0x30, unless who shoots says it), at whom they are
aimed if nobody is given (+0x28: 1 by chance, 2 the nearest, within +0x34 metres and a cone of +0x38 degrees), and in which pattern (+0x08).
Of the patterns one like the other (0) and the fan (3, 4) are built: +0x14 degrees from one to the next, the middle first, then left and
right in turn. +0x0C turns all of them up, +0x24 is the time between them. The blast's charged one is a fan of five.

**A bullet's frame** (0x140317640, 0x14031AF80, read): its time goes on, its flight says where it wants to go, a ray from its last place to
the next one asks the collision (walls, floors, boxes), then it goes there and puts a hit into DamageMan, as the attacker; whom it
strikes for is its shooter. All of its hits have one number, so nobody is hit twice before +0x44 of its row is over. The first one who is hit
ends it, but for +0x1C more. When it ends it hits once more where it is, and goes three frames later.

**To an aim** (flight 5, 0x140320DA0, read): in each 1/60 s the direction goes +0x10 of the way to the aim, after +0x0C seconds, for +0x08 seconds
or for ever. While it turns sharply it is slower, down to 0.3. Speeds are in km/h. Where bullets 110 and 112 are after up to 60 frames is
the same as in the game's own code in an emulator, within 0.0001 m, and so is the hit that they make (measured).

In C++: `BulletMan`, `CBulletCtrl`, `CNormalBullet`, `BulletAims`, `BulletAbility.h`. For an enemy's shot: `BulletMan::Make` with a `BulletShot`, from
a state while the actors decide.

## 4. Magic power

It is in the save (`CPlayerParam` slots 29 to 33, read) and comes back by 0x140544150 (read), at +0x60788 of the player, together with life
and guard:

```
a second = max(rate * (upper - share) ^ exponent * difficulty * words, least)
```

The numbers are in the row of the level in `status_spec.bxon`. The player gets 11 * (1 - share)^2 a second, at least 2, after a pause of a
second in which no magic was held; the life of nobody comes back that way (measured). Whoever has shot until nothing was left has to wait
until 0.15 of it is there again. Retail never reads the least of the guard, but takes that of the magic. `_SetPlayerMpFullMode` fills it up
in every frame.

In C++: `PlayerRecovery.*`, compared with the game's own code (measured): 20 seconds from nothing to all, within 0.0001.

Commands: `_SetMagicSlot` puts one on a button, and with that it is learned; `_LearnMagic`, `_IsLearnMagic`, `_GetMagicSlot`,
`_SetDefaultMagicSetting`, `_SetMagicSettingNothing` (all but guarding and evading), `_BackupMagicSetting` and `_RestoreMagicSetting`,
`_PlayerMagicEnable` and `_PlayerMagicDisable`, `_SetPlayerMpFullMode`.

Not built: the words on weapons that make it come back faster; what a charge has set aside, and its marks on the gauge.

## 5. What comes next

In the order in which the story needs it: the execution; then the others.

**Not built of bullets**: the other ways to fly (9 and 13 jump off walls), the patterns 1, 2, 5 and 6, a player's shot that is turned to an
enemy ahead (+0x10 of the row, 0x140314060), marks and shaken cameras (0x14031D520), effects on the ground, bullets that heal, barriers that
others put up, hits that destroy bullets (0x14036F9B0), and the player among those whom a shot finds by itself.

**Not built of the player's magics**: the marks in the picture and whom they find (0x140542E20), maps that are seen from above or from the side (+0x6B775), the book's light, the sound of charging (5101), what is
said when there is no power (0x1406CA720), that a lance gets shorter in a wall (0x140577700), and that hands destroy bullets.

**Inferred**: how the book is turned while it aims; that a lance aims over the ground when that is nearer than +0x30 of its part, 8 m; what
+0x28 of an order (1 to 3 for the blast's shots) is for is not known.

To try them: `capgras --view A_NORTH_FIELD_01 --entrance 1 --scripts --magic 3,6,5 --enemies 100 --place -24,,47,180,0`, and then Q and E. In
the prologue the map's own script takes the magics away again.

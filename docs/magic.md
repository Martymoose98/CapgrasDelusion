# The magic of the book

What the player does with the four shoulder buttons beside guarding and evading. Built so far: which magic lies on which button, and magic
power that comes back. The magics themselves are not (section 5 has the order). How sure each claim is: *measured* (counted or computed, can
be done again), *read* (seen in the code, at the address), *inferred*.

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

The blast shoots in state 0, too, one shot after the other for as long as the button is held.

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

In the order in which the story needs it: the manager of the bullets and the maker, straight flight first; the controller, the states and
the blast, tapped, held and charged; then the hand, the execution and the lance.
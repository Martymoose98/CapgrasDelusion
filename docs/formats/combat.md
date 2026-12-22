# Fighting: how a blow becomes a hit, and a hit damage

Status: counted and read, nothing is built yet. This is the plan for it as well. How sure each claim is: [README](../../README.md#how-to-read-the-notes).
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

**`DamageMan`** (0x1411AF350) has a list of hits. Its `Execute` (0x140372570) tries each one in every frame (0x14036F9B0), behind the actors and the
bullets. A hit has a matrix, who made it, whom it leaves out, its strength in three numbers (+0x64 life, +0x68 endurance, +0x6C guard), flags (+0xA0), the
teams that it can meet (+0xA4), how many it can meet at once (+0xC4), a radius and its number (+0xD0).

1. Whom it is tried on: one actor, all, those near by, or the player and the companions, by +0x5C.
2. Each of them says whether it can be hit (slot 39) and in which team it is (slot 48).
3. Slot 213 tests the shape against the actor's own. Below 0 the radius says: no test at all.
4. Slot 171 takes the hit. It answers with flags: life lost, guarded, guard broken, endurance gone, dead.

33 functions make hits (measured: those that call one of the six which build one). The player's come from the action command 126, `snow::command::DamageHit`
(0x14067B1D0), which has shape, place, times, effect and sound of the hit in its fields.

**An enemy's blows are not in files.** `CAttacker` (0x1402A8560) asks the actor in every frame which of up to four hits its motion makes (slot 331),
and every kind of enemy has its own function for that. The small shade with the sword (0x140242A70):

| Motion | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|
| hits in frames | 53 to 58 | 45 to 52 | 43 to 50 | 40 to 44 | 46 to 54, 65 to 72 | 91 to 98 |

## 3. Damage

0x14016B5E0, 0x14016BB00, 0x14016B900 and 0x14016B7D0, for everybody alike:

```
steps  = whole part of (defence / attack * 100)
damage = attack * f ^ steps  -  attack * 0.1 * chance  +  attack * 0.1 * charge^2 * chance
```

- `f` is 0.984. It is 0.987 and 0.99 for hits with the flags 4 and 8, and 0.98 to 0.99 by the charge for those with 0x80 or 0x100.
- `chance` is a new random number from 0 to 1 each time. The result is a whole number, at least 1, then times a factor of the one who is hit.
- Flag 0x10: no defence. Flag 1: the second defence, against magic (inferred).
- Guard and endurance lose their number as it is, at least 1. The guard counts only when slot 298 says so, for the side the hit comes from. As long as
  something of it was there, life and endurance are safe, even when that hit empties it; only one of at least one and a half times the full guard goes
  through (0x1400FBCC0). An endurance of 0 staggers, and is full again after that.
- A hit that costs one and a half times the full life marks the dead one (0x40000).

**The player** (`CPlayerParam`). A weapon's number is a percentage of the player's own: attack = level's attack * weapon / 100 * (1 + words / 100)
(0x140407ED0). The level's numbers are in `status_spec.bxon`, the weapons in `weapon_spec.bxon` (38 of 380 bytes, four levels each, with what the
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
| 0x18, 0x1C, 0x20 | the same once a bit of the story is set (0x144374F90, 0x400000) | 1, 1, 1 | 1, 1, 1 | 15, 5, 15 |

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

**The first of the story**: prologue (`A_TOKYO_FIELD_01`): small shades with sword, bow and magic, `MachomanLeader`, `GiantCycrops`, `Priest`. The plains in the north
(`A_NORTH_FIELD_01`): the small shades and the leader, a boar, sheep. The first temple (`A_STONE_TEMPLE_01`): four more models of the small shade with the
sword, and the leader. So **`CActorSmallmanSword` comes first**, then `MachomanLeader`: with these two the first hours stand.

Nearly all common enemies take a hit in the same function (0x14019A230), and share 75 KB of `CActorVehicle` and `CActorHuman`. The small shade has 67 KB of its
own and with its family.

## 5. The plan

1. **Numbers**: the tables of weapons, levels, magic and difficulty, an enemy's 40 numbers, and the four functions of section 3, equal to the game's own.
2. **Hits**: `DamageMan`, the shapes, whom a hit meets, once per blow; hit stop, push back, the times when nobody can be hit.
3. **The player's blows**. The one-handed sword has 27 lists, which reach 218 lists by the names in their fields and 82 types of commands (measured); 56 of these types do nothing here
   yet. Most are for the camera, sounds, effects and the weapon. Fighting needs 126, its neighbours 130 to 135 (`DamageHitStatus` is one of them) and
   105, what may cut an action short; and the states Attack, Guard, JustGuard, Dodge, RoundDodge and Damage.
4. **The small shade with the sword**, then the leader.
5. **Magic**: `snow::ActionMagicBlackBullet` and the player's bullets, `BulletMan`.
6. With 2 and 3: the blurs, the glitch and the loss of colour ([renderer.md](../renderer.md), section 9.9), which hits and little life ask for.

Not settled: what slot 119 does with the difficulty; hit stop; what `snow_enemy_spec.bxon` (104 KB) says beside the numbers above; how the enemies find each other
and take turns; what a hit does with the flags above 0x200.

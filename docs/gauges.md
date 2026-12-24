# The gauges over a map

The bars for the player's life and magic at the top right, and the one for a boss at the bottom. How they look, what they show and how they
move. Their pictures are compositions of the [UI system](formats/tanda.md). How sure each claim is:
[README](../README.md#how-to-read-the-notes).

In the code: `BattleGaugeWidget.*` (the picture), `VariableGauge.*` (how it moves), `BattleGauges.*` (all of them) and
`ScriptCommandsGauges.cpp`.

## 1. The picture

All of them are in one file, `ui/tanda/battle/battle`, with 131 compositions (measured), among them a second set for the digital world. A
widget has names of its own for the layers that it moves; a parameter file (`ui/widget_param`) says which layers these are.

| The widget's name | Player's life | What it is |
|---|---|---|
| `gauge`, three of them | `ins_00_bar`, `ins_01_bar`, `recovery_hp` | the bar, the same bar that flashes when a blow comes, and the light at its end when life comes back |
| `lag_gauge` | `ins_02_bar` | the bar behind, which shows for a moment what was lost |
| `gauge_size_control` | `player_life_max` | the frame |
| `damage_anim_control` | `player_life_status` | a composition with the markers `fine`, `danger` and `damage` |
| `recovery_anim_control` | `player_life_recovery` | the marker `recovery` |

A bar is a composition of ten seconds in which the bar grows from nothing to its full length. The widget does not let its time run: it sets
it to the share that the bar shows (0x140437720, read). The frame grows in the same way.

The colours are not in the picture. Each bar has a [colour overlay](formats/tanda.md): life is green, magic blue and a boss yellow, and what
was lost shows in red, or violet for magic (measured).

## 2. What it shows

The share is life / most life. The **length** of the whole bar goes with the player's level (0x1400B5E40, read): 0.24 of the longest at the
first level and all of it at the last one, in even steps between. For the magic it begins at 0.2. A boss's is always as long as it can be.
So a bar gets longer in the picture as the player gets stronger, and is full at every level.

## 3. How it moves

(0x1400BE600 and 0x140438350, read. Ours was compared with the game's own code: 200 gauges with 45,431 frames of losses and gains at random
differ by 6e-7 at most, measured. The length stayed the same in each of them.)

| | Life | Magic | Boss |
|---|---|---|---|
| lost | at once | at once | at once |
| comes back, for a whole bar | 2 s | 0.5 s | 3 s |
| the bar behind waits | 1 s | 1 s | 1 s |
| and then needs, for a whole bar | 0.8 s | 0.5 s | 2 s |
| danger, from this share down | 0.3 | none | 0.2 |

The bar behind needs a tenth of a second at least. Another loss while it is on its way does not make it wait again: it only goes further.

A loss plays `damage`; when that is over the gauge is `fine` or in `danger` again. A gain of 0.02 or more at once, or a longer bar, plays
`recovery` (0x1400B7F70, read). A gauge that has just opened shows its value without any of this.

## 4. Who opens them

Scripts do, mostly through two functions of the common one: `LIB_SET_OPEN_2D_GAUGE_FAST` opens life and magic and shows them,
`LIB_SET_CLOSE_2D_GAUGE` closes all three and hides the player's. The magic's stays closed until the story has come to it. The number that
`_OpenPlayerLifeGauge` gets is not used (0x1400CD2A0, read). `_SetVisiblePlayerGauge` only hides: what is hidden goes on.
`_OpenBossLifeGauge` gets the number of the boss among the actors of the script. At the end of a map the gauges stay (0x1400CC1B0, read).

## 5. The marks on the magic's gauge

(0x1400B7930, read.) Before the first magic there are none. While one is charged that has steps, a mark stands where the bar ends now and one
at what is left after each further step, as long as there is enough: the lance has 8 steps in all, the hand 5. What is set aside for the
charge goes off the bar at once, and power that comes back takes the marks along. When the magic is over, one mark says what it costs. The
blast has no mark, and leaves the one from before.

A mark is a layer that goes along the bar with its time (`line_01` to `line_08`), like the bars. Its picture has a flash of its own, the
marker `act`; what plays that was not found.

## 6. Not built

- The digital world's set; the gauges of single enemies, of friends and of fish.
- The flash of a mark, and three more magics that count as without steps, for they are not built themselves.
- The player's setting that hides all of this.

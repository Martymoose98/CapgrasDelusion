# Menus

How the game's menus hang together, and the table of things that they show. In C++: `src/game/UIManager.h` (which one is open),
`src/game/SystemHome.h` and `src/game/SystemShort.h` (home and quick menu), `src/game/CItemDatabase.h` and `src/game/ItemUse.h` (the
things). What the title and the save menu look like is in [title_screen.md](title_screen.md) and [save_data.md](save_data.md).

## 1. By number

Every menu has a number, and one function opens them all (0x140085BA0, read). A menu that is open is not opened again. Class names are from
the type information.

| Number | Class | What it is | Built |
|---|---|---|---|
| 0 | `TitleMenuRootSequence` | title | yes |
| 1 | `SystemShortRootSequence` | quick menu: lists of things and weapons | from the home |
| 2 | `SystemHomeRootSequence` | home: what the player's button opens | yes, but for magic and orders |
| 3 | `WhiteBookRootSequence` | the book, with seven tabs | - |
| 4, 5 | `LostWhiteBookSequence`, `ResurrectWhiteBookSequence` | the book goes and comes back | - |
| 6 | `RecordBookRootSequence` | letters and records | - |
| 7, 8 | `SaveloadMenuRootSequence`, `SystemSaveloadMenuRootSequence` | save files; without the look of the book | 7 |
| 9 | `ShopMenuRootSequence` | shop | - |
| 10, 11 | `LargeMapRootSequence`, `DebolMapRootSequence` | maps | - |
| 12 | `NameInputRootSequence` | the player's name | yes |
| 13 | `OptionMenuRootSequence` | options | - |
| 14 | `GameOverRootSequence` | game over | - |
| 15 | `WarpRootSequence` | travel | - |
| 16, 17, 18 | `ResurrectMagicSequence`, `LostSaveDataSequence`, `ResurrectSaveDataSequence` | parts of the last endings | - |
| 19 | `QuickMagicEditSequence` | magic on the buttons | - |
| 20 | `KaineTutorialSequence` | tutorials | - |
| 21 | `LicenseRootSequence` | licences | - |

The book (3), the tutorials (20) and the options (13) are also opened by the home menu, as its children (0x1404D4F60, read).

**Scripts** take them away and give them back with seven switches (`_SnowMenuActive`, `_SnowMenuDisactive`; `_SystemMenuActive` is for the
first; 0x140087A00, read): 0 all, 1 things, 2 weapons, 3 magic, 4 the book, 5 orders for the companions, 6 tutorials.

## 2. The home menu

Four buttons in a cross. No cursor goes from one to the other: a direction opens its branch at once, and another button closes the menu
(0x1404D4F60, read). What they are depends on whether the player has the book (0x1404D76C0, read):

| | Without the book | With it | Switch |
|---|---|---|---|
| up | things | magic | 1, 3 |
| left | options | options | - |
| right | orders | orders | 5 |
| down | weapons | book | 2, 4 |

Retail also opens it by itself when another window becomes the active one (0x140087328, read); here that can be switched off with
`--no-focus-pause`.

A button whose switch is off is dark, and so is the one for things if the player has none that can be used. Besides there are the level and
what is missing for the next one, money, the weapon in the hand, the difficulty, and the quest with the count of what it asks for
(0x1404D8100, read). All of the game stands still meanwhile: the bits 0x19F of the pause.

**The quick menu** is the list that things and weapons open; the home stays behind it as its background and closes with it (0x1404D7480,
read). Ten rows are seen at a time. What is chosen is used at once and the list closes; what would do nothing is refused (0x1404CDF10,
read). On the right side a thing has its explanation and how many of how many there are. A weapon is compared with the one in the hand
(0x1404CBF40, read): attack; what it adds to magic, in percent; and how heavy it is called, in six steps:

| Text | 6302800, the lightest | 6302900 | 6303000 | 6303100 | 6303200 | 6304100 |
|---|---|---|---|---|---|---|
| one-handed | to 25 | to 27 | to 30 | to 32 | to 35 | over 35 |
| two-handed | to 22 | to 25 | to 28 | to 31 | to 35 | over 35 |
| spear | to 25 | to 27 | to 30 | to 32 | over 32 | - |

(0x1404078E0, read.) Retail also opens these lists with buttons of the pad, while they are held or for good; that is not built, nor are the
pictures of the weapons and their words.

## 3. Things

`snow/struct2bin/nier_item_itdll` has 302 things (measured). A head of 32 bytes: `ITD`, version 20091028, where the rows begin, 0, their
number. A row has 64 bytes:

| Offset | |
|---|---|
| +00 | number, 0 to 727; the counts in the save go by it |
| +04 | what it is, one bit of: 1 can be used (20), 2 bait and for the garden (36), 4 seeds and the like (18), 8 materials (99), 0x10 recipes (29), 0x20 keys (80), 0x40 documents (20) |
| +08 | 1 for 27 things that are worth more than others of their kind |
| +0C, +10 | the texts of its name and its explanation: 2,000,000 and 2,200,000 more than 100 times the number |
| +14, +18 | prices, -1 for none; the lower one is for selling (inferred) |
| +1C | how many effects follow |
| +20 | up to four of them: a kind, and a number (float) |

The player can have 10 of what can be used, one of each recipe, key and document, and 99 of the others (0x1403B6B20, read).

**What a thing does** depends on which kinds of effects it has together (0x1403B6FB0, 0x1406CF970, read): 1 heals so many percent of the
life; 6, 7, 8 or 9 together with 2 raises attack, magic, defence or magic defence for so many seconds (which is which is inferred); 5 brings
the companions back; 10 cures; 12 sows. Nobody can use what would do nothing: healing needs a wound (0x1406B6C00, read). Built is healing.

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
| 1 | `SystemShortRootSequence` | quick menu: lists of things and weapons | yes |
| 2 | `SystemHomeRootSequence` | home: what the player's button opens | yes |
| 3 | `WhiteBookRootSequence` | the book, with seven tabs | yes, but for details |
| 4, 5 | `LostWhiteBookSequence`, `ResurrectWhiteBookSequence` | two scenes with the look of the book, in which the player only looks on | yes, but for details |
| 6 | `RecordBookRootSequence` | letters and records | yes |
| 7, 8 | `SaveloadMenuRootSequence`, `SystemSaveloadMenuRootSequence` | save files; the second has no picture of its own | yes |
| 9 | `ShopMenuRootSequence` | shop, and the smith | yes, but for details |
| 10 | `LargeMapRootSequence` | the map of the place | yes |
| 11 | `DebolMapRootSequence` | the way to somebody who has a quest | yes |
| 12 | `NameInputRootSequence` | the player's name | yes |
| 13 | `OptionMenuRootSequence` | options | yes, but for the greeting |
| 14 | `GameOverRootSequence` | game over | yes |
| 15 | `WarpRootSequence` | travel: where to | yes |
| 16 | `ResurrectMagicSequence` | no script of the game opens it (measured) | - |
| 17 | `LostSaveDataSequence` | a scene with the look of menu 7 | yes, but for details |
| 18 | `ResurrectSaveDataSequence` | nothing was found that opens it | - |
| 19 | `QuickMagicEditSequence` | magic on the buttons | yes |
| 20 | `KaineTutorialSequence` | tutorials | yes |
| 21 | `LicenseRootSequence` | licences | yes |

The book (3), the tutorials (20) and the options (13) are also opened by the home menu, as its children (0x1404D4F60, read).

**Scripts** take them away and give them back with seven switches (`_SnowMenuActive`, `_SnowMenuDisactive`; `_SystemMenuActive` is for the
first; 0x140087A00, read): 0 all, 1 things, 2 weapons, 3 magic, 4 the book, 5 orders for the companions, 6 tutorials.

### What lies over what

Every widget's file has a layer, a byte behind the names of its picture. It becomes the upper half of a number of the document
(0x14008CB26), and all documents are sorted by that number in every frame, the lowest first (0x1400848E0, read). Measured in all 414 files:

| Layer | What |
|---|---|
| 0 | what is there while one plays: gauges, the small map, the radio, what the player gets |
| 1 | menus, the bar with the buttons' help, the written cards of ten scenes |
| 2 | the fade |
| 3 | captions, talks, information windows, the loading screen |

So a fade covers the gauges and the map, but people can go on talking in the dark, and scripts do let them. A menu that opens while the
picture is black sets its number a little higher than the fade's (0x140475C80, read). The scripts' commands for the fade hand on a number
of their own, 26, 28 or 32; it is kept, but nothing was found that asks for it.

## 2. The home menu

Four buttons in a cross. No cursor goes from one to the other: a direction opens its branch at once, and another button closes the menu
(0x1404D4F60, read). What they are depends on whether the player has the book (0x1404D76C0, read):

| | Without the book | With it | Switch |
|---|---|---|---|
| up | things | magic | 1, 3 |
| left | options | options | yes |
| right | orders | orders | 5 |
| down | weapons | book | 2, 4 |

On the way to ending E there is magic above, below are things, and on the right the pages about playing, which have the switch 6.

It opens when its button is let go. Who holds the button for a second gets menu 19 instead: only the magic on the buttons (0x14070D7C0,
read; that it is a second is what the program has without its file).

**Magic** (0x1404A7050, 0x1404A6800, read; `src/game/HomePages.h`) is a page of the home menu itself, and menu 19 has the same one. Four
places, two on each side, stand for the four buttons. A button opens its list, and so does going on outwards from its place. The last row
takes away what is there. With a layout for one hand the places of one side cannot be changed.

**Orders** (0x1404D5B40, 0x1404D6360, 0x1404D6030, read) begins with who is there: an animal always, then the companions. Each has three
ways to fight; the one in force has a mark and is in the save, from +0x7C on. The player calls it out. What the companions do with it is not
built, since they do not fight yet, and no animal can be called.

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

(0x1404078E0, read.) The lower of two values has a colour of its own, `STATUS_DOWN_COLOR`. Below them is what the words on the weapon do.

**Buttons of their own** open these lists too (0x14070D4C0, read): up on the pad things, and below, left and right the three kinds of
weapons. After the years between, one of the two ways to press such a button, short and long, takes the last weapon of the kind at once; a
setting says which. Without a weapon of the kind nothing opens.

**Which button does what** is a table of fifteen actions, for the pad and for the keyboard, and eleven more keys (0x1403D1E10, read;
`src/game/InputBindings.h`). The save has the player's own.

**The picture of a weapon** (0x140446410, read; `src/game/WeaponPicture.h`) is a part of its own, with a layer for each of the three kinds. The
picture is among those that all documents share, by the name of the weapon's model, whose last digit is the level.

## 3. Things

`snow/struct2bin/nier_item_itdll` has 302 things (measured). A head of 32 bytes: `ITD`, version 20091028, where the rows begin, 0, their
number. A row has 64 bytes:

| Offset | |
|---|---|
| +00 | number, 0 to 727; the counts in the save go by it |
| +04 | what it is, one bit of: 1 can be used (20), 2 for the garden (36), 4 bait and fish (18), 8 materials (99), 0x10 documents (29), 0x20 keys (80), 0x40 maps (20) |
| +08 | 1 for 27 things that are worth more than others of their kind |
| +0C, +10 | the texts of its name and its explanation: 2,000,000 and 2,200,000 more than 100 times the number |
| +14, +18 | prices for selling and for buying, -1 for none (0x1404C2520, read) |
| +1C | how many effects follow |
| +20 | up to four of them: a kind, and a number (float) |

The player can have 10 of what can be used, one of each document, key and map, and 99 of the others (0x1403B6B20, read).

**What a thing does** depends on which kinds of effects it has together (0x1403B6FB0, 0x1406CF970, read): 1 heals so many percent of the
life; 6, 7, 8 or 9 together with 2 raises attack, magic, defence or magic defence for so many seconds (which is which is inferred); 5 brings
the companions back; 10 cures; 12 is bait for fishing. Nobody can use what would do nothing: healing needs a wound (0x1406B6C00, read). Built is healing.

## 4. Maps

A level's script says with `_SetCurrentMap` which of 41 maps the player is on, and again on another floor. The table is at 0x1412060F0
(measured), 104 bytes for each. `src/game/AreaMaps.h` has what is used of it; in the place of the names it keeps the hashes of the picture
files, which the player's own archives turn into names again.

| Offset | |
|---|---|
| +08 to +14 | two corners in the world, x and z each: what the picture shows |
| +1C | by how many degrees the world is turned under the picture: 90 for four maps |
| +2C, +30 | where the place is on the map of the world |
| +34, +38 | how far the middle is from the picture's own, in its points |
| +44 | the thing that is the map: 707 to 727. Without it there are signs, but no picture (0x1403B66F0, read) |
| +48 | the text of the place's name |
| +60 | the small map's widget; the large map shows the same picture |

**From the world to the picture** (0x1403B7A30, read): turn, take the middle of the corners away, divide by the distance between them; that
is a share from -0.5 to 0.5, and times the picture's size its place from the middle. A sign that points down is turned by 270 degrees, the
map's own turn and the angle from x towards z (0x1403B7950, read). The two were read apart from each other and agree on all 41 maps
(measured, in `talk_tests`).

**The small map** (`src/game/MiniMap.h`) moves the picture so that the player is in the middle of a square with sides of 190, which a mask
cuts out. It is there when nothing is paused, nobody speaks, no menu is open and no script has switched it off with `_MiniMapDisactive`
(0x14045ACE2, read). The player's sign turns with the figure, and the cone behind it with the camera.

**The large map** (`src/game/LargeMapScreen.h`) is menu 10. Its button is Back on a pad (0x1403D1B60, read) and M in a new system save
(measured); the menus' buttons close it as well. It shows the whole picture with the name of the place, or text 1900100 without the map
(0x14046D5C0, read).

**Signs** (the kinds are retail's numbers). Not every map has all of them:

| Sign | Small (0x140458B40) | Large (0x14046D900) | Book (0x140500F80) |
|---|---|---|---|
| the player (0), the goal (13), companions (20) | yes | yes | not the companions |
| people who have something to say from near (16) or from afar (17), by the reach of their talk; enemies (18), animals (19) | yes | - | - |
| who has given a quest, by a mediator: 16 in a brighter look, or 3 in the book | yes | - | yes |
| shops (5 to 12), by what `_SetShopNpc` says of a person; landing places (2), wells (15), mail boxes (4) | yes | yes | yes, with a line in the list |

Shops, landing places, wells and mail boxes have their place in the picture's file; a flag or a person only switches them on (0x140455BD0,
read). On the small map the sign of a shop goes as long as its owner has something else to say.

**Names and ways** are set by a class for each map (slot 9 of the 36 classes `MinimapWidget_*`, slot 3 of `MenuMapWidget_*`, read). Some
come with a flag: text 30033600 stands for a place that has no name yet, and two ways out are not there at all before
(`src/game/MapSigns.cpp`).

**Where to go** (13). `_SetPlayerDestination` gives a place, `_SetPlayerDestinationToActor` somebody who takes the sign along, and the number
of a quest; -2 stands for the story, and only that one is on these two maps (0x1403B1A30, 0x1403B19A0 and 0x1403B0B60, read). On the large
map the sign is where the place is, on the map number 36 it is 15 points lower (0x14046DBCE, read). The small map has a sign of its own over the
picture, which stays at the edge of the frame as long as the place is outside (0x140458B40, read).

**Signs over the player.** Two of the same kind, both 0.35 m above the hips, wherever the player goes; they stand still while anything is
paused. One says which level the player has reached (`src/game/LevelUpNotice.h`; `CLevelUpAnnounce` in RTTI, 0x1400BEC80 and 0x1400BED80,
read), text 3250013 with the number below it. The other is the name of a thing that the player has got, for two seconds
(`src/game/ItemNotes.h`; `CItemGetImage`, 0x140464BD0 and 0x140463BC0, read). It has two pictures that take turns, and up to 63 more names wait.
The picture in front of the name goes by the kind of thing (0x140464EE0 with 0x14044CB00, read; which of the names in `UIIconParam` belongs to
which kind is inferred from their order). Not built: weapons, and what is said when the bag is full.

## 5. Shops

A script puts things on sale with `_SetShopInfo`, `_SetShopTitle` and `_AddShopItem`, and opens the menu with `_StartShop`, which waits
until the player has left. `src/game/ShopMenu.h` is what the menu does, `src/game/ShopScreen.h` its picture. All of the game stands still
meanwhile.

**Buying and selling** (0x1404C0CB0 and the functions of its states, read). Three buttons: buy, sell, leave. The list shows eight things at
a time. Up and down choose one, left and right how many. The count goes round: beyond the most it is none again, and below none the most
that fits into the bag and can be paid. Then a question, and only its "yes" moves money and things.

- A price is the thing's own times the share that the script gave, without what is behind the point (0x1400CFCC0, read). When the player
sells something that the shop sells too, the same share counts; for anything else it is 1 (0x1400D0880, read).

- Not on sale are recipes, keys, documents and weapons that the player has already (0x1400D0B70, read). Nobody buys recipes and keys.

- Weapons are things with numbers from 1000 on, a hundred more for each level. Their prices and texts are in the weapon's own row
(0x1403B6C22, read).

**The smith** (0x1404C0ED0, 0x1404C21D0, read) is a shop of the other kind. The list has all of the player's weapons that have a level
left. It takes the price and up to three materials of the next level, and only a weapon for which all of them are there can be chosen
(0x1403B4ED0, read).

## 6. The options

`OptionMenuRootSequence` (vtable 0x140BE4540, core 0x140496820, read) has two looks, which are two widgets (0x14048F6E0 and 0x140490140,
read):

| Opened by | Widget | Composition | Behind it |
|---|---|---|---|
| the title, as a part of the game of its own (`_StartOption`, 0x140709150) | `BookOptionBaseWidget` | `menu_setting`, black | the book on its table |
| the home | `SystemOptionBaseWidget` | `system_option`, white | the dark that the home leaves there, and the map |

The file has every row for both: a marker, `book` or `system`, gives its texts and lines the colour and makes the parts of the other look
transparent. The title has one list more in front of the others, with the difficulty. It lies in the upper half of a page of double height,
and the page and the book glide up and down together. After the options the home menu is there again (0x1404D4890, read).

**The lists are data.** `ui/menu_param/ui_option_setting_param` has a file for each page with its rows: the numbers of the name and of the
line that explains it, what kind of row it is (an empty line, a button, a value, a bar) and whether it depends on the one above
(`src/game/OptionList.h`). Which file a page takes depends on how far the player has come (0x14048CB70, read).

| Page | What it has | Where in the save's settings |
|---|---|---|
| language | voices, texts, subtitles, keyboard | +74 to +80 |
| game | vibration, what lies over the map, playing in the background, dashing by itself, the button to decide | +84 to +8E, +154, +16F |
| camera | directions, distances, speeds, shaking, the stick | +A0 to +DD, +16D, +16E |
| screen | brightness, window, graphics | +E0 to +FC |
| sound | four volumes, speakers, sound in the background, other music | +10C to +121 |
| automatic fighting | on or off, and what it does; in the easiest game only | +122, +170 to +175 |
| controls | layouts of the pad, the player's own keys | +123 to +14D |
| others | all defaults; from the home also loading and the way to the title; the end | - |

**How it works** (`src/game/OptionMenu.h`). All changes are made in a copy of the settings. "Apply" takes over the page and saves; who
leaves a changed page is asked. The volumes are heard while the bar moves, and go back with "no". Voices and texts can only be changed from
the title (0x1404944A0, read); what cannot be changed is grey (0x1404A2340, read). For another language of the texts the player is asked
once more, and then the menu itself changes to it; retail turns the picture dark meanwhile, ours does not. A choice of the graphics sets
seven values at once, and changing one of them makes it the player's own (0x140491210, read).

**What a setting does** is in `src/game/SystemSettings.h`. All are kept and saved. This is what goes by them, and what nothing goes by yet:

| Page | Counts | Has no effect yet |
|---|---|---|
| language | voices, texts, subtitles; for another keyboard the keys move, so that they stay where they lie | the signs of its own keys |
| game | the whole display, the player's gauges, the boss's gauge, the small map, dashing by itself, the button to decide, playing in the background | vibration, the enemies' gauges, the log of texts, the counter of blows, the mark on the target, the quick change of weapons |
| camera | both directions, the distance, both speeds, both rates of the turning by itself and of the following, the speed and the moment of the swing, shaking, the pull, the exchange of the sticks | the distance in fights, both speeds with magic, the speeds for bosses, for looking and for the locked target |
| screen | everything | - |
| sound | the four volumes, the other music, sound in the background | the speakers |
| automatic fighting | - | everything |
| controls | everything; the menus take their buttons from the pad itself, as in retail | - |

The difficulty counts at once.

**Pages over the list** (`src/game/OptionOverlay.h`).

- *Brightness* (0x140497E80, read): eleven steps, each a gamma for the picture of the map, 1.5 down to 0.5. How the two books on the page
  get it was not found; ours brightens them by what that gamma does to a dark grey.
- *The size of the window* (0x14049A600, 0x14048CE90, read): retail lists every mode of the monitor from 1280 x 720 on. It applies size and
  mode at once and does not ask whether the player can see anything (0x140494D20, read).
- *The pad* (0x140484170, 0x140483700, read). `keyconf_param.bxon` has seven ways to hold it: the usual one, three for the left hand and
  three for the right. With one for the right hand the sticks change places (0x140494A70, read). The player's own begins with the usual one;
  the shoulder buttons and triggers stay with the magic. A button that is chosen for something else leaves what it was for without one.
  Without a button for the main menu nothing can be saved.
- *The keys* (0x140483060, 0x1404834D0, read): 26, and any key but Enter and Escape can be chosen. One that is there twice gets a sign, and
  the page cannot be saved like that.

**Ours: "Play Kaine".** The change over to Kaine has a line on both pages: the last one of what a button can be for, and a row below the
last of the keys. The settings have no place for it among the others, so it has two bytes of its own, +0x8150 and +0x8151, with 0 for the
usual ones: the left stick pressed, and G. The key counts like the others when one is there twice. The usual button gives way to an action
that has the left stick, so that no way to hold a pad of the game's is refused; a button of the player's own belongs to the player's own
layout.

**Different from retail on purpose.** The sizes are only those of 16 to 9 that fit on the monitor, since the menus have no black edges yet.
"Full screen" is a window without a frame over the monitor, whose mode stays as it is: Windows makes the picture larger, and the player can
never be left with one that the monitor does not show. The saved size counts at the next start only if it was chosen in this program.

**Clothes** (page 10) count from the next map on. The save has a byte for each kind that the player has, from +0x50 on (0x1403B3C60, read).

**Licences** are menu 21, eleven pages (0x14046EFB0, read; `src/game/LicenseScreen.h`).

**Credits.** In retail they are no menu but a task, `CStaffRollTask` (vtable 0x140BAA910, read), that scripts and the options start
(`_StartStaffRoll`, 0x14070AA80, and 0x140496820, read). In C++: `src/game/StaffRoll.h` (the rows) and `src/game/StaffRollScreen.h`.
`param/xon/staff_roll_list` has three files: everybody in 887 rows of three texts, which become "name (first, second)"; six lists of twelve
rows that are left out, one for each ending; and the 435 rows of the older game, which only the options show. The picture,
`ui/tanda/endroll/endroll`, has thirty places, and whichever has left it above takes the next row below. The way is as long as all rows and
one picture together, and is gone in the seconds that the script names; after 325 seconds it is over in any case. In the options the
seconds go with the music of the last ending that was seen (the tables at 0x140BE4348), it may take 385, and the player can end it with the
same note that scenes have.

**Not built**: the greeting.

## 7. The book

`WhiteBookRootSequence` (vtable 0x140C11350; 0x140504890, 0x14050BD80 and 0x140505B90, read) has everything that the player has. In C++:
`src/game/WhiteBookScreen.h` (the book and its tags), `src/game/BookTabs.h` (the tabs), `src/game/BookParts.h` (lists, plates, long texts).

Its file is one composition with a page for each tab, and every page is twice as high as the picture: what is chosen above is explained below,
and the book glides there and back. Left and right turn to the next tab as long as the player is above, and so do the pad's shoulder
buttons and a click on a tag; from the last tab to the first the page turns backwards (0x140505B90, read). The gauges are away while the
lower half is seen.

| Tab | Function | What it has |
|---|---|---|
| maps | 0x1405090C0 | the place, by a picture of the book's own (+0x58 of the table in section 4) with the names on it in other places (slot 3 of the classes `MenuMapWidget_*`); below it the world |
| things | 0x140507860 | six kinds; using, and throwing away, which asks how many and then once more. Documents, keys and maps stay (0x1403B5030, read) |
| quests | 0x14050AC90 | running, all, done, and those that nobody can finish any more; below what the player has heard, step by step, and what is wanted |
| weapons | 0x14050C220 | taking one in the hand; below its values and what the smith wants for it, or its story |
| words | 0x14050D0C0 | see below |
| notes | 0x140509560 | status, words, papers, pages about playing, fish, stories |
| the last one | the end of 0x14050BD80 | only for who has something for it: +0xBA8 of the save |

Whatever the player has not looked at yet has a mark. The save has a flag for each: things from +0x420 on, weapons +0x4F8, quests +0x718,
words +0x748, pages about playing +0x800, fish +0xBB8, pieces of stories +0x1228; in a new game all are set (read in the functions behind
0x1403BBCF0).

**Quests** (`src/game/QuestTable.h`). `nier_quest.qstl` has a row of 52 bytes for each, with the offset of its steps and how many there
are. A step has 32 bytes: the flag of the story with which it is reached, a text, and up to four things with their counts. From number 82
on the steps are in `snow_sub_quest_param.bxon`, where a flag can also be one of the new version's own (0x1403BA270, 0x1403BA7C0, read).
The first flag begins a quest, the last one ends it, and the one at +0x28 of its row loses it unless it is done.

**Words** (`src/game/WordDatabase.h`). Every magic, every weapon and the two arts of fighting can have two: one of the 60 that stand
before, and one of the 61 that stand behind (measured). `word_edit.wepl` has 32 bytes for each: number, which of the two places, what it
makes better, and twelve percentages of which one is not 0. For which targets an effect counts is a table at 0x140B90CE0; words that would do
nothing can be put there all the same. In the save the first words are bytes from +0x758 on, the second from +0x7A2: eight magics and two
arts by the magic's number less one, then the weapons. "The best" is the one with the highest number, and between equal ones a rank of
the effects decides (0x1403C38A0, 0x1403C3280, read). In which order name and words stand goes by the language (0x140C11230, measured). What
the words do in a fight is not built.

Not built: that the letters of a page go and come one by one, the colour of the step of a quest that is being worked on, and in the list of
words what is said about effects such as poison.

## 8. Letters and other papers

`RecordBookRootSequence` (0x1404AB290, 0x1404AB920 and 0x1404AC650, read; `src/game/RecordScreen.h`). Scripts open it, by the number of a
thing (`_StartMemoPad`) or by the name of a picture (`_Open2DImage`), and so does the book. `ui_documents_param_list.bxon` has a row of 20
bytes for each paper: which of the looks it has, its text, the thing, the picture's name, and a kind: a letter (nine looks), a log or a
report (four each), two that move by themselves, and a picture of five pieces. Letters, logs and reports have a file each under
`ui/tanda/menu/record_book`. A text that is too long goes on by a line of 42 points, at once, after 0.3 seconds, and then every 0.1.

Most papers wait for the player, for half a second at least, and the game stands still. Those that `_Open2DImage` shows wait for the script.

## 9. Travelling, and the way to a client

**Travelling** (0x1403B94C0, read). `point_table.ctf` has 51 places of nine kinds: 0 are the mail boxes, 1 to 3 are for menu 15 (on foot,
harbours, wells), the others are lifts and boats, whose list is one as in a talk. A place counts once a script has said so with
`_SetActiveWarpPoint`. `_StartWarpPointSelectWindow` gets the number of the place where the player is, and opens nothing if there is no
other one of its kind.

The menu (0x1404F3EB0, 0x1404F4590, read; `src/game/TravelScreen.h`) is the page of the book with the map of the world. Beside the map
stands the name of this place, and below it up to five others. The one that is marked has an arrow on the map. A question follows, and then
the function `SelectWarpPoint` of the map's script gets both numbers, or -1 for the first when the player stays (0x1403B9320, read). The
journey is the script's.

**The way to a client** (0x14070A140, read). `_StartQuestMediation` is a whole talk: up to three quests that somebody has to give, what each
is about, and whether the player wants it. The number goes into the save at +0x70C, and menu 11 shows two maps, that of the place and that
of the world, with the client's sign on both (0x14044E120, 0x14044E960, read; `src/game/QuestMapScreen.h`). A quest is to be had when the
flag at +0x24 of its row is on and it has not begun; the row has the text about it at +0x0C, the map at +0x10, and from +0x14 on the
client's places, in the points of the older game's smaller pictures: 1.5 and 1.34625 of ours.

## 10. Scenes with the look of a menu

In menus 4 and 5 (0x1404763E0 and 0x1404B2140, read in part) and 17 (0x140474690, read) the player only looks on. In C++ they are the
screens of the book and of the save files with another purpose. The files have markers for them, `delete` and `restore` on every page and in
every list, and `<page>_delete` and `<page>_restore` for the tags of the book. Not built: the noise over the picture at the end, and that
lists which are longer than a page are gone through.

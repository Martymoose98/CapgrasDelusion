# What is said: talks, radio, windows, captions

How the game tells the player something in words, which commands of the scripts do it, and from which files the words and the voices come.
The scripts themselves: [scripts.md](scripts.md). The sound of a voice: [sound_in_maps.md](../sound_in_maps.md), section 6. The pictures of
the windows are compositions of the [UI system](tanda.md). How sure each claim is: [README](../../README.md#how-to-read-the-notes).

## 1. The ways, counted

80 commands of a map's script are about messages, with 49,943 calls in all scripts (measured). Two thirds of these say nothing: they choose
which hints a loading screen may show.

| Way | Commands | Calls | Class (RTTI) | Text file |
|---|---|---|---|---|
| **talk**: a window at the bottom, with the speaker's name; the game waits, there can be choices | 15, 14 called | 7,152 | `CTalkWindow` | `talk_*.tkd` |
| **radio**: a line at the top left while the game goes on, usually with a voice | 8 | 3,476 | `CRadioWindow2dItem`, `WindowRadioWidget` | `radio_*.raw` |
| **information**: a window in the middle: items, money, quests, hints, questions | 15, 11 called | 2,134 | `CInfoWindow2dItem`, `WindowInfo...Widget` | `InfoWindow.*.inw` |
| **caption**: text over a picture or a black screen, by the clock | 13 | 242 | `CCaptionText`, `EventCaptionBoard...Widget` | `caption_*.cap` |
| pictures over the screen, and those of the written stories | 7 | 20 | | |
| what menus say later: the quest log, goods of a shop, a line about somebody | 4, 3 called | 1,108 | | `nier_text.txd` |
| the hints of the loading screens | 1 | 33,200 | | |
| the list of places to travel to | 1 | 55 | | |
| messages from the script to an actor, which are no words | 2 | 2,403 | | |
| empty in this version, fonts, and a log | 14, 11 called | 153 | | |

(Commands and calls measured, the groups are ours.) What is asked for most:

| | Command | Calls |
|---|---|---|
| what somebody says when they are spoken to | `_SetEventActionTalk(actor, which of two, talk)` | 3,379 |
| a line that does not stop the game | `_SetRadio(number)` | 2,337 |
| a talk, and the script waits for its end | `_StartTalk(number)` | 2,200 |
| ends the radio; `_CloseTalkWindow` is empty | `_CloseRadioWindow(at once)` | 793 |
| "you got ..." | `_StartInfoItem(window, item, count)` | 646 |
| a hint or a question | `_Start2DInfo(number)` | 485 |
| the next talk's kind of window | `_SetTalkWindowSize(size)` | 432 |

Talks and radio are asked for by the program as well, not only by scripts: seven places start a radio, four a talk (measured).

## 2. The texts

All of it lies in `snow/text/`, one file for a language, and is plain text: rows end in `\r\n`, columns are separated by tabs, and a line
break inside a text is a plain `\n`. The first column is the **number**; rows without one belong to the number above them and follow it as
the next sentences.

| File | Numbers | Rows | With a text | With a voice | For |
|---|---|---|---|---|---|
| `talk_A`, `talk_B` | 1,791, 1,513 | 3,813, 3,652 | 3,403, 2,982 | 3,000, 2,448 | the two halves of the story |
| `talk_C`, `talk_D` | 130, 90 | 474, 368 | 463, 359 | 469, 135 | maps that begin with these letters |
| `talk_EX` | 812 | 1,807 | 1,251 | 952 | what is new in this version, from 100,001 on |
| `talk_common` | 245 | 275 | 97 | 86 | all maps |
| `radio_A`, `radio_B` | 640, 654 | 1,391, 1,518 | 1,376, 1,449 | 1,284, 1,337 | the two halves; maps C take A, and D take B |
| `radio_EX` | 338 | 691 | 607 | 556 | new, from 100,000 on |
| `radio_book_playful` | 100 | 109 | 49 | 0 | what the book says when it is touched |
| `caption_script` | 56 | 132 | 132 | | captions that scripts ask for |
| `EID_*.cap`, 129 files | | 1,161 | | | captions of the event scenes, by the scene's clock |
| `InfoWindow` | 761 | 765 | | | the information windows |

(Measured, for English; "with a voice" means that the sound banks have an event for the line's name.) The same number means another text in
A and B. The game takes the letter from the script's name when it loads the map (0x14041A6F0, read); X brings nothing new, and for E there
is no file, so what was there stays (inferred). The tables name 8,273 of the 8,681 voices that there are; most of the others belong to event
scenes.

`talker_name.tnd` has the 104 names of speakers: a number, then the nine languages, as in `nier_text.txd`.

### Talk: 16 columns (0x1400D25B0, read)

| Column | What |
|---|---|
| 0 | number |
| 1 | the number to go on with (inferred), mostly empty |
| 2, 3, 4 | of the whole talk; section 4 |
| 5 | name of the voice |
| 6, 7 | two floats, empty but for one row; 7 is the size of the letters, usually 28 |
| 8, 9 | calls to the script at the start and at the end of the sentence |
| 10 | whether the two look at each other, with their heads (0x14019C900): -1 no change, 0 yes, 2 no longer; 1 not read |
| 11, 12 | the numbers of two actors, who listens and who speaks; -1 and 1025 are the player, 1025 for the book that is with them (0x14014B700; the book inferred from the names) |
| 13 | 1: the sentence is left out, unless a flag of the save says otherwise |
| 14 | number of the speaker's name |
| 15 | the text |

### Radio: 12 columns (0x1400C81A0 and those round it, read)

| Column | What |
|---|---|
| 0 | number |
| 1 | the number to go on with |
| 2 | importance, 0 to 4; section 3 |
| 3 | `STREAM`: the sentence is there as long as its voice; `TIME`: for a time |
| 4 | name of the voice |
| 5 | seconds: behind the voice, or in all |
| 6 | always empty |
| 7, 8 | calls to the script at the start and at the end of the sentence |
| 9 | 1: left out, as in a talk |
| 10 | number of the speaker's name |
| 11 | the text |

### Captions: 12 columns

Number, place (section 6), size of the letters, colour, four times (start and end for the Japanese voices, then for the English), seconds of
fading in and out, 1 for a sentence that is left out, the text. The files of the event scenes have the same columns, their first row the
scene's version; place, size and colour stand only there and hold for all rows (0x1400B9E20, read).

### Information windows: 14 columns

Number, the window behind this one (seven rows have it), two numbers, a name, ..., in columns 6 and 7 calls to the script at the start and at the end, in 12 the
title, in 13 the text. A window without choices opens the one behind it when it is closed (0x14045FE20 with 0x140460980, read); with choices
the chosen one says what follows. What a script waits for can hang on the last of them: the call of 2401 comes only if 2400 leads there.

### Tags

A text can have tags in angle brackets (measured over the English files): in talks `<STOP>` 696, `<FONT>` 357, `<PAGE>` 220, `<LIST=n>` 218,
`<NIER>` for the player's name 121, `<WAIT=n>` 119. In the information windows `<ALT=n>` 234 for choices, and names of things that are put
in: `<TEXT>`, `<DEC>`, `<ITEM>`, `<NUM>`, `<QUEST>`, `<WORD>`, `<KEYCONF>`. 1,977 rows call a function of the script, `<CB=name>`, before or
after they are shown.

### Signs for buttons and keys

The character 1 and then a number, as one character, stand for a picture in the line. The number says what is to be done, not which button
that is (0x14008F9A0, read):

| Number | What it shows |
|---|---|
| 100 to 124 | a certain button of the pad, in the order of `ui_keyhelp_param` |
| 125 to 139 | the button for one of 15 actions |
| 140 to 150 | the key for walking and for what the pad has no button for |
| 151 to 162 | the button on which a magic lies: 2, 1, 3, 4 and so on to 12; a crossed sign if on none |
| 163 to 167 | the mouse |
| 168 | the menu |
| 169 to 180 | as 151 to 162, but as the button of the mouse that is held |
| 181, 182 | the sticks for walking and for looking |
| 183 to 207 | as 100 to 124, for keyboard and mouse |
| 244 to 353 | a certain key, by the engine's key numbers |

For an action the player's settings say which button of the pad or which key it is (+0x125 and +0x134 of the
[system save](save_data.md); 0x14008EC00, read). A flag chooses between the two (0x14443E48C). It also lets the pad shake or not, so it says
that the player uses a pad, and `_IsUserOperateWithPad` answers it. What sets it was not found: ours goes by what was used last, and a text
that is open changes with it. The pictures are in `keyhelp_one`, `keyhelp_ps4` and `keyhelp_keyboard` of `ui/system`; their names are in
`ui/ui_common_param`. Not built: other pictures for some keys of two kinds of keyboards, and the setting that exchanges the sticks.

## 3. The radio

(All read, unless something else is said. The program has it in `RadioPlayer`, `RadioWindow` and `WindowRadioWidget`.)

**The picture** is the composition `radio` in `ui/tanda/window/radio` (`digi_radio` in the digital world): a strip at the top left with room
for one line, and the speaker's name below it. It comes in 0.1 seconds and goes in as many (measured). Opening and closing post the sound
events `window_radio_open` and `window_radio_close`.

**A sentence** goes through these steps (the table at 0x1410EE2A8):

| Step | What happens | Goes on |
|---|---|---|
| 1 | nothing | in the next frame |
| 2 | the voice is awaited | when it is there, or after 3 seconds |
| 3 | all letters of the line fade in | after 0.3 seconds |
| 4 | the line stays for a time | after the sentence's seconds, with those of the voice if it is a `STREAM` whose voice never came |
| 5 | the line stays while the voice is heard: a `STREAM` with one line | after the sentence's seconds, counted from the end of the voice |

A text that is wider than the window is broken into lines, up to eight, which are shown **one after the other**. Each stays for its share of
the voice: its letters by those of the whole text, each time without the last letter, which a function of the program loses. In Japanese and
English the last one stays for the sentence's own seconds more; in the other languages every line stays for a second at least (0x1400C97D0,
0x1400CAAE0). The last line waits for the end of the voice.

Lines are broken at spaces. In Japanese and Chinese they are broken anywhere, but closing brackets, full stops and small kana do not begin a
line, and opening brackets do not end one (0x1404ECFB0).

**What comes when** (0x1400C9410). A number that is asked for while another is on is compared by importance:

| The new one | is on: 0 to 3 | is on: 4 |
|---|---|---|
| 4 | cuts it off | waits in a queue of eight |
| 0 to 3, less important than the one that is on | is dropped | is dropped |
| 0 to 3, as important or more | comes after the sentence that is on; only one waits, a newer one takes its place | is dropped |

What is dropped or cut off is not lost for the script: all its calls are made at once, those of the numbers behind it too. Between two
numbers the window closes and opens again.

**What stops it.** A talk that begins closes the radio. While a talk or an information window is open, or the game is paused, it stands
still.

## 4. Talks

(Read, unless something else is said. The program has it in `TalkPlayer`, `CTalkWindow` and `WindowTalkWidget`.)

**The kind of a talk** (column 2) says how it goes on. Numbers of talks measured over the English files:

| Kind | Talks | What happens behind a page |
|---|---|---|
| 0 | 3,617 | the player presses a button |
| 1 | 280 | the same, but the next sentence comes below the last one |
| 2 | 395 | it goes on by itself, as soon as the text is there: most of these have none, and only call the script |
| 3 | 4 | as 0, and also when the voice is over |
| -1 | 285 | as 0 |

**Column 3** says from how far away somebody with this talk can be spoken to (0x1404DFAC0): 2 is 30 m, everything else 7.5 m. Column 4
changes a flag at the start; what for was not read.

**The window** opens, then the text comes. The first page of a sentence is there all at once, since no file gives the letters a time, up to
a `<STOP>`, where a button is awaited, or a `<WAIT=seconds>`. A new page begins at `<PAGE>` and when the lines are used up. The game's
clocks for the scripts stand still meanwhile, and while anything is paused the player's buttons do nothing (0x1406BCB40). The radio ends.

There are 19 kinds of the window, made of 13 compositions in `ui/tanda/window/talk`. Lines per page (0x140C016D8, measured), and the
number that a script gives to `_SetTalkWindowSize` (0x1407021C0):

| Kind | Script | Composition | Lines |
|---|---|---|---|
| 1 | 0 | `talk_s` | 5 |
| 2, 3 | -, 1 | `talk_m` | 7, 8 |
| 4 | 2 | `talk_l` | 11 |
| 5 to 8 | 3 to 6 | `talk_sel_3` to `talk_sel_6`, or with `_andq` | 4 to 7 |
| 9, 10 | 7, 8 | `talk_m` | 8, 9 |
| 11, 12, 13 | 9, 11, 12 | `talk_full`, `talk_full_w`, `talk_full_bg` | 12 |
| 14 to 19 | 10, - | `talk_sel_2` to `talk_sel_6`, `talk_m` | 3 to 8 |

**Choices** are at the end of a text: `<LIST=number>text</LIST>`, and the number is the talk that follows in the same window. What a script
gets back is a call: the talk that was chosen has `<CB=function>` in its row. The first press of a direction only marks a choice, so the
button that was for the text chooses nothing.

**The calls** of a row are made when its sentence begins (column 8) and when it is over (column 9). Those of the last sentence wait until
the window closes (0x1404E17D0, 0x1404E1790). The function gets the number of the actor who speaks first, then what the text says.

**Two talks belong to a person** (`_SetEventActionTalk`). The first is the one for the button. The second is a number of the **radio**: each
time the player comes into their view, it is said with a chance of one in five, and then never again (0x140195131, 0x1402FE7A0).

**Their view** is in columns 6 to 9 of the table `unique_npc_base`, twice a distance and a full angle in degrees (0x14041F8F0, 0x14019D1C0,
read). In the first they notice the player; they lose them out of the second, whose distance is the sum of both. It goes from the height of
their eyes, with the axes of their head, to the chest of the player (0x140197710, 0x1400E0C50), to the sides as far as up and down, and no
wall may be between (0x1402B0020). Whoever has not been in the outer view a frame before is not noticed: who appears right in front of
somebody hears nothing. All 50 people of the first village see 5 m and 45 degrees, and 7 m and 70 for the second (measured; so they lose
the player at 12 m).

In the place of a number a script can give a function of its own (`_SetEventActionCallback`: the person, which of the two talks, the
function, two values for it; 0x1406F9170, read). It gets the person's number and the two values. From then on the script is busy with that
person, and nobody can speak to them, until it says that it is over. The shopkeepers work that way (measured).

**When the player speaks to them** they get into a state of their own, `CStateEventTalk_Human` (0x1402FE7A0, 0x1402FE4F0, read). The game
stands still, and if the player is more than 15 degrees to the side they turn round first, for five seconds at most; then the talk begins.
Column 14 of the table says who does not turn: 75 of 450, those who sit, lie or lean (measured). The state ends with the talk, or with the
message 0x4E.

**While they talk.** With each sentence its two actors, columns 11 and 12, are told that they talk with each other, and the two from before
that it is over (messages 39 and 40, 0x1404E1B60, read). A person then plays the motion in column 12 of `unique_npc_base`, and on the
channel above the one for the lips, `_facial_lip_ad`, a difference; afterwards the motion in which they stand, column 11 (0x1401EF2D0). Who
still walks or turns, or is led by a script, does not do it at once: their state gets the message 0x50 or 0x51 with the motion. That of the
script plays it, too, and no longer waits for what it did before (0x1401D1504, read). Who only listens does not play that motion, and while
the book speaks the player does not either: they are told to look at the other one, with their head. When a page is over, a person looks on
for 0.3 seconds, and then for as long as they see the one they have looked at. The end of the talk (message 38, 0x1404E2E70) lets all heads
go. For the player's head whoever they talk with goes before everything else (0x140673BE0, 0x140622B70).

**Shops.** `_SetShopInfo` makes one of nine shops: 0 for things, 1 for making weapons better (`CShopItem`, `CShopCombine`). `_AddShopItem`
puts a thing on sale with a share of its price, 1.0 in 2,079 calls and 0.8 in 189 (measured), and `_StartShop` opens the
[menu](../menus.md) (0x1400D16A0, 0x1400D06D0, 0x1400D1870, read).

## 5. Information windows

(Read, unless something else is said. The program has it in `InfoWindow`, `MapInfoWindow` and `WindowInfoWidget`.)

A window has a number, a title in some, a text and up to two choices. The game stands still while it is there, the scripts too.
`<ALT=number,<CB=function>>text</ALT>` is a choice: first the function is called, then the window with that number comes; -1 is none.

A script can put things into the text. The tags take the numbers of the command one after the other: `<ITEM>` two of them, the number of a
thing and how many, `<QUEST>`, `<TEXT>` and `<NUM>` one, `<DEC_1>` one in hundredths (0x1400DAB50). The names come from `nier_text.txd`;
which text belongs to a thing says `nier_item.itdll` (records of 64 bytes, the text at +0x0C), for a quest `nier_quest.qstl` (52 bytes, at
+0x04).

## 6. Captions

(Read, unless something else is said. The program has it in `CCaptionText`; the class of that name in the game has the texts and the
pictures too.)

A caption has its own clock, and all sentences count from its beginning (0x1400BA4B0). At the start of a sentence its picture opens, at the
end it closes, and when the time of fading out is over too, the next one is looked at. A script that has asked with `_StartCaption` waits
until the last one has gone; with `_SetCaption` it does not. A talk does not stop the clock, an information window does.

Column 1 is the place (0x1400BA190). Scripts nearly always ask for the third:

| Place | Composition of `ui/tanda/event/event_caption` | What it is |
|---|---|---|
| 1 | `caption_a` for one line, `caption_b` for several | the middle of a black picture |
| 2 | `event` of `ui/tanda/event/event_tile` | below the picture, on a black belt: the subtitles of a scene |
| 3 | `caption_a` with its stroke | as 1, a stroke below the line |
| 4, 5 | `caption_a_w`, `caption_b_w` | as 1 and 3, dark on white |

The player's setting for subtitles (+0x7C of the system save) is asked for the second place only: talks and radio always have their text.
(Read; not built.)

**The board** is what the second place is written on (`EventCaptionBoardWidget`): one belt above and one below the picture. A caption does
not open it. The script does (`_OpenCaptionBoard`, 0x1404510F0), also where nothing is said and the player only shall not act, and without
it nothing can be read. The text has no picture of coming and going: it stands there from the start of its sentence until the time of fading
out is over (0x1400BA190). `_CloseCaptionBoard` closes belts and what is over the whole picture, `_CloseCaptionBoardOnlyBelt` the belts
alone. There is a second pair of belts, wholly black instead of letting a fifth of the picture through, and a note about skipping at the
top.

## 7. Pages about playing

They are information windows with numbers from 2000 on. A script opens one with `_Start2DInfo` and says afterwards with `_SetTutorial` that
it has been there (128 flags at +0x7F0 of the save, 0x1403BE570, read); that the menu lists those pages is inferred. Where a page differs
between pad and keyboard, the script asks `_IsUserOperateWithPad` and takes another number.
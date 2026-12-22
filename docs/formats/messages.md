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
| **radio**: a line at the bottom while the game goes on, usually with a voice | 8 | 3,476 | `CRadioWindow2dItem`, `WindowRadioWidget` | `radio_*.raw` |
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
A and B. The game takes the letter from the script's name when it loads the map (0x14041A6F0, read). The tables name 8,273 of the 8,681
voices that there are; most of the others belong to event scenes.

`talker_name.tnd` has the 104 names of speakers: a number, then the nine languages, as in `nier_text.txd`.

### Talk: 16 columns (0x1400D25B0, read)

| Column | What |
|---|---|
| 0 | number |
| 1 | the number to go on with (inferred), mostly empty |
| 2, 3, 4 | of the whole talk; section 3 |
| 5 | name of the voice |
| 6, 7 | two floats, empty but for one row; 7 is the size of the letters, usually 28 |
| 8, 9 | calls to the script at the start and at the end of the sentence |
| 10 | whether the talk turns the two actors to each other: -1 no, 0 yes, 2 back again; 1 not read |
| 11, 12 | the numbers of two actors, who listens and who speaks |
| 13 | 1: the sentence is left out, unless a flag of the save says otherwise |
| 14 | number of the speaker's name |
| 15 | the text |

### Radio: 12 columns (0x1400C81A0 and those round it, read)

| Column | What |
|---|---|
| 0 | number |
| 1 | the number to go on with |
| 2 | importance, 0 to 4; section 4 |
| 3 | `STREAM`: the sentence is there as long as its voice; `TIME`: for a time |
| 4 | name of the voice |
| 5 | seconds: behind the voice, or in all |
| 6 | always empty |
| 7, 8 | calls to the script at the start and at the end of the sentence |
| 9 | 1: left out, as in a talk |
| 10 | number of the speaker's name |
| 11 | the text |

### Captions: 12 columns

Number, lines (1 to 4), size of the letters, colour, four times (two pairs of start and end), seconds of fading in and out, a flag, the
text. The files of the event scenes have the same columns, their first row the scene's version.

### Tags

A text can have tags in angle brackets (measured over the English files): in talks `<STOP>` 696, `<FONT>` 357, `<PAGE>` 220, `<LIST=n>` 218,
`<NIER>` for the player's name 121, `<WAIT=n>` 119. In the information windows `<ALT=n>` 234 for choices, and names of things that are put
in: `<TEXT>`, `<DEC>`, `<ITEM>`, `<NUM>`, `<QUEST>`, `<WORD>`, `<KEYCONF>`. 1,977 rows call a function of the script, `<CB=name>`, before or
after they are shown.
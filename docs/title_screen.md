# The title screen

What the start-up logos and the main menu do, step by step, read from the PC executable on 2026-12-21. Nothing was run. How sure each
claim is and the naming rules: [README](../README.md#how-to-read-the-notes). Class names are RTTI's; function names are ours.

In C++: `src/game/TitleMenu.h` (the logic), `src/game/InfoWindow.h` (the windows), `src/game/InputManager.h` (the input),
`src/game/GameSaveDataManager.h` (the save, which is only read).

## 1. Who does what

| Part | Class | Where |
|---|---|---|
| The 2D screen: logos, "press any button", menu, difficulty | `TitleMenuRootSequence`, a `MenuSequence` | vtable 0x140c06be0, update 0x1404ef2b0 |
| What it was opened with and what was chosen | `TitleMenuContext` | 0x1404ee680 finds it; filled in by 0x14070ae10 |
| The picture `title` | `TitleMenuBaseWidget` | vtable 0x140c07498 |
| The list `menu_list` with four buttons | `TitleMenuButtonListWidget` | vtable 0x140c07428 |
| One button `menu_btn` | `TitleMenuButtonWidget` | vtable 0x140c073c0 |
| The logos | `LogoBaseWidget` | vtable 0x140c07500 |
| The black picture between the 3D scene and the menu | `CommonFadeWidget` (`ui/tanda/common/filter`) | vtable 0x140bbd210 |
| The windows that ask or tell something | no class name; `WindowInfo2lineWidget` to `7line` for the pictures | object 0x144b24aa0 |
| The 3D scene behind it (level, effects, camera) | `CTitleTask`, `snow::TitleBG` | vtable 0x140baafb8; not read further |

`CTitleTask` has nothing to do with the menu: it loads the level "TITLE" and `effect/TITLE` (0x14042cbf0) and draws them (read).

**A new player sees the menu on plain black.** The sequence puts the black picture up before anything else (`black`, at once), at the
lowest place of the drawing order (0x1404eeb60). It is taken away (`black_close`) only when the system save has flag 8 or 32
(0x1404ef6c0, read), which is also what makes `CTitleTask` choose one of its two scenes (0x14042ce60). That the flags are two of the
endings, and that a lower order is further back, is inferred; the logos would not be visible otherwise.

The step of the game that owns both (0x14070ae10) waits for the 3D scene, opens menu number 0 of the menu manager, which is the title
sequence (0x140085ba0), and reads the choice from the context when the sequence has ended.

**Widgets.** A widget is an instance of one composition of a `.tanda` file plus a parameter document (`ui/widget_param`, type
`WidgetParam`) that gives layers names: `NEW_GAME` number 4 is the layer `off_newgame_02en` inside the layer `off_txtimg`. The code
only knows the names and the numbers. The names the title uses are in section 4.

**A sequence stands still during a transition** (0x1400837c0, read). Every frame the owner asks slot 6 first; while any widget of the
sequence says it is in a transition, the sequence's update is not called: no input, no timer. A widget is in a transition while its
current marker is

| Widget | Markers |
|---|---|
| `title`, `menu_list` | `open`, `close` (0x1404f1cd0, 0x1404f1b40); the list also while one of its buttons is |
| `menu_btn` | `enter` (0x1404f1a10) |
| logos | `in`, `out` (0x1404f1fe0) |
| fade | `black_open` (0x1404495a0) |

**Markers.** A composition's marker has a time and the name of the marker that follows it. When the time of the next marker in the
list is reached, the composition continues at the follower: `open` goes on to `show`, `show` to itself, `close` to `hide`, `enter` to
`select_show`, `select` and `normal` to themselves (measured in the file). Starting a marker (0x14008eb10, 0x1407f1be0, 0x1407f1d50):

- the call can name markers that must not be interrupted; then nothing happens while one of those is the current one;
- the time jumps to the marker, except when it is the current marker already and the call does not force it. The menu can so ask for
  `select` every frame.

Opening a widget (slot 3, 0x140088230) plays `open`, unless it is at `show`; "at once" plays `show`. Closing (slot 4, 0x1400882c0)
plays `close`, unless it is at `hide`; "at once" plays `hide`. The logos do the same with `in` and `out` (0x1404f2180, 0x1404f22c0).

## 2. The states

The state is at +0x40 of the sequence (read: the switch at 0x1404ef5bf). The state names are ours.

| State | Function | What happens |
|---|---|---|
| 0 Logos | 0x1404efab0 | the logos, then state 2 |
| 1 Movie | 0x1404f0620 | an attract movie, then state 2 |
| 2 Press any button | 0x1404f12a0 | waits; 30 seconds without input lead to state 1 |
| 3 Load settings | 0x1404f14a0 | loads or creates the system save |
| 4 Check DLC | 0x1404f00d0 | takes away or gives back the DLC's items in the saves |
| 5 Main menu | 0x1404f1020 | |
| 6 Difficulty | 0x1404f0de0 | |
| 7 Rename | 0x1404f09e0 | asks for new names when saves were made with another script |

The sequence starts (slot 7, 0x1404eeb60) in the state its context asks for: 0 at the first start, 2 or 5 when the player comes back
from the game or from the options. In states 2 and 5 the first update opens `title` (`open`, 2.0 seconds long).

### 2.1 Logos

Each step waits for the transition of the step before it. The seconds count only while the logo is at `show`.

| Step | Shown | Seconds | When |
|---|---|---|---|
| 1 | `warning` | 2 | a platform flag (0x14176f71d) which this build always sets to 0: never on PC |
| 2 | `warning_2` | 2 | only when the language is Japanese |
| 3 | `sqex` | 5 | |
| 4 | `toylogic` | 5 | |
| 5 | `bg` plays `out`, then a wait | 1 | |

`bg` starts with `in` (0x1404f3ab0), plays with force, and lies under all of them. Any button (section 3) sets the timer to 5 seconds,
which ends the current logo a frame later. The last 1 second has its own timer and cannot be skipped. Then the language's layers of
`title` are chosen and `title` opens.

### 2.2 Press any button

`menu_list` shows one text, "press any button", on button 2, which is selected; the other three have no text and are disabled.

- Any button of any pad, key of the keyboard or button of the mouse: one frame later button 2 plays `enter`, sound 120022
  (`gamestart`) is played, and state 3 follows. The pad that was used becomes the player's pad.
- 30 seconds without: `title` closes, the black picture comes back if it was away, and a movie plays: `MOVIE_ATRACT_REPLICANT` first, then
  `MOVIE_ATRACT_GESTALT`, taking turns. Any pad button or Escape ends it. Back in state 2, `title` opens again.

State 3 loads the system save ([formats/save_data.md](formats/save_data.md)), or creates one with default settings when there is none;
an error shows a message and leads back to state 2. When the last save was made in another text language, message 46 asks for new
names (state 7). The main menu then comes in: `menu_list` closes, its texts change while it is hidden, and it opens again.

### 2.3 Main menu

| Button | Text | Decide |
|---|---|---|
| 1 | New Game | `enter`; the list closes, the difficulties come in with *Normal* selected (state 6). While there are save files of the way to ending E, a message (47) instead: no new game for now |
| 2 | Load Game | `enter`; `title` closes; result 1 |
| 3 | Settings | `enter`; `title` closes; result 2 |
| 4 | Quit | a yes/no window (2751). Yes ends the program; No leads back to the menu |

- **Nothing is disabled**: *Load Game* can be chosen without a save (0x1404f3230 enables all four; read).
- The first selection is *Load Game* when any of the save files 1 to 6 is there, else *New Game* (0x1404ef34a).
- While a message is open the menu stands still.
- Decide always plays sound 2. The result is handed over after `title` has closed, and the music stops.
- Cancel: the list turns into "press any button" at once, without closing; sound 7; state 2.

### 2.4 Difficulty

Three buttons: Easy, Normal, Hard; the fourth is empty and disabled.

- Normal and Hard: `enter`, `title` closes, result 0. The difficulty is the button's number (0, 1, 2), stored at 0x1411fdfa8.
- Easy: `enter`, then a yes/no window (2270) that offers the automatic battle mode. No: `title` closes, the
  black picture comes back, result 0. Yes: the options open on top, at the settings of that mode, and the game starts when they are closed.
- Cancel: the main menu's texts at once, with *New Game* selected; sound 7; state 5.

### 2.5 The windows

One object shows every window that asks or tells something, by the number of its text (0x14045f640 opens one, 0x14045f630 gives the
answer: -1, then the number of the choice, 0 for *Yes*). The texts are in [formats/audio_movies_text.md](formats/audio_movies_text.md).

| Step | What happens | Function |
|---|---|---|
| 1 | a frame later the window opens, with its choices but without its text; sound 11 | 0x14045e650 |
| 2 | another frame later the text is there, at once | 0x14045e7d0, 0x140460460 |
| 3 | after 0.25 seconds the choices count: sound 5, and the first one gets its mark | 0x14045fd60 |
| 4 | the player chooses; sound 2 | 0x14045ff10 |
| 5 | in the same frame the choices disappear and the window plays `close`; sound 12 | 0x14045e8d0 |
| 6 | a frame later it is gone: the rest of `close` is never seen | 0x14045e830 |

- **Yes is chosen at first.** The texts mark *No* for that (`<@ALT>`), and the text's reader notes it, but handing the choices to their
  list sets the selection to 0 afterwards (0x140460f10, 0x140082a40).
- **Cancel moves the selection to the second choice**, with sound 5, and the window stays. The texts' `<CANCEL=1>` is read and switched off
  by the same function.
- The choices stand side by side: left and right, on the D-pad, the stick, the arrow keys and the keys for walking. A press goes round
  the end, a held direction stops there (0x1400828f0). Start decides as well (0x140089260).
- A text without choices waits for decide, cancel, Start or a click, and shows a sign for it in the corner (`wait_icon`; 0x14045fe20).
  It closes without a sound of its own, only with number 12.
- **The size**: 2 to 7 lines, by the lines of the text, the choices being one (0x1404606b0). The window of 2 lines has a second place for
  the choices, in its middle, for texts without a title.
- **The pictures**: `info_<n>line` in `ui/tanda/window/info`; into its empty layer `select_yesno_list` goes the composition of that name
  from `ui/tanda/window/select`, and into the layer `mark` of each of its two buttons the ink spot from `ui/tanda/common/decision_mark`.
  A new mark plays `open`, the old one goes at once.

System messages are numbers from 1 to 50 for windows of this kind (table 0x140ba0860): 46 is text 2718, 47 is text 2290.

Not built: titles, several texts in a row, the colours, sounds and icons inside a text, the look of the digital world.

## 3. Input

`InputManager` (0x1400772c0) turns the devices into one record per player; the sequence gets the record of the player's pad.
Each button of the record has three bits: pressed in this frame, held, released in this frame.

| Action | Pad | Keyboard | Mouse |
|---|---|---|---|
| Up | D-pad up, left stick above 0.2 | Up, the key for "forward" (W) | |
| Down | D-pad down, left stick below -0.2 | Down, the key for "back" (S) | |
| Left, right (windows) | D-pad, left stick | Left, Right, the keys for "left" and "right" (A, D) | |
| Decide | see below | Enter | left button on the entry |
| Cancel | see below | Escape | right button |

- **The stick** counts as a direction when its value is beyond 0.2, and only on the axis that is further out. The dead zone, 7849 of
  32767, is taken off an axis only while the other axis is inside its own (0x1407c17e0).
- **Decide and cancel on the pad** depend on a setting at 0x1411fe00e: 1 means A decides and B cancels, 0 the other way round. A new
  system save has 1 (0x1403b3840).
- **The keys for walking** are the player's, from the system save (0x140076e40); W, S, A and D are what a new one has.
- **Repeat** (0x1404eef50): a step when a direction is pressed, the next after 0.2 seconds, then every 0.09 seconds. The six checks
  run in this order and the first that is held wins: D-pad up, D-pad down, stick up, stick down, keys up, keys down.
- **Wrap-around**: yes, in both directions, over the disabled entries.
- **Mouse** (0x140082840): moving it onto an entry selects it.
- A change of the selection plays sound 5.
- **"Any button"** (0x1404eede0) is, for the four pads, the D-pad, the four face buttons, Start, Back, the shoulder buttons, the
  triggers and the stick buttons, but not the sticks; any known key; any of the five mouse buttons.
- **The window must be active**: activating it sets a flag (0x14443e48e) that every reading of the input tests. One setting
  (0x1411fe00c) lets the pad count without it.

The keyboard is a `WH_KEYBOARD` hook on the thread that owns the window (0x1407c4b90, 0x1407c4b00), not `GetAsyncKeyState`. The pads
are `XInputGetState` for four pads (0x1407c0e80), and DirectInput for the ones XInput does not know (0x1407c0870).

## 4. Texts and languages

All menu texts are pictures. `menu_btn` holds three compositions, `on_txtimg`, `off_txtimg` and `enter_txtimg`, and each has one layer
per text and language. Setting a button's text (0x1404f28e0) switches exactly one layer on in each of the three.

| Text number | Widget name | Layers | |
|---|---|---|---|
| 0 | `START` | `on_start`, `off_start` | press any button |
| 1 | `NEW_GAME` | `on_newgame`, ... | |
| 2 | `LOAD_GAME` | `on_loadgame`, ... | |
| 3, 4, 5 | `EASY`, `NORMAL`, `HARD` | `on_easy`, `on_normal`, `on_hard`, ... | |
| 6 | `SETTING` | `on_setting`, ... | |
| 7 | `PROFILE` | `on_switch`, ... | not used on PC |
| 8 | `EXIT` | `on_quit`, ... | |
| 9 | | none | an empty button |

`enter_txtimg` uses the `on_` layers. A third Italian "press any button", `START_2`, is always off.

| Language number | Suffix | Ruby over the logo | Trade mark |
|---|---|---|---|
| 1 Japanese | none | `rubi_01jp` | `mark_r` |
| 2 English, 3 French, 4 German, 5 Italian, 6 Spanish | `_02en`, `_03fr`, `_04de`, `_05it`, `_06es` | none | `mark_tm` |
| 7 Simplified Chinese | `_08cs` | `rubi_08cs` | `mark_tm` |
| 8 Traditional Chinese | `_09ct` | `rubi_09ct` | `mark_tm` |
| 9 Korean | `_10ha` | `rubi_10ha` | `mark_tm` |

The language is the system save's (0x1411fdff4), and before there is one, the language of the Windows user (0x1403b1ab0: the numbers
above, English for every other language).

`txt_all` has the only two real texts. `COPYRIGHT_TXT` is text 30300000 of the text table (0x1404f1c00); the format is in
[formats/audio_movies_text.md](formats/audio_movies_text.md). No code uses `GAMER_TAG_TXT`: on PC the layer stays without a text.

## 5. Sounds

The numbers are in the event names (`param/xon/sound_list`).

| Number | Event | When |
|---|---|---|
| 2 | `se000002_core_sys_decide_02` | decide |
| 5 | `se000005_core_sys_cursor_02` | the selection changed |
| 7 | `se000007_core_sys_cancel` | cancel |
| 11 | `se000011_core_sys_open_info` | a window opens (2.5) |
| 12 | `se000012_core_sys_close_info` | a window closes |
| 120022 | `se120022_core_sys_gamestart` | "press any button" was answered |

The music 130200, 130210, 130220 or 130230 (`na_title_a` to `na_title_d`) starts in states 2, 5 and 6, and only when a setting
(0x1411fe0a1) is on and the system save has one of the flags 1, 2, 4, 32; with flag 8 there is none (0x1404ef4a7, read). What the flags
mean is inferred: the endings seen, 8 being the one that deletes the saves. The usual title music does not come from this class.

## 6. Not established

- What starts the usual title music, and what `snow::TitleBG` does.
- What the system messages 48 to 50 are for.
- Whether the windows look and feel like retail's when it runs: the above was read, not compared.

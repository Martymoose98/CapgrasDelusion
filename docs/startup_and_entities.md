# NieR Replicant and NieR:Automata - start-up, the entity system, and the middleware versions

Read from both games' PC executables on 2026-12-21. Nothing was run. The Automata side comes from a separate study of
that game's code.
How sure each claim is, the exe the addresses belong to and the naming rules: [README](../README.md#how-to-read-the-notes).

Tools used (in `tools/`): `rtti_vtables.py` (vtables, base classes, strings), `middleware_versions.py` (PE, Rich header,
version resource, middleware version strings), `fp_rounding_scan.py` (rounding-mode-dependent instructions; needs
capstone). Companion note: `renderer.md`.

---

## 1. The short version

- **Automata runs the game on the process's main thread**; the message pump lives inside its frame loop
  (`MainUpdateExec`). **Replicant splits them**: the main thread only pumps window messages, the game runs on a thread
  named **"AppGameMain"**, rendering on **"RenderThread"**, Direct3D replay on **"CommandExecuteThread"** (read).
- **Replicant's first line, `_set_controlfp(_RC_DOWN, _MCW_RC)`, changes nothing the game computes.** It sets round
  toward minus infinity on the thread that ends up only pumping messages; no other thread sets a rounding mode, and the
  image converts floats to ints almost only by truncation (section 2).
- **The two entity systems are different generations.** Automata has one: a flat handle table of entities, 226 behaviour
  classes built from an object-id factory table and updated in parallel buckets. Replicant has two: libtp's new
  `tp::fwk::Actor` / `ActorComponent` framework, **used by exactly one actor class**, and Cavia's 2010 `CActor` tree of
  **141 classes**, held in one global array by **ActorMan** and updated serially by a fixed list of named managers inside
  the Cavia task `CGameTask` (section 4).
- **No middleware is shared at the same version.** Both use Wwise and Enlighten but at different generations (Wwise
  2015.1 vs a 2019-era release; Enlighten 3.04 vs a newer build with PPPI); everything else differs outright: CRIWARE +
  mruby 1.1.1 + Intel TBB in Automata, Media Foundation + Lua 5.0.2 + zstd + zlib 1.2.8 + the Concurrency Runtime +
  Dear ImGui 1.73 in Replicant; Steamworks 2016 vs 2017 (section 5).

---

## 2. `_set_controlfp(0x100, 0x300)`

`0x300` is `_MCW_RC` (the rounding-control mask), `0x100` is `_RC_DOWN`: results round toward minus infinity instead of
to nearest. It is the first statement of `WinMain` (0x1400b1310) and the image's only call of `_set_controlfp`
(read: xrefs). On x64 the CRT routes it to the SSE control register (MXCSR); the image's only x87 control-word load is in
`__longjmp_internal` (measured: `fp_rounding_scan.py`, one `fldcw`).

**Where it takes effect.** MXCSR is per thread. `WinMain`'s thread, after `GameApplication::OnInitialize` and the window
creation, only runs the message loop of `tp::fwk::Win32::Application::Run` (0x1407be330). The game thread
"AppGameMain", the render thread, the command-replay threads and the five job workers are started by libtp's thread
start (`StartAddress`, 0x1407b1960), which names the thread and calls the entry without touching MXCSR (read); there is
no other `_set_controlfp`, `_controlfp` or `_control87` call (read). A new Windows thread starts with the default
round-to-nearest - that is Windows behaviour, not something read in this image (inferred).

**What would depend on it anyway** (measured: `fp_rounding_scan.py` over every `.pdata` range):

| | Replicant | Automata (2026 build) |
|---|---|---|
| truncating `cvttss2si` / `cvttsd2si` / `cvttps2dq` | 2,856 in 866 / 151 in 105 / 142 in 54 functions | 2,013 in 836 / 186 in 145 / 143 in 54 |
| mode-dependent `cvtss2si` / `cvtsd2si` | 3 in 1 (`powf`) / 1 in 1 (`__static_scalar_sin`) | 3 in 1 / 1 in 1 |
| mode-dependent `cvtps2dq` | 68 in 7: Enlighten's SIMD code (0x14074a5d0..0x14075a660, the `Geo` range), Wwise's mixer (0x1409975e0), CRT `__sse2_sinf4` | 76 in 13 |
| `ldmxcsr` | 16 in 8 functions, all CRT math or Wwise (`powf`, `fmod`, `fmodf`, `fesetenv`'s helper, ...) | 11 in 5 |

No game code uses the `x + 1.5 * 2^23` rounding trick either (measured: no code reference to the float constants
12582912.0 or 8388608.0; the double 1.5 * 2^52 is referenced only by 4 CRT functions).

**So why is it there?** The binary cannot say. Most likely a leftover from Toylogic's framework or the console code
(inferred). Anyone rebuilding the game should keep it in `WinMain` exactly as it is, and **not** apply it to other
threads - that would change the game's arithmetic, which retail never rounded down. Automata has no such call in
`WinMain`; its only control-word writes are Enlighten's denormal setting.

---

## 3. Start-up and the frame

### 3.1 Side by side

| | Automata | Replicant (read) |
|---|---|---|
| Entry | `WinMain` 0x140763C40 -> the CRT's static initialisers -> the start-up function 0x14075E3E0 | `WinMain` 0x1400b1310 |
| First steps | - | `_set_controlfp`; build strings "Snow", "SteamRelease_D3D11", "jenkins-snow_package_build-1172"; a `GameApplication` (a `tp::fwk::Win32::Application`) built on the stack, with two window-message hooks (`ImguiInputWindowMessageHook`, `SystemImeInputWindowMessageHool` - sic); `timeBeginPeriod(1)` |
| Bring-up | `EspSystemApp::StartupSystem` 0x14075EF30: single-instance event, dev-mount strings, memory system, Steam device, a long init chain (scene state, Direct3D 11, DirectInput, CRI CPK mount, task context, model/game job managers), the FMerge setup worker, graphics, sound, the ordering table, file and object readers, the first GameTask queued | `tp::fwk::Win32::Application::Run` 0x1407be330: app slot 0 `GameApplication::OnInitialize` 0x140069040 (base setup 0x140075060; `tp::fwk::ResourceManager` mounts `data/` with the developer fallback `../build_assets/rom/pc/`; window 1920x1080, mode 3, 60, title), then `CreateMainWindow_maybe` 0x1407bdf80. The base constructor's defaults are 1280x720, 3, 60 (0x1407bdb70) |
| Threads | the game loop runs on the main thread; no render thread; three thread mechanisms (`CWorkerJobPool`, `CJobManager` coroutine tasks, raw task threads) | **AppGameMain** runs the game (entry 0x1407bdb30 -> app slot 2 `GameApplication::GameMain` 0x140067f50); the main thread loops `PeekMessage` / `Translate` / `Dispatch` / `Sleep(0)` until WM_QUIT, then joins it and calls app slot 4 |
| Frame | `MainUpdateExec` 0x14075EAF0: message pump, engine clock clamped to 30-60 Hz, the update passes, the ordering-table render | `GameApplication::RunFrame_maybe` 0x140069200 (below) |
| Shutdown | `MainCleanup`, Wwise term | `GameMain` tail: legacy shutdown (0x140405e60), graphics central, then `timeEndPeriod` in `WinMain` |

**The window** (0x1407bdf80, read): class "WindowClass1", in the middle of the chosen monitor, with a frame but no resizing; one flag
makes it borderless in the largest 16:9 area. **The boot** (app slot 1, 0x140068e80, read) runs on the main thread, before
"AppGameMain" exists: it starts every system, adds the first tasks and then runs the frame phases in a loop, without a
picture, until app slot 3 ends it. `SceneBoot` calls slot 3 (read: 0x14007c8a0) when its three PACKs and 55 resident assets are
there, and adds `SystemTask` (priority 123), `TaskAppRender` (122), `UIDrawTask` (121), `ActorTask` (112) and `UIUpdateTask`
(102). Before it there are only `TaskSound` (120), `TaskResource` (119) and `MainSceneController` (116) (read: 0x14007c710).

**The task manager** (0x14003c2e0, read): a task is created, initialised until it says it is done, then running or paused; the
running ones are sorted by priority, highest first and the newer first among equals. At the end the manager ends the tasks
group by group, with 60 seconds for all of them (0x14003bfd0).

### 3.2 Replicant's frame (`GameApplication::RunFrame_maybe`, 0x140069200, read; Hex-Rays fails on it)

1. marker "RenderLoop"; `tp::fwk::GameLoopTaskManager::SystemUpdate_maybe` 0x14003c2e0 (marker "SystemUpdate");
2. `RunOnBeginFrame` 0x14003c730 -> every `GameLoopTask`'s slot 8;
3. `RunOnPreUpdate` 0x14003c7f0 -> slot 9;
4. `RunFrame_LegacyPreUpdate_maybe` 0x140406210 - the Cavia / snow side: a double-precision game clock
   (0x144374EC0 += delta), four 384-byte controller records (0x144B1C560), "AudioMan.Execute", the frame timer at
   0x14122B110 and other legacy managers;
5. `RunOnUpdate` 0x14003c8b0 -> slot 10; `RunOnPostUpdate` 0x14003c970 -> slot 11; `RunOnDrawUpdate` 0x14003ca30 ->
   slot 12;
6. `RunFrame_LegacyPostDraw_maybe` 0x140405a80;
7. `RunOnEndFrame` 0x14003caf0 -> slot 13; marker "ExecuteCommand".

Each `RunOn*` opens a marker with the phase's name and runs a `std::function<void(GameLoopTask*)>` over every task
through `ForEachTask_maybe` 0x14003c660. The tasks (measured: 17 `GameLoopTask` classes by RTTI): `SystemTask`,
`TaskResource`, `ActorTask`, `TaskAppRender` (the renderer, `renderer.md`), `UIDrawTask`, `MainSceneController`
(a `SceneControllerTask`) and six `SceneTask` scenes (`SceneBoot`, `SceneSaveLoadTest`, `SceneSoundTest`,
`SceneMenuViewer`, `SceneTandaViewer`, `SceneWidgetViewer`).

The Cavia game itself runs as a `CTask` (Cavia's task base, 9 slots; 11 subclasses: `CGameTask`, `CTitleTask`,
`CScriptMan`, `CFadeMan`, `CStaffRollTask`, `CTaskMenu`, `CEffectTestTask`, three viewer tasks and `CUshidaTask`;
measured). **No libtp task runs them**: steps 4 and 6 of the frame above call the list of Cavia tasks (the object at 0x14122B110)
themselves (read). In C++: `src/game/CTask.h`.

- **Step 4** (0x140406210), once the 55 resident assets are there: apply the requests (0x1403F2610), slot 6 of every updated task
  (0x1403F25A0), then slot 7 of every one (0x1403F2870). **Step 6** (0x140405A80): slot 8 of every drawn task (0x1403F2540), then the
  requests again.
- **Order**: two lists, for updating and for drawing, each by a priority of its own; the lowest number first and the older first among
  equals. That is the other way round than libtp's tasks. The game and the title have 3, the four pads 5 (0x14042B570).
- **States**: a task is active or not. A request to start or end it (0x1403F26A0) is done at once or at the next "apply"; slot 3 is the
  start, slot 4 the end, slot 5 asks for the end. A task that was asked to end is not updated or drawn any more. Two counters can hold
  updating and drawing back for some frames.
- `CGameTask`'s slot 6 (0x14070CAA0) calls the function pointer at +0x60. Slot 3 (0x14070C950) sets it to 0x140710980, which calls
  `CGameTask::Update` 0x14070d9b0 (read).

`CGameTask::Update` is the Cavia frame, in this fixed order (read: markers): GameTaskUpdateSystem, GameInfoUpdate,
GameTaskUpdateSystemPost, ActorBg.Execute, BGManager.Update, PathPointMan.Execute, ActorMan.PrepareExecute,
PlayableManager::Update, FootStepPrinter, **ActorMan.Execute**, **BulletMan.Execute**, **DamageMan.Execute**,
**ActorMan::Update**, PlayableManager::LastUpdate, BulletMan.LastUpdate, BgManager::DrawASync, UpdateGameCamera(),
ActionTargetMan.Execute. `CGameTask::Draw` 0x14070cbd0 (slot 8): BgManager::DrawSync, Player::Draw, ActorSky::Draw,
ActorMan::Draw, BulletMan::Draw.

The frame clock (0x140069200, read): the time since the frame before, but never more than 1/30 of a second and never less than 1/60. With
more than 60 pictures a second the game therefore runs faster than it should. The legacy step keeps a double game clock of it, and the
dynamic-resolution code has the same limits (`renderer.md` section 6).

---

## 4. The entity system

### 4.1 Automata

- **Handles**: a flat table `g_EntityList` (0x141029510) of `CEntityInfo`; an `EntityHandle` is a 32-bit value with a
  16-bit slot index in bits 8..23 and an 8+8-bit generation tag; a lookup checks the slot against the table size and the
  tag against the slot's stored handle.
- **Creation**: `CSceneEntitySystem::CreateEntity` 0x745820 / `SpawnEntity` 0x7459B0 by name and object id; one
  factory table (0x140F45690) of 1,145 rows naming 226 behaviour classes.
- **Classes**: model -> object -> behaviour -> application behaviour base (149 virtual slots) -> enemy base and 35
  enemies; player, pod, bullet, NPC, animals under the application base.
- **Update**: five passes (pre-update, update, post-update, a fourth, cloth/model) over sixteen scheduler buckets, each a
  batch on the six-slot model pool - parallel; suppression by object-id class against the STOP words.
- **Logic**: integer state machines in switch statements (189 enemy states, 212 player cases).

### 4.2 Replicant

**Layer 1 - libtp's framework, nearly unused** (measured: `rtti_vtables.py` base chains):

- `tp::fwk::Actor` (13 slots) with `ClassInfoRoot_Dispatch<Actor, const ActorSeed&>` (a class registry that builds an
  actor from an `ActorSeed`), `SafeHandle<Actor, 5120>` (a handle table, 5,120 from the template argument `$0BEAA@` -
  inferred) and `AutoList<Actor>` in its bases; `tp::fwk::ActorComponent` (14 slots) in a per-actor `List`;
  `tp::fwk::ActorMessage`; `tp::fwk::ActorManager` singleton (`GetInstance_maybe` 0x14007c360).
- **One** actor class derives from it: `AreaActor`. **Three** components: `MeshComponent`, `ActionCommandComponent`,
  `GameActionCommandComponent`. One message class: `ActorMessageSample`.
- Driven by `ActorTask` (a `GameLoopTask`), which runs `ActorManager` (read; the names are the markers'). In C++:
  `src/libtp/fwk/Actor.h`, `ActorManager.h`, `src/game/ActorTask.h`.

  | Phase of the frame | Step | Slot of the actor |
  |---|---|---|
  | OnPreUpdate | `Actor::CreateUpdate` 0x14004F440, `Actor::OnPreUpdate` 0x14004FE80 | 2 to 5, then 6 |
  | OnUpdate | `Actor::OnUpdate` 0x140050060 | 7 |
  | | `Actor::OnPreUpdatePosition` 0x140050220 | 8 |
  | | `Actor::OnUpdatePosition` 0x140050400 | 9 |
  | | `Actor::UpdateLocator` 0x140050CB0, on the job threads | - |
  | | `Actor::OnPostUpdatePosition` 0x1400505E0 | 10 |
  | OnPostUpdate | `Actor::OnPostAnimation` 0x1400507C0 | 11 |
  | OnDrawUpdate | `Actor::OnDrawUpdate` 0x1400509A0 | 12 |
  | OnEndFrame | `Actor::DestroyUpdate` 0x14004FDC0 | 0 |

- **Eleven groups** (0x14007C420): default, stage, player, player_gimmick, enemy, enemy_gimmick, bullet, gimmick, demo, dropitem_sync,
  dropitem_not_sync. Each step goes through the active actors group by group. Each actor has its own speed of time (+0x1AC).
- **An actor's life**: slot 2 once; wait for its PACK; slot 3 once; then every frame ask each component whether it is there, and tell those
  that are not to go on; wait for the actor it hangs on; then the change it was asked for: active, inactive or destroyed. Slot 4 comes
  before a change and slot 5 after it. A destroyed actor is deleted at the end of the frame.
- **The handle** is 32 bits: 13 for the place in a table of 5,120 and 19 for a serial number (0x14003F1E0). The next free place behind
  the last one is taken, so a place rests as long as possible. 0x7FFFF is no serial. An object that finds the table full lives on, but
  its handle finds nothing.
- **Nothing was found that makes one**: the factory of `AreaActor` (0x14006A140) stands in its class information, and no other code
  refers to it (measured: cross-references). The four handlers of the message table do nothing (0x14006A2E0, read). So the framework
  runs every frame over empty lists (inferred).

**Layer 2 - Cavia's `CActor` tree, which is the game** (measured unless marked):

- **141 classes** have `CActor` in their base chain. The chain is deep: `CActor` -> `CActorModelBase` ->
  `CActorBodyBase` -> `CActorBody` -> `CActorVehicle` -> `CActorHuman` (and on: `CActorHumanSword`, `CActorKaine`,
  `CActorGretel`, ...), with mix-ins by multiple inheritance: `CListNodeArray<8>`, `CGroundGrid`,
  `CActorMotionChannel<3,2,4>`, `CActorCollisionHandle<32>`, and for scripted enemies `CScriptEnemy` +
  `CScriptCommon<ScriptParamForEnemy>` (e.g. `CActorP32` = `CActorGiant` + `CActorVehicle` + scripts).
  `CActorHuman`'s vtable has **418 slots**.
- **Behaviour** is state objects, not switches: `CStateSubBattle<CActorP32>` and siblings, `SingleState<AiStateEnv>`
  (80 classes) and `SingleState<ActionStateEnv>` (17) in the remaster layer, steering behaviours `CSteeringLook` (18
  subclasses), `CSteeringSeek` (14), `CSteeringStay` (12), `CSteeringWander` (11), `CSteeringAvoid` (10).
- **Identity**: `CHandleMan<CActor, 4096>` (0x1400B1550). A `CHandle` is an index and a serial number, 32 bits each; every actor takes
  one in its constructor (+0xD0, 0x1401189D0) and gives it back in its destructor (0x1400EDAA0). Serials start at 2 and go back to 2; 1
  marks a free place, and 0/0 is what a full table gives. The place that was freed last is taken first (read). In C++:
  `src/game/CHandleMan.h`.
- **Creation** (0x1401495E0, read): `ActorMan` makes an actor from an **object number** (0x14018E750, read at its caller), gives it a
  running number, its position, slot 4, its matrix (slot 199), slot 162, and puts it at the end of its list. The caller then gives it its
  model (0x140155BE0) and calls slot 175; an actor without a model is removed again (0x1401474B0).
- **The object numbers** (0x14018E750, read): 2 to 5 are the companions, 141 to 149 things with a class of their own (a cart, a ship, a
  door, a hatch, lights that move), 161 a model that a script or an event places, 163 to 166 stand-ins for blows, 170 to 190 boxes, floors,
  gears and what else moves by itself. Enemies and people are made elsewhere.
- **The steps of a frame** (read). A model's motion goes on in slot 150 (with 151 and 152 behind it); 154 takes a push from outside as the
  way of this frame; 155 to 157 decide; 158 brings the model and its collision to the actor's place; 9 takes the way against the level and
  204 goes it; 160 draws.
- **Walls and floors for all but the player** (slot 9, 0x1400DC360, read): a ray from the waist along the way and one from 0.25 m above the
  feet; then a sphere, pushed out of walls twice, sideways only, but in every eighth frame alone unless there was a wall lately; then the
  floor below. Within 5 cm it is stood on. A way down of 20 m is a deadly fall, and water is told by a number in the level's collision.
- **The player is not one of ActorMan's.** `snow::PlayableManager` (0x140086870) makes a `snow::ActorPlayable` from a row of
  `player_seed_app.bxon` in `param/xon/player_param` (0x14063BD40): five rows, each with a model for every kind of clothes, the book's model
  and the names of its tables. It has slots 150 to 159 called by itself, in front of the others (0x14063C120, 0x14063D500). Where it stands
  when a map starts comes from the script's table ([script_tables.md](formats/script_tables.md)). In C++: `src/game/PlayableManager.h`,
  `ActorPlayable.h`, `ActorMan.h`, `CActor.h`, `CActorModelBase.h`.
- **Removal** (0x1400E2870, read): slots 163 and 183, a counter at +0x1E8 set to 5, and the list of those to be deleted; while the counter
  is above 0 the actor is skipped everywhere. Or deleted at once (0x14014C120).
- **Storage**: one global manager object, `g_ActorMan` (0x142ca6e00, more than 0x67000 bytes): a linked list of all actors, 1,024
  linked lists by a number of the caller (+0x60048), the list of the removed (+0x66078), and an array of `CActor*` at +0x66090 with the
  count at +0x66990, which the loops below use - room for 288 by the gap (read; capacity inferred). That 0x14014BD90, in front of
  `PrepareExecuteLatter`, fills the array is inferred.
- **Update**: serial loops over that array (read):
  - `ActorMan::PrepareExecute` 0x14014bb70 and 0x14014bc30: slot 152 of the actors that have the byte at +0x14D2 set, and clears it;
  - `ActorMan::Execute` 0x14014b490 skips the player (0x14063c440), dead actors (+0x1E8 > 0) and those that 0x1400E14F0 leaves out
    (inferred: too far from the camera); for active ones (+0x13E4) it calls 0x1400E0260, which runs slot 154 and then 155, 156 and 157.
    **The first of those three that answers false removes the actor**;
  - `ActorMan::Update` 0x14014d890: slot 158, then the push-out of actors against each other (0x140148c50, 0x14014dac0) from the velocity
    at +0x190, unless slot 21 answers true, then slot 159. An actor that hardly moves is stopped, unless slot 75 or 76 answers true.
  Slot 222, which both loops call first, only returns the byte at +0x140B (0x1400EA810); an earlier version of these notes took it for
  the actor's update. Bullets and damage have their own managers (`BulletMan::Execute_maybe` 0x140317640, `DamageMan::Execute_maybe`
  0x140372570). No parallel pass was seen (not checked beyond these functions).

**`CGameTask`, slot by slot** (vtable 0x140CC1698, read). It is the older engine's part of the frame and a `CTask` with a second base,
`NierState`, at +0x50 (vtable 0x140CC1688, which has nothing but its destructor).

| Slot | Function | What it does |
|---|---|---|
| 0 | 0x14070D1C0 | deletes it, and an object that it keeps at +0x38 |
| 1 | 0x14070C8E0 | once: sets up the grid of the actors, below |
| 2 | 0x14003CC50 | nothing: an address that many functions without a body share, exported under two names of Wwise that it is not here |
| 3 | 0x14070C950 | at the start: with the argument 1 it takes 0x140710980 as its step function (+0x60), and clears its records |
| 4 | 0x14070C9F0 | at the end: lets go of the map (0x140710050) and clears the same records |
| 5 | 0x1403F2280 | asks for its end, if it is active; the base's |
| 6 | 0x14070CAA0 | every frame: calls the step function, then updates what is only there at times: the fishing menu, fishing, the garden |
| 7 | 0x14070CB60 | after the update of all tasks: the late part of the last two, then `snow::GameAchievementManager` and `snow::GamePresenceManager` |
| 8 | 0x14070CBD0 | gives the renderer the two layers of the height fog, then hands over what is to be drawn, in this order: the level, the player, the sky, the actors, those of path scenes and of the story's scenes, the bullets, fishing, the garden; at last it waits for the jobs that draw the level and the actors |

The menu is known by the name of its widget, `FishingMenuWidget`, and the two managers by theirs (type information). Fishing (0x144345B00)
is inferred from its use of the menu, the garden (0x1443418C0) from its 3 rows of 5 places, each with a record of 24 bytes.

**The grid of the actors**: 128 x 128 cells of 16 m, from -1,024 to 1,024 m in x and z. `ActorMan` has it at +0x30, for each cell the first
actor, the last and their number, 24 bytes. An actor puts itself at the front of its cell's list (0x1400E0370) and knows its cell (+0x88,
+0x8C) and its neighbours (+0x28, +0x30). Whoever stands outside counts to the cell at the edge. The actors pushing each other apart goes
by it (0x14014DAC0), so that not everybody is compared with everybody (inferred).

**What is neither**: the level. `BgManager` keeps its meshes as plain `StaticMesh` objects, and the main menu's whole scene is made of them
([title_scene.md](title_scene.md)).

### 4.3 The player

How `snow::ActorPlayable` walks, runs and jumps. In C++: `src/game/ActorActionBody.h`, `StateActionMove.h`, `ActorPlayable.h`,
`PlayerSpec.h`. All read, unless it says otherwise; the numbers are the first Nier's.

**One frame** (0x14063C120, 0x14063D500):

1. The stick becomes a direction over the ground, seen by the camera of the frame before (0x1406BCB40, 0x1406A48B0). It counts as fully out
   at nine tenths, and an axis that is out by less than 0.05 counts as let go.
2. The commands of the action go on ([actions.md](formats/actions.md)), then the motions.
3. The state looks at the stick and the button and begins actions (0x1406A1EC0), and the way of the frame is worked out (0x1406742F0).
4. The way is taken against walls and floors (0x14066BE20, 0x14066D0B0), the actor turns and goes.
5. The model follows, then the camera.

**The numbers** are a row of `player_spec_app.bxon` (2,284 bytes, class `RunnerSpecWork`; there are three: `nierB`, `nierY`, `kaine`), with
a record of the same kind for walking, running, dashing, and for each of them while something is carried:

| | Walk | Run | Dash |
|---|---|---|---|
| speed, m/s | 1.2 | 6 | 7.2 |
| stick out by at least | 0.1 | 0.85 | |
| turns, degrees a second | 1,800 | 525 | 450 |
| comes to its speed in | 1/50 s | 1/10 s | 1/80 s |

A jump begins at 16.5 m/s, the second one in the air at 12, gravity is five times the earth's, and nothing falls faster than 60 m/s: 2.8 m
high and two thirds of a second long. A jump may still begin 0.1 s after the edge; the second one not before the first has lasted 0.3 s, but
pressing the button earlier is remembered.

**The states** are classes (`StateActionMove`, `StateActionAttack`, ...; about forty). One of them is on, and it changes at the end of a
frame (0x140599440). Beside it `StateActionGlobal` always goes on, which is in one of nine modes: stand, walk, run, dash, brake, jump,
second jump, fall, land. While the state is `StateActionMove`, the mode plays the motions; other states play their own, and the mode then
only goes on in numbers, so that everything is right when they are over. Each mode asks for the name of its action (`run_f_begin`,
`move_jump`, `stay_highland`; slots 391 to 399), with a prefix for whoever carries something or holds a weapon. Letting the stick go brakes
after 0.075 s; a way down of 0.4 m is no fall yet; from 8 m on it is a deep one, after which the player cannot walk on at once.

**The dash** comes out of a dodge, or by itself after three seconds of running, which is an option of the settings menu and off in a new
save. It begins when a foot is right for it, which the action says (flag 127). After 2.6 s more it is a fast one, with 8.4 m/s and actions
of its own (`dash2_...`). It goes on through a jump, as long as the stick stays out.

**Turning round** (0x1406A34C0, 0x1406AAEE0): whoever runs at 4 m/s or more and throws the stick to the other side, through the middle
within 0.16 s, does not run in an arc. `StateActionRunTurn` plays `run_turn_begin`, a motion that brings the body to a stop and round; the
actor turns in the 8 frames that the action gives (flag 36), 10 for a dash, always to the same side. Such states are chains of actions
(`StateActionSequential`): `..._begin`, `..._exec_01` and so on, `..._end_01`, and flags of the actions lead from one to the next.

**Leaning** (0x1406735C0, 0x14066E9B0): from 60 degrees a second on the model rolls to the inside of a turn, by up to 14 degrees at 300 (30
degrees in a dash, where it also goes 0.2 m to the side). Only the model does; the actor stays upright.

**Speed.** Without a command that says otherwise the speed goes where the actor looks, and the actor turns to where the stick points: that
is why it runs in arcs. While the motion itself carries it (stopping, landing), that comes on top.

**Walls** (0x14066BE20): a sphere of 0.7 m whose middle is 1.08 m above the feet. On the ground, in this order: no step onto a wall's flat
top that is more than 0.1 m up; a ray from the middle along the way; one from 0.38 m above the feet; then the sphere, which is pushed out
twice, sideways only. In the air a wall takes the whole way over the ground, and ceilings are looked for, too. A last ray checks that the
result does not lead through a wall; if it does, there is no way at all.

**Floors** (0x14066D0B0): the nearest one from 0.8 m above the new place to 2.5 m below it. Up to 5 cm under the feet it is stood on, up to
25 cm on the way down a slope, both for a frame of a sixtieth. Whoever hangs just over a floor for five seconds is put on it, and whoever
falls for seven without getting anywhere goes back to the last one.

**Others in the way** (0x140671680, 0x14014E240, 0x140148EF0; `src/game/ActorCrowd.h`): to each other actors are spheres with a weight, 70 for
the player, 200 for a person, 10 to 500 for the rest, and a size: 0.8 m for the player and 0.5 m for a person, so these two stay 1.3 m
apart. Whoever would end inside a heavier one is moved out of it over the ground, and pushes the lighter ones aside, with those that they
run into. If one of them cannot give way the player stops where the two touch; somebody ahead is slid along once, and a second one ends the
way.

**The others among themselves** (0x14014D890, 0x14014DAC0, 0x14014B7A0; `src/game/ActorMovement.h`): people and enemies go their way one after
the other, the 16 nearest to the player first. Each looks for the first one ahead that its new place would be inside of: the player,
wherever that is, then its neighbours in this list, 12 up and 12 down, in the village 6. It goes on beside that one, no further than it
wanted to go, and if somebody is there, too, it stops. Weight does not count here, and nobody is pushed: only the player pushes. After 80
ways in a frame the rest have to wait; the things that scripts place are of a kind (0x100) that takes no turn, or the walkers of a full town
would never get one. These numbers are a table's, a row for each of 19 maps and one for all others
(`actor_movement_param.bxon`). Who is turned aside or stopped hears of it (message 0x3E), and so does whom the player runs into.

Who is in the way at all is up to each: people and enemies have two switches, to be gone round and to go round others, and lose them when
they die or ride. Who walks a path and has somebody else in front goes through everybody for three seconds, but stops for the player
(0x1401EF0C0). The player loses the switches at doors and on ladders, and for 0.13 s after a script has let go.

**Water and sand** (0x14066BE20, its end): a trigger with a number under the player, or closer than half a step, ends in
`StateActionDrawn`: the action `drawn_water` or `drawn_sand`, and the script's own `PlayerDrawnCallback` with the number, which decides what
follows. A fall counts as deadly after 180 m.

**On a ladder** (`StateActionLadder`, 0x140595B80; `src/game/StateActionLadder.h`). Where the ladders are is in
[levels.md](formats/levels.md). Whoever goes towards one, within 45 degrees and close enough, gets on it; from the upper end only on foot,
and in the air it can be caught anywhere. The rungs are half a metre apart, a little more or less so that they come out even, and after each
motion the body is put on its rung. The stick climbs up; down it always slides, although the actions for climbing down are there. The button
for jumping, or the one for evading with the stick up, jumps from rung to rung, and near the upper end over it, with a motion as high as the
rungs that are left. The button for doors lets go. A hit takes the player off. Meanwhile the level is not there for the body, there is
neither fighting nor magic, the weapon is away, and a fight that nobody is near to any more is over at once. The script hears of it as
`PlayerInLadderCallback` and `PlayerOutLadderCallback`; how the camera goes along is up to the script as well.

**The hand at a door** (`StateActionOpenDoor`, 0x140585BD0, read; `src/game/StateActionOpenDoor.h`). The door asks the player for it with
message 0x29, and without them it stays shut: in the air, in a fight's action, on a ladder or while a script leads them. The player first
goes to the place that belongs to the door, a quarter of what is left in each frame: half a metre to the side and 0.89 m before a door with
one leaf, in the middle and 0.92 m before one with two, 1 m for the boy. Only there the motion begins, and the leaf in the same frame.
There are four: with one leaf pulled from either side, with two pulled from the one side and pushed from the other. The motion itself takes
the player through; until then neither the level nor anybody else is there for the body, and nobody can hit it. With two
leaves that comes back at frame 195 or 105, and `_SetDoorMotionShort` ends it at 180 or 120. The walls of a door hang on its leaves and turn
with them. Ours on the way through: the player goes up and down with the ground, which is half a metre lower before some doors than behind
them; retail leaves that to the feet that find the ground (inferred), which are not built.

**What scripts make the player do** (`StateActionEvent`; `src/game/ScriptAction.h`). A script takes the player over with
`_StartUniqueActorScriptMode`; from then on the hands count for nothing, and one action follows the other: stand, turn to an angle or to a
place, walk or run somewhere, play a motion so and so often. Each tells a function of the script when it is done.

- Seeking holds the stick towards the goal and lets it go when the way that is left is the way it takes to stop. The last ten centimetres
  are slid in a tenth of a second. After 20 seconds the player is put there, whatever was in the way.
- Turning plays `stay_rotate_l` or `_r`, from 135 degrees on `stay_turn_l` or `_r`, and scales the turn of the motion to what is needed;
  less than 6 degrees go evenly in a quarter of a second. What the script asks for meanwhile waits, and without anything new the player is
  free after it.
- `_SetPlayerDefaultStatus` ends whatever the player is doing. Its reserved form waits until they stand anyway, forbids everything until
  then, and sends message 215.
- A script can forbid running, jumping, dodging, guarding and attacking one by one (+0x6B75C). `_PlayerMoveEnable` and `_PlayerMoveDisable`
  do the opposite of what they are called; the scripts only use the second, which then does nothing.

**The camera** (`CSnowCamera`, 80 KB of code) follows in this order (0x14064B110 and what it calls; in C++ `src/game/CSnowCamera.h`):

1. A stage of `game_camera_param.bxon` is chosen (0x140655440): a base, and over it twelve sets of four, for standing, walking, running and
   dashing. The numbers go from one stage to the next in a time or by a rate, never at once (`lerp_parameter`, below).
2. The distance: 6 m in every scene (0x14070E8E0) unless a script says otherwise, 0.3 m less while standing. Turning quicker than 60 degrees
   a second pulls the camera up to 1.2 m nearer (0x14064EA90), and looking up brings it down to 1.4 m (0x1406504F0). The field of view is 30
   degrees.
3. The point it looks at: 1.5 m above the player's feet (1.7 m for the others), and further to the shoulder when it looks up by more than 5
   degrees. It follows with a lag, up and down more slowly than to the sides, and stays no further behind than the stage allows
   (0x140654290).
4. The angles (0x140658900). The stick turns by 90 degrees a second (the default setting) and takes a moment to get going and to stop. The
   mouse's counts are smoothed, more so when it is slow (0x140646F00). Whoever walks for two and a half seconds with the camera more than 60
   degrees off, and does not touch it, gets it swung round behind (0x14064C4D0): up to 32 degrees a second, until 10 degrees are left.
   Between 55 degrees up and 75 down.
5. The walls (0x1403426F0): the point is pushed off them, and the eye comes to the near side of whatever is between the two. When the way is
   free again it goes back slowly.

**Looking at somebody** (0x14064F630 and what it calls; `src/game/CameraLook.h`, `CSnowCameraLooks.cpp`). The camera behind the player can
turn to five things by itself, a higher number goes before the lower ones: whoever has just struck the player (0), whom the player has locked
on to (2), what a script names (4), and two more. How it does that is a row of `game_camera_param.bxon`, by name: 28 rows of 260 bytes. Only
the lock-on is built, with the row `lock_on`:

- The target need not be in the middle: near by, up to 2 m, it may stay 30 degrees to the side, from 7 m on a degree and a half. The camera
  looks further down than straight at it, by 15 degrees near by and by nothing from 20 m on, between 30 up and 30 down. It comes up to 0.3 m
  nearer.
- It turns by 90 to 360 degrees a second, by how much is left, but slowly when the target is behind, and not at all when it is straight above
  or below. An option of the game multiplies that by 0.1 to 2.
- The stick turns the camera no more as long as that goes on, and scripts cannot put it behind the player.
- It ends when the player lets go, and lets go itself when the camera is not one that can do this.

`lerp_parameter` holds two ways of going to a target: `CDampNo` takes a share of what is left in each sixtieth of a second, `CAtanNoSec`
goes along an arcus tangent in a given time and hands over to the first one near the end. The distance, the field of view and the point are
stacks of such values, the lower ones for the scene and the scripts, the upper ones for what the player does.

**Which camera** (`src/game/LevelCameras.h`, `CCamera.h`). Every map has a table of camera rows ([level_cameras.md](formats/level_cameras.md)).
`_ChangeCameraStatus` takes one: it sets distance, view and height of the camera behind the player and how far the hands may turn it, or
puts a `CFixPositionCamera` somewhere, which looks along a direction or at the player. `_ChangeCamera` changes between the two. The way from
one camera to the next (0x140343D80) goes by what both look at, their angles and their distances; the other kind goes from where the picture
was, evenly in place, yaw and pitch.

*Measured*: 2,100 single steps of the player (speed, turn, rise, walls, floor, lean) with random states on three levels, in the game's own
code in an emulator and here: no difference beyond the last digit. And both cameras, retail's in an emulator and the one here, behind the
same player on the same levels: 3,000 frames of standing, walking, turning by stick and by mouse agree to a hundredth of a millimetre, near
walls to a fifth of one; with rows of a map in between, too, but for a pitch limit that follows another one, which retail heeds a frame
later. 800 random groups of up to 20 actors round the player push each other as in the game's code, to the last bit, and the two ways between
cameras agree in 60 random cases. So do 180 lists of up to 40 people that go their way at once, 2,487 in all, a quarter of them in
somebody's way. The lock-on, too, is *measured*:
twelve walks of 600 frames with two targets that move, change, are let go and lie up to 16 m away, by stick, by mouse, with commands of actions and rows of scripts between them, and no
difference above 0.0007 m, the most that any of the numbers has. Its rows for a map seen from above and for two large enemies are not built, and not tried. Not built: making room for a group of enemies, the rails, and the cameras that look
at an enemy.

### 4.4 What differs, in one table

| | Automata | Replicant |
|---|---|---|
| Model | one system | two: libtp actors (1 class in use) over Cavia `CActor` (141 classes) |
| Identity | generation-tagged handles in one flat table | `CHandle`: index and serial number, 32 bits each, 4,096 places; libtp's `SafeHandle` has 13 + 19 bits and 5,120 places |
| Creation | object-id factory table, 226 classes | `CActor`: from an object number (0x14018E750); libtp: class-info registry with `ActorSeed`, of which no use was found |
| Class shape | 3-4 levels, 149-slot base | 6+ levels plus mix-ins, 418-slot vtables |
| Behaviour | integer state switches in the class | one class per state, steering objects |
| Update | 5 passes x 16 buckets, parallel | named managers in a fixed serial order inside `CGameTask::Update` |
| Driven from | the main-thread frame loop | the AppGameMain thread: libtp task phases, with the Cavia task inside |

---

## 5. Middleware versions - are they the same as Automata's?

Measured with `middleware_versions.py` and `rtti_vtables.py` on both images (Automata: the 2026 build; the 2021
build gives the same middleware strings), plus the earlier data census for the bank formats.

| | Automata | Replicant | Same? |
|---|---|---|---|
| Wwise | 2015.1 line, bank format 113 | bank format 134 (`engine_comparison.md`; a 2019-era release by community tables - inferred); its exported API includes `SetBusDevice`, `GetDeviceSpatialAudioSupport`, `RegisterAudioDeviceStatusCallback` (strings), calls from the device-and-spatial-audio era of Wwise; Automata's images carry no Wwise API names to compare (measured: 0 in both builds) | **no** (by bank format) |
| Enlighten | **3.04.r.48394** (37 source-path strings `enlightensdk-3.04.r.48394`) | no version string; source tree `libtp\third_party\enlightensdk`; has the **PPPI** module (`enlightenpppi\pppimanager.cpp`, 37 strings) and `SystemDataBlock` / the precompute loader that Automata lacks; Automata has `Dx11TextureUpdater` and `TbbThreadGroup`, Replicant has `IGpuTextureUpdater` and `AsyncTaskThreadGroup` (RTTI: 40 vs 38 `Enlighten`/`Geo` classes, 7 only in Replicant, 5 only in Automata) | **no** - Replicant's is a later release (inferred from the modules) |
| Scripting | **mruby 1.1.1** (2014-11-19) | **Lua 5.0.2** (2004), stock double numbers (its `"%.14g"` number format is in the image twice; measured), plus Cavia's `tagscript` | different libraries |
| Threads / tasks | Intel **TBB** (4.0; `TBB: VERSION` strings, `tbbmalloc.dll`) | Microsoft **Concurrency Runtime** (77 `Concurrency` names), no TBB runtime strings | different |
| Archives / compression | CRI File System 2.73.00, CRI LLDECOMP3 0.90.04 (CPK) | **zstd**, probably **1.3.8** (its error-string table has the 1.3-era codes - `Operation on NULL destination buffer`, the seekable-format I/O error - and not 1.4's `Destination buffer is wrong`; a lone "1.3.8" string sits in `.data` at 0x14152be18; inferred) and zlib **inflate 1.2.8** (measured string) | different |
| Sound engine besides Wwise | CRI Atom 2.11.00 / AtomEx 2.11.04 (linked, silent) | none | - |
| Movies | CRI Mana 2.09.00 / CRI Movie 4.06.00 (Sofdec, builds of June 2016) | Media Foundation (`MFPlat.dll`, `MFReadWrite.dll`) | different |
| Steamworks | `steam_api64.dll` **3.75.32.7** (built 2016-12-20); SteamController005, SteamUtils008, UGC 009, UnifiedMessages 001 | `steam_api64.dll` **4.28.51.7** (built 2017-12-15); SteamController006, SteamUtils009, UGC 010, ParentalSettings 001 | **no** (one SDK year apart) |
| Input | DirectInput 8 + **XInput 1.4** | DirectInput 8 + **XInput 9.1.0** | DirectInput yes, XInput no |
| Graphics API | Direct3D 11 | Direct3D 11 + `D3DCOMPILER_47.dll` (87 "Microsoft (R) HLSL Shader Compiler 10" stamps in embedded shaders) | API yes |
| Debug UI | none | **Dear ImGui 1.73** | - |
| IME | `Hw::Ime` (11 classes) | the same 11 `Hw::Ime` names (`engine_comparison.md`) | the one shared component |
| Compiler / linker | linker 14.16 (Visual Studio 2017 15.9); Rich builds 23026 .. 61219 | linker 14.16; Rich builds 24215 .. 41118 (incl. 27045) | same toolset generation, different builds |

**XInput 9.1.0 is not older than 1.4.** Both are the copies built into Windows: `xinput9_1_0.dll` since Vista,
`xinput1_4.dll` since Windows 8 (the numbered 1.1-1.3 came with the DirectX redistributable). The Windows SDK's
`xinput.h` picks the DLL from the target OS macro - Windows 8 or later gives 1.4, anything earlier gives 9.1.0 - so
Replicant was built against a pre-Windows-8 baseline (inferred; both PE headers say OS version 6.0, measured). It costs
nothing: Replicant imports `XInputGetState` and `XInputSetState` by name from 9.1.0, Automata imports ordinals 2 and 3
from 1.4, which are the same two functions (measured: both import tables and the system DLLs' export tables). Neither
game uses battery, keystroke or audio-device calls. A side effect on Automata's side: a static `xinput1_4.dll` import
means the 2021 and 2026 builds cannot start on Windows 7 (inferred from where the DLL ships).

**Answer: none of the shared middleware is at the same version.** The overlap is Wwise and Enlighten by product, at
different generations; Direct3D 11, DirectInput 8 and the Visual Studio 2017 toolset; and `Hw::Ime`.

---

## 6. Not established yet

- `tp::fwk::ActorLocator`: how an actor's place follows the one it hangs on (0x140050CB0, 0x1400408C0).
- Who holds a `CTask` back through the number at +0x2C, and who calls its slot 2.
- Replicant's frame pacing: how long it sleeps at the end of a frame.
- Replicant's exact Wwise and Enlighten version numbers (no version string in the image; a code-level match against SDK
  releases would settle them).
- What `RunFrame_LegacyPreUpdate_maybe` / `PostDraw_maybe` own besides the clock, pads and audio.

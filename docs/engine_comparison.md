# NieR Replicant ver.1.22474487139 and NieR:Automata - two engines compared

Read from both games' PC executables and data on 2026-12-03. The Automata side comes from a separate study of that
game's code.
How sure each claim is, the exe the addresses belong to and the naming rules: [README](../README.md#how-to-read-the-notes).

| | Replicant | Automata |
|---|---|---|
| Image | `NieR Replicant ver.1.22474487139.exe`, linked 2021-06-02 08:06 UTC, build string `jenkins-snow_package_build-1172` | `NieRAutomata.exe` v1.02 (2021), linked 2021-06-23 21:34 UTC |
| Developer | Toylogic (remaster of Cavia's 2010 NieR Gestalt / Replicant) | PlatinumGames |
| Engine | **libtp** - namespace `tp::`, source tree `program\libtp\...` (measured: the Enlighten assert paths `d:\jenkins-snow\workspace\snow_package_build\program\libtp\third_party\enlightensdk\...`) | PlatinumGames' in-house engine - namespaces `Hw`, `hap`, `app`, `lib`, `sys`, `Fw` |
| Game project | **snow** (namespace `snow::`, data folder `snow/`, `C:/work/snow/main/design/...` paths left inside KPK files) | `PRJ_028` (`D:\project\PRJ_028\p2\...\PRJ_028_gdk.pdb`), export tree `Automata_Durango_export` |
| `.text` | 11.2 MB (0xAB66BE), 43,031 functions (measured, IDA) | 12.6 MB (0xC1A000), 33,538 functions |
| RTTI type names | 5,510 (measured, `rtti_names.py` over the image) | 2,654 (measured, same script) |

---

## The short version

**They are two different engines from two different studios, and they share middleware, not code.** Automata runs on
PlatinumGames' engine; Replicant ver.1.22 runs on Toylogic's libtp, with the 2010 Cavia game code carried over on
top of it. Of 5,510 and 2,654 RTTI type names, 82 occur in both images (measured): 64 are middleware and runtime
(Enlighten 35, its `Geo` layer 5, the C++ library 11, COM and Text Services Framework interfaces 9, Wwise's `AK` 2, the
Concurrency Runtime 2), 7 are short names that collide by chance in unrelated namespaces, and 11 are the one real
exception: `Hw::Ime`, eleven classes with exactly the same names in both games. `Hw` is the PlatinumGames library namespace, so Replicant's PC
version carries one PlatinumGames component, the text-input (IME) layer, probably supplied by Square Enix or shared
between the two PC ports (inferred).

**Replicant is layered in a way Automata is not.** Underneath is a modern engine built around 2019-2021: an abstract,
Direct3D 12-shaped render interface (`tp::rhi`), a deferred renderer made of render passes (`tp::rs`), a component
actor framework (`tp::fwk::Actor`, `ActorComponent`), zstd-compressed resource packs and typed binary documents
(BXON). On top sits the original game's code and data, still in Cavia-era formats (`KPK` packages, `CMF` motions,
`cgl` collision and effect emitters, Lua 5.0.2) and a remaster layer (`snow::`) written in the new framework's
idiom. Of the game's 107,735 PACK entries (assets and files), 8,974 are still raw older formats inside libtp
containers, not counting precompiled shaders and Enlighten data (measured, the census in `formats/asset_catalogue.md`).

**Automata is one engine generation, consistent from top to bottom**: one simulation tick per
presented frame with a clock clamped to 30-60 Hz, memory budgets fixed at start-up, a forward+ renderer fed by a sorted
command table, and a gameplay layer of integer state machines in switch statements, joined by names hashed at run time
and fed by text-heavy data (hap documents, CSV tables, motion sequence files).

---

## Side by side

| Area | Automata (PlatinumGames) | Replicant (Toylogic libtp + Cavia code) |
|---|---|---|
| Graphics API | Direct3D 11 (`d3d11.dll`, `dxgi.dll`; `Hw::cGraphicDeviceDx11`) | Direct3D 11 (`d3d11.dll`, `D3DCOMPILER_47.dll`) behind **`tp::rhi`**, an interface shaped like D3D12/Vulkan: `IDevice`, `ICommandList`, `ICommandQueue`, `IFence`, `IPipelineState`, `IDescriptorSet` + `DescriptorSetLayout`, `IIndirectCommand`, `DrawLump` (measured, RTTI). The D3D11 back end implements that interface |
| Renderer | **Forward+**, every pass and draw registered in a sorted ordering table | **Deferred**: `PassGBuffer`, `PassPreZ`, `PassLighting`, `PassGroupLighting`, `PassPseudoLightAccumBuffer`, compute passes for SSAO, SSR and linear depth, `PassVolumeFog`, `PassFurBlur`, `PassDOF`, `PassOETF`, `PassGlitchNoise` and 40 more `tp::rs` classes; `RenderPassSequence`, `GroupRenderPass` (measured, RTTI). **Dynamic resolution** (`DynamicResolutionController` with frame-time error evaluators) - Automata has none |
| Global illumination | Enlighten 3.04 | Enlighten, wrapped as `tp::gi` (`GiManager`, `ResEnlightenSystem`, `ResEnlightenProbe`, `...Albedo`, `...LightmapUV`); its data ships as `.system_sse`, `.ps_sse`, `.uvlmap`, `.albedo` files (measured, census). Version string not found |
| Threads | "three mechanisms, none of them a job queue" | Named threads `RenderThread`, `UIThread`, `InputThread`, `SaveLoadThread`, `CommandExecuteThread`, `CommandDeferredThread`, `EnlUpdateThread`, `AK::IOThread`, and **five job workers** `jobWorker1`-`jobWorker5` (measured, strings); effects update and draw on the render thread (`EffectUpdateOnRenderThread`, `EffectDrawGBufferOnRenderThread`); the Microsoft Concurrency Runtime is linked (70 `Concurrency::` classes). How work is split between them is not read yet |
| Task / frame layer | Intel TBB 4.0, the engine's own update loop | `tp::fwk::GameLoopTask` / `GameLoopTaskManager`, `SceneTask`, `JobWorker`, `MainSceneController` (measured, RTTI). Frame clock not read |
| Gameplay objects | Behaviour classes (`Behavior*`, `Em*`, `Pl*`, `Ba*`, `Bg*` prefixes) as **integer state machines in switch statements**, objects of 96-211 KB | **State classes**: one class per state (`CStateBattleAttack_MMS`, `StateActionKaineAngry`, `StateMermaid2GMDown`, `actor_state::StateFlyMove`, `bullet_state::StateHoming`, ...), steering behaviours (`CSteeringFind`, `CSteeringStay_DupKaine`), actors on `tp::fwk::Actor` + `ActorComponent` + `ActorManager` + `ActorMessage` (measured, RTTI; the dispatch itself is not read) |
| Scripting | **mruby** for hap (`MRUBY_*` strings) | **Lua 5.0.2** (`$Lua: Lua 5.0.2 Copyright (C) 1994-2004 Tecgraf, PUC-Rio $`), a `tagscript::Machine`, `snow::command::*` commands, `ActionCommandParam` (`.bact`) documents and XML `xon:Document` event scripts (`.act`) (measured: strings, census). Which data the Lua VM runs is not established |
| Data documents | BXM (binary XML), CSV tables, hap documents | **BXON / XON**: typed binary documents with self-relative pointers; 92 document types, from `WeaponSpecPackage` to `ExEnvironmentSettings` (measured, census). The same documents exist as XML (`<xon:Document ...>` in `.act` files), which suggests an XML authoring format compiled to BXON (inferred) |
| Packaging | CRI **CPK** archives (`data000.cpk` ...), loose files override them; DAT/DTT pairs inside | **zstd** archives indexed by `info.arc` (a BXON `tpArchiveFileParam`): 6 archives, 19,162 files hashed with FNV-1; `common.arc` loaded whole at boot, the rest on demand or streamed (measured, `replicant_arc.py stats`). Loose files only when there is no `info.arc` at all, and then for every file (read) |
| Asset container | DAT (logic/data) and DTT (textures/models) | **PACK v4**: imports (other PACKs), assets (`.xap`), files; a header part kept in memory and a data part for GPU data (measured) |
| Textures | WTA (headers) + WTP (DDS payloads) | `.rtex` files: a `tpGxTexHead` document + raw mips in the PACK data part; BC1/3/5 dominate, some BC6H/BC7 (measured: 18,220 textures) |
| Models | WMB3/WMB4 | `.rmesh` files: a `tpGxMeshHead` document (bounds, skeleton, buffers) + vertex/index data; LODs as `lod1/2/3.rmesh`; materials are separate PACKs importing a master material (`material/master/master_rs_mlayer0`) and a texture PACK (measured) |
| Animation | MOT motions, `Animation::Motion` classes | Both generations: Cavia `CMF` motions in `KPK` packages (`.cmfl`) and libtp `tp::mot` (`ResMotionPack`, `ResSkeleton`, `ResCJF` / `CjfBinder`, physics bones `ResPBC` / `ResPBS`, `ResCutAnim`, UV and material pattern animation) (measured) |
| Collision / physics | the engine's own collision and cloth | `cgl::collision` (`CollisionManager`, `CgoData`, segment/sphere/capsule/box intersectors) with `.cgol` data in KPK packages - Cavia-era (inferred from the `cgl` name and format); physics bones in `tp::mot` |
| Effects | `Effect::*`, EST files | Two systems: Cavia emitters (`cgl::CEmtManager`, `CEmtModelPlayer`, `.emt`/`.emtl` files, magic `EVMT`) and libtp `tp::eft` / `tp::effect_lib` (`.efd`, `tpEffectResourceInfo`) |
| UI | `UI::*`, `U*` classes (257 of the global names), UID/MCD/FTB files | **Tanda** (`tp::tanda`: `SpriteNode`, `TextNode`, `ShapeNode`, `CompositionNode`, SDF fonts `ResFontSdf`) drawn through `tp::fwk::tanda::DrawCommandCache`; widgets as `WidgetParam` documents (414) and `*Widget` classes (measured) |
| Text | MCD / BXM tables | `TextID`-style ids (`xp::TextID`), language captions as tab-separated `.cap` files per language (cs, ct, de, en, es, fr, it, ja, kr), `snow/text/*_all` packs (measured) |
| Audio | **two** sound engines linked: Wwise (played through) and CRI Atom; bank format **113** (measured, `Init.bnk`) | Wwise only, in `AKPK` file packages (`info.pck`, `media.pck`, `stream.pck`, `stream2.pck`); bank format **134** (measured, `info.pck`); `tp::sound::SoundManager` |
| Movies | CRI Sofdec **USM** (`data\movie\*.usm`), CRI decoders | **ASF / WMV** wrapped in a 24-byte `MARC` header (`data\movie\*.arc`), played through **Media Foundation** (`MFReadWrite.dll`, `tp::movie::MovieReaderWin`, `CMFByteStream`) (measured) |
| Input | DirectInput 8 + XInput 1.4 | DirectInput 8 + XInput 9.1.0, `tp::hid`, IME through `Hw::Ime` + `IMM32.dll` |
| Platform | Steamworks (`steam_api64.dll`) | Steamworks, `tp::achievement`, `tp::presence`, `tp::commerce`, `tp::dlc`, `tp::storage`, `tp::user` |
| Compression | CRI layla (CPK) | zstd everywhere (`tp::res::DecompressZstd`), 16-byte aligned frames |

---

## What is the same

1. **Wwise for sound, at different SDK generations.** Both games play through Audiokinetic Wwise, but the bank formats
   differ - 113 in Automata, 134 in Replicant (measured). Community tables (wwiser) put 134 at Wwise 2019.2. Automata's
   code is from the Wwise 2015.1 line. Bank parsing written for one game does not read the other's banks
   unchanged.
2. **Enlighten for global illumination.** Both link Geomerics Enlighten (39 and 41 `Enlighten::` classes). Automata's
   copy is 3.04 (path string). Replicant wraps it in `tp::gi` and streams precomputed systems and probe sets per level.
3. **Direct3D 11 on PC, Steamworks, DirectInput + XInput.** Same platform base. Replicant's D3D11 sits behind an
   explicit-API interface, so its renderer is written as if for D3D12; Automata talks to D3D11 through `Hw` directly.
4. **`Hw::Ime`.** Identical class names (`cTextService`, `cComposition`, `cCandidateLists`, `cEditText`, the edit
   sessions ...) in both images (measured). The one piece of shared non-middleware code.
5. **Name hashing.** Both games join content by hashed names at run time: Automata and Replicant
   (FNV-1 over the full path for every file in `info.arc` and every PACK entry; measured, `replicant_fmt.fnv1_32`
   reproduces the shipped hashes).
6. **Wwise's API exported from the exe.** Both images export the Wwise `AK::SoundEngine` / `StreamMgr` / `MemoryMgr`
   entry points by name (Replicant: 329 exports, all Wwise or the GPU-preference flags).

## What is different, and why it matters

### 1. Loading: CPK + loose files against zstd PACKs + a hashed index

Automata mounts CRI CPK archives and lets a loose file under `data\` win over the archived one.
Replicant has one index, `info.arc`, a BXON document listing six archives and 19,162 files sorted by FNV-1 hash; the
engine binary-searches it (read: `sub_1408ED1F0` loads `info.arc` and an optional `directory.arc`, checks the BXON type id `0x276C7934` and version 3 in `sub_14086F4C0`, and opens each archive by its
load kind). Load kinds: `common.arc` is read and decompressed **whole** at boot (11,779 small files - materials,
emitters, params), `lang*`, `param`, `init` are **on demand**, `stream.arc` is **streamed**. Every file is a PACK, every
PACK one zstd frame (or a slice of the decompressed `common.arc`). See `formats/archives.md`.

### 2. Data: text-heavy documents against typed binary documents

Automata's content arrives as BXM, CSV and hap documents that nothing validates at run time. Replicant's arrives as
**BXON**: a 20-byte header (magic, version 3, a type id, the type name, the payload) and a payload whose pointers are offsets relative to the field holding them, padded with `&`
and `@` bytes. The engine checks the type id before use (read: `sub_14086F4C0` for `tpArchiveFileParam`,
`sub_140892D20` for `tpGxTexHead` with id `0x2EA74106`). The type ids are not hashes of the type names (measured:
CRC-32, FNV-1/1a and xxHash32 of the names all miss), so they are probably layout or schema hashes (inferred) -
which would make a stale document fail loudly instead of being misread.

### 3. Rendering: forward+ with an ordering table against deferred passes over an explicit API

Automata's renderer is forward+, every draw a callback in a sorted ordering table. Replicant's is a deferred G-buffer
renderer assembled from pass objects (`tp::rs::Pass*`, each with an initializer for its PSOs) and run as a `RenderPassSequence`, with compute passes for
SSAO, SSR and linear depth and **dynamic resolution** driven by frame-time error. Materials are data: a material PACK
imports a master material (`material/master/master_rs_mlayer0`), the textures, and `system/graphic/gx_resident`;
shaders ship precompiled as 33,366 `TPSB` `.shbin` blobs, most named by a 32-bit number (measured).

### 4. Gameplay code: switch-based state machines against state classes

Automata's enemies and player are integer state machines in switch statements. Replicant's game layer names its states as classes - hundreds of `CState*` / `State*` types, bullet and actor motion states, steering
behaviours - on top of a component actor framework (measured, RTTI). The remaster layer (`snow::`) uses the same
pattern for new content (`StateMermaid1TentacleIdle`, `AutoBattle_GuardAvoid`, `DuplicateKaineParamPackage`).
How states are entered and dispatched has not been read.

### 5. Two generations in one game

The legacy layer is visible in names and data: `cgl` (collision, frame heap, effect emitters), `CFuncThread`,
Cavia-era file formats (`KPK` packages holding `.mdvl`, `.cmpl`, `.cgol`, `.pak`, even `.ps3l`; `CMF` motions;
`EVMT` emitters; `CPF` paths; `MTMI` timing; `CTF` files), a `MOVIE_ATRACT_GESTALT` string, and `old_resource/` and
`conv_resource/` data folders (1,487 + 128 files; measured). libtp wraps every one of those files in a PACK with an
empty `tpXonAssetHeader`, so the new loader handles them while the old code reads their contents. Automata has
nothing comparable: its data and code are one generation.

### 6. Audio and video middleware

Automata links CRIWARE for CPK, USM movies and a second sound engine (CRI Atom) that it does not play through.
Replicant has no CRI at all: zstd for packing, Windows Media Foundation for movies (ASF/WMV in `MARC` wrappers), Wwise
only for sound.

---

## Not established yet

- Replicant's frame clock (fixed or variable step, its clamp) and how the job workers are fed.
- Which content the Lua 5.0.2 VM and `tagscript::Machine` run, and how `.act` XML relates to the BXON documents.
- The meaning of most `tpGxMeshHead` tables beyond bounds, buffers, skeleton and the material count
  (`formats/meshes_materials.md`).
- The BXON type-id function.
- What the original's makers used the folder of single files for; the game reads it only when there is no `info.arc`
  (`formats/archives.md`).

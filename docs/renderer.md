# NieR Replicant ver.1.22474487139 - the renderer (libtp `tp::rhi` + `tp::rs`)

Read from the PC version's code from 2026-12-21 on. The game itself was not run; section 11 measures our program.
How sure each claim is, the exe the addresses belong to and the naming rules: [README](../README.md#how-to-read-the-notes).

Tools (in `tools/`):

- `rtti_vtables.py <exe> <vtables.tsv> [strings.tsv]` - every RTTI vtable with its slots and base classes, and every
  printable string. On this image: **4,449 complete object locators, 4,449 vtables, 122,375 strings** (measured).
- `rtti_names.py` - the RTTI type names.

Hex-Rays fails on several of the biggest functions (`TaskAppRender::OnInitialize_maybe`, `tp::rs::System::Initialize`,
`SceneTraverse`, every `Pass*::Execute` that builds draw lumps); those were read from the disassembly.

---

## 1. The short version

- **Three threads carry a frame.** The game loop's `TaskAppRender` task (on the "AppGameMain" thread; the process main thread only pumps window messages) kicks a **RenderThread**, which
  runs `tp::rs::System::Render`: culling, per-frame constants, then every render pass **records** its own
  `tp::rhi::CommandList` - in parallel jobs - and the lists are submitted in a fixed order. A third thread,
  **CommandExecuteThread**, replays the recorded lists onto Direct3D 11's immediate context (read).
- **The frame is 21 submission entries** (17 pass groups, 3 async-compute groups among them, 1 empty state-transition
  pass, 3 stand-alone passes) holding **39 pass objects of 38 classes** (read: `tp::rs::System::CreatePasses`
  0x1407eb1c0). Order: clear and pre-Z, G-buffer, decals, linear depth, SSAO/SSR in compute, shadows, tiled group
  lighting, deferred lighting + fog + DOF, distortion, transparent, effects, post, UI, OETF (section 3).
- **`tp::rhi` is a D3D12-shaped API recorded as closures and replayed on D3D11.** A command list is a bump-allocated
  linked list of `{replay function, data}` nodes (read: `tp::rhi::CommandList::BeginEvent` 0x14079cae0). There is one
  queue: graphics and compute submissions go to the same `tp::rhi::CommandQueue`, fences and waits become no-ops on the
  execute thread, and resource-state transitions compile to an empty function (read, section 4).
- **Pipeline states are decomposed** into D3D11 state objects and set lazily before each draw by
  `tp::rhi::StateCache::FlushGraphicsState` 0x1407a7730 (read). Big frames (>= 2,000 commands) are split: part is
  recorded on a deferred context by a **CommandDeferredThread** and executed with `ExecuteCommandList` (read).
- **Dynamic resolution measures GPU frame time** (two GPU timestamps a frame) against a 30-60 fps target. One frame
  over budget drops the scale to its minimum at once; under budget it climbs back by 0.5 / target-fps a frame. The
  resolution scale is `min + (max - min) * scale`, with min 0.75 and max 1.0 by default (read, section 6).
- **Materials choose passes by flags, shaders by pass program.** Seven `MaterialPSOInitializer` classes decide, per
  material, whether it joins Pre-Z, G-buffer, shadow, dual-paraboloid shadow, transparent or the two distortion passes
  (blend mode, cast-shadow, distortion bytes) and fill a PSO desc whose VS/PS come from the material's pass program
  (`tp::gx::ResShader::GetShader` turns the `.shbin` bytes into a `tp::rhi::Shader` on first use) (read, section 7).

---

## 2. The frame - who drives it

### 2.1 Threads

| Thread | Function | What it does |
|---|---|---|
| AppGameMain (game loop) | `TaskAppRender::OnBeginFrame` 0x140080e60 | marker "TaskAppRender.OnBeginFrame"; prepares effects; if the render thread exists: System vtable slot 3, then sets the kick flag (worker +0x338) and wakes the thread; else calls `System::Render` directly (read) |
| AppGameMain | `TaskAppRender::OnEndFrame` 0x140081e20 | finishes the effect frame, waits for the render thread's done flag (+0x339) (read) |
| **RenderThread** | `TaskAppRender::RenderThreadLoop` 0x1400820e0 | wait for kick -> `tp::rs::System::Render` (System vtable slot 4) -> set done, wake (read). Created in `TaskAppRender::OnInitialize_maybe` 0x140081250 with entry `TaskAppRender::RenderThreadEntry` 0x1400800c0 and the name "RenderThread" (read) |
| gx thread pool | jobs queued by `System::Render` | each pass records its command list (`pass->Execute(list)`, job thunk 0x1407f0570); the effect passes are recorded together in one **EffectRender** job (0x1408be7a0) that first finishes the effect update (read) |
| **CommandExecuteThread** | `tp::rhi::CommandQueue::ExecuteThreadMain` 0x14079f840 | replays the submitted command lists on the immediate context (read) |
| **CommandDeferredThread** | `tp::rhi::CommandQueue::DeferredThreadMain` 0x14079f2f0 | records part of a big frame on a deferred context (read: creation at 0x14079ff94; body not read) |

`TaskAppRender` is a `tp::fwk::GameLoopTask`. The task vtable's slots 8..13 are the six frame phases the
`GameLoopTaskManager` lambdas call (read: lambdas 0x14003ceb0 .. 0x14003cf50 jump to +0x40 .. +0x68). The names are
read too: the six phase runners 0x14003c730, 0x14003c7f0, 0x14003c8b0, 0x14003c970, 0x14003ca30, 0x14003caf0 each open
a marker OnBeginFrame, OnPreUpdate, OnUpdate, OnPostUpdate, OnDrawUpdate, OnEndFrame and run the matching lambda over
every task. They are called in that order by the per-frame function 0x140069200 on the "AppGameMain" thread.

### 2.2 `tp::rs::System::Render` 0x1407e7490, step by step (read)

1. Returns at once when `is_finalized` (+0x5658) is set.
2. **RenderSetup**: picks this frame's half of the double-buffered system command lists (+0x56E0, +0x56F0) and fence
   (+0x5700) by `frame_index` (+0x4914). Culling: `ClipBoxAndFrustumCullingAllInParallel`, or `ClipBoxAll` then
   `FrustumCullingAll`. `tp::rs::System::SampleFrameTime` 0x1407edb10 (dynamic resolution sample). Resets both system
   lists and, for every sequence entry, `AdvanceFrame` (slot 13) and a reset of its command lists.
   PIX events "Gfx Queue Begin" / "Compute Queue Begin".
3. `tp::rs::System::SceneTraverse` 0x1407e8710 and `tp::rs::System::UpdateSystemBuffer` 0x1407edd40 (scene data,
   constant buffers, resolution scale).
4. **GI RenderTexture**: Enlighten texture copy ("GiTextureCopy").
5. **CheckPassSequence**: sets the enable byte of 14 passes from one switch (System +0x14273, or debug globals 0x1451a770b / 0x1451a771f), then for
   every sequence entry: `IsEnabled` (slot 1) -> `Prepare` (slot 2) -> `CollectResourceDescs` (slot 3) into a list of up
   to 256 descriptors.
6. **SetupPassResource**: `sub_14089EF60(System slot 8, System slot 9, list)` allocates the transient targets; then
   caches a set of frame textures in System +0x5160..+0x51A8.
7. **Render**: sorts the entries into three buckets by kind - kinds 4 and 10 and `pass_group_lighting` (+0xAA28) into
   bucket A, kinds 1 and 3 into bucket C, everything else into bucket B. Buckets A + C become the single EffectRender
   job; each bucket-B entry becomes its own job `{pass command list, pass}` on the gx thread pool; then waits for all.
8. **Submit**: for each entry in sequence order: if the previous entry ran on the other queue, `Device::Wait` on its
   fence; after a compute entry, its `_PostGfx` graphics list is executed on the graphics queue; then
   `Device::ExecuteCommandList(queue, list)`; if a later entry depends on it, `Device::Signal(queue, fence)`. Queue
   index 0 = graphics, 2 = compute (from `queue_type` +0x58: 0 / 1).
9. Flips `frame_index` and resets per-frame allocators.

### 2.3 The pass order of a normal frame

`tp::rs::System::CreatePasses` 0x1407eb1c0 fills 17 `GroupRenderPass` objects with `GroupRenderPass::AddPass`
0x1408a0460 and builds the `RenderPassSequence` (System +0x5710) with `RenderPassSequence::AddPass(pass, kind,
dependsOn)` 0x14089f8f0 (read). Submission order = this table's order. A group runs its children in AddPass order and
skips the disabled ones (`GroupRenderPass::Execute` 0x1408a07d0, read).

| # | Entry (System offset) | Name (read) | Queue | Waits on | Passes, in order (System offset) |
|---|---|---|---|---|---|
| 1 | RenderPass +0x6400 | GraphicsBeginStateTransition | gfx | - | (the base class: no work of its own) |
| 2 | group +0x61C0 | PreZAsync (+ PreZAsync_PostGfx) | **compute** | #1 | PassShadowVolumeTexture (+0xF1F0) |
| 3 | group +0x5740, kind 0 | Pre-Z | gfx | - | PassClear (+0x64A0), PassPreZ (+0x6930) |
| 4 | group +0x5800, kind 1 | Effect Pre-Z | gfx | - | PassEffectPreZ (+0x66F0) |
| 5 | group +0x6280 | GBufferAsync (+ _PostGfx) | **compute** | #4 | PassLinearDepthCompute (+0x9C38) |
| 6 | group +0x58C0, kind 2 | G-Buffer | gfx | #2 | PassTextureSky (+0x6B70), PassAlbedo (+0x7658, never enabled), PassGBuffer (+0x76F8) |
| 7 | group +0x5980, kind 3 | EffectMesh Opacity | gfx | - | PassEffectMeshGBuffer (+0x7D40) |
| 8 | group +0x5A40, kind 4 | Effect Opacity | gfx | #5 | PassEffectGBuffer (+0x82F0) |
| 9 | group +0x5B00, kind 5 | PreShadow | gfx | - | PassDecal (+0xA3F8) |
| 10 | pass +0xA018 | GraphicsLinearDepthShadow | gfx | - | PassLinearDepthCompute, second instance |
| 11 | group +0x6340 | ShadowAsync (+ _PostGfx) | **compute** | #10 | PassSsaoCompute (+0xE050), PassSsrCompute (+0xE488) |
| 12 | group +0x5BC0, kind 6 | Shadow | gfx | - | PassShadow (+0xB100) |
| 13 | pass +0x7088 | GraphicsShadowBlur | gfx | #10 | PassShadowBlur |
| 14 | pass +0xAA28 | GraphicsGroupLight | gfx | - | PassGroupLighting (tile-based deferred lighting in compute) |
| 15 | group +0x5C80, kind 7 | Lighting | gfx | #11 | PassLighting (+0xC7A8), PassPseudoLightAccumBuffer (+0xD848), PassFurBlur (+0xF378), PassSsrComposite (+0xEA10), PassSSAOComposite (+0xDD70), PassFog (+0x107A8), PassBombCylinder (+0x10E68), PassDepthOutDistortion (+0x12270), PassDepthOutTransparent (+0x129C0), PassVolumeFog (+0xFCA8), PassDOF (+0x12D70) |
| 16 | group +0x5E00, kind 9 | Distortion | gfx | - | PassDistortion (+0x11628), PassDistortionTransparent (+0x11D78) |
| 17 | group +0x5D40, kind 8 | Model Transparent | gfx | - | PassTransparent (+0x11248) |
| 18 | group +0x5EC0, kind 10 | Effect Transparent | gfx | - | PassEffectParticle (+0x8950), PassEffectDistortion (+0x8D98), PassEffectDistortionTransparent (+0x94E8) |
| 19 | group +0x5F80, kind 11 | Post Effect | gfx | - | PassPostProcess (+0x13050) |
| 20 | group +0x6040, kind 12 | Tanda | gfx | - | PassTanda (+0x135E0, UI and movies), PassGlitchNoise (+0x13818) |
| 21 | group +0x6100, kind 13 | Final | gfx | - | PassComposite (+0x13D50, never enabled), PassOETF (+0x13E30) |

Notes:

- The group names come from a 14-entry table (0x14130e598, stride 0x38) that `CreatePasses` fills at first call; each
  entry also carries two sizes (0xC00000 and 0x80000, probably the command-list memory - inferred) (read: 0x1407ec29d).
  The kind-0 name "Pre-Z" is the string next to the others (0x140ce4588) - inferred.
- "Distortion" (#16) is submitted **before** "Model Transparent" (#17) although its kind is 9 and the transparent
  group's 8 (read: AddPass order).
- **PassAlbedo and PassComposite never run**: their `IsEnabled` is the shared `return false` 0x14005e910 (read);
  PassAlbedo's `Execute` is the base no-op and PassComposite's only closes a PIX event (0x1408b2760).
- `Initialize` (pass setup) order in `CreatePasses` follows the System layout, not the submission order (read).
- The **GPU profiler sections** registered by `System::Initialize` (0x1407e687b..0x1407e6e30, read) give the frame as
  the developers timed it, index 0..0x22: Setup, Clear, Effect Pre-Z, Pre-Z, Sky, Copy For SkyFog, Debug Lightmap,
  G-Buffer, Primitive Mesh G-Buffer, Effect G-Buffer, Linear Depth, Linear Depth, SSAO, Decal, Group Lighting, Shadow,
  Dir Lighting, Copy For Fur, Fur Blur, SSAO Composite, Fog, Copy For Volume Fog, Volume Fog, Bomb Sphere, Depth Of
  Field, Transparent, Effect Particle, Copy For Distortion, Effect Distortion, Post Effect, Tanda, Glitch Noise,
  Composite, "OEFT" (sic). The `PerfTags_*` strings (0x140ce4268..) are the same list.

### 2.4 What is left out before anything is drawn

Read; what is worked out was compared with retail's own code in an emulator on 5,000 random meshes, cameras and maps, without a difference
(measured). Ours is `src/libtp/gx/SceneCulling.h` and `SceneMesh::Cull`.

**Every view has a number, which is a bit in the masks of a node, of a part of a mesh and of a place of a mesh that is drawn many times:**

| bit | view | what clears it |
|---|---|---|
| 0 | the camera | a part that only throws a shadow |
| 1 to 4 | the maps of the sun's shadows, the nearest first (0x1408B58B0) | a mesh that throws none, by its record in the level |
| 6 | the maps of the lamps (0x1408B5E00) | a stand-in for shadows, and any part that a script has switched, on or off (0x1403D0B70) |

A mesh that is drawn many times has room for four views only (0x14061CA20): it throws no shadow into a lamp's map, nor into the fourth of
the sun's.

**In this order** (0x1407D1880, 0x1407D5C30 for a mesh at one place, 0x140868010 for each of many):

1. All eight corners are in one of up to 64 clip boxes ([formats/levels.md](formats/levels.md)): gone for every view.
2. It is too small on the screen: gone. The formula is in [formats/meshes_materials.md](formats/meshes_materials.md).
3. The sphere round its box, then the turned box itself, are outside one of six planes: gone.
4. For the camera, its level of detail. A mesh at one place keeps that level in the shadow maps; each of many places chooses for itself.
5. A mesh that is a piece of a level (bit 16 of its head) and has no skin: the same for each of its parts (0x1407D62A0).

**The maps of the sun** are looked at in the space of the camera and with its projection, only the planes are their own (0x1408B58B0,
0x1408B6E90). So a mesh that is too small for the camera has no shadow either. The maps are laid over the box round everything that throws a
shadow, not round everything (0x1408BF260).

**The places in sight** of a mesh that is drawn many times go into a list per view and level of detail, the farthest first (0x1408698E0,
0x140867D20): the buffer `inst_idx`, which shaders know as `SystemBuffInstanceIndex`.

### 2.5 The pass interface (`tp::rs::RenderPass`, vtable 0x140ce4a80, 14 slots)

| Slot | Name given | Base | Meaning (read unless marked) |
|---|---|---|---|
| 0 | DeletingDestructor | 0x1407e5230 | scalar deleting destructor |
| 1 | IsEnabled | return true (ICF 0x14003ea60) | the pass runs this frame |
| 2 | Prepare | empty | per-frame setup before resources are allocated (6 classes override it) |
| 3 | CollectResourceDescs | empty | adds the pass's transient-resource descriptors (`+0xA0`, `+0xA8`, or own) |
| 4 | Execute(commandList) | empty | records the pass |
| 5 / 6 | ExecuteAsyncPrev / ExecuteAsyncPost | empty | graphics work around an async-compute part (only PassShadowVolumeTexture overrides them) |
| 7 / 8 / 9 | ResetDrawCount_maybe / GetDrawCount_maybe / GetDispatchCount_maybe | +0x90 / +0x94 | counters; meaning inferred |
| 10 | GetPassId | -1 | a pass class id (table in section 5) |
| 11 | SetupCommandLists | 0x14089fb80 | name, queue type, 2 command lists, 2 fences "%s_fence", 2 "_PostGfx" lists for compute passes |
| 12 | ReleaseCommandLists | 0x14089ff60 | |
| 13 | AdvanceFrame | 0x1408a0050 | `frame_index = (frame_index + 1) & 1` |

Measured with `rtti_vtables.py`: 39 classes derive from `RenderPass` (38 `Pass*` + `GroupRenderPass`); every pass
overrides slots 0 and 4 except PassAlbedo, which keeps the base slot 4; 24 more post-effect classes derive from
`tp::gx::PfxPassBase` (LumaPass, VelocityPass, TaaPass, CopyPass, FxaaPass, DofPass, BloomPass, FeedbackBlurPass,
LensBlurPass, LensGhostPass, LightStreakPass, ColorFilterPass, LightShaftPass, KawaseBloomPass, DisplayMapPass,
UpscalePass, BrightnessPass, DepthUpsamplePass, MotionBlurPass, SsaoPass, CalibrationPass, GlitchPass,
DiffusionFilterPass, HeatShimmerPass; 13 slots each) - the post-effect chain behind PassPostProcess / PassDOF /
PassSSAOComposite (section 8).

---

## 3. `tp::rs` passes - what each one reads, writes and runs

Per pass: the System offset, constructor, `Initialize` (called once by `CreatePasses`), `Execute` (slot 4) and the
id from slot 10 (read: vtables, `System::System` 0x1407e30c0, `CreatePasses`).

| Class | vtable | System + | ctor | Initialize | Execute | PassId |
|---|---|---|---|---|---|---|
| `PassClear` | `0x140cff738` | +0x64A0 | 0x1408bbdc0 | 0x1408bbf80 | 0x1408bbff0 | 0 |
| `PassEffectPreZ` | `0x140cf6ca8` | +0x66F0 | 0x1408a2140 | 0x1408a2400 | 0x1408a2450 | 1 |
| `PassPreZ` | `0x140cf7138` | +0x6930 | 0x1408a3180 | 0x1408a3440 | 0x1408a3490 | 2 |
| `PassTextureSky` | `0x140d04408` | +0x6B70 | 0x1408c6580 | 0x1408c69a0 | 0x1408c70b0 | 4 |
| `PassShadowBlur` | `0x140d049e8` | +0x7088 | 0x1408c7e10 | 0x1408c81f0 | 0x1408c8710 | 20 |
| `PassAlbedo` | `0x140d001f0` | +0x7658 | 0x1408bdce0 | - | (base) | -1 |
| `PassGBuffer` | `0x140cf7700` | +0x76F8 | 0x1408a3df0 | 0x1408a4420 | 0x1408a44f0 | 7 |
| `PassEffectMeshGBuffer` | `0x140d01298` | +0x7D40 | 0x1408c01c0 | 0x1408c0510 | 0x1408c0910 | 9 |
| `PassEffectGBuffer` | `0x140cf7cc8` | +0x82F0 | 0x1408a4900 | 0x1408a4c60 | 0x1408a4f90 | 10 |
| `PassEffectParticle` | `0x140cf8a18` | +0x8950 | 0x1408a6230 | 0x1408a6520 | 0x1408a67f0 | 32 |
| `PassEffectDistortion` | `0x140d019c0` | +0x8D98 | 0x1408c0f00 | 0x1408c13c0 | 0x1408c1960 | 34 |
| `PassEffectDistortionTransparent` | `0x140d02090` | +0x94E8 | 0x1408c20e0 | 0x1408c2520 | 0x1408c28a0 | 35 |
| `PassLinearDepthCompute` (x2) | `0x140cf8f18` | +0x9C38, +0xA018 | 0x1408a7360 | 0x1408a7670 | 0x1408a77c0 | 12 |
| `PassDecal` | `0x140cfad48` | +0xA3F8 | 0x1408abb40 | 0x1408abfb0 | 0x1408accb0 | 17 |
| `PassGroupLighting` | `0x140cfe8c0` | +0xAA28 | 0x1408b7d00 | 0x1408b8270 | 0x1408b84b0 | 18 |
| `PassShadow` | `0x140cfe298` | +0xB100 | 0x1408b3a80 | 0x1408b6200 | 0x1408b6580 | 19 |
| `PassLighting` | `0x140cff2f8` | +0xC7A8 | 0x1408b9dc0 | 0x1408bae20 | 0x1408bb880 | 21 |
| `PassPseudoLightAccumBuffer` | `0x140d04f80` | +0xD848 | 0x1408c8ce0 | 0x1408c9070 | 0x1408c9300 | 38 |
| `PassSSAOComposite` | `0x140cf9348` | +0xDD70 | 0x1408a7b60 | 0x1408a7d60 | 0x1408a7dc0 | 24 |
| `PassSsaoCompute` | `0x140cf98d0` | +0xE050 | 0x1408a7ed0 | 0x1408a8300 | 0x1408a8500 | 15 |
| `PassSsrCompute` | `0x140cfa548` | +0xE488 | 0x1408aa900 | 0x1408aacb0 | 0x1408aae90 | 16 |
| `PassSsrComposite` | `0x140cfa000` | +0xEA10 | 0x1408a8f60 | 0x1408a9540 | 0x1408a9af0 | 25 |
| `PassShadowVolumeTexture` | `0x140d05558` | +0xF1F0 | 0x1408c96d0 | 0x1408c9bd0 | 0x1408c9dc0 | -1 |
| `PassFurBlur` | `0x140cfb370` | +0xF378 | 0x1408ad860 | 0x1408adc70 | 0x1408ae1e0 | 23 |
| `PassVolumeFog` | `0x140cffe18` | +0xFCA8 | 0x1408bc1d0 | 0x1408bc5a0 | 0x1408bcea0 | -1 |
| `PassFog` | `0x140cfbb20` | +0x107A8 | 0x1408aea30 | 0x1408aef60 | 0x1408afaf0 | 37 |
| `PassBombCylinder` | `0x140cfc120` | +0x10E68 | 0x1408b0ae0 | 0x1408b0ec0 | 0x1408b1310 | 27 |
| `PassTransparent` | `0x140cf83c0` | +0x11248 | 0x1408a53e0 | 0x1408a57a0 | 0x1408a5c90 | 29 |
| `PassDistortion` | `0x140d02890` | +0x11628 | 0x1408c2de0 | 0x1408c32c0 | 0x1408c3ac0 | 30 |
| `PassDistortionTransparent` | `0x140d02f50` | +0x11D78 | 0x1408c3fc0 | 0x1408c4310 | 0x1408c4680 | 31 |
| `PassDepthOutDistortion` | `0x140d03748` | +0x12270 | 0x1408c4a40 | 0x1408c4f20 | 0x1408c5710 | 26 |
| `PassDepthOutTransparent` | `0x140d03d80` | +0x129C0 | 0x1408c5c10 | 0x1408c5f80 | 0x1408c6280 | 29 |
| `PassDOF` | `0x140cfc550` | +0x12D70 | 0x1408b18e0 | 0x1408b1ae0 | 0x1408b1b40 | 28 |
| `PassPostProcess` | `0x140cfc990` | +0x13050 | 0x1408b1c80 | 0x1408b1e70 | 0x1408b1f00 | 38 |
| `PassTanda` | `0x140cfcdd8` | +0x135E0 | 0x1408b21b0 | 0x1408b2370 | 0x1408b23c0 | 39 |
| `PassGlitchNoise` | `0x140d006e8` | +0x13818 | 0x1408bddc0 | 0x1408be080 | 0x1408be350 | -1 |
| `PassComposite` | `0x140cfd5f8` | +0x13D50 | 0x1408b25c0 | 0x1408b2710 | 0x1408b2760 | 41 |
| `PassOETF` | `0x140cfdbc8` | +0x13E30 | 0x1408b2770 | 0x1408b2c20 | 0x1408b2f50 | 42 |

**In C++** most of them are a file of the same name in `src/libtp/rs`. The others:

| Pass | Where |
|---|---|
| PassClear, PassPreZ, PassGBuffer, the meshes of PassShadow | `System.cpp`, with the pipelines of `MaterialPassInitializers.h` |
| PassTransparent, PassDistortion, PassDistortionTransparent, PassDepthOutDistortion, PassDepthOutTransparent | `PassMaterialEffects.h`; the last two are the same draws, earlier, for materials that write their depth |
| PassEffectPreZ, PassEffectMeshGBuffer, PassEffectDistortionTransparent | models of effects, which ours draws with all other meshes in the passes above (`EffectMeshes.h`). So those that bend and shine through come before the sprites of effects in ours, and behind them in retail |
| PassEffectDistortion | `PassEffectParticle.h` for its sprites; its models as above |
| PassTanda | `src/libtp/fwk/tanda/RenderProcessDefault.h` |
| PassAlbedo, PassComposite | never run in retail |

What each pass reads and runs - the strings its functions (vtable slots 1-6 and `Initialize`) reference: PIX markers,
draw lumps, constant buffers, bound texture names and `.shbin` shaders (measured: `rtti_vtables.py` strings + a scan of
rip-relative `lea`s per function; the binding names are the shaders' own register names, so they say what is read):

| Pass | Reads (bound names) | Shaders | Notes |
|---|---|---|---|
| PassClear | - | - | marker ClearPass |
| PassPreZ / PassEffectPreZ | - | material shaders (pass program "pre_z_pass") | lumps `prez_lump`, `effect_prez_lump` |
| PassTextureSky | texColor, texSrc | rs_sky_vv, rs_sky_sphere_p, rs_sky_panorama_p, rs_sky_box_p, rs_quad_vv, pfx_vv, copy_buffer_p | sky sphere / panorama / box, then "CopyForSkyFog" for the sky-texture fog; default_sky_sphere.bc.rtex |
| PassGBuffer | - (SystemCbRimLight) | material shaders ("gbuffer_pass") | `gbuffer_lump`; six render-target descriptors from System slot 8 (read: 0x1408a4562..) |
| PassEffectMeshGBuffer / PassEffectGBuffer | - | effect material shaders | `effectmesh_gbuffer_lump`, `effect_gbuffer_lump` |
| PassLinearDepthCompute | (depth) | linear_depth_c, linear_depth_with_half_reso_c | compute; twice in the frame |
| PassDecal | texLinearDepth, texEmissive, texBaseColor, texNormal, texORM, texProbeIndirection, texProbeCoeffR/G/B, texIrradiance, texDirection | rs_decal_vv, rs_gi_decal_0..4_p | decal_lump0..4; GI probes (SystemCbLightProbe) |
| PassSsaoCompute | - | gen_ssao_mask_default_c, ssao_cross_bilateral_blur_h_c / _v_c | async compute |
| PassSsrCompute | - | ssr_compute_q0..q3_c, ssr_ray_resolve_c | async compute; four quality levels |
| PassShadow | - | material shaders ("shadow_pass", "dp_shadow_pass") | "Clear Shadow Map", "SpotShadow" (`shadow_spot_lump`), "Barrier Shadow Map", dummy_shadow_tex |
| PassShadowBlur | (shadow maps) | rs_shadow_projection_p.%d, bilateral_blur_2d_c | screen-space shadow mask + compute blur |
| PassShadowVolumeTexture | texShadow0..3, srcTexShadowVolume | shadow_volume_generate_c, shadow_volume_blur_c | writes rwtexShadowVolume; async compute; uses ExecuteAsyncPrev/Post |
| PassGroupLighting | texGBuffer0, 1, 3, 4, texLinearDepth, texSkinLUT, rLightBuffer, texLightAccumRead | rs_tile_based_deferred_c, rs_tile_based_deferred_add_c, snow_clear_group_light_c | writes rwFinal; tiled deferred for light groups; preintegrated_skin_lut.rtex |
| PassLighting | (G-buffer) | rs_df_lighting_p.%d, rs_quad_vv, rs_single_point_light_vv/_p/_s_p, rs_single_spot_light_vv/_p/_s_p | directional full-screen + single point / spot volumes ("Draw PointLight", "Draw SpotLight") |
| PassPseudoLightAccumBuffer | sceneMap, depthMap, texGBuffer0, texGBuffer1 | pseudo_light_accum_buffer_p, rs_quad_vv | |
| PassFurBlur | texSrc, texGBuffer0, texGBuffer3, texLighting, texVelocity | rs_fur_velocity_p, rs_fur_blur_p, copy_buffer_p, pfx_vv | "Extract Fur Velocity", "Fur Blur" |
| PassSsrComposite | ssrRayMap, ssrPrevMap, sceneMap, srcMap, ssrMap, texGBuffer0, 1, 3 | ssr_composite_p, rs_quad_vv | writes outSsrMap / outMap; "SsrRayResolve", "SsrRayBilateral" (history) |
| PassSSAOComposite | - | - | marker only; inferred to drive tp::gx::SsaoPass |
| PassFog | texLinearDepth, texSky, texCubemap | full_screen_post1_vv, apply_height_fog_p, %s.shbin, copy_buffer_for_skytex_p | CbFog, CbHeightFog, CbSkyTextureFog, CbCubemapFog; "PassFogDownscale" |
| PassBombCylinder | texLinearDepth | rs_bomb_cylinder_vv/_p, rs_bomb_sphere_vv/_p | "BombPrecast"; Replicant's magic-bomb volumes (inferred) |
| PassDepthOutDistortion / PassDepthOutTransparent | texSrc | copy_buffer_p, pfx_vv | `depthout_dist_lump`, `depthout_transparent_lump` |
| PassVolumeFog | texLinearDepth, texShadow0..3, texColor, colorMap0 | rs_vfog_simple_vv, rs_vfog_simple_%d_p, rs_bilateral_filter_p, pfx_composite_blur_copy_p | "Ray March", "Bilateral Filter X/Y", "Upscale Blur" |
| PassDOF | - | - | marker "Depth Of Field"; drives tp::gx::DofPass (read), section 9.8 |
| PassDistortion / PassDistortionTransparent | texSrc | copy_buffer_p, pfx_vv + material shaders ("distortion_pass", "distortion_tr_pass") | copies the scene first ("CopyForDistortion") |
| PassTransparent | texColor0, texColor1, bufParticles | material shaders ("tr_pass") | CbBarrage - the bullet-hell projectiles (inferred) |
| PassEffectParticle / PassEffectDistortion / PassEffectDistortionTransparent | texSrc | copy_buffer_p, pfx_vv | `effect_particle_lump`, `effect_dist_lump`, `effect_dist_trans_lump` |
| PassPostProcess | - | - | marker "PostProcess"; the gx Pfx chain (inferred) |
| PassTanda | - | - | "Tanda", "Movie and Tanda", "Movie": UI and Media Foundation movies |
| PassGlitchNoise | texSrc | copy_buffer_p, pfx_vv | "CopyForGlitch" |
| PassOETF | texSrc, tex_Color | pfx_manual_apply_oetf_p.%d, draw_constant_color_p, copy_buffer_p, pfx_vv | the output transfer function to the back buffer |

Not read per pass: the exact targets each pass writes and their formats (except the G-buffer PSO formats in
section 7), and what the transient descriptors at +0xA0 / +0xA8 contain.

---

## 4. `tp::rhi` on Direct3D 11

### 4.1 The shape

- The interfaces are thin. `ICommandList` has **4** vtable slots, `IDevice` **33**, `IDescriptorSet` 14, most views 3-6
  (measured: `rtti_vtables.py`). The recording API is **not virtual**: `tp::rhi::CommandList::Draw`,
  `SetPipelineState` ... are plain functions (read). The concrete classes (`tp::rhi::CommandList`, `Fence`, `Texture`,
  ...) are the only implementations in the image, so the `I*` interfaces exist for the D3D12-style design, not for a
  second backend on PC (inferred).
- Every object is reference counted (`+0x08`, interlocked) and lives on the device's child lists (`IDeviceChild` with
  `DeathListKey` / `ChildListKey` list nodes in its RTTI bases; measured).
- **Object creation** is on the device, one function per class, laid out alphabetically 0x140799e10..0x14079bcd0:
  CreateBuffer, CreateBufferView, CreateCommandList, CreateCommandQueue, CreateConstantBufferView,
  CreateDepthStencilView, CreateDescriptorSet, CreateDescriptorSetLayout, CreateDrawLump, CreateFence,
  CreateIndexBufferView, CreateIndirectCommand, CreateQuery, CreateRenderTargetView, CreateSampler, CreateShader,
  CreateSwapchain, CreateTexture, CreateTextureView, CreateUnorderedAccessView (two), CreateVertexBufferView (read:
  each writes its class's vtable; names from the class).

### 4.2 How a command list is recorded

A `tp::rhi::CommandList` owns a bump allocator (`+0x90` base, `+0x98` cursor) and an intrusive list of nodes (`+0xA0`).
Each recording call allocates a node `{3 list links, replay function, data pointer, payload}` and appends it (read: `tp::rhi::CommandList::BeginEvent` 0x14079cae0). `Reset` 0x14079c1d0 rewinds the
allocator. The replay functions are 16-byte thunks 0x14079d830..0x14079d9c0 that jump to executors working on a
`tp::rhi::StateCache` (read). The map, recorder -> executor -> Direct3D 11 (read; D3D11 slots from
`ID3D11DeviceContext`'s vtable order):

| Recorder | Executor | Direct3D 11 |
|---|---|---|
| CopyBuffer_maybe 0x14079c310 / CopyTexture_maybe 0x14079c370 | 0x1407a68d0 / 0x1407a6920 | CopyResource |
| CopyTextureRegion 0x14079c3d0 | 0x1407a6970 | CopySubresourceRegion of a box, in the BC formats at least 4 x 4 texels |
| Dispatch 0x14079c560 | 0x1407a6a30 | flush compute state, Dispatch |
| DrawIndexed 0x14079c5d0 | 0x1407a6a70 | FlushGraphicsState, DrawIndexed / DrawIndexedInstanced |
| Draw 0x14079c650 | 0x1407a6b10 | FlushGraphicsState, Draw / DrawInstanced |
| ExecuteIndirect 0x14079c800 | 0x1407a6be0 | DrawInstancedIndirect / DrawIndexedInstancedIndirect / DispatchIndirect |
| BeginEvent 0x14079cae0 / EndEvent 0x14079ca80 | 0x1407a6d70 / 0x1407a6d60 | annotation BeginEvent / EndEvent |
| BeginRenderPass 0x14079c220 / EndRenderPass 0x14079c6c0 | 0x1407a6f30 -> StateCache::SetRenderTargets 0x1407a7a40 | CSSetUnorderedAccessViews(null), OMSetRenderTargets |
| SetPipelineState 0x14079d310 | 0x1407a6f20 -> StateCache::SetPipelineState 0x1407a76c0 | compute PSO: CSSetShader at once; graphics: deferred to FlushGraphicsState |
| SetDescriptorSet_maybe 0x14079cf90 (and ResetDescriptorBindings_maybe 0x14079cca0) | by the element's kind: 1 constants 0x1407a6e90, 2 a texture with its sampler 0x1407a7040, 3 a buffer 0x1407a6e70, 4 an output (UAV) 0x1407a70c0 | the stage's *SetConstantBuffers / *SetShaderResources / *SetSamplers / UAVs |
| SetIndexBuffer 0x14079d250 | 0x1407a6eb0 | IASetIndexBuffer (cached) |
| SetVertexBuffers 0x14079d470 | 0x1407a7100 | IASetVertexBuffers |
| SetViewports 0x14079d660 | 0x1407a71b0 | RSSetViewports (24-byte D3D11_VIEWPORT entries) |
| SetScissorRects 0x14079d370 | 0x1407a6ff0 | RSSetScissorRects |
| SetStencilRef 0x14079d420 | 0x1407a7020 | stored in the StateCache (+0x2534), applied by the flush |
| ReadBuffer_maybe 0x14079cbb0 | 0x1407a1f10 | Map for reading, memcpy into the buffer's own memory, Unmap |
| ResolveQuery_maybe 0x14079cf10, 0x14079c7a0, 0x14079c8a0, 0x14079cc50 | 0x14079f250 / 0x1407a6ba0 / 0x1407a6d20 / 0x1407a6e20 | query End / GetData (not read in full) |

**Descriptor sets -> D3D11 bindings.** A descriptor set layout is a list of elements `{register, sampler register, stage mask}`
typed 1 constants, 2 a texture together with the sampler that reads it, 3 a buffer, 4 an output (UAV) (read: 0x14079cf90 and the
binders behind it, which fill the registers of `VSSetConstantBuffers` and its siblings); binding a set records one bind command per
element, and bit 0x20 of the stage mask selects the compute path (read: 0x14079cca0, 0x14079cf90). The set's elements are kept in
`DescriptorSetLayoutElement` maps keyed by a 64-bit value and resource names in `DescriptorResourceInfo` maps keyed by a
`HashText<16>` (measured: RTTI names) - so shader reflection names ("texGBuffer0", "CbScene") are how passes bind
(inferred).

**Pipeline states -> D3D11 states.** `StateCache::FlushGraphicsState` 0x1407a7730 applies, when dirty: OMSetBlendState,
OMSetDepthStencilState, RSSetState, VS / PS / GS / DS / HS SetShader, IASetInputLayout, IASetPrimitiveTopology (read).
The **PSO cache** is `tp::rhi::PipelineStateManager` (vtable 0x140cd68d0) holding a map of `PipelineStateEntity`
keyed by a 64-bit value (measured: RTTI `MapBase<unsigned __int64, PipelineStateEntity, ...>`); its functions
(0x1407bc780..0x1407bd710) were not read.

### 4.3 How it is executed

- `Device::ExecuteCommandList` / `Signal` / `Wait` (vtable slots 24 / 25 / 26: 0x1407aaf30 / 0x1407aaf20 / 0x1407aaf60)
  **drop the queue index** and forward to the one `tp::rhi::CommandQueue` at Device +0xA0 (read). The queue keeps a ring
  of 24-byte items `{0 execute | 1 signal | 2 wait, object}` under a mutex (read: 0x1407a0490, 0x1407a03b0, 0x1407a0570).
- `CommandQueue::Kick` 0x14079f4e0 hands the ring to the **CommandExecuteThread** (`ExecuteThreadMain` 0x14079f840).
  It replays each list's nodes in order through the StateCache onto the immediate context. Signal and Wait items only
  drop their reference: with one immediate context the order is already right, so **fences cost nothing on D3D11**
  (read).
- When the submitted lists hold **2,000 commands or more** (sum of each list's `+0xD0` count; read: `0x7D0`
  compare), the execute thread hands a range to the **CommandDeferredThread**, which records it on a deferred context;
  the execute thread replays its own range on the immediate context and then calls `ExecuteCommandList` with the
  deferred context's command list in order (read: context slot 58, +0x1D0). The thread is created with the deferred
  one at 0x14079ff1d..0x14079ffa7 (read).
- `CommandQueue::WaitIdle` 0x1407a0650 waits for the execute thread, then spins `GetData` on an end-of-frame query with
  `Sleep(1)` (read).
- **Resource-state transitions are empty on D3D11.** `PassShadowVolumeTexture::ExecuteAsyncPrev` 0x1408c9b10 calls a
  transition with `(list, resource, before 9 or 1, after 6)` - and the call target is 0x14003cc50, the identical-code
  folded `ret` (read). The states are in the code; the D3D11 build never needed them.
- Async compute is serialized: the three "Async" groups run on the same immediate context as everything else (read:
  dropped queue index). The design is a D3D12 one; on PC it runs as a single queue.

### 4.4 Device vtable (0x140cd68f8), what is read

Slot 0 deleting destructor 0x1407a9d10; 13-15 return the queue (+0xA0); 16-21 return members (+0x258, +0x260,
+0x268, +0x280); 24 ExecuteCommandList, 25 Signal, 26 Wait, 27 KickQueue_maybe 0x1407aa270, 28 WaitIdle_maybe 0x1407aaf80,
29 / 30 the queue's two GPU timestamps (+0x768 / +0x770) that feed dynamic resolution: a command in the frame's first list and one in its last
end two queries, and the second one waits right there, on the thread that replays, until both have an answer (0x1407A6D20, 0x1407A02C0). The rest is not read.

---

### 4.5 Swap chain, uploads and the end of a frame (read)

- `tp::gx::GxRenderSystem` (singleton 0x14003edb0) owns the device and the "main_swapchain" (0x1407d3a10). The game thread calls
  its four steps: `GxExecuteCommand` 0x1407d3530 (kicks the queue) opens the frame; at its end come the wait for the queue
  0x1407d43c0, `GxPresent` 0x1407d4000 and `GxReadyToNextFrame` 0x1407d40f0 (dead objects, and a resize if one was asked for).
  So the GPU replays the last frame's lists while the tasks record the next ones.
- `tp::rhi::Swapchain` 0x1407a1140: `CreateSwapChainForHwnd` with FLIP_DISCARD, and DISCARD if that fails; alpha ignored,
  mode switch allowed. Present 0x1407a15f0 is `Present(0, TEST)`, then `Present(1, 0)`.
- **Texture uploads**: `tp::gx::ResTexture` 0x1407dc820 makes a staging texture "upload_texture", writes into plain memory that
  stands for it, and records one `CopyTextureRegion` per subresource. The replay copies the memory into the staging texture
  first (0x14079df20).
- The object `BeginRenderPass` takes is a `tp::rhi::DrawLump` (inferred from its size: count +0xA4, colours +0xA8, depth +0xE8,
  240 bytes in all).
- The device builds five shaders of its own, embedded in the exe: `full_screen_vs`, `clear_color_ps`, `full_screen_tex_vv`,
  `generate_mip_p`, `resolve_msaa_p`. No recorded command calls `ClearRenderTargetView`, so clears are draws (inferred).

---

## 5. Pass ids

Slot 10 returns (read: each `mov eax, imm; ret`): Clear 0, EffectPreZ 1, PreZ 2, TextureSky 4, GBuffer 7, EffectMeshGBuffer
9, EffectGBuffer 10, LinearDepthCompute 12, SsaoCompute 15, SsrCompute 16, Decal 17, GroupLighting 18, Shadow 19,
ShadowBlur 20, Lighting 21, FurBlur 23, SSAOComposite 24, SsrComposite 25, DepthOutDistortion 26, BombCylinder 27,
DOF 28, Transparent 29, DepthOutTransparent 29, Distortion 30, DistortionTransparent 31, EffectParticle 32,
EffectDistortion 34, EffectDistortionTransparent 35, Fog 37, PostProcess 38, PseudoLightAccumBuffer 38, Tanda 39,
Composite 41, OETF 42; -1 for Albedo, VolumeFog, GlitchNoise, ShadowVolumeTexture; a group returns its kind (+0xB8).
What uses the id is not read.

---

## 6. Dynamic resolution

- **Where**: `tp::rs::DynamicResolutionController` at System +0x14220 with a `DefaultDynamicResolutionFrameDeltaTimeErrorEvaluator`
  at +0x14268 (read: `System::System`). Two settings records at +0x14200 / +0x14210 `{enabled, min 0.75, max 1.0, target
  60.0}` (read: constructor stores 0x3F400000, 0x3F800000, 0x42700000).
- **What it measures**: `System::SampleFrameTime` 0x1407edb10 pushes one sample a frame `{GPU frame time from the two
  device timestamps, CPU frame delta from QueryPerformanceCounter, 1.0, target fps}`; the target is the setting clamped
  to 30..60 and + 0.5 (read). The ring holds 32 samples (read: `Initialize` desc 0x20 at 0x1407e5fe8).
- **The rule** (`Update` 0x1408ca710 with `Evaluate` 0x1408ca5a0): error_ms = (gpu_us - 1e6 / target_fps) / 1000. If
  error > 0 the controller scale goes **straight to 0**; otherwise it rises by **0.5 / target_fps** per frame, clamped
  to [0, 1] (read). At a 60 fps target that is 0.5 / 60.5 a frame, so 121 frames - about two seconds - from minimum
  back to full resolution.
- **What it changes**: `UpdateSystemBuffer` 0x1407edd40 sets the render resolution scale = min + (max - min) * scale
  with min clamped to >= 0.1 and max to <= 1 (read: 0x1407eea08..0x1407eeaa9), passed to the resolution object at System
  +0x20 (`sub_140897170`). Disabled, both are 1.0. Shaders see it through the **CbDynamicResolution** constant buffer
  (string bound by Decal, FurBlur, SSR, sky, volume fog, pseudo light; measured).
- **Limits**: 0.75 .. 1.0 of the output resolution by default; debug globals (0x1451a770a / 0x1451a7721) can force 0.75
  or 1.0 (read).
- **It is an option of the player's**, off in a fresh save: byte +0xF9 of the system data. `SystemSaveData::Apply` 0x1403B3E30 hands it to System's slot 37,
  0x1407EAC20, with 0.75, 1 and 60 (read).
- **What it means for the passes** (read): the targets keep their size, and the scene fills their upper left corner. Passes that draw into the lit scene, the
  G-buffer or the depth set the smaller viewport with 0x140906DC0; compute passes get the smaller size in their constants and dispatch as many groups fewer;
  shaders that look things up by a place on the screen multiply it with `dr_downscale`. Targets of a pass's own, a half or a quarter in size, are always filled.
- **Back to the whole size**: `TaaPass` reads the colours from the corner and writes the whole picture. In front of it `DepthUpsamplePass` 0x140901DA0 does the
  same for the depth. With the TAA off nothing would bring the colours back.
- **Water and glass look in the wrong place while the scene is smaller.** Their shaders divide the pixel's place by `gScreenSize` and multiply it with
  `dr_downscale`, so the first has to be the size that is drawn. Retail writes the whole size (0x1407EE51B, read), and so do we: at 0.75 the sea of
  `a_seaside_town_01` is a tenth too dark below the horizon, and with the drawn size in its place it is not (measured with ours).
- Two passes do not know about it: `PassSsaoCompute` works out its places as if the corner were everything, and the first half of `PassFurBlur` looks into the
  G-buffer in the wrong place (read in the shaders and the constants). `edge_stretch_*`, which are in the PACK, are for this as well, but nothing names them.

In C++: `src/libtp/rs/DynamicResolution.*`, `src/libtp/gx/DepthUpsamplePass.*`, `System::UpdateResolutionScale`; `--resolution 0.75` holds it at one scale.

---

## 7. Materials and shaders

- **Which passes a material joins** - the seven `tp::rs::*PassInitializer` classes (vtables 0x140ce4c80..0x140ce4da0,
  5 slots: destructor, flag, IsTarget, SetShaderVariants, BuildPipelineDesc) registered through
  `tp::gx::MaterialPipelineInitializerCreator<T>` (read):
  - Pre-Z and G-buffer: blend mode byte (+4) < 2 (`PreZPassInitializer::IsTarget` 0x1408a1020, shared);
  - transparent: blend mode >= 2 (0x1408a1030);
  - shadow and dual-paraboloid shadow: blend mode <= 1 and the cast-shadow byte (+0) set (0x1408a1000, shared);
  - distortion and distortion-transparent: the distortion byte (+1) set (0x1408a0ff0, shared).
  The pass-program names the materials use are `pre_z_pass`, `gbuffer_pass`, `shadow_pass`, `dp_shadow_pass`,
  `tr_pass`, `distortion_pass`, `distortion_tr_pass` (strings 0x140ce3dd0..; measured).
- **The shaders** (read: 0x1408a0920 with 0x14084dd30, 0x14084dc90 and 0x14084cc50). A pass program lists its switches and the values there
  are shaders for. Each switch gets a value: the program's default, then the material's setting of the same name, then the mesh's
  (instancing); a value there is no shader for becomes the default again. Then come the switches that follow from other things: the number
  of bones a vertex hangs on, alpha test (blend mode 1), depth output, distortion, and `TPSVAR_ENABLE_ENLIGHTEN` in the G-buffer. The key is
  the **FNV-1a hash over all values as 32-bit numbers**, and the entry with that key names `<program>_vv.<number>.shbin` and
  `<program>_p.<number>.shbin`. Measured: for the standard material's pre-Z program (14 switches, 3,840 entries) and its G-buffer program (15
  switches, 245,760 entries) all combinations of the values give exactly the keys in the file, and every shader named is there.
- **The vertices** (read: 0x14084cc50, 0x140878760): one stream for each input of the vertex shader, in the shader's order. Positions are three
  floats, normals and tangents R8G8B8A8_SNORM, colours UNORM, bone numbers UINT, texture coordinates two halves, or two floats when byte
  +0x29 of the mesh's header is set, and one float fewer of weights than there are bones.
- **The seven states** (read: slot 4 of each class). All cull back faces unless the material is two-sided.

  | Pass | Targets | Depth | Pixel shader |
  |---|---|---|---|
  | pre_z_pass | none written | less or equal, written | only with alpha test, depth output, or the program's dither, scan line or dissolve switch |
  | gbuffer_pass | five, opaque | equal, not written | always |
  | shadow_pass | none written, D16 | **greater**, written, no depth clip | as pre-Z, without scan lines |
  | dp_shadow_pass | none written, D16 | greater, written | always |
  | tr_pass | one, R16G16B16A16_FLOAT, by the blend mode | less or equal, written if the material says so | always |
  | distortion_pass | one, by the master's name: glass premultiplied, water alpha, else opaque | less or equal, written by the solid ones | always |
  | distortion_tr_pass | one, added | less or equal, not written | always |

- **A draw** (read: 0x140906ea0 for instanced meshes, 0x140907690 for others): the pass's pipeline of the material, the scene's constants, the
  instance's or the mesh's, one texture for the bone matrices, a callback of the pass, the descriptor set, one vertex buffer a stream, the
  indices, `DrawIndexed`. Neighbouring parts of a mesh with the same shape and material become one draw.
- **The PSO a material gets** - `GBufferPassInitializer::BuildPipelineDesc` 0x1408a1800 (read): VS and PS from the
  material's pass program (+0x30 / +0x38, each through `tp::gx::ResShader::GetShader`); the rasterizer from one of two
  presets chosen by material byte +2: 0x14152BD10 culls back faces, 0x14152BCD0 (two-sided) none, clockwise is front in both;
  blend states for 8 targets and the depth test (equal, no writes: pre-Z has filled it) from presets; topology 4 (triangle
  list); render-target format codes **29, 28, 13, 41, 28** and depth **49**. They are `tp::rhi` formats (read: the table of
  0x14079E270): R8G8B8A8_UNORM_SRGB, R8G8B8A8_UNORM, R16G16B16A16_FLOAT, R10G10B10A2_UNORM, R8G8B8A8_UNORM and D32_FLOAT - five
  G-buffer targets, which fits PassGroupLighting reading texGBuffer0, 1, 3, 4 (inferred).
- **The container**: `TPSB`, `i32` count, `i32` offset of the DXBC, then that many pairs of texts: the name of a texture and the name of the
  sampler that reads it (0x1407a42b0, read). The DXBC still has its reflection part, so every constant buffer, texture and output is known by
  name and place (measured on three packs, 660 shaders).
- **Shader objects**: `tp::gx::ResShader::GetShader` 0x1407f27e0 creates the `tp::rhi::Shader` from the resource's
  bytecode (+0x90 pointer, +0x98 size) on first use, under the resource's mutex, via `Device::CreateShader_maybe`
  0x14079b2f0, and caches it at +0x110 (read). The engine's own shaders are loaded by name (`tanda_2d_vv.shbin` ...,
  `TaskAppRender::OnInitialize_maybe`; `linear_depth_c.shbin` ... in pass `Initialize` functions; measured strings).
- **Texture binding** is by name: passes and materials bind `tex*` names that the shader reflection resolves
  (`DescriptorResourceInfo` keyed by `HashText<16>`; inferred). Material texture binding itself (AssetMaterialV2's 29
  slots, `AssetTextureSet`) was not read.

---

- **The lamps** (read: 0x1408b84b0 from 0x1408b9330 on, the shader `rs_tile_based_deferred_c`, whose reflection names every field). A lamp
  is 88 bytes: place and "is it a spot", a sphere for the culling, colour to the power of 2.2 times the intensity (not exposed: the shader's
  last step multiplies the sum of all lamps by `gExposureNormalizeFactor`; only the range follows the exposure), range with 1 / range and 1
  / range squared, direction, cosine of half the outer angle and one over the difference of the two cosines. The sphere round a cone of half
  angle a and range r: up to 45 degrees at r / (2 cos a) with that radius, else at r cos a with r sin a (0x1408940b0). The light is added to
  what the third target of the G-buffer holds, which is the light that surfaces give off themselves. A lamp of an effect is of another kind:
  without +0x28 it reaches as far as its range says and falls off with a number of its own, 4, and with +0x2C it looks the same at every
  exposure (0x140893420).
- **The sun and the sky** (read: `PassLighting` 0x1408ba550, 0x1408bb880, 0x1408bae20). One triangle over the picture is added to the light
  that the lamps gave, only where something was drawn (it lies at the far plane, the depth test is "greater"). Which of the 128 shaders
  `rs_df_lighting_p.%d` runs is a sum: 1 added to the target instead of reading the G-buffer's light (always, 0x1407eb1c0), 2 the sky's light
  goes through the map's probes (byte +0x118 of the sky's node, which 0x1400701f0 clears and nothing sets), 4 its soft light from a texture
  (nothing sets it), 8 the lamps' light from a texture (never), 16 the sun has shadows, 32 there is a sky light, 64 there is a sun. The sun
  of a stage: colour +4, lux +20, and two angles, from straight up +24 and round it +28; its light goes to
  (sin a cos b, -cos a, sin a sin b) (0x140072670).
- **The sun's shadows** (read: `PassShadow` 0x1408b48e0, 0x140897480, 0x140898390, 0x140897b50; `PassShadowBlur` 0x1408c81f0, 0x1408c8710).
  What the camera sees is cut into up to four parts: at given distances, or between even steps and even ratios (`even * (1 - r) + ratio *
  r`). Each part gets a map of 2048 x 2048 (4096 and 1024 are the other two settings of the options) with 16 bits, in which 1 is next to the
  sun. A map covers what is in both the part and the box round the scene, both seen from the sun; it moves in steps of 7 pixels and has only
  sizes of 1/512, so that edges do not swim. The depth of every map reaches over the whole scene. A full-screen pass then writes how much
  sun a pixel gets and its depth, and a compute shader smooths that where a stage asks for it. Compared with retail's own code on 1,500
  random cases (measured): the same parts are used, the matrices agree but for about 8 % that lie one step apart. With numbers that round
  better these are 0.2 %, so it is rounding: retail works out the corners from the inverse projection in floats, with a near plane at 5 cm.
- **The bounced light in the G-buffer pass** (read: 0x1408a40f0, which sets it for every mesh, and the shaders). A mesh with an entry of its own
  in the level's `.uvlmap` gets the switch `TPSVAR_ENABLE_LIGHTMAP` (0x140046390), a vertex buffer more with its places in the lightmap, and
  the six numbers that move them there. The pass asks for `texIrradiance` and `texDirection` by the mesh's GUID (0x140712c90) and gives it
  `black.bc.rtex` when there is no light yet. Every other mesh takes four textures of the probes, `black_volume.rtex` without any. The light is
  the irradiance times (dot(normal, direction - 0.5) + 0.5, not below 0) / the direction's fourth number, times the exposure, and goes into
  the third target.
- **The fixed samplers** (read: 0x1407d1120), by the number that passes ask for: 0 point and 1 linear, both wrapping; 2 anisotropic, wrapping;
  3, 4, 5 the same, clamped; 6 shadow (less or equal, white border) and 7 the same for reversed depth (greater or equal, black border).
- **The linear depth** (read in `linear_depth_c`): near / (depth * (near - far) + far), so 1 at the far plane. `gUVToView` is what a place
  on the screen, from -1 to 1, is multiplied by together with it: the far plane's half size (read in the shaders that use it).
- **Sun, shadows and exposure by stage**: [formats/stage_environment.md](formats/stage_environment.md).

### 7.1 The constants of a frame

Read in `SceneTraverse` 0x1407e8710 and `UpdateSystemBuffer` 0x1407edd40, and checked by running both in an emulator on random cameras,
lights and settings: our buffers (`src/libtp/rs/SystemBuffers.*`) agree with what they write. Layouts are the shaders' (reflection).

| Buffer | Bytes | In System | Filled by | From |
|---|---|---|---|---|
| CbDynamicResolution | 32 | +0x20 | 0x140897170 | the size of the targets and the scale of section 6 |
| SystemCbScene | 912 | +0xA0 | UpdateSystemBuffer | the camera, the settings, a dozen fixed numbers |
| SystemCbLight, twice | 272 | +0xC8, +0xF0 | SceneTraverse | the first `SceneDirectionalLight` and the first `SceneSkyLight` of each of two kinds (+0x1B0) |
| SystemCbLocalIbl | 96 | +0x118 | SceneTraverse | the first `SceneLocalSkyLight` |
| SystemCbRimLight | 96 | +0x190 | UpdateSystemBuffer | the settings |
| SystemCbLightProbe | 64 | in `tp::gi::GiManager` | 0x140719fb0, 0x14071cd10 | the light probes of the map |

- **The settings** are the block of `tp::fwk::GraphicsSettings` (0x1400687f0) behind its vtable: the game's render task hands it to
  System's slot 26 at the start of a frame, slot 27 returns it. `StageEnvironmentManager` fills it, most of it in 0x14035a120, the light
  on characters and their eyes in 0x1403617d0.
- **Exposure**: light is multiplied by `1 / (1.2 * 2^EV)` before it goes into a target (0x1408933f0). A mean luminance L asks for `log2(8
  * max(L, 1/16))` (0x1408933c0).
- **The sun**: its colour to the power of 2.2, and in the fourth number lux times that factor. Its direction, the way the light goes,
  comes from two angles of the stage: from straight above, and round the horizon (0x140072670).
- **The sky**: two colours times two intensities times the factor, for the soft light and for reflections; nine numbers a colour for the
  soft light; the inverse of the sky's rotation. A sky may name an exposure that belongs to its picture. Its reflections are then
  multiplied by 2 to the power of (what the last pictures' brightness asks for - that exposure), which follows with 1 - 2 * seconds of the
  old value kept. Without a sun its colour is white with 0 in the fourth number; without a sky both of its colours are 1.
- **The rim light** and the "reflector" on characters are not multiplied by the exposure. The rim light's direction is (sin y, -cos y sin
  x, -cos y cos x) of its two angles; the reflector becomes four numbers a colour of the first functions on a sphere.
- **The shadows' settings** go the same way: the stage's record from +0x214 on, blended by `StageEnvironmentManager`, into the settings
  +0x42c (0x1403617d0), and from there UpdateSystemBuffer fills the parameters of PassShadow (0x1408b6190) and PassShadowBlur
  (0x1408c81d0). The record has the colour (+0x214), four constant biases (+0x224), slope (+0x234), lambda (+0x238), normal offset
  (+0x23c), four splits (+0x240; metres, for the mode that takes them as given, 0x140898a1f), the blur's sharpness (+0x250), the blend
  between cascades (+0x254), four biases towards the
  camera (+0x258; the name is inferred), the number of cascades less one, the mode and the blur's switch (three bytes at +0x268), and two
  distances (+0x26c; that they are where the shadows begin to fade and end is inferred).
- **`gCameraDir` points to the viewer**: it is the camera's z axis, and the camera looks along -z.
- **What the passes get** is a block of seven pointers a frame, System +0x5040, from slot 18 (0x1407e5b80): the light, the sky's soft and
  its reflected picture, the light of the second kind and its reflected picture, the local sky's constants and picture. What is missing
  becomes the resident `default.skylight` textures, and a second sky that is missing becomes the first.

### 7.2 Lamps that are drawn by themselves

A spot light of a level that throws a shadow does not go into the group that the tiled lighting takes: `CLightMan` makes a
`tp::gx::SceneSpotLight` of it (0x1403f4db0). Only 29 in 5 maps do, and no light that shines to all sides (measured).

- **Its map** is 256, 512 or 1024 wide, with depth 1 at 0.1 m from the lamp and 0 at its range. The view looks along the light with z as its
  up, or y where the light goes along z; the cotangent of half the outer angle is the only zoom (0x140850030). One buffer of 96 bytes serves
  the pass that draws the map and the shader that reads it.
- **Who is drawn into it**: everything whose ball touches the cone; the test takes the whole outer angle for half of it, so it keeps more
  than it has to (0x1408b5e00).
- **Its light** is a cone of eight sides, `tp::gx::ConeShape` (0x140878d00), in the lighting pass behind the sun, added wherever the picture
  lies in front of the cone's far side (0x1408bab40). It fades with (1 - (distance / range)^4)^2 / distance^2 and, across the cone, with the
  square of a straight line between the two cosines.

In C++: `src/libtp/gx/SceneSpotLight.*`, `ConeShape.*`, `PassShadow::RecordSpotLights`, `PassLighting::DrawSpotLight`.

### 7.3 What is seen through, and what bends the picture

Behind the lighting, onto the lit picture, in this order (read):

1. **PassDistortion** 0x1408c3ac0 copies the lit picture (target 9) and draws `distortion_pass`: glass, water, hot air. They read the copy at
   a place that their normals move, and the linear depth, so that nothing in front of them is bent.
2. **PassDistortionTransparent** 0x1408c4680 draws `distortion_tr_pass`: what such a material adds on top.
3. **PassTransparent** 0x1408a5c90 draws `tr_pass`: panes, glows, beams of light, painted shadows. Then the bullets.

- Each sets for every mesh: SystemCbLight (water gets that of the second sky), the sun's four shadow maps with SystemCbShadow, the local sky,
  the skin and environment tables, the probes, and five buffers for the fogs, which these materials work out themselves
  (0x1408c3570, 0x1408c43a0, 0x1408a5a00). `rs_fresnel_distortion` has switches for the fogs of its own.
- They differ in little: only PassDistortion gives water the second sky, and gives the probes to every mesh, also to one with a lightmap. It reads the depth
  sharp, the other two smoothed; PassTransparent does not repeat the picture of the sky beyond its edge, and what is drawn on top of the bent picture has no fog.
- **PassDepthOutDistortion** 0x1408c5710 and **PassDepthOutTransparent** 0x1408c6280 do the same earlier, in front of the volume fog and the depth of
  field, for meshes with a material that writes a depth. One such part takes the whole mesh there (0x1407d76d0).
- **The order** (0x1407e8710, 0x1408bf260): transparent and distorting meshes from the farthest to the nearest, by dot(place of the mesh - camera,
  the camera's z axis), one number for the whole mesh. Behind them come the meshes at many places, unsorted, and unsorted are the distorting ones
  that write a depth.
- **PassDecal** 0x1408accb0 paints boxes with textures onto the G-buffer, behind its meshes and sprites. No level has one (measured): they are
  the blood of fights ([effects.md](formats/effects.md), section 9). In C++: `src/libtp/rs/PassDecal.*`.

In C++: `src/libtp/rs/PassMaterialEffects.*`, `src/libtp/gx/PassBindings.*`.

**The particles** come last, behind the depth of field, the distorting and the transparent meshes (the order of `CreatePasses`, measured).
PassEffectParticle 0x1408a67f0 draws meshes among them, then the sprites of the whole frame from one vertex buffer, in runs with the same
shader, blend, depth test and texture (0x14081f5d0): first those that hide what is behind them, then the blended ones. PassEffectDistortion
0x1408c1960 does the same with the sprites that bend a copy of the picture. PassEffectGBuffer 0x1408a4f90 stands much earlier, behind the
meshes of the G-buffer: its sprites are surfaces, and read the linear depth of what was drawn before them. After it retail makes the linear
depth once more. Who gets into which buffer, and in which order: [effects.md](formats/effects.md), section 8. In C++:
`src/libtp/rs/PassEffectParticle.*`, `PassEffectGBuffer.*`, `EffectSpriteDrawer.*`, `src/libtp/effect_lib/EffectDrawList.*`,
`EffectShaders.*` and `EffectSolidShaders.*`. `tp::eft::SimpleMassiveParticleMan` would draw right behind the particles (0x1408da670), but the
game never starts it.

## 8. The way to the screen

### 8.1 The frame's targets

`0x1407EC6D0` describes them; `CreatePasses` gives every pass the numbers of those it reads and writes (read):

| Number | Format | Size | What |
|---|---|---|---|
| 0, 1, 2, 3, 4 | the G-buffer's (section 7) | full | 2 is the light, which every pass behind the lighting adds to; a shader may write it directly |
| 5 | D32_FLOAT | full | depth |
| 6 | R32_FLOAT | full | linear depth |
| 8, 9 | R16G16B16A16_FLOAT | full | 9 is the copy of the picture for distortion |
| 10 | **R10G10B10A2_UNORM** | full | the finished picture, linear, with the UI on it |
| 17 | as 2 | a quarter | the sky alone; materials read it as `texSky` |
| 18 | R16G16_FLOAT | by a factor, System +0x51B0 | |
| 19 | R16G16_FLOAT | half | |
| 20, 21, 23 | R16G16B16A16_FLOAT | half | |
| 22 | R32_FLOAT | half | linear depth |
| 24 | as 10 | full | the copy of the picture for the glitch noise |
| 31 | as 2 | full | |

### 8.2 `tp::gx::PfxSystem`

`System`'s slot 7 returns it. `PassPostProcess` 0x1408B1F00 hands it the light (2), the depth (5), the linear depth (6) and a half-size picture (23),
and gets target 10 (read). Its settings are 1,472 bytes, two frames of them; `UpdateSystemBuffer` copies them out of `tp::fwk::GraphicsSettings` block by
block from 0x1407EEC7D on, the initial values are in 0x140896760 (read).

**The chain** is a list that `Initialize` 0x1408960D0 fills in this order; `Render` 0x1408953C0 runs what is on (read):

| # | Pass | Runs when (offset in the settings) | Default |
|---|---|---|---|
| 1 | DepthUpsamplePass | there is a depth and the resolution scale (+1408) is below 1 | |
| 2 | VelocityPass | there is a depth and nobody has given a velocity (+1368) | on |
| 3 | TaaPass | byte +100 | on |
| 4 | DiffusionFilterPass | +484 | off, until the game's code asks for it (9.9) |
| 5 | HeatShimmerPass | +528 | off |
| 6 | LumaPass | always | on |
| 7 | BrightnessPass | a bloom, +280 or +324 | on |
| 8 | BloomPass | +140 is 1 | |
| 9 | KawaseBloomPass | +140 is 3 | on |
| 10 | LightStreakPass | +280 | off |
| 11 | LensBlurPass | +264 | off, always |
| 12 | LightShaftPass | +324 | off |
| 13 | LensGhostPass | +264, as the lens blur | off, always |
| 14 | ColorFilterPass | +232, +164, +292, +436, or +536 with a table of colours | off; a stage has it on |
| 15 | MotionBlurPass | +240 | off, always |
| 16 | FeedbackBlurPass | +248 and +244 above 0 | off, until the game's code asks for it (9.9) |
| 17 | FxaaPass | +104 | on |
| 18 | DisplayMapPass | always | on |

- A pass names its inputs and outputs by slots: 0 the picture, 1 depth, 2 velocity, 3 linear depth, 5 the luminance (`LumaPass` leaves it empty), 7 what is
  bright enough for a bloom. Slot 8 is the picture as it was when a pass first asked for that slot (read).
- The passes borrow their targets for a frame; the last one that holds a target gives it back (read).
- With byte +0 off, a `CopyPass` takes the place of the whole chain. `UpscalePass`, `SsaoPass`, `DofPass`, `CalibrationPass` and `GlitchPass` stand
  outside of it, for other passes of the frame.

**Who switches them on.** The settings come from the stage and its areas, through `tp::fwk::GraphicsSettings`. Counted over the game's 76 stages and 2,037
records for areas (measured):

| Effect | Stages | Areas |
|---|---|---|
| table of colours (color_grading_setting) that is not the straight one | 56 | 161 |
| colour filter, by its own switch, which retail does not follow (section 10) | 42 | 563 |
| row of colours by brightness (gradation_map_setting) | 15 | 0 |
| light shafts | 10 | 19 |
| depth of field | 5 | 1,765 |
| fog of a cube map | 2 | 69 |
| heat shimmer | 2 | 1 |
| light streaks | 0 | 1 |

Motion blur, lens blur, lens ghosts and the colours that drift apart at the edges (+292) are never on: nine functions of the game get hold of
`GraphicsSettings`, and none writes their switches, which start at off (0x14003D060; read, and measured by a search for its address).
The diffusion filter, the feedback blur, the glitch and the blur that runs away from a place (+164) follow numbers that the game's code sets in the object
of the stage's surroundings: section 9.9 has who sets them, and what of it ours has.

### 8.3 What runs with the settings as they come

| Pass | What it does (read, in the code and in the shaders) |
|---|---|
| `VelocityPass` 0x1408F36E0 | from the depth and the cameras of two frames: how far a pixel has moved, half the difference on a screen from -1 to 1, y upwards. What moves by itself counts as standing still |
| `TaaPass` 0x1408F4130 | takes the mean of the pixel and its four neighbours across the corners, plus and minus 0.8 standard deviations; brings the last picture's colour of the same place into that range; mixes the two half and half |
| `LumaPass` 0x1408F2A10 | the brightness of a picture, for the exposure: section 8.4 |
| `BrightnessPass` 0x140901250 | half the size: the light above a threshold, up to a limit. Of five pixels the brightest and the darkest do not count |
| `KawaseBloomPass` 0x1408FEF50 | four sizes, a quarter to a thirty-second (quality 0: an eighth and on), each blurred across and down with 5, 5, 7 or 15 samples by quality; from the smallest on each is added to the next larger one, times a weight; then picture * base rate + sum * intensity * blur rate / (1 + w + w^2 + w^3) |
| `HeatShimmerPass` 0x1409067C0 | every pixel shows a place a little beside it, by two pictures of waves that run upwards. By the distance from a start on; not where something closer would show there |
| `LightStreakPass` 0x1408FACB0 | coloured lines through what is very bright: half as many as there are ends, each in 3 passes of 4 samples to a side, or 4 of 8, with steps of 1, 4, 16 and 64 pixels |
| `LightShaftPass` 0x1408FD860 | what is bright and as deep as the sky, times a number by chance for every pixel, is blurred four times towards the place where a light of its own direction is, with the same steps; then added |
| `ColorFilterPass` 0x1408FC990 | the colours, in one draw: a matrix, a row of colours by the brightness, a table; see below |
| `FxaaPass` 0x1408F4C00 | the published FXAA; quality 1 of 0 to 3 |

**The colours.** `pfx_color_filter_p` comes in 32 kinds, one for every choice of five parts (read):

- **The matrix**, 0x1408FBEE0, is a product. The first step is the hue, then saturation, gain, contrast (round 0.5), grey, sepia, negative, a factor and a sum for each
  colour, and the temperature of the light: the colour of a lamp of one temperature over that of another. The fourth number that it is multiplied with is the
  picture's alpha, which the passes before leave at 1.
- **The row of colours**: the brightness (0.299, 0.587, 0.114), held within two limits and taken to a power, is the place in a picture; that colour is mixed in.
- **The table** has 32 x 32 x 32 colours. The light over 100 is coded like HDR10 (ST 2084), looked up and decoded again. `tp::rs::ColorGradingTextureUpdater`
  0x1407E0A30 fills it from one curve for each colour, sampled at 32 places; a curve for all three comes before them (0x140364145). The curves are cubic, from
  point to point (0x1407CD690).
- Two parts are not built: a blur that runs away from a place on the screen, and colours that drift apart, which is never on.

The matrix agrees with that of retail's code for all 165 different filters of the game, and so do the 3,936 samples of the 41 tables; so do the numbers that light
shafts, light streaks and heat shimmer hand to their shaders, for some settings of our own (measured: retail's functions were run in an emulator).

- **TAA always has its lowest quality**: `UpdateSystemBuffer` writes a 0 over the setting (0x1407EF169, read). The three better shaders would follow the
  velocity, but they take 0.5 for "none" and one pixel for every 0.5 beyond it, and `VelocityPass` writes something else: with them a still picture would
  slide by a pixel a frame (read in the shaders; that this is why they are off is inferred).
- **There is no jitter.** Every camera gets the next of 16 points of a Halton sequence (0x1407CF190), but it only moves the projection when a byte of the
  camera is set (0x1407DDE80), and nothing was found that sets it. So the TAA calms flicker and smooths what moves; edges are left to FXAA (inferred).
- Both are on by default. The player's setting for them ends in 0x14372A59C; the way from there to the renderer was not found.
- Of the game's records for a bloom none names kind 1, `BloomPass` (measured).

### 8.4 How bright the picture is

1. `PassPseudoLightAccumBuffer` 0x1408C9300, right behind the lighting, makes a picture of half the size (target 23): the light divided by the colour of the
   surface over 0.18, so that a white room asks for the same exposure as a dark one. Metals, colours below 0.028 and the material kinds 0, 8, 9 and 12
   keep their light. A stage can give the sky a brightness of its own and limit what a pixel counts for.
2. `LumaPass` brings it to 256 x 256, then takes 64 x 64 places of 16 samples each. A stage's record says where their middle is, how much of the picture they
   cover, and how much closer together they are near the middle: place = middle + sign(d) * |d|^weight * area / 2, with d from -1 to 1.
3. Three steps of 4 x 4 samples give the mean. The CPU copies it out of one of two textures, two frames later, and divides it by the exposure of the picture
   that it belongs to: `System` keeps the last three (+0x514C).
4. log2(mean * 8), at least -1, is the exposure value that the picture asks for (`LuminanceToEv` 0x1408933C0); `tp::gx::SceneExposure` follows it.

A second shader for the mean of the logarithms (`pfx_luma_log_measure_p`) is loaded; nothing was found that asks for it.

### 8.5 The display map

`DisplayMapPass` 0x140900090 (read) picks one of 96 shaders: `(((gradient ? 4 : 0) + kind) * 3 + screen) * 4 + (encodes ? 1 : 0) + (Rec. 2020 ? 2 : 0)`. The kinds:

| Kind | Curve |
|---|---|
| 0 | none: what is brighter than 1 is cut off by the target |
| 1 | "Gran Turismo", as it was published ("HDR Theory and Practice", 2017) |
| 2 | "inui": m / (1 + (x s)^-a), from the light at which it reaches a half on as a second curve that ends at the screen's brightest |
| 3 | through four points: a hyperbola, a straight line between the first two points, a second hyperbola, and its tangent behind the third point (0x1408781D0) |

- All of them work on the brightness (0.2126, 0.7152, 0.0722) and keep the shade; kind 3 can also take each colour by itself.
- **Every stage but number 0, the first of the table, has kind 0**: `display_map_setting.bxon` has four records, stages 1 to 75 name record 3 (kind 0),
  stage 0 names record 2 (kind 3) (measured). So the picture is the exposed light, cut off at 1.
- Nobody uses kind 1, and it would look wrong: `SetStage` writes the record's third number of the curve over the first and never sets the third
  (0x140363A5B and 0x140363A7D store to the same field; read).
- The gradient lays a colour over the finished picture, growing in one direction: as light, or as a filter (the stage's record from +404 on).
- The player's brightness is the gamma behind all this (+8 of the settings): `SystemSaveData::Apply` 0x1403B3E30 takes it from a table of eleven, 1.5 down
  to 0.5 (0x140B89C88, read).

### 8.6 The last pass

`PassOETF` 0x1408B2F50 (read) turns the linear picture into the screen's numbers: `pfx_manual_apply_oetf_p`, two shaders for each kind of screen (sRGB,
HDR10 with 200 nits for a 1, HLG). For sRGB both are the same. The picture is always 16 to 9; `draw_constant_color_p` fills the rest of the window
with black. That the light is stored in ten bits before it is encoded costs up to 1.6 steps of 255 in the darkest parts, in retail too (computed).

In C++: `src/libtp/gx/PfxSystem.*` with a file for each pass, `src/libtp/rs/PassPseudoLightAccumBuffer.*`, `PassPostProcess.*`, `PassOETF.*`. The passes that
are off by default are not built. `rhi_tests <game folder>` runs the game's shaders over pictures made by the CPU and compares the results with formulas.

---

## 9. What is laid over the light

These passes run between the lighting and the post effects, in this order. Each one goes by settings of the stage (`docs/formats/stage_environment.md`).

### 9.1 Reflections in the picture

`PassSsrCompute` 0x1408AAE90 and `PassSsrComposite` 0x1408A9AF0 (read). Five of the 76 stages have them (measured).

1. A compute shader follows the mirrored ray of every second pixel on each side through the half-size depth, in steps of some pixels, until it is behind the
   depth by less than a thickness, which grows with the square of the distance. It writes where that is, how sure it is, and the pixel's own depth.
   Four qualities take more and more steps.
2. `ssr_ray_resolve_c` fetches the light there and mixes it with that of the last frame, held within the colours round the pixel.
3. Two blurs, across and down, stop where the depth jumps. The blurred picture is what the next frame mixes with.
4. `ssr_composite_p` adds it: times Schlick's formula with the surface's colour, times 1 - roughness, times the intensity.

A ray of every other pixel ends where it starts: its first look goes one pixel back, which is as far as its start is off, so it lands on the pixel itself
(read in the shader, measured with our run of it). The mixing and the blur hide it.

### 9.2 Occlusion in the corners

`PassSsaoCompute` 0x1408A8500 and `PassSSAOComposite` 0x1408A7DC0 (read). 73 of the 76 stages have it (measured). Horizon-based, from the half-size depth alone: the
radius on the screen is radius * projection[1][1] * height / 2 at a distance of 1. Two blurs follow. The result is multiplied with all of the light, that of lamps and
the sun as well.

### 9.3 Fogs

`PassFog` 0x1408AFAF0 (read) draws up to four, as one triangle at the far plane that passes only where something is in front of it: the sky gets no fog.

| Fog | Formula |
|---|---|
| fog | way = (distance - start) / (end - start); covers way, 1 - e^(-density way) or 1 - e^(-(density way)^2), by its mode; nothing beyond the clip distance. Its colour is light, already exposed |
| height fog, two layers | the density halves in 1000 / falloff metres of height and is constant below its height (the second layer: from the sky down); covered = 1 - 2^-(what lies along the ray), at most the greatest opacity. Shader and mixing both multiply the colour with what is covered |
| the sky's picture | the colour of what `PassTextureSky` keeps, a quarter in size, halved twice and blurred (0x1408B0370), and looked at in five places. As the fog, but its straight mode is multiplied with the density |
| a cube map | over the sky, too |

- `PassDistortionTransparent` gets no fogs either. Ours tells the materials nothing of a fog whose picture is missing: that of a cube map, which nothing loads yet, or of a sky that is not there.
- **The height fog has no end below**: only the density at the camera is held at the one of its height, not that along the ray. A deep sea floor is
  covered completely; the game shows it only through water.
- With a fog and a height fog, one shader does both; the result is the same as one after the other (computed).
- **The switches of the fog and of the height fog do nothing**: the nodes are made visible once (0x140072E40), and only copies read the switches (0x1400FF5DC, 0x140369DA0;
  read, that there is no other reader is inferred). 39 of the 76 stages have the fog's switch off (measured). The first layer of the height fog is on in 74 stages.
- `System`'s slot 20, 0x1407E5B60, hands seven things to materials that apply the fogs themselves: which fogs there are, the same with none for
  `rs_fresnel_distortion`, the constants of the four, and the cube map (read).

### 9.4 Bombs

`PassBombCylinder` 0x1408B1310 (read) paints what lies in the reach of a bomb, wherever the scene is in it: a line at the edge, a ring inside, and a colour that
gets stronger from the middle out. Two lists of nodes, cylinders and `tp::rs::SceneBombSphere`. It draws the far side of a prism with ten sides, or of
`tp::gx::IcosahedronShape`, wherever the scene lies in front of it, and works out from the depth where the scene is. Nothing makes such a node here yet: that is
for the game's magic.

### 9.5 Fur, and why it does nothing

`PassFurBlur` 0x1408AE1E0 (read) runs right behind the measuring of the brightness, in a frame with a mesh of the master material `rs_fur`. It is made to draw the
light out along the hairs: the material writes their direction where others write the normal. But `rs_fur_velocity_p` lets a hair through only where the
alpha of that target is 0, and `rs_fur_blur_p` multiplies the length with the same alpha. So all eight looks go to the same pixel, and the picture stays as it is
(read in both shaders, measured with our run of them).

### 9.6 The disturbed picture

`PassGlitchNoise` 0x1408BE350 and `tp::gx::GlitchPass` 0x140905550 (read) run over the finished picture, menus and films as well, when byte +472 of the post
effects' settings is on: shake, drift, jitter, jump, and two sizes of blocks that change places. The chance in it is a xorshift generator that always starts the same.
Who switches it on is not read.

### 9.7 Light in the air

`PassVolumeFog` 0x1408BCEA0 (read) runs behind the two DepthOut passes, so in front of most of what is seen through. 40 of the 76 stages have it (measured).

1. **Ray March**, at a quarter of the size: 64 steps from the near plane, the first ones short: (i / 63)^2 * range. A step in the sun adds
   colour * step * scattering * the phase function of Henyey and Greenstein (times pi / 4) for the angle to the sun. The sum is divided by 64. One shader for
   each number of shadow maps, 0 to 4; the start is moved a little in a pattern of 4 x 4 pixels.
2. Two **blurs** over 17 pixels. The shader wants the depth in the alpha, to stop where it jumps, but the target is R11G11B10_FLOAT and has none: it
   is a plain blur. The middle pixel counts twice (read, and measured with our run of it).
3. **Upscale Blur** adds the result to the light. Nothing is taken away from what lies behind the air.

The colour counts as it is stored: the game takes it to the power of 2.2 (0x1407EF35D), the pass to the power of 1 / 2.2 (0x1408BD2C3).

`PassShadowVolumeTexture` 0x1408C9DC0 (read) is something else, in spite of the name: 80 x 45 x 32 cells from 0.1 m to 32.1 m, one shadow lookup each, a blur over
5 x 5 x 5 cells, and 85 % of the last frame. It runs first in the frame, so with the shadow maps of the last one. The blur divides by 126 instead of 125.
System hands it to the effects (0x1407E7BA9), whose lit sprites read it; `PassVolumeFog` does not.

In C++: `src/libtp/rs/PassSsao*`, `PassSSAOComposite.*`, `PassSsr*`, `PassFog.*`, `FogConstants.*`, `PassVolumeFog.*`, `PassShadowVolumeTexture.*`,
`src/game/StageFogs.*`.

### 9.8 The depth of field

`PassDOF` 0x1408B1B40 and `tp::gx::DofPass` 0x1408F5520 (read) run behind the light in the air and in front of what is bent or seen through, so glass and water are
sharp at any distance.

1. The light and the depth are copied; what the scene does not fill, when it is drawn smaller, gets the colour of its edge.
2. Half the size, two pictures at once: how far each pixel lies behind the focus, 0 to 1, and how far before it, each times the colour. Of four colours the
   brightest counts no more than the second, and none more than a limit.
3. A quarter of the size. Then each side by itself: a Gauss curve of eight samples across and down, or a disk of 25 samples; and back to half the size.
4. The sides are laid over the sharp picture. Behind the focus the sharp one stays for the first quarter of the way; before it the blur reaches over edges.

A stage gives the distance of the focus, the metres that are sharp round it, the ways to the complete blur, the width of the curve, the limit, the kind, and
which sides count. `dof_setting.bxon` has 1,730 records like that, but nothing reads the file (measured).

### 9.9 Blurs and faults that the game calls for

Four effects do not come from a stage's record, and a fifth changes what comes from it. The game's code
asks for them through one object, 0x14372A0D0, and never touches the renderer itself. It is reached by 85 calls and 37 writes, and all that ask for an
effect are below (measured, by a search for its address; what each does is read).

- 0x14035B290 moves its numbers on by a frame (`CGameTask`, `CTitleTask`). 0x14035A120 hands them to `GraphicsSettings`, from where 0x1407EDD40 takes
  them to the settings of the chain. 0x14035B880 sets all of it back.
- Byte +0 says whether the object is at work: `CGameTask` and `CTitleTask` set it and clear it, `CTaskMenu` clears it.

| Effect | Settings of the chain | Function | What it takes |
|---|---|---|---|
| feedback blur, as `CameraBlur` | +244, flag +248 | 0x14035BB30 | seconds, strength, decay: it stays for the seconds, then loses the decay's part in every frame, until 0.005. Not while a cross-fade runs |
| feedback blur, as cross-fade | the same | 0x14035BB70 | seconds, strength: falls to 0 in a straight line |
| radial blur | place +144, numbers +152, +156, +160, flags +164, +165 | 0x14035C420 | a place in the world, A, B, seconds: A / 5 goes to +152, B to +160 and falls to 0 in a straight line, +156 is 1 |
| | | 0x14035C3D0 | the same with a number for +156 |
| | | 0x14035C570 | the same, A as it is, with flag +165 |
| | | 0x14035C480 | a place on the screen, 0 to 1 |
| | | 0x14035C000 | an angle: its sine and cosine are the place, and +165 is set |
| | | 0x14035C5C0, 0x14035C660 | pixels of the screen |
| | | 0x14035C4F0 | all numbers at once, and nothing falls |
| diffusion filter | +476, +480, flag +484 | 0x14035BF80 | two numbers, and for each the seconds to rise, to stay and to fall; the first goes to +480, the second to +476 |
| glitch | +440 to +468, flag +472 | 0x14035C0C0 | the name of a record in `glitch_param.bxon`, and the way there from the one before |
| | | 0x14035BBC0 | the same file, for a moment, with some chance in the numbers |
| less colour | saturation, +176 | 0x14035C370 | on or off, and what the stage's saturation is multiplied with |

**Who calls them.** Classes from RTTI, the way up to them by calls and vtables (measured); the names of the Lua commands are those of the scripts' table.
A bare address is a caller for which no class was found.

| Who | Functions |
|---|---|
| events of the scripts, `ScriptEventItem` slot 1, in 0x140397930 | a list of effects with a time each, by kind (+72): 1 camera blur, 2 radial blur in the world or on the screen, 3 cross-fade, 4 radial blur by an angle, **5 diffusion filter, the only place that asks for it**. A second list sets the radial blur anew (0x14039975C), and a third one single numbers of both (0x14039B22E) |
| Lua: `_SetRadialBlur` 0x140700C60, `_SetRadialBlurSnow` 0x140700DA0, `_SetCrossFade` 0x1406F87D0, `_SetGlitchFilter` 0x1406FB3F0 | one each |
| commands of an action (docs/formats/actions.md): type 149 0x14067A5E0; type 151 0x14067E0E0, by 0x14069C960 (read; for one magic alone) | camera blur; radial blur in the world, with a number for +156 |
| command of type 150, 0x14067E080 (read) | glitch |
| the same commands when they are over: `snow::command::CameraBlur::Work` 0x140553CC0, `RadialBlur::Work` 0x140553D90 (destructors) | set theirs to 0 |
| the player, `snow::ActorPlayable`: hit (slot 171, 0x1406AC6B0) | glitch |
| the player: messages (slot 180, 0x1406C4E60, 0x1406A8C90), slot 313 (0x1406C4430); 0x140629230, which `ActorPlayable` and `ActionMagicController` reach | radial blur |
| slow time for the player, 0x14063FA30, from `CGameTask`'s frame (inferred from what it does with the clock) | radial blur, numbers +360 to +368 of the player's table, and camera blur, +372 to +380 |
| slot 173 of `BlackLance`, `BlackGLance`, `BlackRoundBlade`, `ActorBlackHand`, `ActorBlackWall`, `ActorBlackZSlash`, `ActorBlackDrainLaser` and `ActorPlayable`, all by 0x1406A6D60; `ActorBlackWall` 0x14062B130; `CActorBomb` 0x140161B50 | radial blur |
| enemies, radial blur in the world | `CActorBoarRide` 0x1400F6590, `CActorCasketBox` 0x1401A1930, `CStateDamageCrash_Human` 0x1401CC1B0 and for Hansel 0x1401DB5A0, `CStateAttackTumble_SVC` 0x1405DBFA0 |
| enemies, radial blur in pixels (0x1403598E0) | the giants' `EarthSpike` 0x1401B2960 and `MeteorSwarm` 0x1401B3540, `DashStab_Hansel` 0x1401CF1E0, `Tackle_Goose` 0x1402729C0, `Attack_GMR` 0x1402CD6D0, `Attack_GMC` 0x1402D2870, `Roar_GMC` 0x1402D4590, and 0x14040CB20 |
| the mermaid, both blurs | `Mermaid1Down` 0x1405E5440, `Mermaid1TentacleStomp` 0x1405EDA50, `Mermaid2Down` 0x1405F8430, `Mermaid2Stomp` 0x1405FAC40, `Mermaid2VoiceBeam` 0x1405FF1F0, `MermaidTentacleAtkVertical` 0x140615600; radial only `Mermaid1VoiceBeam` 0x1405E74A0; camera only `MermaidNeedleExplosion` 0x140634D40, `MermaidNeedleFall` 0x140635920 |
| `StateActionStartCA` 0x1405860D0, `StateDataHookWarp` 0x1405C45E0 | both blurs |
| `StateActionStartCA` 0x1405832C0, `CActorCADummy` 0x14036CC70, both by 0x14036C9A0 | radial blur in pixels |
| `CActorHasScript` slot 2, 0x14011A440: messages (inferred) | both blurs |
| `BattleScCrisisWidgetN` and `D`, 0x1404447B0: little life is left (inferred from the name) | less colour, and camera blur (0x140444F30) |

- In a menu (byte +1, which `SystemHomeRootSequence`, `SystemShortRootSequence`, `OptionMenuRootSequence`, `LargeMapRootSequence`,
  `QuickMagicEditSequence` and `KaineTutorialSequence` set) the glitch has upper limits, +1208 to +1224, which the Lua
  commands `_SetInMenuGlitch...PowerMax` set (0x1406FC3D0 to 0x1406FC490).
- +1229 and +1230 are the options for the dark corners and the mirrored light: with one at 0 a stage's settings do not count (0x14035ACDD, 0x14035AD71).
  0x1403B3E30 and the option menu (0x140494D20) set them, and +1228, which 0x14035A120 does not read: that one is for the smooth edges.
- **Built** are the four blurs, the soft picture and less colour. `ScreenEffects` stands where the object does (the name is ours). Those who ask in ours: the command
  149, the scenes of the story, the three Lua commands for blurs, the small scenes along a path, and the player with less than 30 % of their life left. For that
  `ui_crisis_param` says that the camera shakes, that time stops for a moment, that the last pictures shine through, and that the colours go down to three quarters.
  Not built: the glitch, the blur by pixels, and whoever is not built themselves, among them the hit that takes a combo to its next grade.
- **Shares go by time in ours, on purpose** (`gx/KeptShare.h`). Retail mixes the picture with the one before it by a fixed share a frame, and its frames are never shorter
  than a sixtieth of a second. Ours are, and with 240 frames a second a blur would be gone four times too early. So a share p that stays of a frame becomes p to the power
  of 60 times the frame's seconds, which is p itself at 60 frames a second. That holds for this blur, the smoothing of edges over time, the reflections and the
  shadows in the air.
- **The motion blur is asked for and never drawn.** The action command of type 152 (0x14067C5B0) calls 0x14035C380, and 0x14035B290 lets the number
  fade, but 0x14035A120 does not hand it on, and nobody else reads the object (read; measured by the same search).

---

## 10. Retail's own faults, kept

Ours does the same, so that the pictures are the same.

| Where | What is wrong | When it shows |
|---|---|---|
| water and glass, section 6 | the shaders divide a pixel's place by the whole size and multiply it with the smaller one's part (0x1407EE51B) | the scene is drawn smaller |
| `PassSsaoCompute`, section 6 | works out its places as if the drawn corner were the whole picture | the scene is drawn smaller |
| `PassFurBlur`, sections 6 and 9.5 | the shaders take a length of 0 for every hair; its first half also looks in the wrong place in a smaller scene | the fur is not blurred at all |
| `PassVolumeFog`, section 9.7 | the blur has no depth to stop at, and counts the middle pixel twice | always; hardly visible |
| `PassShadowVolumeTexture`, section 9.7 | divides 125 cells by 126 | always; not visible |
| `PassSsrCompute`, section 9.1 | every second ray ends on the pixel where it starts | always; the blur hides it |
| the fogs' switches, section 9.3 | are read by nobody | a stage that switches its fog off |
| the colour filter's switch | on the way to the renderer another byte takes its place (0x14036A843), which is 1 for every stage and 0 only without one (0x140366B62): the filter is on in every stage | records that have numbers and the switch off |
| the motion blur, section 9.9 | actions ask for it, and the number goes nowhere | actions with command 152 |
| `LumaPass`, section 8.4 | copies the brightness and reads it back at once (0x1408F3134 and 0x1408F3180), and the replay maps it without a choice (0x14079EB00): the CPU waits for the GPU, and then the GPU for the CPU | every frame of a stage with automatic exposure; section 11 has what it costs |
| the display map, [stage_environment.md](formats/stage_environment.md) | writes the contrast twice and the length of the middle never | no record of the game uses either |
| `DofPass`, section 9.8 | takes the colours a pixel further right and down than the depths that it weighs them with; the disk is laid out in pixels of the whole picture, but used on a quarter of it, so it reaches one pixel far | always; hardly visible |
| the same | `copy_buffer_edge_p` mixes the last drawn column and row with the ones before them, half and half | the scene is drawn smaller |
| `ColorFilterPass`, section 8.3 | the matrix for the hue has -0.283 where +0.715 belongs (0x1408FC0CB) | 3 records that turn the hue |
| `LightShaftPass`, section 8.3 | how strong the light is goes by a column of the camera's matrix instead of the row that says where it looks (0x1408FDCB0) | the camera is turned away from the world's axis: the shafts get stronger or weaker with it |
| `ColorFilterPass` | the tint of a lamp goes along one axis instead of across the line of the lamps, since a number is taken from itself (0x14090C78B) | 105 records with a tint |

---

## 11. What a frame costs the GPU

Measured with `capgras --view <map> --show 8 --frames 900 --gpu-times <out.csv>` on a desktop card of the RDNA 2 generation at 1920 x 1080: our program, not the game. Two
timestamps stand round every named range of a frame (`tp::rhi::EventTimer`). Medians of 225 frames in milliseconds, the mean of two runs; for no range
above 0.02 ms were the two runs more than 2.5 % apart. The Direct3D debug layer was on, nobody stood in the maps, and the card's clock was not recorded.

| Pass | village, `a_center_village_01` | harbour, `a_seaside_town_01` | desert, `a_desert_field_01` | library, `a_south_mansion_02` |
|---|---|---|---|---|
| Pre-Z | 0.005 | 0.133 | 0.033 | 0.011 |
| G-Buffer | 0.099 | 0.297 | 0.098 | 0.119 |
| Linear Depth, twice | 0.066 | 0.064 | 0.062 | 0.064 |
| SsaoCompute, SSAOComposite | 0.091 | 0.087 | 0.064 | 0.218 |
| SsrCompute, SsrRayResolve, SsrRayBilateral, SsrComposite | | | | 0.154 |
| DirectionalShadow, ShadowProjection | 0.041 | 0.033 | 0.076 | 0.002 |
| Shadow Volume Texture | 0.022 | 0.012 | 0.021 | 0.011 |
| Group Lighting: which lamp reaches which tile | 0.084 | 0.082 | 0.067 | 0.120 |
| Lighting | 0.072 | 0.058 | 0.029 | 0.085 |
| PseudoLightAccum: for the exposure | 0.033 | 0.029 | 0.022 | 0.045 |
| Texture Sky and its copy | 0.030 | 0.025 | 0.026 | 0.024 |
| Fog | 0.064 | 0.050 | 0.051 | 0.026 |
| Volume Fog: the light in the air | 0.109 | 0.097 | 0.106 | |
| Distortion: the water, with its copy | | 0.232 | 0.022 | |
| Effect Particle | 0.001 | | 0.059 | |
| VelocityPass, TaaPass | 0.120 | 0.094 | 0.075 | 0.119 |
| Heat Shimmer | | | 0.038 | |
| LumaPass, BrightnessPass, KawaseBloomPass | 0.155 | 0.145 | 0.119 | 0.089 |
| LightShaftPass | 0.053 | 0.053 | 0.045 | |
| ColorFilterPass | 0.039 | 0.039 | 0.039 | 0.040 |
| FxaaPass, DisplayMap, OETF | 0.085 | 0.081 | 0.066 | 0.085 |
| **all the work** | **1.26** | **1.71** | **1.22** | **1.30** |
| **from the first command to the last, with waits** | **2.6 to 2.9** | **6.0 to 6.3** | **3.6 to 4.0** | **1.2 to 1.5** |

The rows make up 92 to 94 % of the work; the rest is what lies between the ranges, and passes under 0.01 ms. The depth of field is off in these views.

- **Work and time are two things.** The first numbers said 1.3 ms for `OETF`, a single draw over the picture that takes 0.03. The GPU was faster than the
  thread that replays the commands, and the time it spent waiting counted for whatever range was open. So the timer gives the replay a head start: 40 copies
  of 64 MB in front of each frame, 4.4 ms that count for nobody.
- **The largest wait is retail's own.** `LumaPass` reads the brightness back in the frame that made it (section 10). The CPU stops until the GPU is done; then the
  GPU has nothing to do for 0.3 ms, and another 1.3 to 1.4 ms go by in `OETF`. The library has a fixed exposure, so nothing is read back, and neither wait is
  there. That the second one belongs to the readback is inferred from that. The result is used two frames later anyway, so it could be read then
  (inferred, not tried); ours waits as retail does.
- **Neither game stands still for it.** Retail hands the lists of the frame before to its replay thread at the start of a frame (0x14006929A), works out the
  next frame meanwhile, and waits only at its end (0x140069491, read). The readback holds up that thread, so it costs a frame time only when replay and GPU
  together take longer than the game's own work. Ours has the same order.
- **The rest of the waiting is for the CPU.** In the harbour the replay takes 5.4 to 5.8 ms, with the debug layer, and the pre-Z and the G-buffer wait 1.4 and
  1.6 ms for their draws. Retail has a second thread for the replay, but only from 2,000 commands on (`CommandDeferredThread`, 0x14079F2F0, not
  built yet), and none of these views has as many (measured).

---

## 12. What the shaders ask for, and what they get

The shaders are the game's own, and their reflection names all that they read. So what is missing in the renderer can be counted instead of looked for. Two checks do
it; both are ours:

- `capgras_files materials <game folder>` chooses the shaders for **every material of the game in every pass**, as the renderer does, and lists what they want that
  the material does not bring itself. 6,133 materials of 31 master materials, in two seconds, without a graphics card.
- `capgras ... --frames N --check-bindings <out.csv>` looks at **every draw and dispatch of a run**, right before it goes to Direct3D: textures, buffers, samplers,
  constant buffers, outputs and vertex streams that a shader reads and that are not bound, and numbers in constant buffers that a shader uses and that were 0 in
  every draw. It covers the whole frame, also what no material is behind.

**By pass** (measured on 2026-12-22; "wanted" is what the renderer has to give, by name, vertices left out):

| Pass | Materials | Wanted | Not given |
|---|---|---|---|
| `pre_z_pass` | 5,668 | 5 | 0 |
| `gbuffer_pass` | 5,668 | 14 | 0 |
| `shadow_pass` | 5,000 | 6 | 0 |
| `dp_shadow_pass` | 5,000 | 6 | the pass itself: shadows of point lights, which no level has |
| `tr_pass` | 336 | 14 | 2, for meshes at many places: `gInstanceTransforms` and `gInstanceIndices`. Retail does not have the names either |
| `distortion_pass` | 128 | 29 | 0 |
| `distortion_tr_pass` | 100 | 15 | 2, as `tr_pass` |

No material is without a shader in a pass that has a program for it. 919 materials want second texture coordinates, and some shapes do not have them.

**Switches of the shaders that the owner of a mesh sets.** 0x140046390 (read), which makes a mesh of the game, sets them from a record that its owner fills, and the numbers
that belong to them are parameters of the mesh's own materials. An actor answers for each switch with a function of its own, so its class decides (measured in the vtables):

| Switch | Programs | Parameters | Who has it | Built |
|---|---|---|---|---|
| `TPSVAR_ENABLE_DITHER` | 31 | `gAppDitherAlpha` | every actor with a model | yes |
| `TPSVAR_ENABLE_ALPHA_DISSOLVE` | 30 | `gAppAlpha`, `gDissolve...` (eight), `gAppDissolveSphere...` | people, enemies, animals, the player, actors of scenes | `gAppAlpha` |
| `TPSVAR_ENABLE_COLOR_MATRIX` | 31 | `gAppColorMatrixRow0` to `2` | who has a flag for it | no |
| `TPSVAR_ENABLE_FLASH_EMISSIVE` | 18 | `gAppFlashEmissive` | one kind of enemy | no |
| `TPSVAR_ENABLE_RIM_EMISSIVE` | 16 | `gAppRimColor` | everybody with a life, weapons, the book | yes |
| `TPSVAR_ENABLE_SCANLINE` | 29 | `gAppScanlineParam` | who has a flag for it | no |
| `TPSVAR_VERTEX_GLITCHING` | 61 | `gVertexSmallGlitch...`, `gVertexBigGlitch...` | who has a flag for it | no |
| `TPSVAR_ENABLE_WORLD_OVERRIDE` | 4, those of the eyes | `gAppWorldRow0` to `2`, `gApp1WorldRow0` to `2` | who has eyes | yes |

`TPUVAR_ENABLE_WETNESS` is a switch of the materials, which the same record can set as well (`gWetness`).

**Fading near the camera** (read: 0x140152310, 0x1406B57C0, 0x140159290). Who comes too near to the camera loses more and more pixels to a pattern of 4 by 4. `game_camera_param`
says how near: companions, enemies and people are whole from 1.5 m on and gone at 0.5 m, by the way to their waist (0x1400BEB70); the player is whole from 0.5 m on and
gone at 0.4 m, by the way to the line between feet and eyes. The weapon goes with the player. While a scene plays nobody fades. 31 models have balls of their own for that in
`camera_dither_collision` instead (0x14015CC90, read): giants, large machines and the dark hands. While the camera that follows the player is within one, or half a metre next to it, only 0.35 of
such a model is seen (0.2 of a hand); it comes and goes within a tenth of a second. Not built: people of a crowd, who also fade when they are small in the picture.

**Edges that light up** (read: 0x140156FE0, 0x1406A7760, 0x1406A56E0, 0x1406A5B40, 0x140156C60). `model_rim_flash` has 45 flashes by name (measured): for how long or until
somebody ends it, a colour, a strength and how close to the edge it stays, each between two ends on a wave of rise, hold, fall and rest, and seconds for coming and going. A
model can have several; the one with the higher rank covers the others, and while it comes or goes they shine through. The colour goes to the power of 2.2, times the strength.
Who asks: the commands 134 and 135 of an action ([actions.md](formats/actions.md)) for a blow that is charged, somebody who uses a thing, a magic for which there is not enough
power, and two commands of the scripts. Not built: the new weapon's (0x1406C4D50), those of what a magic drains, and of whom one attack of the companion has marked.

**Dissolving** (read: 0x1400FCFB0, 0x140158E20). An enemy that comes out of nothing takes shape within a second, and one that is dead vanishes within three, along the noise of
its materials (`gAppAlpha`). A group can also come one after the other. In some scenes of the story models
dissolve in a ball that grows, with an edge that glows (`gAppDissolveSphere...`, 0x140049760, read; [event_scenes.md](formats/event_scenes.md)). Black smoke (effect 158, or 598 for the
largest) stands where an enemy takes shape, 0.4 times as large for the small ones, and both its coming and its going are heard (0x140194160, 0x1401940E0, 0x140196CA0
and 0x140197030, read). Not built: that in the places where enemies look like data, which have other sizes and sounds.

**The eyes** are built. Their shaders bend what lies behind the cornea by the way the eyeball looks, and take that way from the mesh's own matrix, which for somebody with
bones is no way at all. With the switch on they have a matrix for each eyeball: its bone, turned by (0, -90, 180) degrees (0x14015BA60 and 0x140151410, read). Who has
bones named `LeftEye` or `RightEye` gets it (0x140151550), and people, players, companions and actors of scenes always. Without it the iris slid away from the
pupil's place, the further the more somebody faced away from one side of the world, up to an eye that was all white (measured).

**In a run** (measured: the plains with people, a harbour, a library, a desert, and the title after ending D; 1.4 million draws and dispatches). What is left:

| Where | What | Why |
|---|---|---|
| Shadow Volume Texture | the four shadow maps | in the first frame, and in a scene without a sun; retail has a white picture there (inferred) |
| UI | `tex_alpha`, `cbScreen` of `tanda_2d_p` | only read for retail's masks; ours cuts the pictures instead ([tanda.md](formats/tanda.md)) |
| shadow maps | slope and normal offset are 0 | so say the stages' records |
| fogs, sky, bloom, local sky | single numbers | the stage has them at 0 |

---

## 13. Not established yet

- The rest of `SceneTraverse` (lists of nodes, shadow maps); most of the System vtable (42 slots, about 14 read).
- `SetupPassResource` (`sub_14089EF60`): whether transient targets alias memory.
- Which targets each pass writes (section 8.1 has their formats).
- The PSO cache (`PipelineStateManager`, `PipelineStateEntity`) and the descriptor-set layout builder.
- The CommandDeferredThread split in detail.
- What most passes of the post-effect chain do in detail, and `tp::tanda`'s renderer.
- What slot 7-9 counters and the pass ids are used for.

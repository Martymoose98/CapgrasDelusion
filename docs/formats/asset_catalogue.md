# Asset catalogue: every type in the game

Source: `python tools/replicant_pack.py census <game folder> --csv census.csv` (2026-12-03), which
reads the header part of all 19,162 PACKs (0 failures) - 107,735 entries: 19,162 assets and 88,573 files. The DLC adds
473 PACKs, also with 0 failures. The raw output is not in this repository; the command above rebuilds it.

Top-level folders (files in `info.arc`): `snow` 6,479, `bg` 5,756, `chara` 2,489, `old_resource` 1,487, `effect`
1,210, `gimmick` 895, `material` 199, `level` 155, `motion` 151, `ui` 150, `conv_resource` 128, `param` 54,
`system` 7, `movie` 1, `sound` 1.

## libtp formats (BXON header documents) - 92 types

| Type | Count | Extension | Notes |
|---|---|---|---|
| tpXonAssetHeader | 19,162 | `.xap` | every PACK's asset (`pack_bxon.md`) |
| tpGxTexHead | 18,220 | `.<role>.rtex` | textures (`textures.md`) - roles: bc 4,431, n 4,105, orm 4,042, (none) 3,449, linear 626, e 374, bm 274, noise 108, cv 107, n.linear 101, orm.linear 92, s 68, maskc 65, maskd 63, th 54, mask 52, ao 35, l 22, d 21, lm 20, dn 10, bc2 10, im 8 |
| tpGxMeshHead | 3,681 | `.rmesh`, `.lodN.rmesh` | meshes (`meshes_materials.md`): base 3,084, lod1 308, lod2 233, lod3 56 |
| WidgetParam | 414 | `.bxon` | UI widgets (`ui/`) |
| ActionCommandParam | 410 | `.bact` | action command scripts (`snow/`, `param/`) - `tp::fwk::ResActionCommand` |
| TimingParamPackage | 297 | `.bxon` | timing tables (`snow/`) |
| tpEffectResourceInfo | 186 | `.bxon` | libtp effect resources (`effect/`), beside `.efd` |
| ExEnvironmentSettings | 178 | `.bxon` | per-area environment (`param/`) |
| WindEnvironmentSettings | 161 | `.bxon` | per-area wind |
| tpTandaParam | 146 | `.tanda` | Tanda UI layouts (`ui/`) |
| LevelData | 69 | `.blvl` | levels (`level/`): [levels.md](levels.md) |
| EventCurveParamPackage | 39 | `.bxon` | event curves |
| OptionSettingItemListParam | 30 | `.bxon` | options menu |
| tpMotPhyBoneCollision | 16 | `.pbc` | physics-bone collision (`chara/`) |
| EnemyDataExpressionPackage, TutorialInfoParamList | 9 each | `.bxon` | |
| tpTandaFontSdfParam | 5 | | SDF fonts |
| EffectAnotherNamePackage, tpGraphicsQualitySettings | 4 each | | |
| AppMeshAssetParamData | 2 | | |
| one each | 72 types | | AbilityEditIconParam, ActorDecalSettingPackage, ActorStageMoveParamPackage, AppMeshLODParamData, AutoBattleSettingPackage, AutoExposurePreset, BaseEnvironmentSettings, BattleStatusSetting, BloomSettings, BoarrideParamPackage, CameraShakeParamPackage, ColorGradingPreset, CurveParamPackage, DOFSettings, DecalGenerateParamTable, DecalSystemParam, DifficultParamPackage, DisplayMapPreset, DocumentsInfoParamList, DuplicateKaineParamPackage, EffectAlphaSettings, EffectViewerSettingList, EnemyBloodSettingPackage, EnemyLockOnFlashPackage, EnemySpecPackage, ExclusionStaffListParam, FarmParamPackage, FishingParamPackage, FootStepPackage, GameCameraParamMagicActionEnumTable, GlitchParamPackage, GradationMapSettings, GroundMaterialPackage, KeyBoardIconParam, KeyConfigTypeParam, LightShaftSettings, LightStreakSettings, MagicSpecPackage, ModelRimFlashPackage, ModelShakeParamPackage, MouseIconParam, MovieFadeParamPackage, OriginalStaffRollArrayParam, PadShakeParamPackage, PlatformAchievementParamData, PlatformPresenceParamData, PlayerSeedPackage, PlayerSpecPackage, SSAOSettings, SnowEftNumTable, SnowEventEftNumTable, SnowEventUniqueEftNumTable, SnowOthersEftNumTable, SnowStageEftNumTable, SnowSubQuestParamList, SoundNovelBackGround, SoundParam, StaffRollEnumArrayParam, StatusSpecPackage, UICrisisParamParamData, UIFont, UIIconParam, UIKeyhelpParamParamData, WeaponSpecPackage, WeaponStoryStampParam, WeaponSwingPackage, WhiteBookSpecPackage, bullet_light_package, camera_dither_collision_package, enemy_flex_timing_overwrite_package, physics_bone_param_package, tpXonIDEnumDataBundle |

## Raw formats (no BXON; identified by the first four bytes) - 35 magics

"Identification" is **measured** where a string or the exe names it, otherwise **inferred** from the extension, the
folder and the bytes.

| Magic | Count | Extensions | Identification |
|---|---|---|---|
| `TPSB` | 33,366 | `<number>.shbin`, `.shbin` | precompiled shaders (`material/` 32,857, `system/` 509); measured by folder |
| `tQ\x10\xAD` | 21,763 | `.ps_sse`, `.system_sse` | Enlighten precomputed data, SSE platform build: probe sets and radiosity systems (`level/`); inferred from `tp::gi::ResEnlightenProbe` / `ResEnlightenSystem` |
| `EVMT` | 3,451 | `.emtl`, `.emt`, `.emtbakl` | Cavia effect emitters / timelines, played by `cgl::CEmtManager` (inferred) |
| `KPKy` | 1,676 | `.mdvl` 813, `.cmpl` 566, `.cgol` 107, `.pak` 98, `.pakl` 86, `.ps3l` 4, `.binl` 1, `.wepl` 1 | Cavia `KPK` packages of numbered parts ([kpk.md](kpk.md)); `.cgol` = collision (`cgl::collision::CgoData`), `.mdvl` models, `.ps3l` a PS3 leftover; paths inside read `C:/work/snow/main/design/graphic...` |
| `0.2.` + variants | ~1,200 | `.<lang>.cap` | captions: tab-separated text, one file per language (cs ct de en es fr it ja kr) |
| `KPK\x7F` | 870 | `.cmfl` 684, `.efd` 186 | KPK packages of `CMF\x01` motion files (`.cmfl`, names like `dyw010_facial_closedeyes_ad`) and effect data; [kpk.md](kpk.md) |
| `\xEF\xBB\xBF<` | 409 | `.act` 405, `.lvl` 4 | **XML** (UTF-8 BOM): `<xon:Document ...>` event action documents |
| `UVLM` | 364 | `.uvlmap` | Enlighten lightmap UVs (`tp::gi::ResEnlightenLightmapUV`) |
| `CPF\x02`, `CPFd`, `//..` | 464 | `.scrl`, `.scrll` | paths / script lists (`CPF` binary, `//` a text form) |
| `CJF\x01` | 264 | `.cjf` 162, `.cjfs` 102 | skeletons (`tp::mot::ResCJF`, `ResCJFS`); [motion.md](motion.md) |
| `MTMI` | 214 | `.timl` | timing lists with motion names (`SMS010_01_DASH^LO_01`) (`old_resource/timing/`) |
| `CTF\x01`, `CTFg`, `CTFi`, `[def` | 227 | `.ctfl`, `.ctf`, `.pbs` | `CTFi` = physics-bone settings (`tp::mot::ResPBS`), others not identified |
| `ALBD` | 154 | `.albedo` | Enlighten albedo (`tp::gi::ResEnlightenAlbedo`) |
| `sall` | 90 | `.binl` | not identified (`old_resource/`, `conv_resource/`) |
| `CURV` | 22 | `.crvl` | curves |
| `1000`, `1..0`, `2000`, `1100`, `1...` | ~70 | `.<lang>.tkd`, `.inw`, `.raw`, `.txd`, `.tnd` | per-language text data (tab-separated, starting with a version number) |
| `...#` | 8 | `.txt` | staff-roll text |
| `CCF\x02`, `ITD\x01`, `QST\x01` | 3, 1, 1 | `.cpfl`, `.itdll`, `.qstl` | Cavia tables: `ITD` items, `QST` quests (inferred from names) |

Not counted above: the per-language Wwise packages and the movies, which are not PACKs (`audio_movies_text.md`).

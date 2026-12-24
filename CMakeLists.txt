cmake_minimum_required(VERSION 3.24)
project(CapgrasDelusion LANGUAGES C CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "CapgrasDelusion builds with MSVC for x64 only, like the game.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- zstd ----------------------------------------------------------------------------------------------------------
# Downloaded at configure time, so none of its files are in this repository. Only the decoder is built. Its own CMake
# project is too old for current CMake, so SOURCE_SUBDIR names a folder without one and the target is declared here.
include(FetchContent)
FetchContent_Declare(zstd
    GIT_REPOSITORY https://github.com/facebook/zstd.git
    GIT_TAG v1.3.8
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR lib)
FetchContent_MakeAvailable(zstd)

file(GLOB ZSTD_SOURCES CONFIGURE_DEPENDS ${zstd_SOURCE_DIR}/lib/common/*.c ${zstd_SOURCE_DIR}/lib/decompress/*.c)
add_library(zstd_decoder STATIC ${ZSTD_SOURCES})
target_include_directories(zstd_decoder SYSTEM PUBLIC ${zstd_SOURCE_DIR}/lib PRIVATE ${zstd_SOURCE_DIR}/lib/common)
target_compile_definitions(zstd_decoder PRIVATE XXH_NAMESPACE=ZSTD_ ZSTD_LEGACY_SUPPORT=0)
target_compile_options(zstd_decoder PRIVATE /W0)

# ---- Lua -----------------------------------------------------------------------------------------------------------
# The language of the game's scripts, in the version the game has. Downloaded from its makers, like zstd, so none of its files are in this
# repository. The game's scripts were compiled for a machine of 32 bits and write a size in four bytes, where Lua expects the machine's own
# eight: the game's Lua is changed there (0x1403EC660 and 0x1403ECE10, read), and so is ours, in a copy of that one file.
FetchContent_Declare(lua
    URL https://www.lua.org/ftp/lua-5.0.2.tar.gz
    URL_HASH SHA256=a6c85d85f912e1c321723084389d63dee7660b81b8292452b190ea7190dd73bc
    SOURCE_SUBDIR src)
FetchContent_MakeAvailable(lua)

set(LUA_LOADER_OF_THE_GAME ${CMAKE_CURRENT_BINARY_DIR}/lua_loader/lundump.c)
file(READ ${lua_SOURCE_DIR}/src/lundump.c LUA_LOADER)
string(REPLACE "size_t x;" "unsigned int x;" LUA_LOADER_CHANGED "${LUA_LOADER}")
string(REPLACE "TESTSIZE(sizeof(size_t)" "TESTSIZE(sizeof(unsigned int)" LUA_LOADER_CHANGED "${LUA_LOADER_CHANGED}")
string(FIND "${LUA_LOADER_CHANGED}" "unsigned int x;" LUA_SIZE_CHANGED)
string(FIND "${LUA_LOADER_CHANGED}" "TESTSIZE(sizeof(unsigned int)" LUA_TEST_CHANGED)

if(LUA_SIZE_CHANGED EQUAL -1 OR LUA_TEST_CHANGED EQUAL -1)
    message(FATAL_ERROR "Lua's lundump.c is not the one this project knows.")
endif()

file(CONFIGURE OUTPUT ${LUA_LOADER_OF_THE_GAME} CONTENT "@LUA_LOADER_CHANGED@" @ONLY)

file(GLOB LUA_SOURCES CONFIGURE_DEPENDS ${lua_SOURCE_DIR}/src/*.c)
list(FILTER LUA_SOURCES EXCLUDE REGEX "/(ltests|lundump)\\.c$")
add_library(lua STATIC ${LUA_SOURCES} ${LUA_LOADER_OF_THE_GAME} ${lua_SOURCE_DIR}/src/lib/lauxlib.c ${lua_SOURCE_DIR}/src/lib/lmathlib.c)
target_include_directories(lua SYSTEM PUBLIC ${lua_SOURCE_DIR}/include PRIVATE ${lua_SOURCE_DIR}/src)
target_compile_definitions(lua PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(lua PRIVATE /W0)

# MSVC 19.52 gets a line of this file wrong when it optimizes: of `(n == -1) ? 0 : (1 << n)`, the new size of a table, only the shift is
# left. The first table that has to grow then asks for 2^31 places.
set_source_files_properties(${lua_SOURCE_DIR}/src/ltable.c PROPERTIES COMPILE_OPTIONS "/Od")

# ---- our code ------------------------------------------------------------------------------------------------------
add_library(capgras_options INTERFACE)
target_compile_options(capgras_options INTERFACE /W4 /WX /permissive- /utf-8 /Zc:__cplusplus)

# What every library uses to report.
add_library(capgras_log STATIC
    src/capgras/Log.cpp
    src/capgras/Log.h)
target_include_directories(capgras_log PUBLIC src)
target_compile_definitions(capgras_log PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_link_libraries(capgras_log PRIVATE capgras_options)

# The machine that runs the programs of animals and bosses.
add_library(tagscript STATIC
    src/tagscript/Machine.cpp
    src/tagscript/Machine.h
    src/tagscript/Program.cpp
    src/tagscript/Program.h
    src/tagscript/TagScriptMachine.cpp
    src/tagscript/TagScriptMachine.h)
target_include_directories(tagscript PUBLIC src)
target_link_libraries(tagscript PRIVATE capgras_options)

# Stands for the parts of Geomerics' Enlighten that the game links: our own code, from the game's program and files.
add_library(enlighten STATIC
    src/enlighten/BounceResampling.cpp
    src/enlighten/BounceResampling.h
    src/enlighten/CpuWorker.cpp
    src/enlighten/CpuWorker.h
    src/enlighten/DirectInputLighting.cpp
    src/enlighten/DirectInputLighting.h
    src/enlighten/DirectionalVisibility.cpp
    src/enlighten/DirectionalVisibility.h
    src/enlighten/EnvironmentLighting.cpp
    src/enlighten/EnvironmentLighting.h
    src/enlighten/GeoGuid.h
    src/enlighten/GeoHash.cpp
    src/enlighten/GeoHash.h
    src/enlighten/GeoInputStream.cpp
    src/enlighten/GeoInputStream.h
    src/enlighten/IndirectInputLighting.cpp
    src/enlighten/IndirectInputLighting.h
    src/enlighten/InputLight.h
    src/enlighten/IrradianceSolver.cpp
    src/enlighten/IrradianceSolver.h
    src/enlighten/LightEvaluation.cpp
    src/enlighten/LightEvaluation.h
    src/enlighten/LightList.cpp
    src/enlighten/LightList.h
    src/enlighten/MaterialBuffers.cpp
    src/enlighten/MaterialBuffers.h
    src/enlighten/PppiManager.cpp
    src/enlighten/PppiManager.h
    src/enlighten/PreparedLight.cpp
    src/enlighten/PreparedLight.h
    src/enlighten/ProbeBounce.cpp
    src/enlighten/ProbeBounce.h
    src/enlighten/ProbeSolver.cpp
    src/enlighten/ProbeSolver.h
    src/enlighten/RadDataBlock.cpp
    src/enlighten/RadDataBlock.h
    src/enlighten/RadProbeSetCore.cpp
    src/enlighten/RadProbeSetCore.h
    src/enlighten/SolverParts.cpp
    src/enlighten/SolverParts.h
    src/enlighten/SystemDataBlock.cpp
    src/enlighten/SystemDataBlock.h
    src/enlighten/Vec128.h)
target_include_directories(enlighten PUBLIC src)
target_compile_definitions(enlighten PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_link_libraries(enlighten PRIVATE capgras_log capgras_options)

add_library(libtp STATIC
    src/capgras/ByteRange.h
    src/capgras/Stopwatch.h
    src/libtp/effect_lib/CEffect.cpp
    src/libtp/effect_lib/CEffect.h
    src/libtp/effect_lib/CEffectCrossParts.cpp
    src/libtp/effect_lib/CEffectCrossParts.h
    src/libtp/effect_lib/CEffectMan.cpp
    src/libtp/effect_lib/CEffectMan.h
    src/libtp/effect_lib/CEffectPartsBase.cpp
    src/libtp/effect_lib/CEffectPartsBase.h
    src/libtp/effect_lib/CEffectPartsDraw.cpp
    src/libtp/effect_lib/CEffectTraceParts.cpp
    src/libtp/effect_lib/CEffectTraceParts.h
    src/libtp/effect_lib/CEffectTwoPointTraceParts.cpp
    src/libtp/effect_lib/CEffectTwoPointTraceParts.h
    src/libtp/effect_lib/CParticleStatus.h
    src/libtp/effect_lib/CRingBuff.cpp
    src/libtp/effect_lib/CRingBuff.h
    src/libtp/effect_lib/EffectCurve.cpp
    src/libtp/effect_lib/EffectCurve.h
    src/libtp/effect_lib/EffectDrawList.cpp
    src/libtp/effect_lib/EffectDrawList.h
    src/libtp/effect_lib/EffectHarmonics.cpp
    src/libtp/effect_lib/EffectHarmonics.h
    src/libtp/effect_lib/EffectMath.cpp
    src/libtp/effect_lib/EffectMath.h
    src/libtp/effect_lib/EffectRandom.h
    src/libtp/effect_lib/EffectShaders.cpp
    src/libtp/effect_lib/EffectShaders.h
    src/libtp/effect_lib/EffectSolidShaders.cpp
    src/libtp/effect_lib/EffectSolidShaders.h
    src/libtp/effect_lib/EffectTextures.cpp
    src/libtp/effect_lib/EffectTextures.h
    src/libtp/effect_lib/EmtPlayer.cpp
    src/libtp/effect_lib/EmtPlayer.h
    src/libtp/effect_lib/SimplexNoise.cpp
    src/libtp/effect_lib/SimplexNoise.h
    src/libtp/eft/EfdRecords.h
    src/libtp/eft/ResEfd.cpp
    src/libtp/eft/ResEfd.h
    src/libtp/fnd/Hash.cpp
    src/libtp/fnd/Hash.h
    src/libtp/fnd/RelPtr.h
    src/libtp/fnd/SafeHandle.h
    src/libtp/fnd/SharedHandle.h
    src/libtp/fnd/Text.h
    src/libtp/fs/File.cpp
    src/libtp/fs/File.h
    src/libtp/fwk/ActionCommandExecutor.cpp
    src/libtp/fwk/ActionCommandExecutor.h
    src/libtp/fwk/Actor.cpp
    src/libtp/fwk/Actor.h
    src/libtp/fwk/ActorManager.cpp
    src/libtp/fwk/ActorManager.h
    src/libtp/fwk/GameLoopTask.h
    src/libtp/fwk/GameLoopTaskManager.cpp
    src/libtp/fwk/GameLoopTaskManager.h
    src/libtp/fwk/ResActionCommand.cpp
    src/libtp/fwk/ResActionCommand.h
    src/libtp/fwk/ResourceManager.cpp
    src/libtp/fwk/ResourceManager.h
    src/libtp/fwk/Scene.cpp
    src/libtp/fwk/Scene.h
    src/libtp/fwk/Win32Application.cpp
    src/libtp/fwk/Win32Application.h
    src/libtp/fwk/tanda/RenderProcessDefault.cpp
    src/libtp/fwk/tanda/RenderProcessDefault.h
    src/libtp/gi/AlbedoMap.cpp
    src/libtp/gi/AlbedoMap.h
    src/libtp/gi/EnlightenAssets.h
    src/libtp/gi/GiManager.cpp
    src/libtp/gi/GiManager.h
    src/libtp/gi/LightmapUvMap.cpp
    src/libtp/gi/LightmapUvMap.h
    src/libtp/gi/LightProbes.h
    src/libtp/gi/ResEnlightenAlbedo.h
    src/libtp/gi/ResEnlightenLightmapUV.cpp
    src/libtp/gi/ResEnlightenLightmapUV.h
    src/libtp/gi/ResEnlightenProbe.h
    src/libtp/gi/ResEnlightenSystem.h
    src/libtp/gi/RuntimeManager.cpp
    src/libtp/gi/RuntimeManager.h
    src/libtp/gx/BrightnessPass.cpp
    src/libtp/gx/BrightnessPass.h
    src/libtp/gx/ColorFilterPass.cpp
    src/libtp/gx/ColorFilterPass.h
    src/libtp/gx/ConeShape.cpp
    src/libtp/gx/ConeShape.h
    src/libtp/gx/CopyPass.cpp
    src/libtp/gx/CopyPass.h
    src/libtp/gx/CylinderShape.cpp
    src/libtp/gx/CylinderShape.h
    src/libtp/gx/DepthUpsamplePass.cpp
    src/libtp/gx/DepthUpsamplePass.h
    src/libtp/gx/DiffusionFilterPass.cpp
    src/libtp/gx/DiffusionFilterPass.h
    src/libtp/gx/DisplayMapPass.cpp
    src/libtp/gx/DisplayMapPass.h
    src/libtp/gx/DofPass.cpp
    src/libtp/gx/DofPass.h
    src/libtp/gx/FeedbackBlurPass.cpp
    src/libtp/gx/FeedbackBlurPass.h
    src/libtp/gx/FxaaPass.cpp
    src/libtp/gx/FxaaPass.h
    src/libtp/gx/GlitchPass.cpp
    src/libtp/gx/GlitchPass.h
    src/libtp/gx/GxCentral.cpp
    src/libtp/gx/GxCentral.h
    src/libtp/gx/GxRenderSystem.cpp
    src/libtp/gx/GxRenderSystem.h
    src/libtp/gx/HeatShimmerPass.cpp
    src/libtp/gx/HeatShimmerPass.h
    src/libtp/gx/IcosahedronShape.cpp
    src/libtp/gx/IcosahedronShape.h
    src/libtp/gx/IMotionBinder.h
    src/libtp/gx/IPfxPass.h
    src/libtp/gx/KawaseBloomPass.cpp
    src/libtp/gx/KawaseBloomPass.h
    src/libtp/gx/KeptShare.h
    src/libtp/gx/LightShaftPass.cpp
    src/libtp/gx/LightShaftPass.h
    src/libtp/gx/LightStreakPass.cpp
    src/libtp/gx/LightStreakPass.h
    src/libtp/gx/LumaPass.cpp
    src/libtp/gx/LumaPass.h
    src/libtp/gx/Material.cpp
    src/libtp/gx/Material.h
    src/libtp/gx/MaterialInstance.cpp
    src/libtp/gx/MaterialInstance.h
    src/libtp/gx/MaterialPipeline.cpp
    src/libtp/gx/MaterialPipeline.h
    src/libtp/gx/MeshAsset.cpp
    src/libtp/gx/MeshAsset.h
    src/libtp/gx/MeshHead.cpp
    src/libtp/gx/MeshHead.h
    src/libtp/gx/PartVisibility.h
    src/libtp/gx/PassBindings.cpp
    src/libtp/gx/PassBindings.h
    src/libtp/gx/PassConstants.h
    src/libtp/gx/PassProgram.cpp
    src/libtp/gx/PassProgram.h
    src/libtp/gx/PfxSettings.h
    src/libtp/gx/PfxSystem.cpp
    src/libtp/gx/PfxSystem.h
    src/libtp/gx/PictureTarget.cpp
    src/libtp/gx/PictureTarget.h
    src/libtp/gx/MeshLightmap.h
    src/libtp/gx/MeshSwitches.h
    src/libtp/gx/ResMesh.cpp
    src/libtp/gx/ResMesh.h
    src/libtp/gx/ResShader.cpp
    src/libtp/gx/ResShader.h
    src/libtp/gx/ResTexture.cpp
    src/libtp/gx/ResTexture.h
    src/libtp/gx/SceneCulling.cpp
    src/libtp/gx/SceneCulling.h
    src/libtp/gx/SceneDecal.h
    src/libtp/gx/SceneExposure.cpp
    src/libtp/gx/SceneExposure.h
    src/libtp/gx/SceneFog.h
    src/libtp/gx/SceneLight.h
    src/libtp/gx/SceneSpotLight.cpp
    src/libtp/gx/SceneSpotLight.h
    src/libtp/gx/SceneMesh.cpp
    src/libtp/gx/SceneMesh.h
    src/libtp/gx/Skylight.cpp
    src/libtp/gx/Skylight.h
    src/libtp/gx/TaaPass.cpp
    src/libtp/gx/TaaPass.h
    src/libtp/gx/TexHead.cpp
    src/libtp/gx/TexHead.h
    src/libtp/gx/VelocityPass.cpp
    src/libtp/gx/VelocityPass.h
    src/libtp/hid/Keyboard.cpp
    src/libtp/hid/Keyboard.h
    src/libtp/hid/Mouse.cpp
    src/libtp/hid/Mouse.h
    src/libtp/hid/Pad.cpp
    src/libtp/hid/Pad.h
    src/libtp/math/BoundingBox.cpp
    src/libtp/math/BoundingBox.h
    src/libtp/math/Frustum.cpp
    src/libtp/math/Frustum.h
    src/libtp/math/KeyCurve.cpp
    src/libtp/math/KeyCurve.h
    src/libtp/math/KMath.cpp
    src/libtp/math/KMath.h
    src/libtp/math/VectorMath.h
    src/libtp/math/XorShift128.h
    src/libtp/mot/AimAxis.cpp
    src/libtp/mot/AimAxis.h
    src/libtp/mot/BonePose.cpp
    src/libtp/mot/BonePose.h
    src/libtp/mot/CMotionManagerBase.cpp
    src/libtp/mot/CMotionManagerBase.h
    src/libtp/mot/CPhysicalBoneCollision.cpp
    src/libtp/mot/CPhysicalBoneCollision.h
    src/libtp/movie/MovieReaderWin.cpp
    src/libtp/movie/MovieReaderWin.h
    src/libtp/mot/Cjf.cpp
    src/libtp/mot/Cjf.h
    src/libtp/mot/CjfBinder.cpp
    src/libtp/mot/CjfBinder.h
    src/libtp/mot/Cmf.cpp
    src/libtp/mot/Cmf.h
    src/libtp/mot/Damping.h
    src/libtp/mot/MotionChannel.cpp
    src/libtp/mot/MotionChannel.h
    src/libtp/mot/MotionPackages.cpp
    src/libtp/mot/MotionPackages.h
    src/libtp/mot/MotionPlayer.cpp
    src/libtp/mot/MotionPlayer.h
    src/libtp/mot/Pbc.cpp
    src/libtp/mot/Pbc.h
    src/libtp/mot/Pbs.cpp
    src/libtp/mot/Pbs.h
    src/libtp/mot/PhysicsBone.cpp
    src/libtp/mot/PhysicsBone.h
    src/libtp/mot/PhysicsBoneSet.cpp
    src/libtp/mot/PhysicsBoneSet.h
    src/libtp/mot/PoseInertia.cpp
    src/libtp/mot/PoseInertia.h
    src/libtp/mot/ResCJF.cpp
    src/libtp/mot/ResCJF.h
    src/libtp/mot/ResMotionPack.cpp
    src/libtp/mot/ResMotionPack.h
    src/libtp/mot/ResPBC.h
    src/libtp/mot/ResPBS.h
    src/libtp/res/ArchiveFileParam.h
    src/libtp/res/Asset.h
    src/libtp/res/AssetArchive.cpp
    src/libtp/res/AssetArchive.h
    src/libtp/res/AssetArchiveContainer.cpp
    src/libtp/res/AssetArchiveContainer.h
    src/libtp/res/CtfTable.h
    src/libtp/res/DecompressZstd.cpp
    src/libtp/res/DecompressZstd.h
    src/libtp/res/Kpk.cpp
    src/libtp/res/Kpk.h
    src/libtp/res/PieceStream.cpp
    src/libtp/res/PieceStream.h
    src/libtp/res/ResFile.h
    src/libtp/res/ResXonAssetParam.h
    src/libtp/res/Resource.cpp
    src/libtp/res/Resource.h
    src/libtp/res/ResourceLoader.cpp
    src/libtp/res/ResourceLoader.h
    src/libtp/res/ResourcePack.cpp
    src/libtp/res/ResourcePack.h
    src/libtp/rhi/BindingAudit.cpp
    src/libtp/rhi/BindingAudit.h
    src/libtp/rhi/CommandList.cpp
    src/libtp/rhi/CommandList.h
    src/libtp/rhi/CommandQueue.cpp
    src/libtp/rhi/CommandQueue.h
    src/libtp/rhi/DescriptorSet.cpp
    src/libtp/rhi/DescriptorSet.h
    src/libtp/rhi/Device.cpp
    src/libtp/rhi/Device.h
    src/libtp/rhi/EventTimer.cpp
    src/libtp/rhi/EventTimer.h
    src/libtp/rhi/Format.cpp
    src/libtp/rhi/Format.h
    src/libtp/rhi/PipelineState.cpp
    src/libtp/rhi/PipelineState.h
    src/libtp/rhi/ReferenceObject.h
    src/libtp/rhi/Resources.cpp
    src/libtp/rhi/Resources.h
    src/libtp/rhi/Shader.cpp
    src/libtp/rhi/Shader.h
    src/libtp/rhi/StateCache.cpp
    src/libtp/rhi/StateCache.h
    src/libtp/rhi/Swapchain.cpp
    src/libtp/rhi/Swapchain.h
    src/libtp/rs/ColorGradingTextureUpdater.cpp
    src/libtp/rs/ColorGradingTextureUpdater.h
    src/libtp/rs/ComputePass.cpp
    src/libtp/rs/ComputePass.h
    src/libtp/rs/DynamicResolution.cpp
    src/libtp/rs/DynamicResolution.h
    src/libtp/rs/EffectSpriteDrawer.cpp
    src/libtp/rs/EffectSpriteDrawer.h
    src/libtp/rs/FogConstants.cpp
    src/libtp/rs/FogConstants.h
    src/libtp/rs/FrameConstants.cpp
    src/libtp/rs/FrameConstants.h
    src/libtp/rs/LightUnits.h
    src/libtp/rs/MaterialPassInitializers.cpp
    src/libtp/rs/MaterialPassInitializers.h
    src/libtp/rs/PassBombCylinder.cpp
    src/libtp/rs/PassBombCylinder.h
    src/libtp/rs/PassDOF.cpp
    src/libtp/rs/PassDOF.h
    src/libtp/rs/PassDecal.cpp
    src/libtp/rs/PassDecal.h
    src/libtp/rs/PassEffectGBuffer.cpp
    src/libtp/rs/PassEffectGBuffer.h
    src/libtp/rs/PassEffectParticle.cpp
    src/libtp/rs/PassEffectParticle.h
    src/libtp/rs/PassFog.cpp
    src/libtp/rs/PassFog.h
    src/libtp/rs/PassFurBlur.cpp
    src/libtp/rs/PassFurBlur.h
    src/libtp/rs/PassGlitchNoise.cpp
    src/libtp/rs/PassGlitchNoise.h
    src/libtp/rs/PassGroupLighting.cpp
    src/libtp/rs/PassGroupLighting.h
    src/libtp/rs/PassLighting.cpp
    src/libtp/rs/PassLighting.h
    src/libtp/rs/PassLinearDepthCompute.cpp
    src/libtp/rs/PassLinearDepthCompute.h
    src/libtp/rs/PassMaterialEffects.cpp
    src/libtp/rs/PassMaterialEffects.h
    src/libtp/rs/PassOETF.cpp
    src/libtp/rs/PassOETF.h
    src/libtp/rs/PassPostProcess.cpp
    src/libtp/rs/PassPostProcess.h
    src/libtp/rs/PassPseudoLightAccumBuffer.cpp
    src/libtp/rs/PassPseudoLightAccumBuffer.h
    src/libtp/rs/PassSSAOComposite.cpp
    src/libtp/rs/PassSSAOComposite.h
    src/libtp/rs/PassShadow.cpp
    src/libtp/rs/PassShadow.h
    src/libtp/rs/PassShadowBlur.cpp
    src/libtp/rs/PassShadowBlur.h
    src/libtp/rs/PassShadowVolumeTexture.cpp
    src/libtp/rs/PassShadowVolumeTexture.h
    src/libtp/rs/PassSsaoCompute.cpp
    src/libtp/rs/PassSsaoCompute.h
    src/libtp/rs/PassSsrComposite.cpp
    src/libtp/rs/PassSsrComposite.h
    src/libtp/rs/PassSsrCompute.cpp
    src/libtp/rs/PassSsrCompute.h
    src/libtp/rs/PassTextureSky.cpp
    src/libtp/rs/PassTextureSky.h
    src/libtp/rs/PassVolumeFog.cpp
    src/libtp/rs/PassVolumeFog.h
    src/libtp/rs/SceneBomb.h
    src/libtp/rs/SceneLights.h
    src/libtp/rs/ScreenPass.cpp
    src/libtp/rs/ScreenPass.h
    src/libtp/rs/ShadowCascades.cpp
    src/libtp/rs/ShadowCascades.h
    src/libtp/rs/SunShadowViews.h
    src/libtp/rs/System.cpp
    src/libtp/rs/System.h
    src/libtp/rs/SystemBuffers.cpp
    src/libtp/rs/SystemBuffers.h
    src/libtp/tanda/Node.cpp
    src/libtp/tanda/Node.h
    src/libtp/tanda/ResFontSdf.cpp
    src/libtp/tanda/ResFontSdf.h
    src/libtp/tanda/ResTanda.cpp
    src/libtp/tanda/ResTanda.h
    src/libtp/tanda/TandaParam.cpp
    src/libtp/tanda/TandaParam.h
    src/libtp/tanda/TextLayout.cpp
    src/libtp/tanda/TextLayout.h
    src/libtp/tanda/TextPictures.h
    src/libtp/tanda/Triangles.cpp
    src/libtp/tanda/Triangles.h
    src/libtp/thread/Thread.cpp
    src/libtp/thread/Thread.h
    src/libtp/xon/Bxon.h
    src/libtp/xon/ResXon.h)
target_include_directories(libtp PUBLIC src)
target_compile_definitions(libtp PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_link_libraries(libtp PUBLIC capgras_log enlighten zstd_decoder d3d11 d3dcompiler dinput8 dxgi dxguid mfplat mfreadwrite mfuuid xinput9_1_0 PRIVATE capgras_options)

# The collision of the older engine: what of its library cgl is not in the game's own classes.
add_library(cgl STATIC
    src/cgl/collision/BoxTests.cpp
    src/cgl/collision/BoxTests.h
    src/cgl/collision/CgoData.cpp
    src/cgl/collision/CgoData.h
    src/cgl/collision/CollisionManager.cpp
    src/cgl/collision/CollisionManager.h
    src/cgl/collision/Contacts.h
    src/cgl/collision/MeshContacts.cpp
    src/cgl/collision/PlaceGrid.cpp
    src/cgl/collision/PlaceGrid.h
    src/cgl/collision/ShapeContacts.cpp
    src/cgl/collision/TriangleTests.cpp
    src/cgl/collision/TriangleTests.h
    src/cgl/collision/VectorMath.cpp
    src/cgl/collision/VectorMath.h
    src/cgl/collision/Volumes.cpp
    src/cgl/collision/Volumes.h)
target_link_libraries(cgl PUBLIC libtp PRIVATE capgras_options)

# Stands for the parts of Audiokinetic's Wwise that the game links: our own code, from the public Vorbis specification and the game's files.
add_library(wwise STATIC
    src/wwise/AkERPatterns.cpp
    src/wwise/AkERPatterns.h
    src/wwise/AkEqBand.cpp
    src/wwise/AkEqBand.h
    src/wwise/AkFXTailHandler.h
    src/wwise/AkFastMath.h
    src/wwise/AkGain.cpp
    src/wwise/AkGain.h
    src/wwise/AkMedia.h
    src/wwise/AkPropBundle.cpp
    src/wwise/AkPropBundle.h
    src/wwise/AkRecordReader.h
    src/wwise/AkReverbDsp.cpp
    src/wwise/AkReverbDsp.h
    src/wwise/AkSpeakerPan.cpp
    src/wwise/AkSpeakerPan.h
    src/wwise/AkTransform.h
    src/wwise/AkTypes.h
    src/wwise/AkVorbisCodebook.cpp
    src/wwise/AkVorbisDecoder.cpp
    src/wwise/AkVorbisDecoder.h
    src/wwise/AkVorbisMdct.cpp
    src/wwise/CAkAction.cpp
    src/wwise/CAkAction.h
    src/wwise/CAkAttenuation.cpp
    src/wwise/CAkAttenuation.h
    src/wwise/CAkAudioLibIndex.h
    src/wwise/CAkAudioMgr.cpp
    src/wwise/CAkAudioMgr.h
    src/wwise/CAkBankMgr.cpp
    src/wwise/CAkBankMgr.h
    src/wwise/CAkChainCtx.cpp
    src/wwise/CAkChainCtx.h
    src/wwise/CAkCompressorFX.cpp
    src/wwise/CAkCompressorFX.h
    src/wwise/CAkContainers.cpp
    src/wwise/CAkContainers.h
    src/wwise/CAkDelayFX.cpp
    src/wwise/CAkDelayFX.h
    src/wwise/CAkEffect.h
    src/wwise/CAkEvent.cpp
    src/wwise/CAkEvent.h
    src/wwise/CAkFDNReverbFX.cpp
    src/wwise/CAkFDNReverbFX.h
    src/wwise/CAkFilePackage.cpp
    src/wwise/CAkFilePackage.h
    src/wwise/CAkFxBase.cpp
    src/wwise/CAkFxBase.h
    src/wwise/CAkGuitarDistortionFX.cpp
    src/wwise/CAkGuitarDistortionFX.h
    src/wwise/CAkIndexable.h
    src/wwise/CAkLEngine.cpp
    src/wwise/CAkLEngine.h
    src/wwise/CAkListener.cpp
    src/wwise/CAkListener.h
    src/wwise/CAkMediaCache.cpp
    src/wwise/CAkMediaCache.h
    src/wwise/CAkMeterFX.cpp
    src/wwise/CAkMeterFX.h
    src/wwise/CAkModulator.cpp
    src/wwise/CAkModulator.h
    src/wwise/CAkMusicCtx.cpp
    src/wwise/CAkMusicCtx.h
    src/wwise/CAkMusicNode.cpp
    src/wwise/CAkMusicNode.h
    src/wwise/CAkMusicRenderer.cpp
    src/wwise/CAkMusicRenderer.h
    src/wwise/CAkMusicSwitchCtx.cpp
    src/wwise/CAkMusicSwitchCtx.h
    src/wwise/CAkNodeModifiers.cpp
    src/wwise/CAkNodeModifiers.h
    src/wwise/CAkPBI.cpp
    src/wwise/CAkPBI.h
    src/wwise/CAkPath.cpp
    src/wwise/CAkPath.h
    src/wwise/CAkParameterEQFX.cpp
    src/wwise/CAkParameterEQFX.h
    src/wwise/CAkParameterNodeBase.cpp
    src/wwise/CAkParameterNodeBase.h
    src/wwise/CAkPeakLimiterFX.cpp
    src/wwise/CAkPeakLimiterFX.h
    src/wwise/CAkPlayingMgr.cpp
    src/wwise/CAkPlayingMgr.h
    src/wwise/CAkPositionRepository.cpp
    src/wwise/CAkPositionRepository.h
    src/wwise/CAkRTPCMgr.cpp
    src/wwise/CAkRTPCMgr.h
    src/wwise/CAkRegistryMgr.h
    src/wwise/CAkResampler.cpp
    src/wwise/CAkResampler.h
    src/wwise/CAkRoomVerbFX.cpp
    src/wwise/CAkRoomVerbFX.h
    src/wwise/CAkSinkFile.cpp
    src/wwise/CAkSinkFile.h
    src/wwise/CAkSinkXAudio2.cpp
    src/wwise/CAkSinkXAudio2.h
    src/wwise/CAkSrcLpHpFilter.cpp
    src/wwise/CAkSrcLpHpFilter.h
    src/wwise/CAkStateMgr.cpp
    src/wwise/CAkStateMgr.h
    src/wwise/CAkTransition.cpp
    src/wwise/CAkTransition.h
    src/wwise/CAkURenderer.cpp
    src/wwise/CAkURenderer.h)
target_link_libraries(wwise PUBLIC libtp xaudio2 PRIVATE capgras_options)

add_library(game STATIC
    src/game/ActionCamera.cpp
    src/game/ActionCamera.h
    src/game/ActionCancel.cpp
    src/game/ActionCancel.h
    src/game/ActionCommands.cpp
    src/game/ActionCommands.h
    src/game/ActionDamage.cpp
    src/game/ActionDamage.h
    src/game/ActionEffects.cpp
    src/game/ActionEffects.h
    src/game/ActionStateController.h
    src/game/ActionMagic.cpp
    src/game/ActionMagic.h
    src/game/ActionMagicBlackHand.cpp
    src/game/ActionMagicBlackHand.h
    src/game/ActionMagicController.cpp
    src/game/ActionMagicController.h
    src/game/ActionSounds.cpp
    src/game/ActionSounds.h
    src/game/ActionMarkerRings.cpp
    src/game/ActionMarkerRings.h
    src/game/TargetMarker.cpp
    src/game/TargetMarker.h
    src/game/ActionMarkers.cpp
    src/game/ActionMarkers.h
    src/game/ActionHelp.cpp
    src/game/ActionHelp.h
    src/game/ActionTargetMarkers.cpp
    src/game/ActionTargetMarkers.h
    src/game/ActionTargets.cpp
    src/game/ActionTargets.h
    src/game/ActorActionBody.cpp
    src/game/ActorActionBody.h
    src/game/ActorActionModel.cpp
    src/game/ActorActionModel.h
    src/game/ActorFace.cpp
    src/game/ActorFace.h
    src/game/ActorCrowd.cpp
    src/game/ActorCrowd.h
    src/game/ActorEffects.cpp
    src/game/ActorEffects.h
    src/game/ActorKinds.cpp
    src/game/ActorKinds.h
    src/game/ActorMan.cpp
    src/game/ActorMan.h
    src/game/ActorMovement.cpp
    src/game/ActorMovement.h
    src/game/ActorMotion.cpp
    src/game/ActorMotion.h
    src/game/ActorPhysics.cpp
    src/game/ActorRanges.cpp
    src/game/ActorRanges.h
    src/game/ActorPhysics.h
    src/game/ActorPlayable.cpp
    src/game/ActorPlayable.h
    src/game/ActorState.cpp
    src/game/ActorState.h
    src/game/ActorTask.cpp
    src/game/ActorTask.h
    src/game/ActorBlackHand.cpp
    src/game/ActorBlackHand.h
    src/game/ActorSnowModel.cpp
    src/game/ActorSnowModel.h
    src/game/ActorWhiteBook.cpp
    src/game/ActorWhiteBook.h
    src/game/AppDecalManager.cpp
    src/game/AppDecalManager.h
    src/game/AppSceneEnvironmentManager.cpp
    src/game/AppSceneEnvironmentManager.h
    src/game/AreaMaps.cpp
    src/game/MapSigns.cpp
    src/game/AreaMaps.h
    src/game/AreaPicture.cpp
    src/game/AreaPicture.h
    src/game/AssetManager.cpp
    src/game/AssetManager.h
    src/game/AttackKey.cpp
    src/game/AutoWalk.cpp
    src/game/AttackKey.h
    src/game/BackgroundScene.cpp
    src/game/BackgroundScene.h
    src/game/BattleSense.cpp
    src/game/BattleSense.h
    src/game/BattleStatus.cpp
    src/game/BattleStatus.h
    src/game/BgManager.cpp
    src/game/BgManager.h
    src/game/BattleGaugeWidget.cpp
    src/game/BattleGaugeWidget.h
    src/game/BattleGauges.cpp
    src/game/BattleGauges.h
    src/game/MagicGaugeMarks.cpp
    src/game/MagicGaugeMarks.h
    src/game/ButtonSelectionController.cpp
    src/game/ButtonSelectionController.h
    src/game/BlackLance.cpp
    src/game/BlackLance.h
    src/game/BookMaps.cpp
    src/game/BookNotes.cpp
    src/game/BookParts.cpp
    src/game/BookParts.h
    src/game/BookQuests.cpp
    src/game/BookTabs.cpp
    src/game/BookTabs.h
    src/game/BookWeapons.cpp
    src/game/BookWords.cpp
    src/game/BuddyTurn.h
    src/game/BladeTrail.cpp
    src/game/BladeTrail.h
    src/game/BulletAbility.h
    src/game/BulletAims.cpp
    src/game/BulletAims.h
    src/game/BulletMan.cpp
    src/game/BulletMan.h
    src/game/ButtonHelp.cpp
    src/game/ButtonHelp.h
    src/game/ButtonSigns.cpp
    src/game/ButtonSigns.h
    src/game/CActorAnimal.cpp
    src/game/CActorAnimal.h
    src/game/CActorBodyBase.cpp
    src/game/CActorBodyBase.h
    src/game/CActorEagle.cpp
    src/game/CActorEagle.h
    src/game/CActorGiant.cpp
    src/game/CActorGiant.h
    src/game/CActorGretel.cpp
    src/game/CActorGretel.h
    src/game/CActorHansel.cpp
    src/game/CActorHansel.h
    src/game/CActorHasScript.cpp
    src/game/CActorHasScript.h
    src/game/CActorHasScriptHits.cpp
    src/game/CActorHasScriptNatives.cpp
    src/game/CActorHasScriptPlaces.cpp
    src/game/CActorMachomanLeader.cpp
    src/game/CActorMachomanLeader.h
    src/game/CActorPriest.cpp
    src/game/CActorPriest.h
    src/game/CActorShade.cpp
    src/game/CActorShade.h
    src/game/CActorSmallman.cpp
    src/game/CActorSmallman.h
    src/game/CActorVehicle.cpp
    src/game/CActorVehicle.h
    src/game/CAttacker.cpp
    src/game/CAttacker.h
    src/game/CAudioMan.cpp
    src/game/CAudioMan.h
    src/game/CActor.cpp
    src/game/CActor.h
    src/game/CActorBox.cpp
    src/game/CActorBox.h
    src/game/CActorCasketBox.cpp
    src/game/CActorCasketBox.h
    src/game/CActorDamageDummy.cpp
    src/game/CActorDamageDummy.h
    src/game/CActorDoor.cpp
    src/game/CActorDoor.h
    src/game/CActorHumanNpc.cpp
    src/game/CActorHumanNpc.h
    src/game/CActorModelBase.cpp
    src/game/CActorModelBase.h
    src/game/CActorPartner.cpp
    src/game/CActorPartner.h
    src/game/CActorPartnerFight.cpp
    src/game/CActorVehicleHits.cpp
    src/game/CActorWeapon.cpp
    src/game/CActorWeapon.h
    src/game/CBulletCtrl.cpp
    src/game/CBulletCtrl.h
    src/game/CCamera.cpp
    src/game/CCamera.h
    src/game/CChainCollision.cpp
    src/game/CChainCollision.h
    src/game/CEventMan.cpp
    src/game/CEventMan.h
    src/game/CFixPositionCamera.cpp
    src/game/CFixPositionCamera.h
    src/game/CRailCamera.cpp
    src/game/CRailCamera.h
    src/game/CScriptCamera.cpp
    src/game/CameraLever.cpp
    src/game/CameraLever.h
    src/game/CScriptCamera.h
    src/game/CSnowCameraScripts.cpp
    src/game/ScriptCommandsLooks.cpp
    src/game/ScriptCommandsStates.cpp
    src/game/ScriptCommandsPlayer.cpp
    src/game/CGameTask.cpp
    src/game/CGameTask.h
    src/game/CHandleMan.h
    src/game/CCaptionText.cpp
    src/game/CCaptionText.h
    src/game/CItemDatabase.cpp
    src/game/CItemDatabase.h
    src/game/CLightMan.cpp
    src/game/CLightMan.h
    src/game/CModelMotionManager.cpp
    src/game/CModelMotionManager.h
    src/game/CNormalBullet.cpp
    src/game/CNormalBullet.h
    src/game/CParamSetForVehicle.cpp
    src/game/CParamSetForVehicle.h
    src/game/CPathCamera.cpp
    src/game/CPathCamera.h
    src/game/CPointPathCamera.cpp
    src/game/CPointPathCamera.h
    src/game/CPhysicalChainModelBase.cpp
    src/game/CPhysicalChainModelBase.h
    src/game/CPlayerParam.cpp
    src/game/CPlayerParam.h
    src/game/CRunner.cpp
    src/game/CRunner.h
    src/game/CSaveDataMan.cpp
    src/game/CSaveDataMan.h
    src/game/CScriptMan.cpp
    src/game/CScriptMan.h
    src/game/CSnowCamera.cpp
    src/game/CSnowCamera.h
    src/game/CSnowCameraLooks.cpp
    src/game/CStateBattle.cpp
    src/game/CStateBattle.h
    src/game/CStateBattle_GMC.cpp
    src/game/CStateBattlePatrol.cpp
    src/game/CStateBattlePatrol.h
    src/game/CStateBattle_Hansel.cpp
    src/game/CStateBattle_Hansel.h
    src/game/CStateBattle_Smallman.cpp
    src/game/CStateBattle_Smallman.h
    src/game/CStateBattle_GMC.h
    src/game/CStateDamage.cpp
    src/game/CStateDamage.h
    src/game/CStateDamage_Hansel.cpp
    src/game/CStateDamage_Hansel.h
    src/game/CStateEventTalk.cpp
    src/game/CStateEventTalk.h
    src/game/CStateMachine.h
    src/game/CStateLive.cpp
    src/game/CStateLive.h
    src/game/CStateScript.cpp
    src/game/CStateScript.h
    src/game/CStateSeekByPath.cpp
    src/game/CStateSeekByPath.h
    src/game/CSteeringBird.cpp
    src/game/CSteeringBird.h
    src/game/CSteeringGiant.cpp
    src/game/CSteeringGiant.h
    src/game/CSteeringState.cpp
    src/game/CSteeringState.h
    src/game/CTask.cpp
    src/game/CTask.h
    src/game/CTalkWindow.cpp
    src/game/CTalkWindow.h
    src/game/CTitleTask.cpp
    src/game/CTitleTask.h
    src/game/CameraLook.cpp
    src/game/CameraLook.h
    src/game/CameraDither.cpp
    src/game/CameraDither.h
    src/game/CameraShaker.cpp
    src/game/CameraShaker.h
    src/game/CameraShakes.cpp
    src/game/CameraShakes.h
    src/game/CameraStatus.h
    src/game/CaptionTexts.cpp
    src/game/CMovieMan.cpp
    src/game/CMovieMan.h
    src/game/ChapterMenu.cpp
    src/game/ChapterMenu.h
    src/game/Chapters.cpp
    src/game/Chapters.h
    src/game/CaptionTexts.h
    src/game/CollisionWorld.cpp
    src/game/CollisionWorld.h
    src/game/CompanionMan.cpp
    src/game/CompanionMan.h
    src/game/CrisisPicture.cpp
    src/game/CrisisPicture.h
    src/game/DamageInfo.cpp
    src/game/DamageInfo.h
    src/game/DamageMan.cpp
    src/game/DamageMan.h
    src/game/ShineAreas.cpp
    src/game/ShineAreas.h
    src/game/PadShakes.cpp
    src/game/PadShakes.h
    src/game/Destinations.cpp
    src/game/Destinations.h
    src/game/DoorInterlude.cpp
    src/game/DoorInterlude.h
    src/game/DropItems.cpp
    src/game/DropItems.h
    src/game/EffectMeshes.cpp
    src/game/EffectMeshes.h
    src/game/EffectNumbers.cpp
    src/game/EffectNumbers.h
    src/game/EffectOtherNames.cpp
    src/game/EffectOtherNames.h
    src/game/EnemyGroups.cpp
    src/game/EnemyGroups.h
    src/game/EnemyParam.cpp
    src/game/EnemyParam.h
    src/game/EnemySpec.cpp
    src/game/EnemySpec.h
    src/game/EnvironmentAreas.cpp
    src/game/EnvironmentAreas.h
    src/game/EventActors.cpp
    src/game/EventActors.h
    src/game/EventCaptionBoardWidget.cpp
    src/game/EventCaptionBoardWidget.h
    src/game/EventCards.cpp
    src/game/EventCards.h
    src/game/EventBlurs.cpp
    src/game/EventBlurs.h
    src/game/EventCurves.cpp
    src/game/EventCurves.h
    src/game/EventEffects.cpp
    src/game/EventEffects.h
    src/game/EventLights.cpp
    src/game/EventLights.h
    src/game/EventPast.cpp
    src/game/EventPast.h
    src/game/EventPaths.cpp
    src/game/EventPaths.h
    src/game/EventSceneLists.cpp
    src/game/EventSceneLists.h
    src/game/EventSceneText.cpp
    src/game/EventSceneText.h
    src/game/FightCommands.cpp
    src/game/FightCommands.h
    src/game/FlagPoints.cpp
    src/game/FlagPoints.h
    src/game/FootStepPrinter.cpp
    src/game/FootStepPrinter.h
    src/game/FootSteps.cpp
    src/game/FootSteps.h
    src/game/GameApplication.cpp
    src/game/GameApplication.h
    src/game/GameDifficult.cpp
    src/game/GameDifficult.h
    src/game/GameMenus.cpp
    src/game/GameMenus.h
    src/game/GameOverMenu.cpp
    src/game/GameOverMenu.h
    src/game/GameOverScreen.cpp
    src/game/GameOverScreen.h
    src/game/GameProgress.cpp
    src/game/GameProgress.h
    src/game/GameRandom.cpp
    src/game/GameRandom.h
    src/game/GameSaveData.cpp
    src/game/GameSaveData.h
    src/game/GameSaveDataManager.cpp
    src/game/GameSaveDataManager.h
    src/game/GameSpeed.cpp
    src/game/GameSpeed.h
    src/game/GameWindows.cpp
    src/game/GameWindows.h
    src/game/GroundMaterials.cpp
    src/game/GroundMaterials.h
    src/game/GuardWalk.cpp
    src/game/GuardWalk.h
    src/game/HeadLook.cpp
    src/game/HeadLook.h
    src/game/HitBlood.cpp
    src/game/HitBlood.h
    src/game/HitStatus.h
    src/game/HitEffects.cpp
    src/game/HitEffects.h
    src/game/HitStop.cpp
    src/game/HitStop.h
    src/game/InfoWindow.cpp
    src/game/InfoWindow.h
    src/game/InputManager.cpp
    src/game/InputManager.h
    src/game/ItemUse.cpp
    src/game/ItemUse.h
    src/game/Ladders.cpp
    src/game/Ladders.h
    src/game/ItemNotes.cpp
    src/game/ItemNotes.h
    src/game/LargeMapScreen.cpp
    src/game/LargeMapScreen.h
    src/game/LevelUpNotice.cpp
    src/game/LevelUpNotice.h
    src/game/LerpParameter.h
    src/game/LevelCameras.cpp
    src/game/LevelCameras.h
    src/game/LevelWorkID.cpp
    src/game/LevelWorkID.h
    src/game/LoadingScreen.cpp
    src/game/LoadingScreen.h
    src/game/LookDirection.h
    src/game/MagicMarker.cpp
    src/game/MagicMarker.h
    src/game/MagicSpec.cpp
    src/game/MagicSpec.h
    src/game/MapInfoWindow.cpp
    src/game/MapInfoWindow.h
    src/game/MapPaths.cpp
    src/game/MapPaths.h
    src/game/MenuParams.cpp
    src/game/MenuParams.h
    src/game/MenuParts.h
    src/game/MenuRepeat.h
    src/game/MenuScreen.h
    src/game/MiniMap.cpp
    src/game/MiniMap.h
    src/game/MenuInput.h
    src/game/ModelParts.cpp
    src/game/ModelParts.h
    src/game/CurveManager.cpp
    src/game/CurveManager.h
    src/game/DissolveBall.h
    src/game/ModelRimFlash.cpp
    src/game/ModelRimFlash.h
    src/game/MotionBinder.cpp
    src/game/MotionBinder.h
    src/game/MotionLoan.cpp
    src/game/MotionLoan.h
    src/game/MotionWork.cpp
    src/game/MotionWork.h
    src/game/NameInput.cpp
    src/game/NameInput.h
    src/game/NameInputScreen.cpp
    src/game/NameInputScreen.h
    src/game/OptionList.cpp
    src/game/OptionList.h
    src/game/OptionMenu.cpp
    src/game/OptionMenu.h
    src/game/OptionOverlay.cpp
    src/game/OptionOverlay.h
    src/game/OptionScreen.cpp
    src/game/OptionScreen.h
    src/game/OptionSettings.cpp
    src/game/OptionSettings.h
    src/game/ParameterSet.cpp
    src/game/ParameterSet.h
    src/game/PartPlace.cpp
    src/game/PartPlace.h
    src/game/PartnerSwitch.cpp
    src/game/PartnerSwitch.h
    src/game/PathFile.cpp
    src/game/PathFile.h
    src/game/PathGraph.cpp
    src/game/PathGraph.h
    src/game/PathSounds.cpp
    src/game/PathSounds.h
    src/game/PhysicalChainTables.cpp
    src/game/PhysicalChainTables.h
    src/game/PeopleTalks.cpp
    src/game/PeopleTalks.h
    src/game/PhysicsBoneManager.cpp
    src/game/PhysicsBoneManager.h
    src/game/PhysicsBoneParam.cpp
    src/game/PhysicsBoneParam.h
    src/game/PlaceMath.cpp
    src/game/PlaceMath.h
    src/game/PlaceMover.cpp
    src/game/PlaceMover.h
    src/game/PlayableManager.cpp
    src/game/PlayableManager.h
    src/game/PlayerHits.cpp
    src/game/PlayerInput.cpp
    src/game/PlayerInput.h
    src/game/PlayerCollar.cpp
    src/game/PlayerCollar.h
    src/game/PlayerNeckController.cpp
    src/game/PlayerNeckController.h
    src/game/PlayerRecovery.cpp
    src/game/PlayerRewards.cpp
    src/game/PlayerRecovery.h
    src/game/PlayerSpec.h
    src/game/PlayerWishes.cpp
    src/game/QuestTable.cpp
    src/game/QuestTable.h
    src/game/RadioPlayer.cpp
    src/game/RadioPlayer.h
    src/game/RadioTexts.cpp
    src/game/RadioTexts.h
    src/game/RadioWindow.cpp
    src/game/RadioWindow.h
    src/game/ResCJFS.h
    src/game/ResCTFL.h
    src/game/ResKpk.h
    src/game/ResLevel.cpp
    src/game/ResLevel.h
    src/game/RootScriptManager.cpp
    src/game/RootScriptManager.h
    src/game/SaveMenu.cpp
    src/game/SaveMenu.h
    src/game/SaveMenuScreen.cpp
    src/game/SaveMenuScreen.h
    src/game/SceneBoot.cpp
    src/game/SceneBoot.h
    src/game/SceneSurroundings.cpp
    src/game/SceneSurroundings.h
    src/game/ScreenEffects.cpp
    src/game/ScreenEffects.h
    src/game/ScreenFade.cpp
    src/game/ScreenFade.h
    src/game/ScriptActors.cpp
    src/game/ScriptActors.h
    src/game/ScriptCallbacks.cpp
    src/game/ScriptCallbacks.h
    src/game/ScriptCommands.h
    src/game/ScriptCommandsCamera.cpp
    src/game/ScriptCommandsCompanions.cpp
    src/game/ScriptCommandsEvents.cpp
    src/game/ScriptCommandsFight.cpp
    src/game/ScriptCommandsFlow.cpp
    src/game/ScriptCommandsGauges.cpp
    src/game/ScriptCommandsMaps.cpp
    src/game/ScriptCommandsMenus.cpp
    src/game/ScriptCommandsPeople.cpp
    src/game/ScriptCommandsProgress.cpp
    src/game/ScriptCommandsSaving.cpp
    src/game/ScriptCommandsShops.cpp
    src/game/ScriptCommandsSound.cpp
    src/game/ScriptCommandsTalk.cpp
    src/game/ScriptCommandsUpper.cpp
    src/game/ScriptCommandsWorld.cpp
    src/game/ScriptEffects.cpp
    src/game/ScriptEffects.h
    src/game/ScriptEventItem.cpp
    src/game/ScriptEventItem.h
    src/game/ScriptManager.cpp
    src/game/ScriptManager.h
    src/game/ScriptNatives.h
    src/game/ScriptPathScenes.cpp
    src/game/ScriptPathScenes.h
    src/game/ScriptScenes.cpp
    src/game/ScriptScenes.h
    src/game/ScriptShapes.cpp
    src/game/ScriptShapes.h
    src/game/ScriptSounds.cpp
    src/game/ScriptSounds.h
    src/game/ScriptState.cpp
    src/game/ScriptState.h
    src/game/ScriptTable.cpp
    src/game/ScriptTable.h
    src/game/ScriptWallLights.cpp
    src/game/ScriptWallLights.h
    src/game/Shake.cpp
    src/game/Shake.h
    src/game/ShopMenu.cpp
    src/game/ShopMenu.h
    src/game/ShopRegister.cpp
    src/game/ShopRegister.h
    src/game/ShopScreen.cpp
    src/game/ShopScreen.h
    src/game/SnowBonePhysicsBinder.cpp
    src/game/SnowBonePhysicsBinder.h
    src/game/SkipMan.cpp
    src/game/SkipMan.h
    src/game/OwnEffects.cpp
    src/game/OwnEffects.h
    src/game/SnowEffectMan.cpp
    src/game/SnowEffectMan.h
    src/game/SoundGameObject.cpp
    src/game/SoundGameObject.h
    src/game/SoundMap.cpp
    src/game/SoundMap.h
    src/game/StageEnvironment.cpp
    src/game/StageEnvironment.h
    src/game/StageEnvironmentManager.cpp
    src/game/StageEnvironmentManager.h
    src/game/StageFogs.cpp
    src/game/StageFogs.h
    src/game/StageWind.cpp
    src/game/StageWind.h
    src/game/StateActionAttack.cpp
    src/game/StateActionAttack.h
    src/game/StateActionBase.h
    src/game/StateActionDamage.cpp
    src/game/StateActionDamage.h
    src/game/StateActionDodge.cpp
    src/game/StateActionDodge.h
    src/game/StateActionDrawn.cpp
    src/game/StateActionDrawn.h
    src/game/StateActionBoxMove.cpp
    src/game/StateActionBoxMove.h
    src/game/StateActionCutScene.cpp
    src/game/StateActionCutScene.h
    src/game/StateActionEvent.cpp
    src/game/StateActionEvent.h
    src/game/StateActionGlobal.cpp
    src/game/StateActionGlobal.h
    src/game/StateActionGuard.cpp
    src/game/StateActionGuard.h
    src/game/StateActionLadder.cpp
    src/game/StateActionLadder.h
    src/game/StateActionMagicCharge.cpp
    src/game/StateActionMagicCharge.h
    src/game/StateActionMove.cpp
    src/game/StateActionMove.h
    src/game/StateActionOpenDoor.cpp
    src/game/StateActionOpenDoor.h
    src/game/StateActionStripping.cpp
    src/game/StateActionStripping.h
    src/game/StateActionTalk.cpp
    src/game/StateActionTalk.h
    src/game/TalkGestures.h
    src/game/StateActionSequential.cpp
    src/game/StateActionSequential.h
    src/game/StateActionTurn.cpp
    src/game/StateActionTurn.h
    src/game/StateMessages.cpp
    src/game/StateMessages.h
    src/game/StatusSpec.h
    src/game/TalkPages.cpp
    src/game/TalkPages.h
    src/game/TalkPlayer.cpp
    src/game/TalkPlayer.h
    src/game/TalkTexts.cpp
    src/game/TalkTexts.h
    src/game/TargetFinder.cpp
    src/game/TargetFinder.h
    src/game/TargetSpec.h
    src/game/TargetTurn.cpp
    src/game/TargetTurn.h
    src/game/TaskResource.cpp
    src/game/TaskResource.h
    src/game/SystemHome.cpp
    src/game/SystemHome.h
    src/game/SystemHomeScreen.cpp
    src/game/SystemHomeScreen.h
    src/game/SystemSettings.cpp
    src/game/SystemSettings.h
    src/game/SystemShort.cpp
    src/game/SystemShort.h
    src/game/SystemShortScreen.cpp
    src/game/SystemShortScreen.h
    src/game/TaskSound.cpp
    src/game/TaskSound.h
    src/game/TextCalls.cpp
    src/game/TextCalls.h
    src/game/TextDataMan.cpp
    src/game/TextDataMan.h
    src/game/TextInput.cpp
    src/game/TextInput.h
    src/game/TextLanguage.cpp
    src/game/TextLanguage.h
    src/game/TextTable.cpp
    src/game/TextTable.h
    src/game/TextTags.cpp
    src/game/TextTags.h
    src/game/TitleBG.cpp
    src/game/TitleBG.h
    src/game/TitleMenu.cpp
    src/game/TitleMenu.h
    src/game/TitleScene.cpp
    src/game/TitleScene.h
    src/game/TitleSceneView.cpp
    src/game/TitleSceneView.h
    src/game/TitleScreen.cpp
    src/game/TitleScreen.h
    src/game/UIManager.cpp
    src/game/UIManager.h
    src/game/UiColors.cpp
    src/game/UiColors.h
    src/game/UiFont.h
    src/game/VariableGauge.cpp
    src/game/VariableGauge.h
    src/game/ViewCone.cpp
    src/game/ViewCone.h
    src/game/WayChase.cpp
    src/game/WayChase.h
    src/game/WayTrail.cpp
    src/game/WayTrail.h
    src/game/WeaponMan.cpp
    src/game/WeaponMan.h
    src/game/WeaponPicture.cpp
    src/game/WeaponPicture.h
    src/game/WeaponSpec.h
    src/game/WeaponTexts.cpp
    src/game/WeaponTexts.h
    src/game/WhiteBookScreen.cpp
    src/game/WhiteBookScreen.h
    src/game/FragmentPicture.cpp
    src/game/FragmentPicture.h
    src/game/InputBindings.cpp
    src/game/InputBindings.h
    src/game/HomePages.cpp
    src/game/HomePages.h
    src/game/QuickMagicScreen.cpp
    src/game/QuickMagicScreen.h
    src/game/LicenseScreen.cpp
    src/game/LicenseScreen.h
    src/game/StaffRoll.cpp
    src/game/StaffRoll.h
    src/game/StaffRollScreen.cpp
    src/game/StaffRollScreen.h
    src/game/QuestMapScreen.cpp
    src/game/QuestMapScreen.h
    src/game/TravelScreen.cpp
    src/game/TravelScreen.h
    src/game/RecordScreen.cpp
    src/game/RecordScreen.h
    src/game/TutorialScreen.cpp
    src/game/TutorialScreen.h
    src/game/TandaScreen.cpp
    src/game/TandaScreen.h
    src/game/WindAreaSettingMan.cpp
    src/game/WindAreaSettingMan.h
    src/game/WindowInfoWidget.cpp
    src/game/WindowInfoWidget.h
    src/game/WindowRadioWidget.cpp
    src/game/WindowRadioWidget.h
    src/game/WindowTalkWidget.cpp
    src/game/WindowTalkWidget.h
    src/game/WordDatabase.cpp
    src/game/WordDatabase.h
    src/game/WorldMap.cpp
    src/game/WorldMap.h)
target_link_libraries(game PUBLIC cgl libtp tagscript wwise d3dcompiler PRIVATE capgras_options lua)

add_executable(capgras_files
    programs/capgras_files/Game.cpp
    programs/capgras_files/Game.h
    programs/capgras_files/Illumination.cpp
    programs/capgras_files/Illumination.h
    programs/capgras_files/Levels.cpp
    programs/capgras_files/Levels.h
    programs/capgras_files/main.cpp
    programs/capgras_files/Materials.cpp
    programs/capgras_files/Materials.h
    programs/capgras_files/Scripts.cpp
    programs/capgras_files/Scripts.h
    programs/capgras_files/Verify.cpp
    programs/capgras_files/Verify.h)
target_link_libraries(capgras_files PRIVATE game libtp capgras_options)

# The game's icon is taken from the builder's own copy, at build time, and never from here. A program that has it in it is for the
# builder alone.
set(CAPGRAS_GAME_PROGRAM "" CACHE FILEPATH "The game's program, from your own copy: capgras gets its icon")
add_executable(icon_from_game programs/icon_from_game/main.cpp)
target_link_libraries(icon_from_game PRIVATE capgras_options)
target_compile_definitions(icon_from_game PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)

set(CAPGRAS_ICON_LINE "// no icon: CAPGRAS_GAME_PROGRAM is not set")

if(CAPGRAS_GAME_PROGRAM)
    set(CAPGRAS_ICON_LINE "101 ICON \"game.ico\"")
    add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/game.ico
        COMMAND icon_from_game "${CAPGRAS_GAME_PROGRAM}" ${CMAKE_CURRENT_BINARY_DIR}/game.ico
        DEPENDS icon_from_game
        VERBATIM)
    set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/capgras.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/game.ico)
endif()

configure_file(programs/capgras/capgras.rc.in ${CMAKE_CURRENT_BINARY_DIR}/capgras.rc @ONLY)

add_executable(capgras WIN32
    ${CMAKE_CURRENT_BINARY_DIR}/capgras.rc
    $<$<BOOL:${CAPGRAS_GAME_PROGRAM}>:${CMAKE_CURRENT_BINARY_DIR}/game.ico>
    programs/capgras/capgras.manifest
    programs/capgras/BindingReport.cpp
    programs/capgras/BindingReport.h
    programs/capgras/Capture.cpp
    programs/capgras/Capture.h
    programs/capgras/GpuTimes.cpp
    programs/capgras/GpuTimes.h
    programs/capgras/main.cpp
    programs/capgras/LevelViewTask.cpp
    programs/capgras/LevelViewTask.h
    programs/capgras/MapLoadTask.cpp
    programs/capgras/MapLoadTask.h
    programs/capgras/Options.cpp
    programs/capgras/Options.h
    programs/capgras/SceneList.cpp
    programs/capgras/SceneList.h
    programs/capgras/SceneViewTask.cpp
    programs/capgras/SceneViewTask.h
    programs/capgras/TestWay.cpp
    programs/capgras/TestWay.h
    programs/capgras/TextureViewTask.cpp
    programs/capgras/TextureViewTask.h)
target_link_libraries(capgras PRIVATE game capgras_options d3dcompiler winmm)

enable_testing()
add_executable(bones_tests tests/bones_tests.cpp)
target_link_libraries(bones_tests PRIVATE game capgras_options)
add_test(NAME bones_tests COMMAND bones_tests)

add_executable(combat_tests tests/combat_tests.cpp)
target_link_libraries(combat_tests PRIVATE game capgras_options)
add_test(NAME combat_tests COMMAND combat_tests)

add_executable(magic_tests tests/magic_tests.cpp)
target_link_libraries(magic_tests PRIVATE game capgras_options)
add_test(NAME magic_tests COMMAND magic_tests)

add_executable(companion_tests tests/companion_tests.cpp)
target_link_libraries(companion_tests PRIVATE game capgras_options)
add_test(NAME companion_tests COMMAND companion_tests)

add_executable(effect_tests tests/effect_tests.cpp)
target_link_libraries(effect_tests PRIVATE libtp capgras_options)
add_test(NAME effect_tests COMMAND effect_tests)

add_executable(enlighten_tests tests/enlighten_tests.cpp)
target_link_libraries(enlighten_tests PRIVATE libtp capgras_options)
add_test(NAME enlighten_tests COMMAND enlighten_tests)

add_executable(libtp_tests tests/libtp_tests.cpp)
target_link_libraries(libtp_tests PRIVATE game capgras_options)
add_test(NAME libtp_tests COMMAND libtp_tests)

add_executable(rhi_tests tests/rhi_tests.cpp)
target_link_libraries(rhi_tests PRIVATE libtp capgras_options d3dcompiler)
add_test(NAME rhi_tests COMMAND rhi_tests)

add_executable(scene_tests tests/scene_tests.cpp)
target_link_libraries(scene_tests PRIVATE game capgras_options)
add_test(NAME scene_tests COMMAND scene_tests)

add_executable(script_tests tests/script_tests.cpp)
target_link_libraries(script_tests PRIVATE game capgras_options)
add_test(NAME script_tests COMMAND script_tests)

add_executable(talk_tests tests/talk_tests.cpp)
target_link_libraries(talk_tests PRIVATE game capgras_options)
add_test(NAME talk_tests COMMAND talk_tests)

# ---- how the solution looks in Visual Studio -----------------------------------------------------------------------
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT capgras_files)
set_target_properties(lua zstd_decoder PROPERTIES FOLDER third_party)

foreach(TARGET_NAME bones_tests enlighten libtp wwise game capgras_files combat_tests magic_tests icon_from_game effect_tests enlighten_tests libtp_tests
        rhi_tests scene_tests script_tests talk_tests)
    get_target_property(TARGET_SOURCES ${TARGET_NAME} SOURCES)
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${TARGET_SOURCES})
endforeach()

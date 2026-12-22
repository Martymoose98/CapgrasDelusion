#include "libtp/rs/System.h"

#include <algorithm>
#include <cstring>
#include <iterator>

#include "libtp/fwk/ResourceManager.h"
#include "libtp/gi/LightProbes.h"
#include "libtp/gx/ResTexture.h"
#include "libtp/rs/LightUnits.h"

namespace tp::rs
{

DynamicResolutionSettings System::s_DynamicResolution;
std::optional<float> System::s_ForcedScale;

bool System::Initialize(rhi::Device& Device)
{
    static constexpr SystemCbLightProbe kNoProbes;

    m_pDevice = &Device;
    MaterialPSOInitializer::RegisterAll();

    m_SceneConstants = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(SystemCbScene), kFramesInFlight });
    const rhi::RefPtr<rhi::Buffer> Probes = Device.CreateBuffer({ rhi::BufferFlag_Constant, sizeof(kNoProbes), 1, &kNoProbes });

    if (!m_SceneConstants || !Probes || !m_Constants.Initialize(Device) || !m_Fogs.Initialize(Device))
    {
        return false;
    }

    for (uint32_t Slot = 0; Slot < kFramesInFlight; ++Slot)
    {
        m_SceneViews[Slot] = Device.CreateConstantBufferView(*m_SceneConstants, Slot);
    }

    m_NoLightProbe = Device.CreateConstantBufferView(*Probes, 0);

    fwk::ResourceManager& Resources = fwk::ResourceManager::GetInstance();
    m_ResidentShaders = Resources.Load("system/graphic/libtp/resident_shader");
    m_Shaders = Resources.Load("system/graphic/libtp/rs_shader");
    m_EffectShaders = Resources.Load(gx::PfxSystem::kShaderPackName);
    m_Textures = Resources.Load("system/graphic/libtp/resident_texture");

    return true;
}

void System::Finalize(void)
{
    *this = System();
}

/** @brief 0x1407EB1C0 does this for all 39 (read). */
bool System::CreatePasses(void)
{
    const auto IsHere = [](const fnd::SharedHandle<res::ResourcePack>& Pack) { return Pack && Pack->IsReady(); };

    if (!m_bHasPasses && IsHere(m_ResidentShaders) && IsHere(m_Shaders) && IsHere(m_EffectShaders) && IsHere(m_Textures))
    {
        m_bHasPasses = m_LinearDepth.Initialize(*m_pDevice, *m_ResidentShaders) &&
                       m_LinearDepthAndHalf.Initialize(*m_pDevice, *m_ResidentShaders, true) &&
                       m_PseudoLight.Initialize(*m_pDevice, *m_Shaders, *m_ResidentShaders) &&
                       m_GroupLighting.Initialize(*m_pDevice, *m_Shaders) && m_Lighting.Initialize(*m_pDevice, m_Shaders) &&
                       m_Shadow.Initialize(*m_pDevice) && m_ShadowBlur.Initialize(*m_pDevice, *m_Shaders, *m_ResidentShaders) &&
                       m_Effects.Initialize(*m_pDevice, *m_EffectShaders, *m_ResidentShaders) && m_Oetf.Initialize(*m_pDevice, m_Effects) &&
                       m_Distortion.Initialize(m_Effects) && m_Particles.Initialize(*m_pDevice) &&
                       m_BendingParticles.Initialize(*m_pDevice) &&
                       m_SolidParticles.Initialize(*m_pDevice, kGBufferCount) && m_Ssao.Initialize(*m_pDevice, *m_ResidentShaders) &&
                       m_SsaoComposite.Initialize(*m_pDevice, m_Effects) && m_Ssr.Initialize(*m_pDevice, *m_ResidentShaders) &&
                       m_SsrComposite.Initialize(*m_pDevice, *m_Shaders, *m_ResidentShaders) &&
                       m_FurBlur.Initialize(*m_pDevice, *m_Shaders, *m_EffectShaders, *m_ResidentShaders) &&
                       m_GlitchNoise.Initialize(m_Effects) && m_BombCylinder.Initialize(*m_pDevice, *m_Shaders) &&
                       m_Decals.Initialize(*m_pDevice, *m_Shaders) &&
                       m_Fog.Initialize(*m_pDevice, *m_ResidentShaders, *m_EffectShaders) &&
                       m_VolumeFog.Initialize(*m_pDevice, *m_Shaders, *m_EffectShaders) &&
                       m_ShadowVolume.Initialize(*m_pDevice, *m_ResidentShaders) &&
                       m_TextureSky.Initialize(*m_pDevice, *m_Shaders, m_Effects, FindResidentTexture("default_sky_sphere.bc.rtex"));
    }

    return m_bHasPasses;
}

bool System::CreateTargets(uint32_t Width, uint32_t Height)
{
    // tp::rhi's formats as the G-buffer's pipelines name them, 0x1408A1800 (read).
    static constexpr uint32_t kFormats[kGBufferCount] = { 29, 28, 13, 41, 28 };
    static constexpr const char* kNames[kGBufferCount] = { "GBuffer0", "GBuffer1", "GBuffer2", "GBuffer3", "GBuffer4" };
    static constexpr uint32_t kDepthFormat = 49;

    std::array<rhi::RefPtr<rhi::RenderTargetView>, kGBufferCount> Targets;
    rhi::TextureDesc Desc;
    Desc.m_Width = Width;
    Desc.m_Height = Height;

    for (uint32_t Index = 0; Index < kGBufferCount; ++Index)
    {
        Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_RenderTarget;
        Desc.m_Format = static_cast<rhi::Format>(kFormats[Index]);
        const rhi::RefPtr<rhi::Texture> Target = m_pDevice->CreateTexture(kNames[Index], Desc);

        if (!Target)
        {
            return false;
        }

        Targets[Index] = m_pDevice->CreateRenderTargetView(*Target);
        m_GBufferViews[Index] = m_pDevice->CreateTextureView(*Target);
    }

    Desc.m_Flags = rhi::TextureFlag_ShaderResource | rhi::TextureFlag_DepthStencil;
    Desc.m_Format = static_cast<rhi::Format>(kDepthFormat);
    const rhi::RefPtr<rhi::Texture> Depth = m_pDevice->CreateTexture("Depth", Desc);

    if (!Depth)
    {
        return false;
    }

    const rhi::RefPtr<rhi::DepthStencilView> DepthTarget = m_pDevice->CreateDepthStencilView(*Depth);
    m_DepthView = m_pDevice->CreateTextureView(*Depth);
    m_NoTargets = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({}));
    m_PreZLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({}, DepthTarget));
    m_GBufferLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump(Targets, DepthTarget));
    m_DecalLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump(std::span(Targets).first(PassDecal::kTargetCount), DepthTarget));
    m_Width = Width;
    m_Height = Height;

    if (!m_LinearDepth.CreateTargets(*m_pDevice, Width, Height) || !m_GroupLighting.CreateTargets(*m_pDevice, Width, Height) ||
        !m_LinearDepthAndHalf.CreateTargets(*m_pDevice, Width, Height) || !m_PseudoLight.CreateTargets(*m_pDevice, Width, Height) ||
        !m_Ssao.CreateTargets(*m_pDevice, Width, Height) || !m_Ssr.CreateTargets(*m_pDevice, Width, Height) ||
        !m_SsrComposite.CreateTargets(*m_pDevice, Width, Height) || !m_ShadowBlur.CreateTargets(*m_pDevice, Width, Height) ||
        !m_Distortion.CreateTargets(*m_pDevice, Width, Height) || !m_VolumeFog.CreateTargets(*m_pDevice, Width, Height) ||
        !m_FurBlur.CreateTargets(*m_pDevice, Width, Height) || !m_GlitchNoise.CreateTargets(*m_pDevice, Width, Height) ||
        !m_Fog.CreateTargets(*m_pDevice, Width, Height) ||
        !m_PostProcess.CreateTargets(*m_pDevice, Width, Height))
    {
        return false;
    }

    if (!m_TextureSky.CreateTargets(*m_pDevice, Targets[kGBufferLight], Width, Height))
    {
        return false;
    }

    m_LightingLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &m_GroupLighting.GetTarget(), 1 }, DepthTarget));
    m_LightLump = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &m_GroupLighting.GetTarget(), 1 }));

    return true;
}

rhi::RefPtr<rhi::TextureView> System::FindResidentTexture(const char* FileName) const
{
    const auto* File = dynamic_cast<const gx::ResTexture*>(m_Textures->Find(fnd::HashTextPtr(FileName)));

    return File != nullptr ? File->GetTextureView() : rhi::RefPtr<rhi::TextureView>();
}

float System::UpdateResolutionScale(float DeltaSeconds) noexcept
{
    static constexpr float kSpareFps = 0.5f;

    DynamicResolutionSample Sample;
    Sample.m_GpuTimeUs = m_pDevice->GetGpuTimeUs();
    Sample.m_CpuSeconds = DeltaSeconds;
    Sample.m_TargetFps = s_DynamicResolution.m_TargetFps + kSpareFps;
    m_ResolutionController.PushSample(Sample);

    return s_ForcedScale.value_or(s_DynamicResolution.GetScale(m_ResolutionController.Update()));
}

D3D11_VIEWPORT System::GetViewport(void) const noexcept
{
    return { 0.0f, 0.0f, m_Resolution.m_DynamicSize[0], m_Resolution.m_DynamicSize[1], 0.0f, 1.0f };
}

D3D11_RECT System::GetScissor(void) const noexcept
{
    const RenderSize Size = m_Resolution.GetSize();

    return { 0, 0, static_cast<LONG>(Size.m_Width), static_cast<LONG>(Size.m_Height) };
}

void System::UpdateSystemBuffer(const SceneCamera& Camera, const SceneLights& Lights, float Seconds, float DeltaSeconds, uint32_t FrameSlot)
{
    const float Aspect = static_cast<float>(m_Width) / static_cast<float>(m_Height);
    const K_MATH::CMatrix Projection = K_MATH::MakeProjection(Camera.m_VerticalFieldOfView, Aspect, Camera.m_Near, Camera.m_Far);

    m_Scene.SetCamera(Camera.m_View, Projection, Camera.m_Near, Camera.m_Far, m_Frame == 0);
    m_Scene.SetCharacterLight(Lights.m_CharacterLight);
    m_Scene.m_ExposureNormalizeFactor = GetExposure(Lights.m_Ev);
    m_Scene.m_GiLightEvaluateScale = Lights.m_GiLightEvaluateScale;
    m_Scene.m_Time = Seconds;
    m_Scene.m_DeltaTime = DeltaSeconds;

    // The whole size even when less is drawn, as in retail (0x1407EE51B), although the water's shaders would need the other one.
    m_Scene.m_ScreenSize[0] = static_cast<float>(m_Width);
    m_Scene.m_ScreenSize[1] = static_cast<float>(m_Height);

    gx::PfxCamera& EffectCamera = m_Effects.GetSettings().m_Camera;
    EffectCamera.m_InverseViewProjection = m_Scene.m_InverseViewProjection;
    EffectCamera.m_PreviousViewProjection = m_Scene.m_PreviousViewProjection;
    m_Effects.GetSettings().m_View = Camera.m_View;
    m_Effects.GetSettings().m_Projection = m_Scene.m_Projection;

    memcpy(m_SceneConstants->GetMemory(FrameSlot), &m_Scene, sizeof(m_Scene));
    m_Constants.Update(Lights, DeltaSeconds, m_Resolution, FrameSlot);

    // A fog whose picture is missing has to be off for the materials, too: they would fade into black.
    gx::SceneFogs Fogs = Lights.m_Fogs;
    Fogs.m_SkyTextureFog.m_bIsVisible = Fogs.m_SkyTextureFog.m_bIsVisible && Lights.m_pSkySphere != nullptr;
    Fogs.m_CubemapFog.m_bIsVisible = Fogs.m_CubemapFog.m_bIsVisible && Fogs.m_CubemapFog.m_Texture;
    m_Fogs.Update(Fogs, Camera.m_Far, FrameSlot);
}

/** @brief In 0x1408A40F0 (read). */
void System::UpdateIndirectLight(const SceneLights& Lights)
{
    m_IndirectLight.m_pLightmaps = Lights.m_pLightmaps;
    m_IndirectLight.m_Black = FindResidentTexture("black.bc.rtex");

    if (Lights.m_pLightProbes != nullptr)
    {
        m_IndirectLight.m_ProbeIndirection = Lights.m_pLightProbes->m_Indirection;
        m_IndirectLight.m_ProbeCoefficients = Lights.m_pLightProbes->m_Coefficients;
        m_LightProbe = Lights.m_pLightProbes->m_Constants;
    }
    else
    {
        m_IndirectLight.m_ProbeIndirection = FindResidentTexture("black_volume.rtex");
        m_IndirectLight.m_ProbeCoefficients.fill(m_IndirectLight.m_ProbeIndirection);
        m_LightProbe = m_NoLightProbe;
    }
}

std::optional<float> System::GetMeasuredEv(void) const noexcept
{
    const std::optional<float> Luminance = m_Effects.GetMeasuredLuminance();

    // What is measured has been exposed; it is the picture of three frames before the next one.
    return Luminance ? std::optional<float>(LuminanceToEv(*Luminance / GetExposure(m_Exposures[m_Frame % kKeptExposures]))) : std::nullopt;
}

gx::MeshPassContext System::MakeMeshContext(MaterialPass Pass, uint32_t FrameSlot) const
{
    gx::MeshPassContext Context;
    Context.m_Pass = static_cast<uint32_t>(Pass);
    Context.m_FrameSlot = FrameSlot;
    Context.m_pScene = m_SceneViews[FrameSlot].Get();
    Context.m_pLightProbe = m_LightProbe.Get();
    Context.m_pRimLight = m_Constants.GetRimLight(FrameSlot).Get();
    Context.m_pIndirectLight = &m_IndirectLight;

    return Context;
}

void System::DrawMeshes(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, MaterialPass Pass,
                        uint32_t FrameSlot) const
{
    const gx::MeshPassContext Context = MakeMeshContext(Pass, FrameSlot);

    for (const gx::SceneMesh* Mesh : Meshes)
    {
        Mesh->Draw(Commands, Context);
    }
}

void System::RecordOverLight(rhi::CommandList& Commands, const SceneLights& Lights, uint32_t FrameSlot)
{
    const gx::PfxSettings& Effects = m_Effects.GetSettings();
    const rhi::RefPtr<rhi::ConstantBufferView> Resolution = m_Constants.GetResolution(FrameSlot);
    const RenderSize Size = m_Resolution.GetSize();

    if (Effects.m_Ssr.m_bEnabled != 0)
    {
        const PassSsrComposite::Inputs Sources = { &m_Scene,          Resolution,        GetLight(),        m_Ssr.GetResult(),
                                                   m_GBufferViews[0], m_GBufferViews[1], m_GBufferViews[3], Size };
        m_SsrComposite.Record(Commands, Sources, *m_LightLump, Effects.m_Ssr, FrameSlot);
    }
    else
    {
        m_SsrComposite.ForgetHistory();
    }

    if (Effects.m_Ssao.m_bEnabled != 0)
    {
        m_SsaoComposite.Record(Commands, m_Ssao.GetResult(), Resolution, *m_LightLump, Size.m_Width, Size.m_Height);
    }

    const PassFog::Inputs Sources = { &m_Scene, &Lights.m_Fogs, &m_Fogs.GetConstants(), Resolution, m_LinearDepth.GetResult(),
                                      Lights.m_pSkySphere != nullptr ? GetSky() : rhi::RefPtr<rhi::TextureView>() };
    m_Fog.Record(Commands, Sources, *m_LightingLump, Size.m_Width, Size.m_Height, FrameSlot);

    const PassBombCylinder::Inputs Bombs = {
        m_SceneViews[FrameSlot], Resolution, m_LinearDepth.GetResult(), Lights.m_BombCylinders, Lights.m_BombSpheres, Size
    };
    m_BombCylinder.Record(Commands, *m_pDevice, Bombs, *m_LightingLump, FrameSlot);
}

gx::PassBindings System::MakeEffectBindings(MaterialPass Pass, const PassLighting::Inputs& Light, uint32_t FrameSlot) const
{
    using PassSampler = gx::PassBindings::PassSampler;
    static constexpr const char* kShadowNames[] = { "texShadow0", "texShadow1", "texShadow2", "texShadow3" };
    static constexpr const char* kWater = "rs_xlu_water";                      // it has the light of the second sky
    static constexpr const char* kFresnelDistortion = "rs_fresnel_distortion"; // it shows a picture that has its fog already

    const bool IsBent = Pass == MaterialPass::Distortion;
    gx::PassBindings Bindings;

    if (IsBent)
    {
        Bindings.AddConstants("SystemCbLight", m_Constants.GetSecondLight(FrameSlot), kWater);
        Bindings.AddTexture("texSpecularLD", Light.m_SecondSkyReflection, PassSampler::LinearClamp, kWater);
    }

    Bindings.AddConstants("SystemCbLight", Light.m_Light);
    Bindings.AddConstants("SystemCbLocalIbl", Light.m_LocalReflection);
    Bindings.AddConstants("SystemCbDynamicResolution", Light.m_Resolution);
    Bindings.AddConstants("SystemCbShadow", Light.m_Shadow);

    // What is added on top of the bent picture brings no fog of its own.
    const FogConstants& Fogs = GetFogConstants();
    Bindings.AddConstants("SystemCbFogsBranch", Pass == MaterialPass::DistortionTransparent ? Fogs.m_NoFogsBranch : Fogs.m_Branch);
    Bindings.AddConstants("SystemCbFogsBranch", IsBent ? Fogs.m_NoFogsBranch : Fogs.m_Branch, kFresnelDistortion);
    Bindings.AddConstants("SystemCbFog", Fogs.m_Fog);
    Bindings.AddConstants("SystemCbHeightFog", Fogs.m_HeightFog);
    Bindings.AddConstants("SystemCbSkyTextureFog", Fogs.m_SkyTextureFog);
    Bindings.AddConstants("SystemCbCubemapFog", Fogs.m_CubemapFog);
    Bindings.AddTexture("texCubemap", Fogs.m_Cubemap, PassSampler::LinearWrap);

    for (uint32_t Cascade = 0; Cascade < std::size(kShadowNames); ++Cascade)
    {
        Bindings.AddTexture(kShadowNames[Cascade], Light.m_Shadow ? m_Shadow.GetMap(Cascade) : rhi::RefPtr<rhi::TextureView>(),
                            PassSampler::ReverseShadow);
    }

    Bindings.AddTexture("texSky", GetSky(), Pass == MaterialPass::Transparent ? PassSampler::LinearClamp : PassSampler::LinearWrap);
    Bindings.AddTexture("texSceneDepth", Light.m_LinearDepth, IsBent ? PassSampler::PointClamp : PassSampler::LinearClamp);
    Bindings.AddTexture("texSpecularLD", Light.m_SkyReflection, PassSampler::LinearClamp);
    Bindings.AddTexture("texLocalSpecularLD0", Light.m_LocalReflectionCube, PassSampler::LinearClamp);
    Bindings.AddTexture("texSkinLUT", Light.m_SkinTable, PassSampler::LinearClamp);
    Bindings.AddTexture("texEnvBRDF", Light.m_EnvironmentBrdf, PassSampler::LinearClamp);

    return Bindings;
}

SunShadowViews System::GetSunShadows(const SunLight& Sun) const
{
    SunShadowViews Result;

    if (Sun.m_Intensity > 0.0f && m_Shadow.GetConstants())
    {
        Result.m_Constants = m_Shadow.GetConstants();
        Result.m_CascadeCount = m_Shadow.GetCascadeCount();

        for (uint32_t Index = 0; Index < kMaxCascades; ++Index)
        {
            Result.m_Maps[Index] = m_Shadow.GetMap(Index);
        }
    }

    return Result;
}

void System::RecordMaterialEffects(rhi::CommandList& Commands, std::span<const gx::SceneMesh* const> Meshes, const SceneLights& Lights,
                                   const SceneCamera& Camera, const PassLighting::Inputs& Light, uint32_t FrameSlot)
{
    const MaterialEffectMeshes Lists = MaterialEffectMeshes::Make(Meshes, Camera.m_View);
    const gx::PassBindings Bending = MakeEffectBindings(MaterialPass::Distortion, Light, FrameSlot);
    const gx::PassBindings OnTop = MakeEffectBindings(MaterialPass::DistortionTransparent, Light, FrameSlot);
    const gx::PassBindings Blending = MakeEffectBindings(MaterialPass::Transparent, Light, FrameSlot);
    MaterialEffectInputs Sources;
    Sources.m_Context = MakeMeshContext(MaterialPass::Transparent, FrameSlot);
    Sources.m_pTarget = m_LightingLump.Get();
    Sources.m_Viewport = GetViewport();
    Sources.m_Scissor = GetScissor();

    const auto With = [&Sources](const gx::PassBindings& Bindings)
    {
        MaterialEffectInputs Result = Sources;
        Result.m_pBindings = &Bindings;

        return Result;
    };

    // The order in which retail hands the lists over: docs/renderer.md, section 3.
    m_Distortion.Record(Commands, m_Effects, With(Bending), Lists.m_DistortingDepthOut, GetLight());
    PassTransparent::Record(Commands, With(Blending), Lists.m_TransparentDepthOut);

    const PassVolumeFog::Inputs Air = { &m_Scene,
                                        Light.m_Scene,
                                        Light.m_Resolution,
                                        Light.m_LinearDepth,
                                        GetSunShadows(Lights.m_Sun),
                                        Lights.m_Sun.m_Direction,
                                        m_Resolution.GetSize() };
    m_VolumeFog.Record(Commands, Air, Lights.m_Fogs.m_VolumeFog, *m_LightLump, FrameSlot);

    gx::DofPass::Inputs Focus;
    Focus.m_Color = { GetLight(), m_LightLump, m_Width, m_Height };
    Focus.m_Depth = m_DepthView;
    Focus.m_Resolution = Light.m_Resolution;
    Focus.m_Viewport = GetViewport();
    Focus.m_NearClip = m_Scene.m_NearClip;
    Focus.m_FarClip = m_Scene.m_FarClip;
    PassDOF::Record(Commands, m_Effects, Focus, FrameSlot);

    m_Distortion.Record(Commands, m_Effects, With(Bending), Lists.m_Distorting, GetLight());
    PassDistortionTransparent::Record(Commands, With(OnTop), Lists.m_Distorting);
    PassTransparent::Record(Commands, With(Blending), Lists.m_Transparent);
}

EffectSpriteDrawer::Frame System::MakeSpriteFrame(const SceneCamera& Camera) const
{
    EffectSpriteDrawer::Frame Frame;
    Frame.m_pTextures = m_pSpriteTextures;
    Frame.m_ViewProjection = m_Scene.m_ViewProjection;
    Frame.m_Far = Camera.m_Far;
    Frame.m_FadeStart = m_pSprites->m_FadeStart;
    Frame.m_FadeEnd = m_pSprites->m_FadeEnd;
    Frame.m_Resolution = m_Resolution;
    Frame.m_Viewport = GetViewport();
    Frame.m_Scissor = GetScissor();

    return Frame;
}

void System::RecordSolidSprites(rhi::CommandList& Commands, const SceneCamera& Camera, uint32_t FrameSlot)
{
    if (m_pSprites == nullptr)
    {
        return;
    }

    PassEffectGBuffer::Inputs Sources;
    Sources.m_pSprites = &m_pSprites->m_GBuffer;
    Sources.m_Frame = MakeSpriteFrame(Camera);
    Sources.m_pTarget = m_GBufferLump.Get();
    Sources.m_LinearDepth = m_LinearDepth.GetResult();
    Sources.m_Scene = m_SceneViews[FrameSlot];
    Sources.m_LightProbe = m_LightProbe;
    Sources.m_pIndirectLight = &m_IndirectLight;

    if (!m_SolidParticles.Record(Commands, Sources, FrameSlot))
    {
        return;
    }

    // The sprites have moved the depth. Retail makes its linear depth twice for that: before them, and behind the decals.
    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();
    m_LinearDepth.Record(Commands, *m_pDevice, m_DepthView, Camera.m_Near, Camera.m_Far, m_Resolution.GetSize(), FrameSlot);
}

void System::RecordDecals(rhi::CommandList& Commands, const SceneLights& Lights, uint32_t FrameSlot)
{
    if (Lights.m_Decals.empty())
    {
        return;
    }

    PassDecal::Inputs Sources;
    Sources.m_Decals = Lights.m_Decals;
    Sources.m_pTarget = m_DecalLump.Get();
    Sources.m_Scene = m_SceneViews[FrameSlot];
    Sources.m_Resolution = m_Constants.GetResolution(FrameSlot);
    Sources.m_LightProbe = m_LightProbe;
    Sources.m_LinearDepth = m_LinearDepth.GetResult();
    Sources.m_pIndirectLight = &m_IndirectLight;
    Sources.m_Size = m_Resolution.GetSize();
    m_Decals.Record(Commands, *m_pDevice, Sources, FrameSlot);

    // The depth has to be free before a shader reads it.
    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();
}

void System::RecordParticles(rhi::CommandList& Commands, const SceneLights& Lights, const SceneCamera& Camera, uint32_t FrameSlot)
{
    if (m_pSprites == nullptr)
    {
        return;
    }

    const effect_lib::EffectDrawList* const Shown[PassEffectParticle::kListCount] = { &m_pSprites->m_DepthOnly, &m_pSprites->m_Solid,
                                                                                      &m_pSprites->m_Blended };
    PassEffectParticle::Inputs Sources;
    Sources.m_Lists = Shown;
    Sources.m_Frame = MakeSpriteFrame(Camera);
    Sources.m_pTarget = m_LightingLump.Get();
    Sources.m_LinearDepth = m_LinearDepth.GetResult();
    Sources.m_Lighting = m_pSprites->m_Lighting;
    Sources.m_Exposure = GetExposure(Lights.m_Ev);
    Sources.m_Scene = m_SceneViews[FrameSlot];
    Sources.m_Shadow = GetSunShadows(Lights.m_Sun);
    Sources.m_ShadowVolume = m_ShadowVolume.GetResult();
    Sources.m_ShadowVolumeConstants = m_ShadowVolume.GetConstants();

    m_Particles.Record(Commands, Sources, FrameSlot);

    if (!m_pSprites->m_Distortion.GetRuns().empty())
    {
        const effect_lib::EffectDrawList* const Bending = &m_pSprites->m_Distortion;
        Sources.m_Lists = { &Bending, 1 };
        Sources.m_Picture = m_Distortion.CopyLight(Commands, m_Effects, GetLight());
        m_BendingParticles.Record(Commands, Sources, FrameSlot);
    }
}

/** @brief A picture that is missing becomes the resident one. In SceneTraverse, 0x1407E9FC1 and 0x1407EA402 (read). */
void System::SetSkyInputs(PassLighting::Inputs& Light, const SceneLights& Lights) const
{
    const rhi::RefPtr<rhi::TextureView> Default = FindResidentTexture("default.skylight.s.rtex");
    const auto GetReflection = [&Default](const auto* Sky) { return Sky != nullptr && Sky->m_Specular ? Sky->m_Specular : Default; };

    Light.m_bHasSky = Lights.m_pSky != nullptr;
    Light.m_SkyReflection = GetReflection(Lights.m_pSky);
    Light.m_SecondSkyReflection = GetReflection(Lights.m_pSecondSky != nullptr ? Lights.m_pSecondSky : Lights.m_pSky);
    Light.m_LocalReflectionCube = GetReflection(Lights.m_pLocalSky);
}

void System::SetClipBoxes(std::vector<K_MATH::OrientedBox> Boxes)
{
    static constexpr size_t kMost = 64; // in 0x1407CF680 (read)

    Boxes.resize(std::min(Boxes.size(), kMost));

    if (Boxes != m_ClipBoxes)
    {
        m_ClipBoxes = std::move(Boxes);
        ++m_ClipVersion;
    }
}

bool System::Record(rhi::CommandList& Commands, std::span<gx::SceneMesh* const> Meshes, const SceneLights& Lights,
                    const SceneCamera& Camera, float Seconds, float DeltaSeconds, uint32_t Width, uint32_t Height)
{
    static constexpr float kNothing[4] = {};
    static constexpr float kFarDepth = 1.0f;

    if (Width == 0 || Height == 0 || !CreatePasses() || ((m_Width != Width || m_Height != Height) && !CreateTargets(Width, Height)))
    {
        return false;
    }

    const uint32_t FrameSlot = static_cast<uint32_t>(m_Frame % kFramesInFlight);
    m_Resolution = CbDynamicResolution::Make(Width, Height, UpdateResolutionScale(DeltaSeconds));
    const RenderSize Size = m_Resolution.GetSize();
    const D3D11_VIEWPORT Viewport = GetViewport();
    const D3D11_RECT Scissor = GetScissor();

    UpdateSystemBuffer(Camera, Lights, Seconds, DeltaSeconds, FrameSlot);
    UpdateIndirectLight(Lights);
    m_FrameSlot = FrameSlot;
    m_Exposures[m_Frame % kKeptExposures] = Lights.m_Ev;
    ++m_Frame;

    // SceneTraverse puts what the camera sees on its lists, and what throws a shadow on others (0x1408BF260, read).
    const gx::CullView View = gx::MakeCameraCullView(Camera.m_View, m_Scene.m_Projection, m_Lod);
    std::vector<const gx::SceneMesh*> Seen;
    std::vector<gx::SceneMesh*> Casters;
    m_Counts = {};
    m_Counts.m_Meshes = static_cast<uint32_t>(Meshes.size());

    for (gx::SceneMesh* Mesh : Meshes)
    {
        Mesh->SetClipBoxes(m_ClipBoxes, m_ClipVersion);
        Mesh->Cull(*m_pDevice, View, FrameSlot);

        if (Mesh->IsSeen(View.m_Index))
        {
            Seen.push_back(Mesh);
        }

        if (Mesh->CastsShadow())
        {
            Casters.push_back(Mesh);
        }

        Mesh->CountPlaces(m_Counts.m_Places, m_Counts.m_Triangles, m_Counts.m_SeenPlaces, m_Counts.m_SeenTriangles);
    }

    m_Counts.m_SeenMeshes = static_cast<uint32_t>(Seen.size());
    m_Counts.m_Casters = static_cast<uint32_t>(Casters.size());

    Commands.BeginEvent(L"ClearPass");
    Commands.ClearTarget(*m_GBufferLump, kNothing);
    Commands.ClearDepth(*m_GBufferLump, kFarDepth);
    Commands.EndEvent();

    m_ShadowVolume.Record(Commands, m_SceneViews[FrameSlot], m_Scene, GetSunShadows(Lights.m_Sun), FrameSlot);

    // Retail draws the parts sorted from near to far here (0x1408A3490, read), which changes the speed and not the picture.
    Commands.BeginEvent(L"Pre-Z");
    Commands.BeginRenderPass(*m_PreZLump);
    Commands.SetViewports({ &Viewport, 1 });
    Commands.SetScissorRects({ &Scissor, 1 });
    DrawMeshes(Commands, Seen, MaterialPass::PreZ, FrameSlot);
    Commands.EndRenderPass();
    Commands.EndEvent();

    if (Lights.m_pSkySphere != nullptr)
    {
        m_TextureSky.Record(Commands, *Lights.m_pSkySphere, m_SceneViews[FrameSlot], m_GBufferViews[kGBufferLight], Lights.m_Ev, Viewport,
                            FrameSlot);
        Commands.SetViewports({ &Viewport, 1 });
        Commands.SetScissorRects({ &Scissor, 1 });
    }

    Commands.BeginEvent(L"G-Buffer");
    Commands.BeginRenderPass(*m_GBufferLump);
    DrawMeshes(Commands, Seen, MaterialPass::GBuffer, FrameSlot);
    Commands.EndRenderPass();
    Commands.EndEvent();

    // The targets have to be free before a shader reads them.
    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();
    m_LinearDepth.Record(Commands, *m_pDevice, m_DepthView, Camera.m_Near, Camera.m_Far, Size, FrameSlot);
    RecordSolidSprites(Commands, Camera, FrameSlot);
    RecordDecals(Commands, Lights, FrameSlot);

    // Decals do not change the depth, but this is where retail has its second one.
    m_LinearDepthAndHalf.Record(Commands, *m_pDevice, m_DepthView, Camera.m_Near, Camera.m_Far, Size, FrameSlot);

    const rhi::RefPtr<rhi::ConstantBufferView> Resolution = m_Constants.GetResolution(FrameSlot);
    const gx::PfxSettings& Effects = m_Effects.GetSettings();

    if (Effects.m_Ssao.m_bEnabled != 0)
    {
        const PassSsaoCompute::Inputs Sources = { m_LinearDepthAndHalf.GetHalf(),
                                                  { m_Scene.m_UvToView[0], m_Scene.m_UvToView[1] },
                                                  m_Scene.m_Projection.m_Rows[1][1],
                                                  Camera.m_Near,
                                                  Camera.m_Far };
        m_Ssao.Record(Commands, Sources, Effects.m_Ssao, FrameSlot);
    }

    if (Effects.m_Ssr.m_bEnabled != 0)
    {
        m_Ssr.Record(Commands, { &m_Scene, Resolution, m_LinearDepthAndHalf.GetHalf(), m_GBufferViews[3] }, Effects.m_Ssr, FrameSlot);
    }

    const bool HasSun = Lights.m_Sun.m_Intensity > 0.0f;

    if (HasSun)
    {
        const float HalfHeight = std::tan(Camera.m_VerticalFieldOfView / 2.0f);
        const float Aspect = static_cast<float>(Width) / static_cast<float>(Height);
        const ShadowCamera Eye = { Camera.m_View, HalfHeight * Aspect, HalfHeight, Camera.m_Near, Camera.m_Far };
        m_Shadow.Record(Commands, *m_pDevice, Casters, *m_SceneViews[FrameSlot], Lights.m_Sun.m_Shadows, Eye, View,
                        Lights.m_Sun.m_Direction, FrameSlot);

        const PassShadowBlur::Inputs Sources = { m_SceneViews[FrameSlot], Resolution, m_LinearDepth.GetResult(), Size };
        m_ShadowBlur.Record(Commands, *m_pDevice, m_Shadow, Sources, Lights.m_Sun.m_ShadowBlur, FrameSlot);
        Commands.BeginRenderPass(*m_NoTargets);
        Commands.EndRenderPass();
    }

    if (!Lights.m_SpotLights.empty())
    {
        PassShadow::RecordSpotLights(Commands, Casters, *m_SceneViews[FrameSlot], Lights.m_SpotLights, FrameSlot);
        Commands.BeginRenderPass(*m_NoTargets);
        Commands.EndRenderPass();
    }

    const rhi::RefPtr<rhi::TextureView> SkinTable = FindResidentTexture("preintegrated_skin_lut.rtex");
    const PassGroupLighting::Inputs Sources = {
        m_SceneViews[FrameSlot], m_GBufferViews, m_LinearDepth.GetResult(), SkinTable, Resolution, Size
    };
    m_GroupLighting.Record(Commands, *m_pDevice, Sources, Lights.m_Lamps, Lights.m_Ev, FrameSlot);

    PassLighting::Inputs Light;
    Light.m_Scene = m_SceneViews[FrameSlot];
    Light.m_Resolution = Resolution;
    Light.m_Light = m_Constants.GetLight(FrameSlot);
    Light.m_GBuffer = m_GBufferViews;
    Light.m_LinearDepth = m_LinearDepth.GetResult();
    Light.m_SkinTable = SkinTable;
    Light.m_LocalReflection = m_Constants.GetLocalIbl(FrameSlot);
    Light.m_SpotLights = Lights.m_SpotLights;
    Light.m_bHasSun = HasSun;
    Light.m_EnvironmentBrdf = FindResidentTexture("env_brdf.rtex");
    SetSkyInputs(Light, Lights);

    if (HasSun)
    {
        Light.m_Shadow = m_Shadow.GetConstants();
        Light.m_ShadowMask = m_ShadowBlur.GetResult();
    }

    // The shadow maps have left their own viewport behind.
    Commands.SetViewports({ &Viewport, 1 });
    Commands.SetScissorRects({ &Scissor, 1 });
    m_Lighting.Record(Commands, *m_LightingLump, Light);

    // From here on in the order of retail's group "Lighting": docs/renderer.md, section 2.3.
    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();

    m_PseudoLight.Record(Commands, { GetLight(), m_LinearDepthAndHalf.GetHalf(), m_GBufferViews[0], m_GBufferViews[1], Resolution },
                         Effects.m_Measure, GetExposure(Lights.m_Ev), FrameSlot);
    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();

    if (std::any_of(Seen.begin(), Seen.end(), [](const gx::SceneMesh* Mesh) { return Mesh->GetTraits().m_bHasFur; }))
    {
        const PassFurBlur::Inputs FurSources = { &m_Scene, Resolution, GetLight(), m_GBufferViews[0], m_GBufferViews[3], Size };
        m_FurBlur.Record(Commands, FurSources, *m_LightLump, FrameSlot);
    }

    RecordOverLight(Commands, Lights, FrameSlot);
    RecordMaterialEffects(Commands, Seen, Lights, Camera, Light, FrameSlot);
    RecordParticles(Commands, Lights, Camera, FrameSlot);

    Commands.BeginRenderPass(*m_NoTargets);
    Commands.EndRenderPass();

    m_Effects.SetGradingTable(m_ColorGrading.Record(*m_pDevice, Commands, m_Effects.GetSettings().m_Grading, FrameSlot));
    m_Effects.SetGradationMap(m_GradationMap ? m_GradationMap : FindResidentTexture("gradation_map.rtex"));
    m_Effects.SetShimmerWaves(FindResidentTexture("shimmer_distortion.rtex"));

    const PassPostProcess::Inputs Finished = { &m_Scene,
                                               GetLight(),
                                               m_DepthView,
                                               m_LinearDepth.GetResult(),
                                               m_PseudoLight.GetResult(),
                                               Resolution,
                                               m_Resolution.m_Downscale[0] };
    m_PostProcess.Record(Commands, m_Effects, Finished, FrameSlot);

    return true;
}

void System::RecordOutput(rhi::CommandList& Commands, const rhi::DrawLump& Window, uint32_t WindowWidth, uint32_t WindowHeight)
{
    m_GlitchNoise.Record(Commands, m_Effects, m_PostProcess.GetResult(), m_Scene.m_Time, m_Scene.m_DeltaTime, m_FrameSlot);
    m_Oetf.Record(Commands, m_Effects, m_PostProcess.GetResult(), Window, WindowWidth, WindowHeight, m_FrameSlot);
}

} // namespace tp::rs

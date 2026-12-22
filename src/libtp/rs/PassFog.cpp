#include "libtp/rs/PassFog.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PictureTarget.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

GxCbScene::GxCbScene(const SystemCbScene& Scene) noexcept
    : m_WorldToView(Scene.m_View), m_WorldToClip(Scene.m_ViewProjection), m_ViewToClip(Scene.m_Projection),
      m_ViewToWorld(Scene.m_InverseView), m_ScreenInfo{ Scene.m_NearClip, Scene.m_FarClip, Scene.m_ScreenSize[0], Scene.m_ScreenSize[1] },
      m_FrustumCorner{ Scene.m_FrustumCorner[0], Scene.m_FrustumCorner[1], Scene.m_FrustumCorner[2], 0.0f },
      m_PreviousWorldToView(Scene.m_PreviousView), m_PreviousWorldToClip(Scene.m_PreviousViewProjection),
      m_PreviousViewToClip(Scene.m_PreviousProjection), m_PreviousViewToWorld(Scene.m_PreviousInverseView)
{}

bool PassFog::Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders, const res::ResourcePack& EffectShaders)
{
    static constexpr const char* kSkyShaders[] = { "apply_skytex_fog_linear_p.shbin", "apply_skytex_fog_exp_p.shbin",
                                                   "apply_skytex_fog_exp2_p.shbin" };
    static constexpr const char* kFogShaders[] = { "apply_fog_linear_p.shbin", "apply_fog_exp_p.shbin", "apply_fog_exp2_p.shbin" };
    static constexpr const char* kBothShaders[] = { "apply_fogs_linear_p.shbin", "apply_fogs_exp_p.shbin", "apply_fogs_exp2_p.shbin" };
    static constexpr const char* kCubemapShaders[] = { "apply_cubemap_fog_linear_p.shbin", "apply_cubemap_fog_exp_p.shbin",
                                                       "apply_cubemap_fog_exp2_p.shbin" };

    // The triangle lies at the far plane, and only what is behind something passes: where the sky is, there is no fog.
    rhi::PipelineDesc Mixing;
    Mixing.m_VertexShader = FindShader(ResidentShaders, "full_screen_post1_vv.shbin");
    Mixing.m_InputElements = ScreenTriangle::GetFarPlaneElements();
    Mixing.m_Blend = rhi::BlendMode::Alpha;
    Mixing.m_bDepthTest = true;
    Mixing.m_DepthFunction = D3D11_COMPARISON_GREATER;

    // The shader for both has already mixed them, and its alpha is what is left of the light behind.
    rhi::PipelineDesc Mixed = Mixing;
    Mixed.m_BlendTargetCount = 1;
    Mixed.m_BlendTargets[0] = { TRUE,
                                D3D11_BLEND_ONE,
                                D3D11_BLEND_SRC_ALPHA,
                                D3D11_BLEND_OP_ADD,
                                D3D11_BLEND_ZERO,
                                D3D11_BLEND_ONE,
                                D3D11_BLEND_OP_ADD,
                                D3D11_COLOR_WRITE_ENABLE_ALL };

    rhi::PipelineDesc OverAll = Mixing;
    OverAll.m_bDepthTest = false;

    rhi::PipelineDesc Copying;
    Copying.m_VertexShader = FindShader(EffectShaders, "pfx_vv.shbin");

    bool IsComplete = Copying.m_VertexShader && m_CopyTriangle.Initialize(Device) && m_CopyConstants.Initialize(Device) &&
                      m_Copy.Initialize(Device, ResidentShaders, "copy_buffer_p.shbin", Copying) &&
                      m_SkyBlur.Initialize(Device, ResidentShaders, "copy_buffer_for_skytex_p.shbin", Copying) && Mixing.m_VertexShader &&
                      m_Triangle.InitializeAtFarPlane(Device) && m_Scene.Initialize(Device) &&
                      m_HeightFog.Initialize(Device, ResidentShaders, "apply_height_fog_p.shbin", Mixing);

    for (uint32_t Mode = 0; Mode < kModeCount; ++Mode)
    {
        IsComplete = IsComplete && m_Fog[Mode].Initialize(Device, ResidentShaders, kFogShaders[Mode], Mixing) &&
                     m_BothFogs[Mode].Initialize(Device, ResidentShaders, kBothShaders[Mode], Mixed) &&
                     m_SkyFog[Mode].Initialize(Device, ResidentShaders, kSkyShaders[Mode], Mixing) &&
                     m_CubemapFog[Mode].Initialize(Device, ResidentShaders, kCubemapShaders[Mode], OverAll);
    }

    return IsComplete;
}

bool PassFog::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr uint32_t kFirstDivisor = 4; // 0.25 and 0.0625 (read)
    static constexpr uint32_t kLastDivisor = 16;

    bool IsComplete = m_BlurredSky.Initialize(Device, "BlurredSky", gx::kPictureFormat, Width / kLastDivisor, Height / kLastDivisor);

    for (uint32_t Level = 0; Level < kSkyLevelCount; ++Level)
    {
        IsComplete = IsComplete && m_SkyLevels[Level].Initialize(Device, "PassFogDownscale", gx::kPictureFormat,
                                                                 (Width / kFirstDivisor) >> Level, (Height / kFirstDivisor) >> Level);
    }

    return IsComplete;
}

void PassFog::BlurSky(rhi::CommandList& Commands, const rhi::RefPtr<rhi::TextureView>& Sky,
                      const rhi::RefPtr<rhi::ConstantBufferView>& Resolution, uint32_t FrameSlot)
{
    const rhi::RefPtr<rhi::Sampler> Sampler = gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);
    const rhi::RefPtr<rhi::TextureView>* pSource = &Sky;

    for (const gx::PictureTarget& Level : m_SkyLevels)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = m_Copy.CreateSet();
        Set->SetTexture("texSrc", *pSource, Sampler);
        Level.Begin(Commands);
        m_Copy.Draw(Commands, *Set, m_CopyTriangle);
        Commands.EndRenderPass();
        pSource = &Level.m_View;
    }

    const float Width = static_cast<float>(m_SkyLevels.back().m_Width);
    const float Height = static_cast<float>(m_SkyLevels.back().m_Height);
    const CbCopyBufferSkyTextureFog Constants = { { Width, Height, 1.0f / Width, 1.0f / Height } };

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_SkyBlur.CreateSet();
    Set->SetTexture("texSrc", *pSource, Sampler);
    Set->SetConstants("CbDynamicResolution", Resolution);
    Set->SetConstants("CbCopyBufferSkyTextureFog", m_CopyConstants.Write(FrameSlot, Constants));
    m_BlurredSky.Begin(Commands);
    m_SkyBlur.Draw(Commands, *Set, m_CopyTriangle);
    Commands.EndRenderPass();
}

void PassFog::Record(rhi::CommandList& Commands, const Inputs& Sources, const rhi::DrawLump& Light, uint32_t Width, uint32_t Height,
                     uint32_t FrameSlot)
{
    const gx::SceneFogs& Fogs = *Sources.m_pFogs;
    const FogConstants& Constants = *Sources.m_pConstants;
    const bool HasSkyFog = Fogs.m_SkyTextureFog.m_bIsVisible && Sources.m_Sky;
    const bool HasCubemapFog = Fogs.m_CubemapFog.m_bIsVisible && Fogs.m_CubemapFog.m_Texture;

    if (Fogs.m_CubemapFog.m_bIsVisible && !HasCubemapFog)
    {
        capgras::NotBuilt(0x140073A80, "the picture for the fog of a cube map");
    }

    if (!Fogs.m_Fog.m_bIsVisible && !Fogs.m_HeightFog.m_bIsVisible && !HasSkyFog && !HasCubemapFog)
    {
        return;
    }

    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const rhi::RefPtr<rhi::ConstantBufferView>& Scene = m_Scene.Write(FrameSlot, GxCbScene(*Sources.m_pScene));
    const auto GetProgram = [](const ModePrograms& Programs, gx::FogMode Mode) -> const ScreenProgram&
    { return Programs[std::min<uint32_t>(static_cast<uint32_t>(Mode), kModeCount - 1)]; };

    const auto Draw = [&](const ScreenProgram& Program)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetConstants("CbScene", Scene);
        Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
        Set->SetConstants("CbFog", Constants.m_Fog);
        Set->SetConstants("CbHeightFog", Constants.m_HeightFog);
        Set->SetConstants("CbSkyTextureFog", Constants.m_SkyTextureFog);
        Set->SetConstants("CbCubemapFog", Constants.m_CubemapFog);
        Set->SetTexture("texLinearDepth", Sources.m_LinearDepth, Central.GetSampler(PassSampler::PointClamp));
        Set->SetTexture("texSky", m_BlurredSky.m_View, Central.GetSampler(PassSampler::LinearWrap));
        Set->SetTexture("texCubemap", Constants.m_Cubemap, Central.GetSampler(PassSampler::LinearWrap));
        Program.Draw(Commands, *Set, m_Triangle);
    };

    Commands.BeginEvent(L"Fog");

    if (HasSkyFog)
    {
        BlurSky(Commands, Sources.m_Sky, Sources.m_Resolution, FrameSlot);
    }

    Commands.BeginRenderPass(Light);
    gx::SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height));

    if (Fogs.m_Fog.m_bIsVisible)
    {
        Draw(GetProgram(Fogs.m_HeightFog.m_bIsVisible ? m_BothFogs : m_Fog, Fogs.m_Fog.m_Mode));
    }
    else if (Fogs.m_HeightFog.m_bIsVisible)
    {
        Draw(m_HeightFog);
    }

    if (HasSkyFog)
    {
        Draw(GetProgram(m_SkyFog, Fogs.m_SkyTextureFog.m_Mode));
    }

    if (HasCubemapFog)
    {
        Draw(GetProgram(m_CubemapFog, Fogs.m_CubemapFog.m_Mode));
    }

    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs

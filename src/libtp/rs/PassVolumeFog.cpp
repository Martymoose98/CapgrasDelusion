#include "libtp/rs/PassVolumeFog.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

bool PassVolumeFog::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& EffectShaders)
{
    rhi::PipelineDesc March;
    March.m_VertexShader = FindShader(Shaders, "rs_vfog_simple_vv.shbin");

    rhi::PipelineDesc Adding;
    Adding.m_VertexShader = FindShader(EffectShaders, "pfx_vv.shbin");
    Adding.m_Blend = rhi::BlendMode::Add;

    bool IsComplete = March.m_VertexShader && Adding.m_VertexShader && m_Triangle.Initialize(Device) && m_Constants.Initialize(Device) &&
                      m_Blur.Initialize(Device, Shaders, "rs_bilateral_filter_p.shbin", {}) &&
                      m_Upscale.Initialize(Device, EffectShaders, "pfx_composite_blur_copy_p.shbin", Adding);

    for (uint32_t Count = 0; Count < kProgramCount; ++Count)
    {
        char Name[32];
        snprintf(Name, sizeof(Name), "rs_vfog_simple_%u_p.shbin", Count);
        IsComplete = IsComplete && m_RayMarch[Count].Initialize(Device, Shaders, Name, March);
    }

    return IsComplete && std::all_of(m_BlurConstants.begin(), m_BlurConstants.end(),
                                     [&Device](gx::PassConstants<CbVolumeFogBlur>& Constants) { return Constants.Initialize(Device); });
}

bool PassVolumeFog::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr uint32_t kDownscale = 4;                     // 0x140D4F060 (read)
    static constexpr auto kFormat = static_cast<rhi::Format>(43); // R11G11B10_FLOAT

    m_Width = Width;
    m_Height = Height;

    return std::all_of(
        m_Targets.begin(), m_Targets.end(), [&](gx::PictureTarget& Target)
        { return Target.Initialize(Device, "Volume Fog", kFormat, std::max(Width / kDownscale, 1u), std::max(Height / kDownscale, 1u)); });
}

CbVolumeFog PassVolumeFog::MakeConstants(const SystemCbScene& Scene, const gx::VolumeFogSetting& Setting,
                                         const K_MATH::CVector& SunDirection) noexcept
{
    CbVolumeFog Result;
    std::copy(std::begin(Scene.m_CameraPosition), std::end(Scene.m_CameraPosition), Result.m_CameraPosition);
    Result.m_Anisotropy = Setting.m_Anisotropy;

    // Retail takes the colour to the power of 2.2 on its way here (0x1407EF35D) and back again (0x1408BD2C3), so it counts as it is stored.
    std::transform(std::begin(Result.m_FogColor), std::end(Result.m_FogColor), std::begin(Setting.m_Color), std::begin(Result.m_FogColor),
                   [](float, float Channel) { return std::clamp(Channel, 0.0f, 1.0f); });
    Result.m_BetaS = Setting.m_Scattering;
    Result.m_SunLightDirection[0] = SunDirection.m_X;
    Result.m_SunLightDirection[1] = SunDirection.m_Y;
    Result.m_SunLightDirection[2] = SunDirection.m_Z;
    std::copy(std::begin(Scene.m_UvToView), std::end(Scene.m_UvToView), Result.m_UvToView);
    Result.m_FarClip = Scene.m_FarClip;
    Result.m_FogRange = Setting.m_Range;

    // The camera looks along its -z.
    const float (&Back)[4] = Scene.m_View.m_Rows[2];
    const float Length = std::sqrt(Back[0] * Back[0] + Back[1] * Back[1] + Back[2] * Back[2]);

    if (Length > 0.0f)
    {
        std::transform(std::begin(Back), std::begin(Back) + std::size(Result.m_CameraDirection), Result.m_CameraDirection,
                       [Length](float Part) { return -Part / Length; });
    }
    else
    {
        Result.m_CameraDirection[2] = -1.0f;
    }

    return Result;
}

void PassVolumeFog::RecordRays(rhi::CommandList& Commands, const Inputs& Sources, const gx::VolumeFogSetting& Setting, uint32_t FrameSlot)
{
    static constexpr float kNothing[4] = {};
    static constexpr const char* kMapNames[] = { "texShadow0", "texShadow1", "texShadow2", "texShadow3" };
    static_assert(std::size(kMapNames) == kMaxCascades);

    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const SunShadowViews& Shadow = Sources.m_Shadow;
    const ScreenProgram& Program = m_RayMarch[Shadow.m_Constants ? std::min<uint32_t>(Shadow.m_CascadeCount, kMaxCascades) : 0];
    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetConstants("CbVolumeFog", m_Constants.Write(FrameSlot, MakeConstants(*Sources.m_pScene, Setting, Sources.m_SunDirection)));
    Set->SetConstants("SystemCbScene", Sources.m_SceneView);
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetConstants("CbShadow", Shadow.m_Constants);
    Set->SetTexture("texLinearDepth", Sources.m_LinearDepth, Central.GetSampler(PassSampler::LinearClamp));

    for (uint32_t Index = 0; Index < kMaxCascades; ++Index)
    {
        Set->SetTexture(kMapNames[Index], Shadow.m_Maps[Index], Central.GetSampler(PassSampler::ReverseShadow));
    }

    Commands.BeginEvent(L"Ray March");
    Commands.ClearTarget(*m_Targets[0].m_Lump, kNothing);
    m_Targets[0].Begin(Commands);
    Program.Draw(Commands, *Set, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

/**
 * @brief The shader keeps apart what lies at other depths, which it expects in the alpha. But the targets have none, so it always reads 1
 * there, and what is left of it is a blur over 17 pixels; the sharpness does nothing. So it is in retail.
 */
void PassVolumeFog::RecordBlurs(rhi::CommandList& Commands, float Sharpness, uint32_t FrameSlot)
{
    static constexpr const wchar_t* kEvents[] = { L"Bilateral Filter X", L"Bilateral Filter Y" };
    static_assert(std::size(kEvents) == kBlurCount);

    const rhi::RefPtr<rhi::Sampler> Sampler = gx::GxCentral::GetInstance().GetSampler(PassSampler::PointClamp);

    for (uint32_t Index = 0; Index < kBlurCount; ++Index)
    {
        const gx::PictureTarget& Into = m_Targets[Index + 1];
        CbVolumeFogBlur Constants;
        Constants.m_Offset[Index] = 1.0f / static_cast<float>(Index == 0 ? Into.m_Width : Into.m_Height);
        Constants.m_Sharpness = Sharpness;

        const rhi::RefPtr<rhi::DescriptorSet> Set = m_Blur.CreateSet();
        Set->SetConstants("CbBlur", m_BlurConstants[Index].Write(FrameSlot, Constants));
        Set->SetTexture("texColor", m_Targets[Index].m_View, Sampler);

        Commands.BeginEvent(kEvents[Index]);
        Into.Begin(Commands);
        m_Blur.Draw(Commands, *Set, m_Triangle);
        Commands.EndRenderPass();
        Commands.EndEvent();
    }
}

void PassVolumeFog::Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::VolumeFogSetting& Setting,
                           const rhi::DrawLump& Light, uint32_t FrameSlot)
{
    if (Setting.m_bEnabled == 0)
    {
        return;
    }

    Commands.BeginEvent(L"Volume Fog");
    RecordRays(Commands, Sources, Setting, FrameSlot);
    RecordBlurs(Commands, Setting.m_Sharpness, FrameSlot);

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Upscale.CreateSet();
    Set->SetTexture("colorMap0", m_Targets.back().m_View, gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"Upscale Blur");
    Commands.BeginRenderPass(Light);
    gx::SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(m_Width), static_cast<float>(m_Height));
    m_Upscale.Draw(Commands, *Set, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();
    Commands.EndEvent();
}

} // namespace tp::rs

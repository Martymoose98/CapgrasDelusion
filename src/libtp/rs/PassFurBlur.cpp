#include "libtp/rs/PassFurBlur.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "libtp/gx/GxCentral.h"

namespace tp::rs
{

using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

bool PassFurBlur::Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const res::ResourcePack& EffectShaders,
                             const res::ResourcePack& ResidentShaders)
{
    rhi::PipelineDesc State;
    State.m_VertexShader = FindShader(EffectShaders, "pfx_vv.shbin");

    return State.m_VertexShader && m_Triangle.Initialize(Device) && m_Constants.Initialize(Device) &&
           m_Copy.Initialize(Device, ResidentShaders, "copy_buffer_p.shbin", State) &&
           m_Extract.Initialize(Device, Shaders, "rs_fur_velocity_p.shbin", State) &&
           m_Blur.Initialize(Device, Shaders, "rs_fur_blur_p.shbin", State);
}

bool PassFurBlur::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kHairFormat = static_cast<rhi::Format>(28); // R8G8B8A8_UNORM

    return m_CopyTarget.Initialize(Device, "CopyForFurBlur", gx::kPictureFormat, Width, Height) &&
           m_Hairs.Initialize(Device, "ExtractFurVelocity", kHairFormat, Width, Height);
}

CbFurBlur PassFurBlur::MakeConstants(const SystemCbScene& Scene) noexcept
{
    static constexpr float kMaxFurLength = 5.0f;
    static constexpr float kUsualView = std::numbers::pi_v<float> / 4.0f;

    const float View = 2.0f * std::atan(1.0f / Scene.m_Projection.m_Rows[1][1]);

    CbFurBlur Result;
    Result.m_FovScale = std::clamp(std::abs(kUsualView / View), 0.0f, 1.0f);
    Result.m_MaxFurLength = kMaxFurLength;

    return Result;
}

void PassFurBlur::Record(rhi::CommandList& Commands, const Inputs& Sources, const rhi::DrawLump& Light, uint32_t FrameSlot)
{
    const gx::GxCentral& Central = gx::GxCentral::GetInstance();
    const float Width = static_cast<float>(Sources.m_Size.m_Width);
    const float Height = static_cast<float>(Sources.m_Size.m_Height);

    const rhi::RefPtr<rhi::DescriptorSet> CopySet = m_Copy.CreateSet();
    CopySet->SetTexture("texSrc", Sources.m_Light, Central.GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"CopyForFurBlur");
    m_CopyTarget.Begin(Commands);
    m_Copy.Draw(Commands, *CopySet, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();

    // The shader does not know about a scene that is drawn smaller, and looks for the hairs in the wrong place then. So it is in retail.
    const rhi::RefPtr<rhi::DescriptorSet> ExtractSet = m_Extract.CreateSet();
    ExtractSet->SetTexture("texGBuffer0", Sources.m_BaseColor, Central.GetSampler(PassSampler::LinearClamp));
    ExtractSet->SetTexture("texGBuffer3", Sources.m_Normal, Central.GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"Extract Fur Velocity");
    Commands.BeginRenderPass(*m_Hairs.m_Lump);
    gx::SetViewport(Commands, 0.0f, 0.0f, Width, Height);
    m_Extract.Draw(Commands, *ExtractSet, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();

    const rhi::RefPtr<rhi::DescriptorSet> BlurSet = m_Blur.CreateSet();
    BlurSet->SetConstants("CbFurBlur", m_Constants.Write(FrameSlot, MakeConstants(*Sources.m_pScene)));
    BlurSet->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    BlurSet->SetTexture("texLighting", m_CopyTarget.m_View, Central.GetSampler(PassSampler::LinearClamp));
    BlurSet->SetTexture("texVelocity", m_Hairs.m_View, Central.GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"Fur Blur");
    Commands.BeginRenderPass(Light);
    gx::SetViewport(Commands, 0.0f, 0.0f, Width, Height);
    m_Blur.Draw(Commands, *BlurSet, m_Triangle);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::rs

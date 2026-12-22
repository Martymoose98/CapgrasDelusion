#include "libtp/rs/PassSsaoCompute.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace tp::rs
{

bool PassSsaoCompute::Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders)
{
    return m_Generate.Initialize(Device, ResidentShaders, "gen_ssao_mask_default_c.shbin") &&
           m_Blurs[0].Initialize(Device, ResidentShaders, "ssao_cross_bilateral_blur_h_c.shbin") &&
           m_Blurs[1].Initialize(Device, ResidentShaders, "ssao_cross_bilateral_blur_v_c.shbin") && m_Constants.Initialize(Device) &&
           m_BlurConstants.Initialize(Device);
}

bool PassSsaoCompute::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(18); // R16G16_FLOAT

    m_Width = std::max(Width / 2, 1u);
    m_Height = std::max(Height / 2, 1u);

    return m_Mask.Initialize(Device, "SsaoMask", kFormat, m_Width, m_Height) &&
           m_Between.Initialize(Device, "SsaoMaskBlurX", kFormat, m_Width, m_Height);
}

CbGenSsaoMaskCompute PassSsaoCompute::MakeConstants(const Inputs& Sources, const gx::SsaoSetting& Setting, uint32_t Width,
                                                    uint32_t Height) noexcept
{
    const float SizeX = static_cast<float>(Width);
    const float SizeY = static_cast<float>(Height);

    CbGenSsaoMaskCompute Result;
    std::copy_n(Sources.m_UvToView, std::size(Sources.m_UvToView), Result.m_UvToView);
    Result.m_FarClip = Sources.m_Far;
    Result.m_NearClip = Sources.m_Near;
    Result.m_ScreenRadius = Setting.m_Radius * std::abs(Sources.m_ProjectionScaleY) * 0.5f * SizeY;
    Result.m_Bias = Setting.m_Bias;
    Result.m_Intensity = Setting.m_Intensity;
    Result.m_NegativeInverseSquaredRadius = -1.0f / (Setting.m_Radius * Setting.m_Radius);
    Result.m_Multiplier = 1.0f / (1.0f - Setting.m_Bias);
    Result.m_AoScale = Setting.m_AoScale;

    // The depth has the size of the mask.
    for (float* Size : { Result.m_OutSize, Result.m_InSize })
    {
        Size[0] = SizeX;
        Size[1] = SizeY;
        Size[2] = 1.0f / SizeX;
        Size[3] = 1.0f / SizeY;
    }

    return Result;
}

void PassSsaoCompute::Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::SsaoSetting& Setting, uint32_t FrameSlot)
{
    const float SizeX = static_cast<float>(m_Width);
    const float SizeY = static_cast<float>(m_Height);
    const CbSsaoBlur Blur = { { SizeX, SizeY, 1.0f / SizeX, 1.0f / SizeY }, (Sources.m_Far - Sources.m_Near) * Setting.m_Sharpness + 1.0f };
    const rhi::RefPtr<rhi::ConstantBufferView>& BlurView = m_BlurConstants.Write(FrameSlot, Blur);

    Commands.BeginEvent(L"SsaoCompute");
    const rhi::RefPtr<rhi::DescriptorSet> Generate = m_Generate.CreateSet();
    Generate->SetConstants("CbGenSsaoMaskCompute", m_Constants.Write(FrameSlot, MakeConstants(Sources, Setting, m_Width, m_Height)));
    Generate->SetTexture("depthMap", Sources.m_HalfLinearDepth);
    Generate->SetOutput("aoMask", m_Mask.m_Output);
    m_Generate.Dispatch(Commands, *Generate, m_Width, m_Height);

    const ComputeTarget* From = &m_Mask;
    const ComputeTarget* Into = &m_Between;

    for (const ComputeProgram& Program : m_Blurs)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetConstants("cbBlurParam", BlurView);
        Set->SetTexture("srcMap", From->m_View);
        Set->SetOutput("outMap", Into->m_Output);
        Program.Dispatch(Commands, *Set, m_Width, m_Height);
        std::swap(From, Into);
    }

    Commands.EndEvent();
}

} // namespace tp::rs

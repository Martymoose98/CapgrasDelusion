#include "libtp/rs/PassSsrCompute.h"

#include <algorithm>
#include <cstdio>
#include <iterator>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PictureTarget.h"

namespace tp::rs
{

bool PassSsrCompute::Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders)
{
    bool IsComplete = m_Constants.Initialize(Device);

    for (uint32_t Quality = 0; Quality < kQualityCount; ++Quality)
    {
        char Name[32];
        snprintf(Name, sizeof(Name), "ssr_compute_q%u_c.shbin", Quality);
        IsComplete = IsComplete && m_Programs[Quality].Initialize(Device, ResidentShaders, Name);
    }

    return IsComplete;
}

bool PassSsrCompute::CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height)
{
    m_Width = std::max(Width / 2, 1u);
    m_Height = std::max(Height / 2, 1u);

    return m_Rays.Initialize(Device, "SsrRays", gx::kPictureFormat, m_Width, m_Height);
}

void PassSsrCompute::Record(rhi::CommandList& Commands, const Inputs& Sources, const gx::SsrSetting& Setting, uint32_t FrameSlot)
{
    using PassSampler = gx::MaterialPipelineInitializerBase::PassSampler;

    static constexpr float kLeastThickness = 0.01f;

    const SystemCbScene& Scene = *Sources.m_pScene;
    CbSsrMainCompute Constants;
    Constants.m_Projection = Scene.m_Projection;
    Constants.m_View = Scene.m_View.Expand();
    Constants.m_InverseView = Scene.m_InverseView.Expand();
    Constants.m_PreviousViewProjection = Scene.m_PreviousViewProjection;
    std::copy_n(Scene.m_UvToView, std::size(Scene.m_UvToView), Constants.m_UvToView);

    // The depth has the size of the result.
    for (float* Size : { Constants.m_OutSize, Constants.m_InSize })
    {
        Size[0] = static_cast<float>(m_Width);
        Size[1] = static_cast<float>(m_Height);
        Size[2] = 1.0f / Size[0];
        Size[3] = 1.0f / Size[1];
    }

    Constants.m_FarClip = Scene.m_FarClip;
    Constants.m_NearClip = Scene.m_NearClip;
    Constants.m_RayStridePixel =
        static_cast<float>(std::max(std::min<int32_t>(Setting.m_RayStridePixel, static_cast<int32_t>(m_Width)), 0));
    Constants.m_MinThickness = std::max(Setting.m_MinThickness, kLeastThickness);
    Constants.m_MaxThickness = std::max(Setting.m_MaxThickness, Constants.m_MinThickness);
    Constants.m_ThicknessMaxDistance = std::max(Setting.m_ThicknessMaxDistance, 1.0f);
    Constants.m_FrameCount = ++m_FrameCount;

    const ComputeProgram& Program = m_Programs[std::clamp<int32_t>(Setting.m_Quality, 0, kQualityCount - 1)];
    const rhi::RefPtr<rhi::Sampler> Sampler = gx::GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);
    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetConstants("CbDynamicResolution", Sources.m_Resolution);
    Set->SetConstants("CbSsrMainCompute", m_Constants.Write(FrameSlot, Constants));
    Set->SetTexture("depthMap", Sources.m_HalfLinearDepth);
    Set->SetTexture("texGBuffer3", Sources.m_Normal, Sampler);
    Set->SetOutput("ssrComputeOut", m_Rays.m_Output);

    Commands.BeginEvent(L"SsrCompute");
    Program.Dispatch(Commands, *Set, m_Width, m_Height);
    Commands.EndEvent();
}

} // namespace tp::rs

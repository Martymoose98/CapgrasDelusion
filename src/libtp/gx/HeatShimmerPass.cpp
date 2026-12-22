#include "libtp/gx/HeatShimmerPass.h"

#include <algorithm>
#include <iterator>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool HeatShimmerPass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Program, "pfx_heat_shimmer_p.shbin") && m_Constants.Initialize(Owner.GetDevice());
}

void HeatShimmerPass::Finalize(void)
{
    m_Program = {};
    m_Constants = {};
    m_Outputs = {};
}

bool HeatShimmerPass::IsEnabled(const PfxSystem& Owner) const
{
    // Ours looks for the pictures, too: the chain of a test has none.
    return Owner.GetSettings().m_HeatShimmer.m_bEnabled != 0 && Owner.GetShimmerWaves() && Owner.GetSources().m_LinearDepth.m_View;
}

bool HeatShimmerPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

void HeatShimmerPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    static constexpr float kLongestWay = 99999.898f; // then it starts anew
    static constexpr float kShortestDistance = 0.1f;

    const HeatShimmerSetting& Setting = Owner.GetSettings().m_HeatShimmer;
    const PfxSystem::Inputs& Sources = Owner.GetSources();

    for (uint32_t Index = 0; Index < std::size(m_Offsets); ++Index)
    {
        m_Offsets[Index] += Sources.m_DeltaSeconds * Setting.m_Speed[Index];
        m_Offsets[Index] = m_Offsets[Index] >= kLongestWay ? 0.0f : m_Offsets[Index];
    }

    CbHeatShimmer Constants;
    std::copy(std::begin(Setting.m_Scale0), std::end(Setting.m_Scale0), Constants.m_Scale0);
    std::copy(std::begin(Setting.m_Scale1), std::end(Setting.m_Scale1), Constants.m_Scale1);
    Constants.m_Offset0[1] = m_Offsets[0];
    Constants.m_Offset1[1] = m_Offsets[1];
    Constants.m_Strength[0] = Setting.m_Strength[0] * Sources.m_ResolutionScale;
    Constants.m_Strength[1] = Setting.m_Strength[1] * Sources.m_ResolutionScale;
    Constants.m_ClipNearFar[0] = Sources.m_NearClip;
    Constants.m_ClipNearFar[1] = Sources.m_FarClip;
    Constants.m_ResolutionScale = Sources.m_ResolutionScale;
    Constants.m_StartDistance = std::max(Setting.m_StartDistance, kShortestDistance);
    Constants.m_InterpolateDistance = std::max(Setting.m_InterpolateDistance, kShortestDistance);

    const rhi::RefPtr<rhi::Sampler> Linear = GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetConstants("CbHeatShimmer", m_Constants.Write(Owner.GetFrameSlot(), Constants));
    Set->SetTexture("texScene", m_Inputs[0]->m_View, Linear);
    Set->SetTexture("texDepth", m_Inputs[1]->m_View, Linear);
    Set->SetTexture("texDistortion", Owner.GetShimmerWaves(), Linear);

    Commands.BeginEvent(L"Heat Shimmer");
    Owner.Draw(Commands, *m_Outputs[0], m_Program, *Set);
    Commands.EndEvent();
}

} // namespace tp::gx

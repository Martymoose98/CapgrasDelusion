#include "libtp/gx/DepthUpsamplePass.h"

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool DepthUpsamplePass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Program, "copy_buffer_scale_r_p.shbin");
}

void DepthUpsamplePass::Finalize(void)
{
    m_Program = {};
    m_Outputs = {};
}

bool DepthUpsamplePass::IsEnabled(const PfxSystem& Owner) const
{
    static constexpr float kNearlyWhole = 0.99999988f; // the number before 1, as retail has it

    return Owner.GetSources().m_Depth.m_View && Owner.GetSources().m_ResolutionScale < kNearlyWhole;
}

bool DepthUpsamplePass::AllocateOutputs(PfxSystem& Owner)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(10); // R32_FLOAT

    m_Outputs[0] = Owner.Borrow(kFormat);

    return m_Outputs[0] != nullptr;
}

void DepthUpsamplePass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("texSrc", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));
    Set->SetConstants("CbDynamicResolution", Owner.GetSources().m_Resolution);

    Commands.BeginEvent(L"DepthUpsamplePass");
    Owner.Draw(Commands, *m_Outputs[0], m_Program, *Set);
    Commands.EndEvent();
}

} // namespace tp::gx

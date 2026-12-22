#include "libtp/gx/VelocityPass.h"

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool VelocityPass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Program, "pfx_velocity_p.shbin") && m_Constants.Initialize(Owner.GetDevice());
}

void VelocityPass::Finalize(void)
{
    m_Program = {};
    m_Constants = {};
    m_Outputs = {};
}

bool VelocityPass::IsEnabled(const PfxSystem& Owner) const
{
    return Owner.GetSources().m_Depth.m_View && !Owner.GetSources().m_Velocity.m_View;
}

bool VelocityPass::AllocateOutputs(PfxSystem& Owner)
{
    static constexpr auto kFormat = static_cast<rhi::Format>(18); // R16G16_FLOAT, 0x1408F3560 (read)

    m_Outputs[0] = Owner.Borrow(kFormat);

    return m_Outputs[0] != nullptr;
}

void VelocityPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("depthMap", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));
    Set->SetConstants("CbVelocity", m_Constants.Write(Owner.GetFrameSlot(), Owner.GetSettings().m_Camera));

    Commands.BeginEvent(L"VelocityPass");
    Owner.Draw(Commands, *m_Outputs[0], m_Program, *Set);
    Commands.EndEvent();
}

} // namespace tp::gx

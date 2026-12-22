#include "libtp/gx/CopyPass.h"

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool CopyPass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Program, "copy_buffer_p.shbin");
}

void CopyPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("texSrc", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));

    Commands.BeginEvent(L"CopyPass");
    Owner.GetOutput().Begin(Commands);
    m_Program.Draw(Commands, *Set, Owner.GetTriangle());
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::gx

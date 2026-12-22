#include "libtp/gx/CopyPass.h"

#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool CopyPass::Initialize(PfxSystem& Owner) { return m_Program.Initialize(Owner.GetDevice(), Owner.GetShaders(), "copy_buffer_p.shbin"); }

void CopyPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    const FullScreen& Screen = Owner.GetFullScreen();
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("texSrc", m_Inputs[0]->m_View);
    Set->SetSampler("texSrc_s", Screen.GetSampler(FullScreen::SamplerKind::LinearClamp));

    Commands.BeginEvent(L"CopyPass");
    Owner.GetOutput().Begin(Commands);
    m_Program.Draw(Commands, Screen, *Set);
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::gx

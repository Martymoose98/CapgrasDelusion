#include "libtp/gx/BrightnessPass.h"

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool BrightnessPass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Program, "pfx_bloom_brightness_p.shbin") && m_Constants.Initialize(Owner.GetDevice());
}

void BrightnessPass::Finalize(void)
{
    m_Program = {};
    m_Constants = {};
    m_Outputs = {};
}

bool BrightnessPass::IsEnabled(const PfxSystem& Owner) const
{
    const PfxSettings& Settings = Owner.GetSettings();

    return Settings.m_Bloom.m_Kind != BloomKind::None || Settings.m_LightStreak.m_bEnabled != 0 || Settings.m_LightShaft.m_bEnabled != 0;
}

bool BrightnessPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat, kScale);

    return m_Outputs[0] != nullptr;
}

void BrightnessPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    const BloomSetting& Setting = Owner.GetSettings().m_Bloom;
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("texSrc", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));
    Set->SetConstants("CbBloom",
                      m_Constants.Write(Owner.GetFrameSlot(), { Setting.m_Threshold, Setting.m_UpperLimit, Setting.m_Intensity }));

    Commands.BeginEvent(L"BrightnessPass");
    Owner.Draw(Commands, *m_Outputs[0], m_Program, *Set);
    Commands.EndEvent();
}

} // namespace tp::gx

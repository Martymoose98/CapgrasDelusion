#include "libtp/gx/FxaaPass.h"

#include <algorithm>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool FxaaPass::Initialize(PfxSystem& Owner)
{
    static constexpr std::array<const char*, kQualityCount> kShaders = { "pfx_fxaa_low_p.shbin", "pfx_fxaa_p.shbin",
                                                                         "pfx_fxaa_high_p.shbin", "pfx_fxaa_highest_p.shbin" };

    bool IsComplete = m_Constants.Initialize(Owner.GetDevice());

    for (uint32_t Index = 0; Index < kQualityCount; ++Index)
    {
        IsComplete = IsComplete && Owner.CreateProgram(m_Programs[Index], kShaders[Index]);
    }

    return IsComplete;
}

void FxaaPass::Finalize(void)
{
    m_Programs = {};
    m_Constants = {};
    m_Outputs = {};
}

bool FxaaPass::IsEnabled(const PfxSystem& Owner) const
{
    return Owner.GetSettings().m_Fxaa.m_bEnabled;
}

bool FxaaPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

void FxaaPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    const PictureTarget& Output = *m_Outputs[0];
    const rs::ScreenProgram& Program = m_Programs[std::min<uint32_t>(Owner.GetSettings().m_Fxaa.m_Quality, kQualityCount - 1)];
    const float Width = static_cast<float>(Output.m_Width);
    const float Height = static_cast<float>(Output.m_Height);
    const float X = 1.0f / Width;
    const float Y = 1.0f / Height;
    const CbFxaaParam Constants = { { Width, Height, X, Y }, { -0.5f * X, -0.5f * Y, 0.5f * X, 0.5f * Y }, { -X, -Y, X, Y } };

    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetTexture("texColor", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp));
    Set->SetConstants("cbFxaaParam", m_Constants.Write(Owner.GetFrameSlot(), Constants));

    Commands.BeginEvent(L"FxaaPass");
    Owner.Draw(Commands, Output, Program, *Set);
    Commands.EndEvent();
}

} // namespace tp::gx

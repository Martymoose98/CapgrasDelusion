#include "libtp/gx/TaaPass.h"

#include <algorithm>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/KeptShare.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

using PassSampler = MaterialPipelineInitializerBase::PassSampler;

bool TaaPass::Initialize(PfxSystem& Owner)
{
    static constexpr std::array<const char*, kQualityCount> kShaders = { "pfx_taa_low_p.shbin", "pfx_taa_p.shbin", "pfx_taa_high_p.shbin",
                                                                         "pfx_taa_highest_p.shbin" };

    bool IsComplete = Owner.CreateProgram(m_Copy, "copy_buffer_p.shbin") && m_Constants.Initialize(Owner.GetDevice());

    for (uint32_t Index = 0; Index < kQualityCount; ++Index)
    {
        IsComplete = IsComplete && Owner.CreateProgram(m_Programs[Index], kShaders[Index]);
    }

    return IsComplete;
}

void TaaPass::Finalize(void)
{
    m_Programs = {};
    m_Copy = {};
    m_Constants = {};
    m_History = {};
    m_Lumps = {};
    m_Outputs = {};
}

bool TaaPass::IsEnabled(const PfxSystem& Owner) const
{
    return Owner.GetSettings().m_Taa.m_bEnabled;
}

bool TaaPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

bool TaaPass::ResetHistory(PfxSystem& Owner, rhi::CommandList& Commands)
{
    const uint32_t Width = m_Outputs[0]->m_Width;
    const uint32_t Height = m_Outputs[0]->m_Height;

    for (PictureTarget& History : m_History)
    {
        const bool HasSize = History.m_View && History.m_Width == Width && History.m_Height == Height;

        if (!HasSize && !History.Initialize(Owner.GetDevice(), "taa_history", kPictureFormat, Width, Height))
        {
            return false;
        }

        const rhi::RefPtr<rhi::DescriptorSet> Set = m_Copy.CreateSet();
        Set->SetTexture("texSrc", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::PointClamp));
        Owner.Draw(Commands, History, m_Copy, *Set);
    }

    return true;
}

void TaaPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    const TaaSetting& Setting = Owner.GetSettings().m_Taa;
    const uint32_t FrameSlot = Owner.GetFrameSlot();
    const uint32_t Quality = std::min<uint32_t>(Setting.m_Quality, kQualityCount - 1);
    const PictureTarget& Output = *m_Outputs[0];
    const bool HasHistory =
        Owner.GetPreviousSettings().m_Taa.m_bEnabled && m_History[0].m_Width == Output.m_Width && m_History[0].m_Height == Output.m_Height;

    Commands.BeginEvent(L"TaaPass");

    if (!HasHistory && !ResetHistory(Owner, Commands))
    {
        Commands.EndEvent();
        return;
    }

    const PictureTarget& Previous = m_History[(FrameSlot + 1) % kHistoryCount];
    const PictureTarget& Next = m_History[FrameSlot];
    const std::array<rhi::RefPtr<rhi::RenderTargetView>, 2> Targets = { Output.m_Lump->GetTargets().front(),
                                                                        Next.m_Lump->GetTargets().front() };
    m_Lumps[FrameSlot] = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump(Targets));

    const float Width = static_cast<float>(Output.m_Width);
    const float Height = static_cast<float>(Output.m_Height);
    const float Kept = GetKeptShare(Setting.m_LerpFactor, Owner.GetSources().m_DeltaSeconds);
    const CbTaa Constants = { Setting.m_Gamma, Kept, { Width, Height }, { 1.0f / Width, 1.0f / Height } };
    const rs::ScreenProgram& Program = m_Programs[Quality];
    const GxCentral& Central = GxCentral::GetInstance();
    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetTexture("CurrColorMap", m_Inputs[0]->m_View, Central.GetSampler(PassSampler::LinearClamp));
    Set->SetTexture("PrevColorMap", Previous.m_View, Central.GetSampler(PassSampler::LinearClamp));

    if (Quality != 0 && m_Inputs[1] != nullptr)
    {
        Set->SetTexture("VelocityMap", m_Inputs[1]->m_View, Central.GetSampler(PassSampler::PointClamp));
    }

    Set->SetConstants("CbTaa", m_Constants.Write(FrameSlot, Constants));
    Set->SetConstants("CbDynamicResolution", Owner.GetSources().m_Resolution);

    Commands.BeginRenderPass(*m_Lumps[FrameSlot]);
    SetViewport(Commands, 0.0f, 0.0f, Width, Height);
    Program.Draw(Commands, *Set, Owner.GetTriangle());
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::gx

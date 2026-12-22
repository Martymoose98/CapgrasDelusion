#include "libtp/gx/FeedbackBlurPass.h"

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/KeptShare.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

using PassSampler = MaterialPipelineInitializerBase::PassSampler;

static bool IsOn(const PfxSettings& Settings) noexcept
{
    return Settings.m_FeedbackBlur.m_bEnabled != 0 && Settings.m_FeedbackBlur.m_Strength > 0.0f;
}

bool FeedbackBlurPass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Program, "pfx_feedback_blur_p.shbin") && Owner.CreateProgram(m_Copy, "copy_buffer_p.shbin") &&
           m_Constants.Initialize(Owner.GetDevice());
}

void FeedbackBlurPass::Finalize(void)
{
    m_Program = {};
    m_Copy = {};
    m_Constants = {};
    m_History = {};
    m_Lumps = {};
    m_Outputs = {};
}

bool FeedbackBlurPass::IsEnabled(const PfxSystem& Owner) const { return IsOn(Owner.GetSettings()); }

bool FeedbackBlurPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

bool FeedbackBlurPass::ResetHistory(PfxSystem& Owner, rhi::CommandList& Commands)
{
    const uint32_t Width = m_Outputs[0]->m_Width;
    const uint32_t Height = m_Outputs[0]->m_Height;

    for (PictureTarget& History : m_History)
    {
        const bool HasSize = History.m_View && History.m_Width == Width && History.m_Height == Height;

        if (!HasSize && !History.Initialize(Owner.GetDevice(), "feedback_blur_history", kPictureFormat, Width, Height))
        {
            return false;
        }

        const rhi::RefPtr<rhi::DescriptorSet> Set = m_Copy.CreateSet();
        Set->SetTexture("texSrc", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::PointClamp));
        Owner.Draw(Commands, History, m_Copy, *Set);
    }

    return true;
}

void FeedbackBlurPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    const uint32_t FrameSlot = Owner.GetFrameSlot();
    const PictureTarget& Output = *m_Outputs[0];
    const bool HasHistory =
        IsOn(Owner.GetPreviousSettings()) && m_History[0].m_Width == Output.m_Width && m_History[0].m_Height == Output.m_Height;

    Commands.BeginEvent(L"FeedbackBlurPass");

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

    const float Kept = GetKeptShare(Owner.GetSettings().m_FeedbackBlur.m_Strength, Owner.GetSources().m_DeltaSeconds);
    const CbFeedbackBlurParam Constants = { 1.0f - Kept, Kept };

    // Which sampler retail has here was not read; every pixel looks at its own place, so it does not matter.
    const rhi::RefPtr<rhi::Sampler>& Sampler = GxCentral::GetInstance().GetSampler(PassSampler::PointClamp);
    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Program.CreateSet();
    Set->SetTexture("currTex", m_Inputs[0]->m_View, Sampler);
    Set->SetTexture("prevTex", Previous.m_View, Sampler);
    Set->SetConstants("cbFeedbackBlurParam", m_Constants.Write(FrameSlot, Constants));

    Commands.BeginRenderPass(*m_Lumps[FrameSlot]);
    SetViewport(Commands, 0.0f, 0.0f, static_cast<float>(Output.m_Width), static_cast<float>(Output.m_Height));
    m_Program.Draw(Commands, *Set, Owner.GetTriangle());
    Commands.EndRenderPass();
    Commands.EndEvent();
}

} // namespace tp::gx

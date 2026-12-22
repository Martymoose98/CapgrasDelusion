#include "libtp/gx/DiffusionFilterPass.h"

#include <cmath>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool DiffusionFilterPass::Initialize(PfxSystem& Owner)
{
    return Owner.CreateProgram(m_Across, "pfx_diffusion_x_p.shbin") && Owner.CreateProgram(m_Down, "pfx_diffusion_y_p.shbin") &&
           m_Constants[0].Initialize(Owner.GetDevice()) && m_Constants[1].Initialize(Owner.GetDevice());
}

void DiffusionFilterPass::Finalize(void)
{
    m_Across = {};
    m_Down = {};
    m_Constants = {};
    m_Outputs = {};
}

bool DiffusionFilterPass::IsEnabled(const PfxSystem& Owner) const
{
    // Retail does not look at the variance: with 0 its curve would have no weights at all.
    return Owner.GetSettings().m_Diffusion.m_bEnabled != 0 && Owner.GetSettings().m_Diffusion.m_Variance > 0.0f;
}

bool DiffusionFilterPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

CbDiffusion DiffusionFilterPass::MakeConstants(uint32_t Size, bool IsDown, float Variance, float BlendFactor) noexcept
{
    static constexpr size_t kSide = (CbDiffusion::kSamples - 1) / 2;
    static constexpr float kCenterWeight = 2.0f; // the samples beside it lie between two pixels, so each stands for both
    static constexpr float kHalfPixel = 0.5f;

    CbDiffusion Result;
    Result.m_BlendFactor = BlendFactor;
    Result.m_Weights[0] = kCenterWeight;
    float Sum = kCenterWeight;

    for (size_t Index = 1; Index <= kSide; ++Index)
    {
        const float Pixels = static_cast<float>(Index) - kHalfPixel;
        const float Weight = kCenterWeight * std::exp(-0.5f * Pixels * Pixels / Variance);
        const float Offset = Pixels / static_cast<float>(Size);

        Result.m_Offsets[Index][IsDown] = Offset;
        Result.m_Offsets[Index + kSide][IsDown] = -Offset;
        Result.m_Weights[Index] = Result.m_Weights[Index + kSide] = Weight;
        Sum += 2.0f * Weight;
    }

    for (float& Weight : Result.m_Weights)
    {
        Weight /= Sum;
    }

    return Result;
}

void DiffusionFilterPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    static constexpr float kHalf = 0.5f;

    const DiffusionSetting& Setting = Owner.GetSettings().m_Diffusion;
    const uint32_t FrameSlot = Owner.GetFrameSlot();
    const BorrowedTarget Blurred = Owner.Borrow(kPictureFormat, kHalf);

    if (Blurred == nullptr)
    {
        return;
    }

    const rhi::RefPtr<rhi::Sampler>& Smooth = GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);
    const CbDiffusion Across = MakeConstants(Blurred->m_Width, false, Setting.m_Variance, Setting.m_BlendFactor);
    const CbDiffusion Down = MakeConstants(Blurred->m_Height, true, Setting.m_Variance, Setting.m_BlendFactor);

    Commands.BeginEvent(L"Diffusion Filter");

    const rhi::RefPtr<rhi::DescriptorSet> First = m_Across.CreateSet();
    First->SetTexture("texColor", m_Inputs[0]->m_View, Smooth);
    First->SetConstants("CbDiffusion", m_Constants[0].Write(FrameSlot, Across));
    Commands.BeginEvent(L"Gauss X");
    Owner.Draw(Commands, *Blurred, m_Across, *First);
    Commands.EndEvent();

    const rhi::RefPtr<rhi::DescriptorSet> Second = m_Down.CreateSet();
    Second->SetTexture("texColor", m_Inputs[0]->m_View, Smooth);
    Second->SetTexture("texBlur", Blurred->m_View, Smooth);
    Second->SetConstants("CbDiffusion", m_Constants[1].Write(FrameSlot, Down));
    Commands.BeginEvent(L"Gauss Y");
    Owner.Draw(Commands, *m_Outputs[0], m_Down, *Second);
    Commands.EndEvent();

    Commands.EndEvent();
}

} // namespace tp::gx

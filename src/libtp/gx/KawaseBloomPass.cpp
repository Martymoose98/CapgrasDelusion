#include "libtp/gx/KawaseBloomPass.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

/** @brief What a bloom's quality stands for. The switch at 0x1408FF074 (read). */
struct BloomQuality
{
    float m_FirstScale; // of the largest blurred picture to the whole one
    uint32_t m_GaussIndex;
};

static constexpr uint32_t kGaussSampleCounts[] = { 5, 7, 15 };
static constexpr const char* kGaussShaders[] = { "pfx_gauss_5_p.shbin", "pfx_gauss_7_p.shbin", "pfx_gauss_15_p.shbin" };
static constexpr BloomQuality kQualities[] = { { 0.125f, 0 }, { 0.25f, 0 }, { 0.25f, 1 }, { 0.25f, 2 } };

CbBlur KawaseBloomPass::MakeGauss(uint32_t SampleCount, uint32_t Width, uint32_t Height, bool IsDown, float Deviation) noexcept
{
    const uint32_t SideCount = (SampleCount - 1) / 2;
    const float StepX = IsDown ? 0.0f : 1.0f / static_cast<float>(Width);
    const float StepY = IsDown ? 1.0f / static_cast<float>(Height) : 0.0f;

    CbBlur Result;
    Result.m_Weights[0] = 1.0f;
    float Sum = Result.m_Weights[0];

    for (uint32_t Side = 1; Side <= SideCount; ++Side)
    {
        const float Distance = static_cast<float>(Side);
        const float Weight = std::exp(-Distance * Distance / (2.0f * Deviation * Deviation));
        const float Offset = Distance - 0.5f;
        const uint32_t Opposite = Side + SideCount;

        Result.m_Weights[Side] = Weight;
        Result.m_Offsets[Side][0] = Offset * StepX;
        Result.m_Offsets[Side][1] = Offset * StepY;

        Result.m_Weights[Opposite] = Weight;
        Result.m_Offsets[Opposite][0] = -Offset * StepX;
        Result.m_Offsets[Opposite][1] = -Offset * StepY;
        Sum += 2.0f * Weight;
    }

    for (float& Weight : Result.m_Weights)
    {
        Weight /= Sum;
    }

    return Result;
}

float KawaseBloomPass::GetWeightSum(float LevelWeight) noexcept
{
    float Sum = 1.0f;

    for (uint32_t Level = 1; Level < kLevelCount; ++Level)
    {
        Sum += std::pow(LevelWeight, static_cast<float>(Level));
    }

    return Sum;
}

bool KawaseBloomPass::Initialize(PfxSystem& Owner)
{
    static_assert(std::size(kGaussShaders) == kGaussCount && std::size(kGaussSampleCounts) == kGaussCount);

    // The smaller picture is added to the larger, times its alpha (kind 2 of the table at 0x140D0D138, read), which is 1 in this format.
    rhi::Device& Device = Owner.GetDevice();
    bool IsComplete = Owner.CreateProgram(m_Upscale, "pfx_bloom_weighted_composite_p.shbin", rhi::BlendMode::Add) &&
                      Owner.CreateProgram(m_Composite, "pfx_kawase_bloom_composite_p.shbin") && m_CompositeConstants.Initialize(Device);

    for (uint32_t Index = 0; Index < kGaussCount; ++Index)
    {
        IsComplete = IsComplete && Owner.CreateProgram(m_Gauss[Index], kGaussShaders[Index]);
    }

    for (PassConstants<CbBlur>& Constants : m_BlurConstants)
    {
        IsComplete = IsComplete && Constants.Initialize(Device);
    }

    for (PassConstants<CbBloomWeightedComposite>& Constants : m_UpscaleConstants)
    {
        IsComplete = IsComplete && Constants.Initialize(Device);
    }

    return IsComplete;
}

void KawaseBloomPass::Finalize(void)
{
    m_Gauss = {};
    m_Upscale = {};
    m_Composite = {};
    m_BlurConstants = {};
    m_UpscaleConstants = {};
    m_CompositeConstants = {};
    m_Outputs = {};
}

bool KawaseBloomPass::IsEnabled(const PfxSystem& Owner) const
{
    return Owner.GetSettings().m_Bloom.m_Kind == BloomKind::Kawase;
}

bool KawaseBloomPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

void KawaseBloomPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    const BloomSetting& Setting = Owner.GetSettings().m_Bloom;
    const BloomQuality& Quality = kQualities[std::min<size_t>(Setting.m_Quality, std::size(kQualities) - 1)];
    const rs::ScreenProgram& Gauss = m_Gauss[Quality.m_GaussIndex];
    const uint32_t FrameSlot = Owner.GetFrameSlot();
    const rhi::RefPtr<rhi::Sampler> Linear = GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);

    // For every size the picture that is blurred across, then the one that is blurred down as well.
    std::array<BorrowedTarget, 2 * kLevelCount> Targets;
    float Scale = Quality.m_FirstScale;

    for (uint32_t Index = 0; Index < Targets.size(); ++Index)
    {
        Targets[Index] = Owner.Borrow(kBlurFormat, Scale);
        Scale = Index % 2 != 0 ? Scale / 2.0f : Scale;

        if (!Targets[Index])
        {
            return;
        }
    }

    Commands.BeginEvent(L"KawaseBloomPass");
    Commands.BeginEvent(L"MultipleGaussBlur");
    const PictureTarget* Source = m_Inputs[1];

    for (uint32_t Index = 0; Index < Targets.size(); ++Index)
    {
        const PictureTarget& Into = *Targets[Index];
        const float Deviation = Index < 2 ? Setting.m_Deviation : 2.0f * Setting.m_Deviation;
        const CbBlur Blur = MakeGauss(kGaussSampleCounts[Quality.m_GaussIndex], Into.m_Width, Into.m_Height, Index % 2 != 0, Deviation);

        const rhi::RefPtr<rhi::DescriptorSet> Set = Gauss.CreateSet();
        Set->SetTexture("ColorBuffer", Source->m_View, Linear);
        Set->SetConstants("CbBlur", m_BlurConstants[Index].Write(FrameSlot, Blur));
        Owner.Draw(Commands, Into, Gauss, *Set);
        Source = &Into;
    }

    Commands.EndEvent();
    Commands.BeginEvent(L"UpscaleWithBlur");

    for (uint32_t Level = kLevelCount - 1; Level > 0; --Level)
    {
        const PictureTarget& Smaller = *Targets[2 * Level + 1];
        const float Width = static_cast<float>(Smaller.m_Width);
        const float Height = static_cast<float>(Smaller.m_Height);
        const CbBloomWeightedComposite Upscale = { { Width, Height }, { 1.0f / Width, 1.0f / Height }, Setting.m_LevelWeight };

        const rhi::RefPtr<rhi::DescriptorSet> Set = m_Upscale.CreateSet();
        Set->SetTexture("colorMap0", Smaller.m_View, Linear);
        Set->SetConstants("CbBloomWeightedComposite", m_UpscaleConstants[Level].Write(FrameSlot, Upscale));
        Owner.Draw(Commands, *Targets[2 * Level - 1], m_Upscale, *Set);
    }

    Commands.EndEvent();
    Commands.BeginEvent(L"FinalComposite");

    CbBloomComposite Composite;
    Composite.m_Threshold = Setting.m_Threshold;
    Composite.m_Intensity = Setting.m_Intensity / GetWeightSum(Setting.m_LevelWeight);
    Composite.m_BlurRate = Setting.m_BlurRate;
    Composite.m_BaseRate = Setting.m_BaseRate;

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Composite.CreateSet();
    Set->SetTexture("ColorMap0", Targets[1]->m_View, Linear);
    Set->SetTexture("ColorMap1", m_Inputs[0]->m_View, GxCentral::GetInstance().GetSampler(PassSampler::PointClamp));
    Set->SetConstants("CbBloom", m_CompositeConstants.Write(FrameSlot, Composite));
    Owner.Draw(Commands, *m_Outputs[0], m_Composite, *Set);
    Commands.EndEvent();
    Commands.EndEvent();
}

} // namespace tp::gx

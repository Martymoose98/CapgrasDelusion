#include "libtp/gx/LightStreakPass.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <span>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

static constexpr uint32_t kLowSampleCount = 4;

static bool IsHigh(const LightStreakSetting& Setting) noexcept
{
    static constexpr uint8_t kFirstHighQuality = 2;

    return Setting.m_Quality >= kFirstHighQuality;
}

uint32_t LightStreakPass::GetEndCount(const LightStreakSetting& Setting) noexcept
{
    static constexpr int32_t kLeastEnds = 2;

    return static_cast<uint32_t>(std::clamp<int32_t>(Setting.m_EndCount, kLeastEnds, 2 * kMostLines));
}

uint32_t LightStreakPass::GetPassCount(const LightStreakSetting& Setting) noexcept
{
    return IsHigh(Setting) ? kMostPasses : kMostPasses - 1;
}

/** @brief The colours along a line, 0x14152B080 to 0x14152B200 (read): one set for a single line, one for more. */
static void GetColor(uint32_t EndCount, bool IsHigh, uint32_t Sample, float Part, float (&Color)[4]) noexcept
{
    using ColorTriple = float[3];

    static constexpr uint32_t kSingleLineEnds = 2;
    static constexpr float kMiddle = 0.63f;   // the grey that they all go to
    static constexpr float kPaleness = 0.85f; // how much of the difference to it stays when there are several lines
    static constexpr ColorTriple kStarHigh[] = { { 0.5f, 0.5f, 0.5f }, { 0.8f, 0.3f, 0.3f }, { 1.0f, 0.2f, 0.2f }, { 0.5f, 0.2f, 0.6f },
                                                 { 0.2f, 0.2f, 1.0f }, { 0.2f, 0.3f, 0.7f }, { 0.2f, 1.0f, 0.2f }, { 0.3f, 0.5f, 0.3f } };
    static constexpr ColorTriple kStarLow[] = { { 0.5f, 0.5f, 0.5f }, { 1.0f, 0.2f, 0.2f }, { 0.2f, 0.2f, 1.0f }, { 0.2f, 1.0f, 0.2f } };
    static constexpr ColorTriple kLineHigh[] = { { 0.2f, 0.2f, 0.75f }, { 0.1f, 0.1f, 0.5f }, { 0.4f, 0.4f, 0.85f }, { 0.2f, 0.2f, 0.6f },
                                                 { 0.3f, 0.3f, 0.6f },  { 0.1f, 0.1f, 0.7f }, { 0.2f, 0.2f, 0.8f },  { 0.0f, 0.0f, 0.8f } };
    static constexpr ColorTriple kLineLow[] = { { 0.2f, 0.2f, 0.75f }, { 0.4f, 0.4f, 0.85f }, { 0.3f, 0.3f, 0.6f }, { 0.2f, 0.2f, 0.8f } };

    const bool IsSingle = EndCount == kSingleLineEnds;
    const ColorTriple* Colors = IsSingle ? (IsHigh ? kLineHigh : kLineLow) : (IsHigh ? kStarHigh : kStarLow);
    const float Kept = IsSingle ? Part : (1.0f - Part) * kPaleness;

    for (uint32_t Channel = 0; Channel < std::size(Colors[Sample]); ++Channel)
    {
        Color[Channel] = std::lerp(kMiddle, Colors[Sample][Channel], Kept);
    }
}

/** @brief The first line's angle for each number of ends, in degrees beyond a whole part of the circle. Measured with retail's code. */
static float GetStartAngle(uint32_t EndCount) noexcept
{
    static constexpr float kStartAngles[] = { 0.0f, 0.0f, 0.0f, 15.0f, 30.0f, 60.0f, 0.0f, 0.0f, 0.0f };

    return kStartAngles[EndCount];
}

CbLightStreak LightStreakPass::MakeConstants(const LightStreakSetting& Setting, uint32_t Line, uint32_t Pass, uint32_t Width,
                                             uint32_t Height) noexcept
{
    static constexpr float kStepFactor = 4.0f; // each pass takes steps as much longer than the one before
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
    static constexpr float kCircle = 360.0f;

    const uint32_t EndCount = GetEndCount(Setting);
    const uint32_t SampleCount = IsHigh(Setting) ? CbLightStreak::kSampleCount : kLowSampleCount;
    const float Angle =
        (kCircle * static_cast<float>(Line + 1) / static_cast<float>(EndCount) + GetStartAngle(EndCount)) * kRadiansPerDegree;
    const float Step = std::pow(kStepFactor, static_cast<float>(Pass));
    const float StepX = Step * std::cos(Angle) / static_cast<float>(Width);
    const float StepY = Step * std::sin(Angle) / static_cast<float>(Height);

    // The first pass is the greyest one of a star, and the most coloured of a single line.
    const float ColorPart = static_cast<float>(GetPassCount(Setting) - Pass) / static_cast<float>(kMostPasses);

    CbLightStreak Result;
    Result.m_Exposure = Setting.m_Exposure;

    for (uint32_t Sample = 0; Sample < SampleCount; ++Sample)
    {
        const float Steps = static_cast<float>(Sample);
        const float Weight = std::pow(Setting.m_Decay, Step * Steps);
        const float Before[] = { StepX * Steps, StepY * Steps, Weight };
        const float Behind[] = { -Before[0], -Before[1], Weight };
        std::copy(std::begin(Before), std::end(Before), Result.m_Before[Sample]);
        std::copy(std::begin(Behind), std::end(Behind), Result.m_Behind[Sample]);
        GetColor(EndCount, IsHigh(Setting), Sample, ColorPart, Result.m_Colors[Sample]);
    }

    return Result;
}

bool LightStreakPass::Initialize(PfxSystem& Owner)
{
    rhi::Device& Device = Owner.GetDevice();

    return Owner.CreateProgram(m_Streak, "pfx_light_streak_p.shbin") &&
           Owner.CreateProgram(m_StreakHigh, "pfx_light_streak_high_p.shbin") &&
           Owner.CreateProgram(m_Combine, "copy_buffer_p.shbin", rhi::BlendMode::Add) &&
           Owner.CreateProgram(m_Enlarge, "pfx_composite_blur_copy_p.shbin") &&
           Owner.CreateProgram(m_Composite, "pfx_composite_blur_add_p.shbin") &&
           std::all_of(m_Constants.begin(), m_Constants.end(), [&Device](auto& Constants) { return Constants.Initialize(Device); });
}

void LightStreakPass::Finalize(void)
{
    m_Streak = {};
    m_Combine = {};
    m_Composite = {};
    m_StreakHigh = {};
    m_Enlarge = {};
    m_Constants = {};
    m_Outputs = {};
}

bool LightStreakPass::IsEnabled(const PfxSystem& Owner) const
{
    return Owner.GetSettings().m_LightStreak.m_bEnabled != 0;
}

bool LightStreakPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

/** @brief Retail draws all but the last step with the light added to a target that it has cleared, which only the sum of the lines needs. */
void LightStreakPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    static constexpr float kScales[] = { 0.125f, 0.25f, 0.25f, 0.4f }; // by the quality: 0x1408FADC5 (read)
    static constexpr float kEnlargedScale = 0.5f;
    static constexpr float kNothing[4] = {};

    const rhi::RefPtr<rhi::Sampler> Linear = GxCentral::GetInstance().GetSampler(PassSampler::LinearClamp);
    const LightStreakSetting& Setting = Owner.GetSettings().m_LightStreak;
    const float Scale = kScales[std::min<size_t>(Setting.m_Quality, std::size(kScales) - 1)];
    const std::array<BorrowedTarget, 2> Targets = { Owner.Borrow(kPictureFormat, Scale), Owner.Borrow(kPictureFormat, Scale) };
    const BorrowedTarget Star = Owner.Borrow(kPictureFormat, Scale);
    const BorrowedTarget Enlarged = Owner.Borrow(kPictureFormat, kEnlargedScale);

    if (!Targets[0] || !Targets[1] || !Star || !Enlarged)
    {
        return;
    }

    const auto Draw = [&](const rs::ScreenProgram& Program, const char* TextureName, const PictureTarget& From, const PictureTarget& Into)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
        Set->SetTexture(TextureName, From.m_View, Linear);
        Owner.Draw(Commands, Into, Program, *Set);
    };

    const rs::ScreenProgram& Program = IsHigh(Setting) ? m_StreakHigh : m_Streak;
    const uint32_t LineCount = GetEndCount(Setting) / 2;
    const uint32_t PassCount = GetPassCount(Setting);
    Commands.BeginEvent(L"LightStreakPass");
    Commands.ClearTarget(*Star->m_Lump, kNothing);

    for (uint32_t Line = 0; Line < LineCount; ++Line)
    {
        const PictureTarget* From = m_Inputs[2];
        Commands.BeginEvent(L"StarGenerate");

        for (uint32_t Pass = 0; Pass < PassCount; ++Pass)
        {
            const PictureTarget& Into = *Targets[Pass % 2];
            const CbLightStreak Constants = MakeConstants(Setting, Line, Pass, Into.m_Width, Into.m_Height);
            const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
            Set->SetTexture("colorMap", From->m_View, Linear);
            Set->SetConstants("CbLightStreak", m_Constants[Line * kMostPasses + Pass].Write(Owner.GetFrameSlot(), Constants));
            Owner.Draw(Commands, Into, Program, *Set);
            From = &Into;
        }

        Commands.EndEvent();
        Commands.BeginEvent(L"Combine");
        Draw(m_Combine, "texSrc", *From, *Star);
        Commands.EndEvent();
    }

    Commands.BeginEvent(L"Upscale");
    Draw(m_Enlarge, "colorMap0", *Star, *Enlarged);
    Commands.EndEvent();

    const rhi::RefPtr<rhi::DescriptorSet> Set = m_Composite.CreateSet();
    Set->SetTexture("colorMap0", Enlarged->m_View, Linear);
    Set->SetTexture("colorMap1", m_Inputs[1]->m_View, Linear);

    Commands.BeginEvent(L"Compo");
    Owner.Draw(Commands, *m_Outputs[0], m_Composite, *Set);
    Commands.EndEvent();
    Commands.EndEvent();
}

} // namespace tp::gx

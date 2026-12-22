#include "libtp/gx/ColorFilterPass.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <numbers>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

/** @brief The parts of the shader's number. In 0x1408FC990 (read). */
enum ColorFilterPart : uint32_t
{
    ColorFilterPart_Grading = 1 << 0,
    ColorFilterPart_Matrix = 1 << 1,
    ColorFilterPart_ChromaticAberration = 1 << 2, // not built
    ColorFilterPart_RadialBlur = 1 << 3,
    ColorFilterPart_Gradation = 1 << 4,
    ColorFilterPart_Built = ColorFilterPart_Grading | ColorFilterPart_Matrix | ColorFilterPart_RadialBlur | ColorFilterPart_Gradation,
};

static uint32_t GetParts(const PfxSystem& Owner) noexcept
{
    const PfxSettings& Settings = Owner.GetSettings();
    uint32_t Parts = 0;
    Parts |= Settings.m_Grading.m_bEnabled && Owner.GetGradingTable() ? ColorFilterPart_Grading : 0;
    Parts |= Settings.m_ColorFilter.m_bEnabled != 0 ? ColorFilterPart_Matrix : 0;
    Parts |= Settings.m_RadialBlur.m_bEnabled != 0 ? ColorFilterPart_RadialBlur : 0;

    // Retail draws without looking whether the row of colours has been loaded.
    Parts |= Settings.m_Gradation.m_bEnabled != 0 && Owner.GetGradationMap() ? ColorFilterPart_Gradation : 0;

    return Parts;
}

bool ColorFilterPass::Initialize(PfxSystem& Owner)
{
    static constexpr size_t kNameSize = 32;

    rhi::Device& Device = Owner.GetDevice();
    bool IsComplete = m_Matrix.Initialize(Device) && m_RadialBlur.Initialize(Device) && m_Gradation.Initialize(Device) &&
                      m_Grading.Initialize(Device);

    for (uint32_t Parts = 1; Parts < kProgramCount; ++Parts)
    {
        if ((Parts & ~ColorFilterPart_Built) == 0)
        {
            char Name[kNameSize];
            snprintf(Name, sizeof(Name), "pfx_color_filter_p.%u.shbin", Parts);
            IsComplete = IsComplete && Owner.CreateProgram(m_Programs[Parts], Name);
        }
    }

    return IsComplete;
}

void ColorFilterPass::Finalize(void)
{
    m_Programs = {};
    m_Matrix = {};
    m_RadialBlur = {};
    m_Gradation = {};
    m_Grading = {};
    m_Outputs = {};
}

bool ColorFilterPass::IsEnabled(const PfxSystem& Owner) const
{
    return GetParts(Owner) != 0;
}

bool ColorFilterPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

void ColorFilterPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    static constexpr float kTableSize = static_cast<float>(ColorGradingSetting::kSampleCount);

    const GxCentral& Central = GxCentral::GetInstance();
    const PfxSettings& Settings = Owner.GetSettings();
    const uint32_t FrameSlot = Owner.GetFrameSlot();
    const uint32_t Parts = GetParts(Owner);
    const rs::ScreenProgram& Program = m_Programs[Parts];
    const rhi::RefPtr<rhi::DescriptorSet> Set = Program.CreateSet();
    Set->SetTexture("tex_Color", m_Inputs[0]->m_View, Central.GetSampler(PassSampler::LinearWrap));

    if ((Parts & ColorFilterPart_RadialBlur) != 0)
    {
        const RadialBlurSetting& Blur = Settings.m_RadialBlur;
        CbRadialBlur Constants;
        Constants.m_Center[0] = std::clamp(Blur.m_Center[0], 0.0f, 1.0f);
        Constants.m_Center[1] = std::clamp(Blur.m_Center[1], 0.0f, 1.0f);
        Constants.m_Length = Blur.m_Length;
        Constants.m_AspectRatio = static_cast<float>(m_Outputs[0]->m_Width) / static_cast<float>(m_Outputs[0]->m_Height);
        Constants.m_IsRadial = Blur.m_bIsDirection != 0 ? 0.0f : 1.0f;
        Constants.m_DistancePower = Blur.m_DistancePower;
        Constants.m_BlendFactor = Blur.m_BlendFactor;
        Set->SetConstants("CbRadialBlur", m_RadialBlur.Write(FrameSlot, Constants));
    }

    if ((Parts & ColorFilterPart_Matrix) != 0)
    {
        Set->SetConstants("CbColorCorrection", m_Matrix.Write(FrameSlot, MakeMatrix(Settings.m_ColorFilter)));
    }

    if ((Parts & ColorFilterPart_Gradation) != 0)
    {
        const GradationMapSetting& Gradation = Settings.m_Gradation;
        const CbGradationMap Constants = { Gradation.m_GreatestLuma, Gradation.m_LeastLuma, Gradation.m_BlendFactor, Gradation.m_Gamma };
        Set->SetConstants("CbGradationMap", m_Gradation.Write(FrameSlot, Constants));
        Set->SetTexture("GradationMap", Owner.GetGradationMap(), Central.GetSampler(PassSampler::LinearClamp));
    }

    if ((Parts & ColorFilterPart_Grading) != 0)
    {
        const CbColorGrading Constants = { { kTableSize, kTableSize, kTableSize }, Settings.m_Grading.m_MaxRange };
        Set->SetConstants("CbColorGrading", m_Grading.Write(FrameSlot, Constants));
        Set->SetTexture("texGradingLUT", Owner.GetGradingTable(), Central.GetSampler(PassSampler::LinearClamp));
    }

    Commands.BeginEvent(L"ColorFilterPass");
    Owner.Draw(Commands, *m_Outputs[0], Program, *Set);
    Commands.EndEvent();
}

// ---- The matrix ----------------------------------------------------------------------------------------------------

/** @brief A matrix of three rows, whose last column is added. */
static K_MATH::CMatrix MakeRows(const float (&Rows)[3][3], const float (&Added)[3]) noexcept
{
    K_MATH::CMatrix Result;

    for (uint32_t Row = 0; Row < std::size(Rows); ++Row)
    {
        for (uint32_t Column = 0; Column < std::size(Rows[Row]); ++Column)
        {
            Result.m_Rows[Row][Column] = Rows[Row][Column];
        }

        Result.m_Rows[Row][3] = Added[Row];
    }

    return Result;
}

static K_MATH::CMatrix MakeScale(float Red, float Green, float Blue, float Added = 0.0f) noexcept
{
    return MakeRows({ { Red, 0.0f, 0.0f }, { 0.0f, Green, 0.0f }, { 0.0f, 0.0f, Blue } }, { Added, Added, Added });
}

/** @brief The part Amount of each colour is replaced by a mean of all three, times a colour. 0x14090C840 and 0x14090C8D0 (read). */
static K_MATH::CMatrix MakeSingleColor(float Amount, const float (&Weights)[3], const float (&Color)[3]) noexcept
{
    float Rows[3][3];

    for (uint32_t Row = 0; Row < std::size(Rows); ++Row)
    {
        for (uint32_t Column = 0; Column < std::size(Rows[Row]); ++Column)
        {
            Rows[Row][Column] = Amount * Weights[Column] * Color[Row] + (Row == Column ? 1.0f - Amount : 0.0f);
        }
    }

    return MakeRows(Rows, {});
}

/**
 * @brief Turns the colours round the grey ones, as the filter hueRotate of SVG does it. One number is retail's mistake: the last row has
 * the sine of the row above in its second place, -0.283, where the filter has +0.715 (0x1408FC0CB, read).
 */
static K_MATH::CMatrix MakeHue(float Degrees) noexcept
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

    const float C = std::cos(Degrees * kRadiansPerDegree);
    const float S = std::sin(Degrees * kRadiansPerDegree);

    return MakeRows({ { 0.213f + 0.787f * C - 0.213f * S, 0.715f - 0.715f * C - 0.715f * S, 0.072f - 0.072f * C + 0.928f * S },
                      { 0.213f - 0.213f * C + 0.143f * S, 0.715f + 0.285f * C + 0.14f * S, 0.072f - 0.072f * C - 0.283f * S },
                      { 0.213f - 0.213f * C - 0.787f * S, 0.715f - 0.715f * C - 0.283f * S, 0.072f + 0.928f * C + 0.072f * S } },
                    {});
}

static K_MATH::CMatrix MakeSaturation(float Saturation) noexcept
{
    static constexpr float kLuma[] = { 0.213f, 0.715f, 0.072f };
    static constexpr float kWhite[] = { 1.0f, 1.0f, 1.0f };

    return MakeSingleColor(1.0f - Saturation, kLuma, kWhite);
}

/** @brief A place in the diagram of the colours of light, CIE 1960. */
struct Chromaticity
{
    float m_U;
    float m_V;
};

/** @brief Where the light of a lamp of this temperature lies, by two polynomials for x and y of the diagram of 1931. */
static Chromaticity GetLampChromaticity(double Kelvin) noexcept
{
    const auto X = static_cast<float>(
        (((((-3.31672e-24 * Kelvin + 1.11951e-19) * Kelvin - 1.39671e-15) * Kelvin + 6.90001e-12) * Kelvin + 3.31067e-9) * Kelvin -
         0.00016747) *
            Kelvin +
        0.811973208);
    const auto Y = static_cast<float>(
        ((((5.67564e-20 * Kelvin - 1.81438e-15) * Kelvin + 2.22415e-11) * Kelvin - 1.27946e-7) * Kelvin + 0.000317653) * Kelvin +
        0.136977825);
    const float Divisor = 12.0f * Y - 2.0f * X + 3.0f;

    return { 4.0f * X / Divisor, 6.0f * Y / Divisor };
}

/**
 * @brief The colour of a lamp's light, as bright as 1. 0x14090C590 and 0x14090C9B0 (read). The tint is meant to go across the line on
 * which the lamps lie. Retail takes a number from itself there, 0x14090C78B, so that it goes along one axis of the diagram whatever the
 * temperature is.
 */
static void GetLampColor(float Kelvin, float Tint, float (&Color)[3]) noexcept
{
    static constexpr float kToRed[] = { 3.24096990f, -1.53738296f, -0.498611003f }; // from XYZ to the colours of sRGB, 0x14152BE60
    static constexpr float kToGreen[] = { -0.969244003f, 1.87596798f, 0.0415549986f };
    static constexpr float kToBlue[] = { 0.0556299984f, -0.203977004f, 1.05697203f };

    const Chromaticity Here = GetLampChromaticity(Kelvin);
    const Chromaticity Beside = GetLampChromaticity(Kelvin - 1.0f);
    const float U = Here.m_U - Tint * std::copysign(1.0f, Beside.m_U - Here.m_U);
    const float Divisor = 2.0f * U - 8.0f * Here.m_V + 4.0f;
    const float X = 3.0f * U / Divisor;
    const float Y = 2.0f * Here.m_V / Divisor;
    const float Light[] = { X / Y, 1.0f, (1.0f - X - Y) / Y };
    const auto Mix = [&Light](const float (&Weights)[3]) { return Light[0] * Weights[0] + Light[1] * Weights[1] + Light[2] * Weights[2]; };

    Color[0] = Mix(kToRed);
    Color[1] = Mix(kToGreen);
    Color[2] = Mix(kToBlue);
}

K_MATH::CMatrix ColorFilterPass::MakeMatrix(const ColorFilterSetting& Setting) noexcept
{
    static constexpr float kDaylight = 6504.0f; // the white of the screen
    static constexpr float kMiddle = 0.5f;      // the brightness that the contrast leaves as it is
    static constexpr float kGrayWeights[] = { 0.22015f, 0.706655f, 0.07133f };
    static constexpr float kWhite[] = { 1.0f, 1.0f, 1.0f };
    static constexpr float kSepiaWeights[] = { 0.298912f, 0.586611f, 0.114478f };
    static constexpr float kSepia[] = { 0.941f, 0.784f, 0.569f };

    float White[3];
    float Lamp[3];
    float Neutral[3];
    GetLampColor(kDaylight, 0.0f, White);
    GetLampColor(Setting.m_Temperature, Setting.m_Tint, Lamp);
    GetLampColor(Setting.m_NeutralTemperature, Setting.m_NeutralTint, Neutral);

    // The last factor is the first step.
    K_MATH::CMatrix Result = MakeSaturation(Setting.m_Saturation) * MakeHue(Setting.m_Hue);
    Result = MakeScale(Setting.m_Gain, Setting.m_Gain, Setting.m_Gain) * Result;

    const float Contrast = 1.0f + Setting.m_Contrast;
    Result = MakeScale(Contrast, Contrast, Contrast, -kMiddle * Setting.m_Contrast) * Result;
    Result = MakeSingleColor(Setting.m_Grayscale, kGrayWeights, kWhite) * Result;
    Result = MakeSingleColor(Setting.m_Sepia, kSepiaWeights, kSepia) * Result;

    if (Setting.m_bNegative != 0)
    {
        Result = MakeScale(-1.0f, -1.0f, -1.0f, 1.0f) * Result;
    }

    Result = MakeScale(Setting.m_Scale[0], Setting.m_Scale[1], Setting.m_Scale[2]) * Result;
    Result = MakeRows({ { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } }, Setting.m_Offset) * Result;
    Result = MakeScale(Lamp[0] / White[0], Lamp[1] / White[1], Lamp[2] / White[2]) * Result;

    return MakeScale(White[0] / Neutral[0], White[1] / Neutral[1], White[2] / Neutral[2]) * Result;
}

} // namespace tp::gx

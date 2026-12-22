#include "libtp/gx/LightShaftPass.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

#include "libtp/gx/GxCentral.h"
#include "libtp/gx/PfxSystem.h"

namespace tp::gx
{

bool LightShaftPass::Initialize(PfxSystem& Owner)
{
    rhi::Device& Device = Owner.GetDevice();

    return Owner.CreateProgram(m_Mask, "pfx_light_shaft_mask_p.shbin") && Owner.CreateProgram(m_Blur, "pfx_light_shaft_blur_p.shbin") &&
           Owner.CreateProgram(m_Add, "pfx_composite_add_p.shbin") && Owner.CreateProgram(m_Copy, "copy_buffer_p.shbin") &&
           Owner.CreateProgram(m_Enlarge, "pfx_composite_blur_copy_p.shbin") && m_MaskConstants.Initialize(Device) &&
           std::all_of(m_BlurConstants.begin(), m_BlurConstants.end(), [&Device](auto& Constants) { return Constants.Initialize(Device); });
}

void LightShaftPass::Finalize(void)
{
    m_Mask = {};
    m_Add = {};
    m_Blur = {};
    m_Copy = {};
    m_Enlarge = {};
    m_MaskConstants = {};
    m_BlurConstants = {};
    m_Outputs = {};
}

bool LightShaftPass::IsEnabled(const PfxSystem& Owner) const
{
    return Owner.GetSettings().m_LightShaft.m_bEnabled != 0;
}

bool LightShaftPass::AllocateOutputs(PfxSystem& Owner)
{
    m_Outputs[0] = Owner.Borrow(kPictureFormat);

    return m_Outputs[0] != nullptr;
}

/**
 * @brief The light's way, as a point one metre from the camera, goes through the camera like any other: whether it comes from the front or
 * goes there, its place on the screen is the same one.
 *
 * How strongly it counts is meant to go by the angle between the light and where the camera looks: all of it up to 60 degrees. But the way
 * the camera looks is the third row of its matrix, and retail takes the third column (0x1408FDCB0, read). They are the same for a camera
 * that is not turned; for any other the light is stronger or weaker than was meant.
 */
LightShaftPass::Place LightShaftPass::Locate(const LightShaftSetting& Setting, const K_MATH::CMatrix& View,
                                             const K_MATH::CMatrix& Projection) noexcept
{
    static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
    static constexpr float kFullStrengthAngle = std::numbers::pi_v<float> / 3.0f;

    const float Zenith = Setting.m_Zenith * kRadiansPerDegree;
    const float Azimuth = Setting.m_Azimuth * kRadiansPerDegree;
    const float Way[] = { std::sin(Zenith) * std::cos(Azimuth), -std::cos(Zenith), std::sin(Zenith) * std::sin(Azimuth) };
    float InView[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    float OnScreen[4] = {};

    for (uint32_t Row = 0; Row < std::size(Way); ++Row)
    {
        InView[Row] = View.m_Rows[Row][0] * Way[0] + View.m_Rows[Row][1] * Way[1] + View.m_Rows[Row][2] * Way[2];
    }

    for (uint32_t Row = 0; Row < std::size(OnScreen); ++Row)
    {
        for (uint32_t Column = 0; Column < std::size(InView); ++Column)
        {
            OnScreen[Row] += Projection.m_Rows[Row][Column] * InView[Column];
        }
    }

    const auto [X, Y, Depth, W] = OnScreen;

    // Closer than the near plane: the light comes from the side.
    if (!(Depth / W > 0.0f))
    {
        return {};
    }

    const float Alignment = std::abs(View.m_Rows[0][2] * Way[0] + View.m_Rows[1][2] * Way[1] + View.m_Rows[2][2] * Way[2]);

    return { { 0.5f + 0.5f * X / W, 0.5f - 0.5f * Y / W }, std::min(Alignment / std::cos(kFullStrengthAngle), 1.0f) };
}

CbLightShaftBlur LightShaftPass::MakeBlur(uint32_t Index, const LightShaftSetting& Setting, const Place& Light, uint32_t Width,
                                          uint32_t Height) noexcept
{
    static constexpr float kStepFactor = 4.0f; // each blur takes steps as much longer than the one before

    const float Step = std::pow(kStepFactor, static_cast<float>(Index));
    const float Radius = 2.0f * Setting.m_Radius / static_cast<float>(Width);
    float Sum = 0.0f;

    CbLightShaftBlur Result;
    Result.m_Strength = Light.m_Strength;
    std::copy(std::begin(Light.m_Center), std::end(Light.m_Center), Result.m_Center);
    Result.m_Aspect = static_cast<float>(Width) / static_cast<float>(Height);
    Result.m_SquaredRadius = Radius * Radius;

    for (uint32_t Sample = 0; Sample < CbLightShaftBlur::kSampleCount; ++Sample)
    {
        const float Steps = Step * static_cast<float>(Sample);
        const float Weight = std::pow(Setting.m_Decay, Steps);
        float (&Target)[4] = Result.m_Samples[Sample];
        Target[0] = Steps / static_cast<float>(Height);
        Target[1] = Target[0];
        Target[2] = Weight;
        Target[3] = Setting.m_Intensity;
        Sum += Weight;
    }

    for (float (&Sample)[4] : Result.m_Samples)
    {
        Sample[2] /= Sum;
    }

    return Result;
}

void LightShaftPass::Execute(PfxSystem& Owner, rhi::CommandList& Commands)
{
    using PassSampler = MaterialPipelineInitializerBase::PassSampler;

    static constexpr float kScales[] = { 0.0625f, 0.125f, 0.25f, 0.5f }; // by the quality: 0x1408FDD5B (read)

    const GxCentral& Central = GxCentral::GetInstance();
    const rhi::RefPtr<rhi::Sampler> Linear = Central.GetSampler(PassSampler::LinearClamp);
    const PfxSettings& Settings = Owner.GetSettings();
    const LightShaftSetting& Setting = Settings.m_LightShaft;
    const uint32_t FrameSlot = Owner.GetFrameSlot();
    const Place Light = Locate(Setting, Settings.m_View, Settings.m_Projection);
    const float Scale = kScales[std::min<size_t>(Setting.m_Quality, std::size(kScales) - 1)];

    const auto Draw = [&](const wchar_t* Event, const rs::ScreenProgram& Program, const rhi::DescriptorSet& Set, const PictureTarget& Into)
    {
        Commands.BeginEvent(Event);
        Owner.Draw(Commands, Into, Program, Set);
        Commands.EndEvent();
    };

    const std::array<BorrowedTarget, 2> Targets = { Owner.Borrow(kPictureFormat, Scale), Owner.Borrow(kPictureFormat, Scale) };
    const BorrowedTarget Enlarged = Owner.Borrow(kPictureFormat, 2.0f * Scale);

    if (Light.m_Strength <= 0.0f || !Targets[0] || !Targets[1] || !Enlarged)
    {
        const rhi::RefPtr<rhi::DescriptorSet> Set = m_Copy.CreateSet();
        Set->SetTexture("texSrc", m_Inputs[0]->m_View, Linear);
        Draw(L"LightShaftPass", m_Copy, *Set, *m_Outputs[0]);
        return;
    }

    Commands.BeginEvent(L"LightShaftPass");

    CbLightShaftMask Mask;
    Mask.m_DepthThreshold = Setting.m_DepthThreshold;
    Mask.m_NoiseFrequency = Setting.m_NoiseFrequency;
    std::copy(std::begin(Light.m_Center), std::end(Light.m_Center), Mask.m_Center);

    const rhi::RefPtr<rhi::DescriptorSet> MaskSet = m_Mask.CreateSet();
    MaskSet->SetTexture("colorMap", m_Inputs[2]->m_View, Linear);
    MaskSet->SetTexture("depthMap", m_Inputs[1]->m_View, Central.GetSampler(PassSampler::Shadow));
    MaskSet->SetConstants("CbMask", m_MaskConstants.Write(FrameSlot, Mask));
    Draw(L"GenerateMask", m_Mask, *MaskSet, *Targets[0]);

    for (uint32_t Index = 0; Index < kBlurCount; ++Index)
    {
        const PictureTarget& From = *Targets[Index % 2];
        const PictureTarget& Into = *Targets[(Index + 1) % 2];
        const rhi::RefPtr<rhi::DescriptorSet> Set = m_Blur.CreateSet();
        Set->SetTexture("colorMap", From.m_View, Linear);
        Set->SetConstants("CbBlur", m_BlurConstants[Index].Write(FrameSlot, MakeBlur(Index, Setting, Light, Into.m_Width, Into.m_Height)));
        Draw(L"RecursiveBlur", m_Blur, *Set, Into);
    }

    static_assert(kBlurCount % 2 == 0, "the last blur ends in the first target");

    const rhi::RefPtr<rhi::DescriptorSet> EnlargeSet = m_Enlarge.CreateSet();
    EnlargeSet->SetTexture("colorMap0", Targets[0]->m_View, Linear);
    Draw(L"UpscaleWithBlur", m_Enlarge, *EnlargeSet, *Enlarged);

    const rhi::RefPtr<rhi::DescriptorSet> AddSet = m_Add.CreateSet();
    AddSet->SetTexture("colorMap0", Enlarged->m_View, Linear);
    AddSet->SetTexture("colorMap1", m_Inputs[0]->m_View, Linear);
    Draw(L"Composite", m_Add, *AddSet, *m_Outputs[0]);
    Commands.EndEvent();
}

} // namespace tp::gx

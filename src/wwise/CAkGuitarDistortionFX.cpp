#include "wwise/CAkGuitarDistortionFX.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "wwise/AkFastMath.h"
#include "wwise/AkGain.h"

static constexpr float kPercent = 0.01f;
static constexpr float kFullPercent = 100.0f;

bool CAkGuitarDistortionFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    AkRecordReader Record(Bytes);

    for (AkEqBand& Band : m_Bands)
    {
        Band.ReadSettings(Record);
    }

    m_Distortion = static_cast<Distortion>(Record.Read<uint32_t>());
    m_Drive = Record.Read<float>();
    m_Tone = Record.Read<float>();
    m_Rectification = Record.Read<float>();
    m_OutputGain = AkGetOutputGain(Record.Read<float>());
    m_WetDryMix = Record.Read<float>();

    CheckSettings();

    return Record.IsFine();
}

void CAkGuitarDistortionFX::SetParam(uint16_t ParamId, float Value)
{
    static constexpr float kGainLimitDb = 48.0f;
    static constexpr float kOutputLimitDb = 24.0f;
    static constexpr uint32_t kParamsPerBand = 10;

    const float Percent = std::clamp(Value, 0.0f, kFullPercent);

    if (ParamId < Param_Distortion)
    {
        m_Bands[ParamId / kParamsPerBand].SetParam(ParamId % kParamsPerBand, Value, kGainLimitDb);

        return;
    }

    switch (ParamId)
    {
    case Param_Distortion:
        m_Distortion = static_cast<Distortion>(Value);
        break;

    case Param_Drive:
        m_Drive = Percent;
        break;

    case Param_Tone:
        m_Tone = Percent;
        break;

    case Param_Rectification:
        m_Rectification = Percent;
        break;

    case Param_OutputLevel:
        m_OutputGain = AkGetOutputGain(std::clamp(Value, -kOutputLimitDb, kOutputLimitDb));
        break;

    case Param_WetDryMix:
        m_WetDryMix = Percent;
        break;

    default:
        break;
    }

    CheckSettings();
}

void CAkGuitarDistortionFX::CheckSettings(void) const
{
    switch (m_Distortion)
    {
    case Distortion::None:
    case Distortion::Fuzz:
        break;

    case Distortion::Overdrive:
        capgras::NotBuilt(0x140A74680, "the guitar distortion's overdrive");
        break;

    case Distortion::Heavy:
        capgras::NotBuilt(0x140A74130, "the guitar distortion's heavy kind");
        break;

    case Distortion::Clip:
        capgras::NotBuilt(0x140A73740, "the guitar distortion's clipping");
        break;
    }

    if (m_Rectification != 0.0f)
    {
        capgras::NotBuilt(0x140A74C10, "the guitar distortion's rectifier");
    }
}

CAkGuitarDistortionFX::Levels CAkGuitarDistortionFX::GetLevels(void) const noexcept
{
    static constexpr float kDriveBase = 25.0f;
    static constexpr float kDriveScale = 4.0f;
    static constexpr float kDriveOffset = 3.0f;

    const float Dry = (kFullPercent - m_WetDryMix) * kPercent;

    Levels Now;
    Now.m_Drive = m_Drive;
    Now.m_InputGain = std::pow(kDriveBase, m_Drive * kPercent) * kDriveScale - kDriveOffset;
    Now.m_WetGain = m_OutputGain * (1.0f - Dry);
    Now.m_DryGain = m_OutputGain * Dry;

    return Now;
}

void CAkGuitarDistortionFX::Init(uint32_t ChannelCount, uint32_t SampleRate)
{
    m_SampleRate = static_cast<float>(SampleRate);
    m_LastLevels = GetLevels();
    m_DcFilters.assign(ChannelCount, {});

    for (AkEqBand& Band : m_Bands)
    {
        Band.Init(ChannelCount);
    }
}

void CAkGuitarDistortionFX::ProcessBands(uint32_t First, uint32_t Last, std::span<float* const> Channels, uint32_t FrameCount) noexcept
{
    for (uint32_t Band = First; Band < Last; ++Band)
    {
        m_Bands[Band].Process(static_cast<AkFilterType>(m_Bands[Band].GetFilterType()), m_SampleRate, Channels, FrameCount);
    }
}

void CAkGuitarDistortionFX::ProcessFuzz(const Levels& Now, float* Samples, uint32_t FrameCount) const noexcept
{
    // The curve of a valve, y = (x - q) / (1 - exp(-d (x - q))) + q / (1 - exp(d q)): straight upwards, soon at its end downwards. The
    // resting point q makes it lopsided.
    static constexpr float kRestingPoint = -0.2f;
    static constexpr float kLargestExponent = 37.0f;
    static constexpr float kOctavesPerTone = 0.03f;
    static constexpr float kLeastHardness = 4.0f;
    static constexpr float kLoudest = 1.0f;

    const float Hardness = AkFastPower(m_Tone, kOctavesPerTone * kAkFloatStepsPerOctave, kLeastHardness);
    const float Offset = kRestingPoint / (1.0f - AkFastExp(Hardness * kRestingPoint));
    const float FrameShare = 1.0f / static_cast<float>(FrameCount);

    // What the drive adds in front is taken back behind it.
    float InputGain = m_LastLevels.m_InputGain;
    const float InputStep = (Now.m_InputGain - InputGain) * FrameShare;
    float OutputGain = AkFastPow10(m_LastLevels.m_Drive * -kPercent);
    const float OutputStep = (AkFastPow10(Now.m_Drive * -kPercent) - OutputGain) * FrameShare;

    for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
    {
        const float Input = Samples[Frame] * InputGain;
        float Bent = 1.0f / Hardness;

        if (Input != kRestingPoint)
        {
            const float Distance = Input - kRestingPoint;
            const float Exponent = Distance * Hardness;
            Bent = Distance / (1.0f - (Exponent <= kLargestExponent ? AkFastExp(-Exponent) : 0.0f));
        }

        Samples[Frame] = std::clamp(Offset + Bent, -kLoudest, kLoudest) * OutputGain;
        InputGain += InputStep;
        OutputGain += OutputStep;
    }
}

void CAkGuitarDistortionFX::RemoveDc(DcFilter& Past, float* Samples, uint32_t FrameCount) const noexcept
{
    static constexpr float kCutoffHertz = 40.0f;

    const float Feedback = 1.0f - 2.0f * std::numbers::pi_v<float> * kCutoffHertz / m_SampleRate;

    for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
    {
        const float Input = Samples[Frame];
        Past.m_Output = Input - Past.m_Input + Past.m_Output * Feedback;
        Past.m_Input = Input;
        Samples[Frame] = Past.m_Output;
    }
}

bool CAkGuitarDistortionFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    if (!HasInput)
    {
        return false;
    }

    const Levels Now = GetLevels();
    const float FrameShare = 1.0f / static_cast<float>(FrameCount);
    const float WetStep = (Now.m_WetGain - m_LastLevels.m_WetGain) * FrameShare;
    const float DryStep = (Now.m_DryGain - m_LastLevels.m_DryGain) * FrameShare;

    m_Dry.resize(size_t{ FrameCount } * Channels.size());

    for (size_t Channel = 0; Channel < Channels.size(); ++Channel)
    {
        std::copy_n(Channels[Channel], FrameCount, m_Dry.data() + Channel * FrameCount);
    }

    ProcessBands(0, kBandsBefore, Channels, FrameCount);

    if (m_Distortion == Distortion::Fuzz)
    {
        for (float* const Samples : Channels)
        {
            ProcessFuzz(Now, Samples, FrameCount);
        }
    }

    ProcessBands(kBandsBefore, kBandCount, Channels, FrameCount);

    for (size_t Channel = 0; Channel < std::min(Channels.size(), m_DcFilters.size()); ++Channel)
    {
        float* const Samples = Channels[Channel];
        const float* const Dry = m_Dry.data() + Channel * FrameCount;
        float WetGain = m_LastLevels.m_WetGain;
        float DryGain = m_LastLevels.m_DryGain;

        for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
        {
            Samples[Frame] = Dry[Frame] * DryGain + Samples[Frame] * WetGain;
            WetGain += WetStep;
            DryGain += DryStep;
        }

        RemoveDc(m_DcFilters[Channel], Samples, FrameCount);
    }

    m_LastLevels = Now;

    return true;
}

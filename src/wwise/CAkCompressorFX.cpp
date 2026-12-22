#include "wwise/CAkCompressorFX.h"

#include <algorithm>
#include <cmath>

#include "wwise/AkFastMath.h"
#include "wwise/AkGain.h"
#include "wwise/AkRecordReader.h"

bool CAkCompressorFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    AkRecordReader Record(Bytes);
    m_ThresholdDb = Record.Read<float>();
    m_Ratio = Record.Read<float>();
    m_Attack = Record.Read<float>();
    m_Release = Record.Read<float>();
    m_OutputGain = AkGetOutputGain(Record.Read<float>());
    m_bProcessLfe = Record.Read<uint8_t>() != 0;
    m_bIsLinked = Record.Read<uint8_t>() != 0;

    return Record.IsFine();
}

void CAkCompressorFX::SetParam(uint16_t ParamId, float Value)
{
    static constexpr float kLowestThresholdDb = -96.3f;
    static constexpr float kLongestSeconds = 2.0f;
    static constexpr float kOutputLimitDb = 24.0f;

    switch (ParamId)
    {
    case Param_Threshold:
        m_ThresholdDb = std::clamp(Value, kLowestThresholdDb, 0.0f);
        break;

    case Param_Ratio:
        m_Ratio = Value;
        break;

    case Param_Attack:
        m_Attack = std::clamp(Value, 0.0f, kLongestSeconds);
        break;

    case Param_Release:
        m_Release = std::clamp(Value, 0.0f, kLongestSeconds);
        break;

    case Param_OutputLevel:
        m_OutputGain = AkGetOutputGain(std::clamp(Value, -kOutputLimitDb, kOutputLimitDb));
        break;

    case Param_ProcessLfe:
        m_bProcessLfe = Value != 0.0f;
        break;

    case Param_IsLinked:
        m_bIsLinked = Value != 0.0f;
        break;

    default:
        break;
    }
}

void CAkCompressorFX::Init(uint32_t ChannelCount, uint32_t SampleRate)
{
    m_SampleRate = static_cast<float>(SampleRate);
    m_LastOutputGain = m_OutputGain;

    m_ChangedChannels = m_bProcessLfe ? ChannelCount : AkGetChannelsWithoutLfe(ChannelCount);
    m_GroupSize = m_bIsLinked ? std::max(m_ChangedChannels, 1u) : 1;
    m_Groups.assign(m_ChangedChannels / m_GroupSize, {});
}

float CAkCompressorFX::GetSmoothing(float Seconds) const noexcept
{
    static constexpr float kDecay = -2.2f; // a tenth is left after the time that is set, nearly
    static constexpr float kShortestSeconds = 0.001f;

    return std::exp(kDecay / (std::max(Seconds, kShortestSeconds) * m_SampleRate));
}

void CAkCompressorFX::Process(State& Past, std::span<float* const> Channels, uint32_t FrameCount) const noexcept
{
    static constexpr float kMeanDecayPerSecond = -43.066322f; // the mean square forgets in 23 ms
    static constexpr float kNeverZero = 1.0e-25f;
    static constexpr float kDecadesPerDecibel = 0.05f;

    const float MeanSmoothing = std::exp(kMeanDecayPerSecond / m_SampleRate);
    const float AttackSmoothing = GetSmoothing(m_Attack);
    const float ReleaseSmoothing = GetSmoothing(m_Release);
    const float Slope = 1.0f / m_Ratio - 1.0f;
    const float ChannelShare = 1.0f / static_cast<float>(Channels.size());

    float ReductionDb = Past.m_ReductionDb;
    float MeanSquare = Past.m_MeanSquare;

    for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
    {
        float Sum = 0.0f;

        for (const float* const Samples : Channels)
        {
            Sum += Samples[Frame] * Samples[Frame];
        }

        const float Square = Sum * ChannelShare + kNeverZero;
        MeanSquare = (MeanSquare - Square) * MeanSmoothing + Square;

        const float LevelDb = Channels.size() > 1 ? AkFastPowerToDecibels(MeanSquare) : AkFastSinglePowerToDecibels(MeanSquare);
        const float ExcessDb = std::max(LevelDb - m_ThresholdDb, 0.0f);
        const float Smoothing = ExcessDb < ReductionDb ? ReleaseSmoothing : AttackSmoothing;
        ReductionDb = (ReductionDb - ExcessDb) * Smoothing + ExcessDb;

        const float Gain = AkFastPow10(ReductionDb * Slope * kDecadesPerDecibel);

        for (float* const Samples : Channels)
        {
            Samples[Frame] *= Gain;
        }
    }

    Past.m_ReductionDb = ReductionDb;
    Past.m_MeanSquare = MeanSquare;
}

bool CAkCompressorFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    if (!HasInput)
    {
        return false;
    }

    const std::span<float* const> Changed = Channels.first(std::min<size_t>(m_ChangedChannels, Channels.size()));

    for (size_t Group = 0; (Group + 1) * m_GroupSize <= Changed.size(); ++Group)
    {
        Process(m_Groups[Group], Changed.subspan(Group * m_GroupSize, m_GroupSize), FrameCount);
    }

    AkApplyGain(Changed, FrameCount, m_LastOutputGain, m_OutputGain);
    m_LastOutputGain = m_OutputGain;

    return true;
}

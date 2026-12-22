#include "wwise/CAkPeakLimiterFX.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "capgras/Log.h"
#include "wwise/AkFastMath.h"
#include "wwise/AkGain.h"
#include "wwise/AkRecordReader.h"

bool CAkPeakLimiterFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    AkRecordReader Record(Bytes);
    m_ThresholdDb = Record.Read<float>();
    m_Ratio = Record.Read<float>();
    m_LookAhead = Record.Read<float>();
    m_Release = Record.Read<float>();
    m_OutputGain = AkGetOutputGain(Record.Read<float>());
    m_bProcessLfe = Record.Read<uint8_t>() != 0;
    m_bIsLinked = Record.Read<uint8_t>() != 0;
    m_bHasNewDelay = true;

    return Record.IsFine();
}

void CAkPeakLimiterFX::SetParam(uint16_t ParamId, float Value)
{
    static constexpr float kLowestThresholdDb = -96.3f;
    static constexpr float kOutputLimitDb = 24.0f;

    switch (ParamId)
    {
    case Param_Threshold:
        m_ThresholdDb = std::clamp(Value, kLowestThresholdDb, 0.0f);
        break;

    case Param_Ratio:
        m_Ratio = Value;
        break;

    case Param_LookAhead:
        m_LookAhead = Value;
        m_bHasNewDelay = true;
        break;

    case Param_Release:
        m_Release = Value;
        break;

    case Param_OutputLevel:
        m_OutputGain = AkGetOutputGain(std::clamp(Value, -kOutputLimitDb, kOutputLimitDb));
        break;

    case Param_ProcessLfe:
        m_bProcessLfe = Value != 0.0f;
        m_bHasNewDelay = true;
        break;

    case Param_IsLinked:
        m_bIsLinked = Value != 0.0f;
        m_bHasNewDelay = true;
        break;

    default:
        break;
    }
}

void CAkPeakLimiterFX::Init(uint32_t ChannelCount, uint32_t SampleRate)
{
    m_ChannelCount = ChannelCount;
    m_SampleRate = static_cast<float>(SampleRate);
    m_LastOutputGain = m_OutputGain;

    SetUp();
}

void CAkPeakLimiterFX::SetUp(void)
{
    if (!m_bProcessLfe && AkGetChannelsWithoutLfe(m_ChannelCount) != m_ChannelCount)
    {
        capgras::NotBuilt(0x140A48070, "a peak limiter that leaves out the channel for the deepest tones; it is limited too");
    }

    // DELIBERATE DEVIATION: without any look-ahead retail's loop never ends (0x140A47920); ours takes one frame.
    m_LookAheadFrames = std::max(static_cast<uint32_t>(m_SampleRate * m_LookAhead), 1u);
    m_GroupSize = m_bIsLinked ? std::max(m_ChannelCount, 1u) : 1;

    m_Lines.assign(m_ChannelCount, std::vector<float>(m_LookAheadFrames));
    m_Groups.assign(m_ChannelCount / m_GroupSize, {});
    m_Offset = 0;
    m_bIsFirst = true;
    m_bHasNewDelay = false;
}

float CAkPeakLimiterFX::GetExcessDb(float Peak) const noexcept
{
    return std::max(AkFastGainToDecibels(Peak) - m_ThresholdDb, 0.0f);
}

void CAkPeakLimiterFX::FindFirstPeak(State& Past, std::span<float* const> Channels, uint32_t FrameCount) const noexcept
{
    const uint32_t Count = std::min(m_LookAheadFrames, FrameCount);

    for (const float* const Samples : Channels)
    {
        for (uint32_t Frame = 0; Frame < Count; ++Frame)
        {
            const float Magnitude = std::abs(Samples[Frame]);

            // Of several that are equally loud a single channel takes the last one, linked ones the first.
            if (Channels.size() > 1 ? Magnitude > Past.m_Peak : Magnitude >= Past.m_Peak)
            {
                Past.m_Peak = Magnitude;
                Past.m_HoldFrames = Count - Frame;
            }
        }
    }
}

void CAkPeakLimiterFX::Process(State& Past, std::span<float* const> Channels, std::span<std::vector<float>> Lines,
                               uint32_t FrameCount) const noexcept
{
    static constexpr float kAttackDecay = -4.4f;  // a hundredth is left when the peak is there, nearly
    static constexpr float kReleaseDecay = -2.2f; // a tenth is left after the time that is set, nearly
    static constexpr float kDecadesPerDecibel = 0.05f;

    const float AttackSmoothing = std::exp(kAttackDecay / static_cast<float>(m_LookAheadFrames));
    const float ReleaseSmoothing = std::exp(kReleaseDecay / (m_SampleRate * m_Release));
    const float Slope = kDecadesPerDecibel / m_Ratio - kDecadesPerDecibel;

    State Now = Past;
    float ExcessDb = GetExcessDb(Now.m_Peak);
    uint32_t Offset = m_Offset;

    for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
    {
        for (const float* const Samples : Channels)
        {
            Now.m_NextPeak = std::max(std::abs(Samples[Frame]), Now.m_NextPeak);
        }

        if (Now.m_HoldFrames == 0 || Now.m_NextPeak > Now.m_Peak)
        {
            Now.m_Peak = Now.m_NextPeak;
            Now.m_NextPeak = 0.0f;
            Now.m_HoldFrames = m_LookAheadFrames;
            ExcessDb = GetExcessDb(Now.m_Peak);
        }
        else
        {
            --Now.m_HoldFrames;
        }

        const float Smoothing = ExcessDb < Now.m_ReductionDb ? ReleaseSmoothing : AttackSmoothing;
        Now.m_ReductionDb = (Now.m_ReductionDb - ExcessDb) * Smoothing + ExcessDb;
        const float Gain = AkFastPow10(Now.m_ReductionDb * Slope);

        for (size_t Channel = 0; Channel < Channels.size(); ++Channel)
        {
            const float Delayed = std::exchange(Lines[Channel][Offset], Channels[Channel][Frame]);
            Channels[Channel][Frame] = Gain * Delayed;
        }

        Offset = Offset + 1 == m_LookAheadFrames ? 0 : Offset + 1;
    }

    Past = Now;
}

bool CAkPeakLimiterFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    if (m_bHasNewDelay)
    {
        SetUp();
    }

    if (!m_Tail.Advance(HasInput, FrameCount, m_LookAheadFrames))
    {
        return false;
    }

    const std::span<std::vector<float>> Lines(m_Lines);

    for (size_t Group = 0; (Group + 1) * m_GroupSize <= std::min(Channels.size(), Lines.size()); ++Group)
    {
        const size_t First = Group * m_GroupSize;
        const std::span<float* const> Together = Channels.subspan(First, m_GroupSize);

        if (m_bIsFirst)
        {
            FindFirstPeak(m_Groups[Group], Together, FrameCount);
        }

        Process(m_Groups[Group], Together, Lines.subspan(First, m_GroupSize), FrameCount);
    }

    m_bIsFirst = false;
    m_Offset = (m_Offset + FrameCount) % m_LookAheadFrames;

    AkApplyGain(Channels, FrameCount, m_LastOutputGain, m_OutputGain);
    m_LastOutputGain = m_OutputGain;

    return m_Tail.GoesOn();
}

#include "wwise/CAkDelayFX.h"

#include <algorithm>
#include <cmath>

#include "wwise/AkGain.h"
#include "wwise/AkRecordReader.h"

static constexpr float kPercent = 0.01f;
static constexpr float kFullPercent = 100.0f;

bool CAkDelayFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    AkRecordReader Record(Bytes);
    m_DelayTime = Record.Read<float>();
    m_Levels.m_Feedback = Record.Read<float>() * kPercent;
    m_Levels.m_WetDryMix = Record.Read<float>() * kPercent;
    m_Levels.m_Output = AkGetOutputGain(Record.Read<float>());
    m_bIsFeedbackOn = Record.Read<uint8_t>() != 0;
    m_bProcessLfe = Record.Read<uint8_t>() != 0;
    m_bHasNewDelay = true;
    m_bHasNewTail = true;

    return Record.IsFine();
}

void CAkDelayFX::SetParam(uint16_t ParamId, float Value)
{
    static constexpr float kLowestLevelDb = -96.3f;

    switch (ParamId)
    {
    case Param_DelayTime:
        m_DelayTime = Value;
        m_bHasNewDelay = true;
        break;

    case Param_Feedback:
        m_Levels.m_Feedback = std::clamp(Value, 0.0f, kFullPercent) * kPercent;
        m_bHasNewTail = true;
        break;

    case Param_WetDryMix:
        m_Levels.m_WetDryMix = std::clamp(Value, 0.0f, kFullPercent) * kPercent;
        break;

    case Param_OutputLevel:
        m_Levels.m_Output = AkGetOutputGain(std::clamp(Value, kLowestLevelDb, 0.0f));
        break;

    case Param_IsFeedbackOn:
        m_bIsFeedbackOn = Value != 0.0f;
        m_bHasNewTail = true;
        break;

    case Param_ProcessLfe:
        m_bProcessLfe = Value != 0.0f;
        m_bHasNewDelay = true;
        break;

    default:
        break;
    }
}

void CAkDelayFX::Init(uint32_t ChannelCount, uint32_t SampleRate)
{
    m_ChannelCount = ChannelCount;
    m_SampleRate = SampleRate;
    m_LastLevels = m_Levels;

    if (!m_bIsFeedbackOn)
    {
        m_LastLevels.m_Feedback = 0.0f;
    }

    SetUpDelay();
    m_TailLength = ComputeTailLength();
    m_bHasNewTail = false;
}

void CAkDelayFX::SetUpDelay(void)
{
    static constexpr uint32_t kGroup = 4; // retail's works on four frames at once

    const auto Frames = static_cast<uint32_t>(static_cast<float>(m_SampleRate) * m_DelayTime);
    const uint32_t LineCount = m_bProcessLfe ? m_ChannelCount : AkGetChannelsWithoutLfe(m_ChannelCount);

    // DELIBERATE DEVIATION: without any delay retail's loop never ends; ours takes the shortest one.
    const uint32_t Length = std::max((Frames + kGroup - 1) / kGroup * kGroup, kGroup);

    m_Lines.assign(LineCount, std::vector<float>(Length));
    m_Offset = 0;
    m_bHasNewDelay = false;
}

uint32_t CAkDelayFX::ComputeTailLength(void) const noexcept
{
    static constexpr float kDecibelsPerDecade = 20.0f;
    static constexpr float kTailDb = -60.0f;
    static constexpr float kLoudestEchoDb = -0.6f; // from here on it would be more than a hundred
    static constexpr float kMostEchoes = 100.0f;

    const auto Length = static_cast<uint32_t>(m_Lines.empty() ? 0 : m_Lines.front().size());

    if (!m_bIsFeedbackOn || m_Levels.m_Feedback == 0.0f)
    {
        return Length;
    }

    const float EchoDb = std::log10(m_Levels.m_Feedback) * kDecibelsPerDecade;
    const float Echoes = EchoDb < kLoudestEchoDb ? kTailDb / EchoDb : kMostEchoes;

    return static_cast<uint32_t>(static_cast<float>(Length) * Echoes);
}

bool CAkDelayFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    if (m_bHasNewDelay)
    {
        SetUpDelay();
    }

    if (m_bHasNewTail)
    {
        m_TailLength = ComputeTailLength();
        m_bHasNewTail = false;
    }

    if (!m_Tail.Advance(HasInput, FrameCount, m_TailLength))
    {
        return false;
    }

    if (!m_bIsFeedbackOn)
    {
        // For good: switching it on again does not bring the old value back, in retail neither.
        m_Levels.m_Feedback = 0.0f;
    }

    uint32_t Offset = m_Offset;

    for (size_t Channel = 0; Channel < std::min(Channels.size(), m_Lines.size()); ++Channel)
    {
        float* const Samples = Channels[Channel];
        std::vector<float>& Line = m_Lines[Channel];
        AkRamp Feedback(m_LastLevels.m_Feedback, m_Levels.m_Feedback, FrameCount);
        AkRamp WetDryMix(m_LastLevels.m_WetDryMix, m_Levels.m_WetDryMix, FrameCount);
        AkRamp Output(m_LastLevels.m_Output, m_Levels.m_Output, FrameCount);
        Offset = m_Offset;

        for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
        {
            const float Input = Samples[Frame];
            const float Echo = Line[Offset];
            const float Wet = WetDryMix.Next();

            Samples[Frame] = (Input * (1.0f - Wet) + Echo * Wet) * Output.Next();
            Line[Offset] = Echo * Feedback.Next() + Input;
            Offset = Offset + 1 == Line.size() ? 0 : Offset + 1;
        }
    }

    m_Offset = Offset;
    m_LastLevels = m_Levels;

    return m_Tail.GoesOn();
}

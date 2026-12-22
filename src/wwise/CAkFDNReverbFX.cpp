#include "wwise/CAkFDNReverbFX.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "wwise/AkRecordReader.h"

static constexpr uint32_t kSurroundCount = 6; // 5.1 and 7.1 have the low frequencies in their last channel
static constexpr uint32_t kLargeSurroundCount = 8;
static constexpr uint32_t kLaneCount = 4; // retail works on four lines at once, and adds up in that order

/** @brief As the plug-in's settings have it, 0x140A8C580 (read): times 0.05, which can round otherwise than a division by 20. */
static float GetGain(float Decibels) noexcept
{
    static constexpr float kDecadesPerDecibel = 0.05f;

    return std::pow(10.0f, Decibels * kDecadesPerDecibel);
}

/** @brief The smallest odd number from Length up that nothing up to the root of the first one divides. In 0x140A810A0 (read). */
static uint32_t GetPrimeLength(uint32_t Length) noexcept
{
    Length |= 1;
    const auto Root = static_cast<uint32_t>(std::sqrt(static_cast<double>(Length)));

    for (uint32_t Divisor = 3; Divisor <= Root;)
    {
        if (Length % Divisor == 0)
        {
            Length += 2;
            Divisor = 3;
        }
        else
        {
            Divisor += 2;
        }
    }

    return Length;
}

void CAkFDNReverbFX::DelayLine::Reset(size_t Length)
{
    m_Samples.assign(Length, 0.0f);
    m_Position = 0;
}

float CAkFDNReverbFX::DelayLine::Exchange(float Input) noexcept
{
    if (m_Samples.empty())
    {
        return Input;
    }

    const float Output = m_Samples[m_Position];
    m_Samples[m_Position] = Input;
    m_Position = m_Position + 1 == m_Samples.size() ? 0 : m_Position + 1;

    return Output;
}

bool CAkFDNReverbFX::SetParamsBlock(std::span<const uint8_t> Bytes)
{
    AkRecordReader Record(Bytes);
    Params New;
    New.m_DecayTime = Record.Read<float>();
    New.m_HighFrequencyRatio = Record.Read<float>();
    New.m_LineCount = Record.Read<uint32_t>();
    New.m_DryGain = GetGain(Record.Read<float>());
    New.m_WetGain = GetGain(Record.Read<float>());
    New.m_PreDelay = Record.Read<float>();
    New.m_bProcessLfe = Record.Read<uint8_t>() != 0;
    New.m_LengthsMode = Record.Read<uint32_t>();

    if (New.m_LengthsMode == 1)
    {
        for (uint32_t Line = 0; Line < std::min(New.m_LineCount, kMaxLineCount); ++Line)
        {
            New.m_Lengths[Line] = Record.Read<float>();
        }
    }

    if (!Record.IsFine())
    {
        return false;
    }

    m_Params = New;
    m_bIsDirty = true;

    return true;
}

void CAkFDNReverbFX::SetParam(uint16_t ParamId, float Value)
{
    static constexpr float kQuietest = -96.3f; // decibels

    switch (ParamId)
    {
    case ParamId_DecayTime:
        m_Params.m_DecayTime = Value;
        break;
    case ParamId_HighFrequencyRatio:
        m_Params.m_HighFrequencyRatio = Value;
        break;
    case ParamId_DryLevel:
        m_Params.m_DryGain = GetGain(std::clamp(Value, kQuietest, 0.0f));
        break;
    case ParamId_WetLevel:
        m_Params.m_WetGain = GetGain(std::clamp(Value, kQuietest, 0.0f));
        break;
    case ParamId_PreDelay:
        m_Params.m_PreDelay = Value;
        m_bIsDirty = true;
        break;
    case ParamId_ProcessLfe:
        m_Params.m_bProcessLfe = Value != 0.0f;
        m_bIsDirty = true;
        break;
    case ParamId_LineCount:
    case ParamId_LengthsMode:
        capgras::NotBuilt(0x140A8C420, "a value of the game that changes a matrix reverb's lines");
        break;
    default:
        if (ParamId - ParamId_FirstLength < kMaxLineCount)
        {
            m_Params.m_Lengths[ParamId - ParamId_FirstLength] = Value;
            m_bIsDirty = true;
        }
        break;
    }
}

/** @brief 0x140A81010 (read). */
void CAkFDNReverbFX::Init(uint32_t ChannelCount, uint32_t SampleRate)
{
    static constexpr float kSteadyStateFrequency = 10.0f; // below it the input is held back, so that no steady level builds up
    static constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

    m_ChannelCount = ChannelCount;
    m_SampleRate = SampleRate;
    m_DryGain = m_Params.m_DryGain;
    m_WetGain = m_Params.m_WetGain;
    m_SteadyStateFeedback = 1.0f - kTwoPi * kSteadyStateFrequency / static_cast<float>(SampleRate);

    Setup();
}

/** @brief Lines and channels for the present settings, all silent. 0x140A810A0 and 0x140A8C190 (read). */
void CAkFDNReverbFX::Setup(void)
{
    // Milliseconds, chosen so that the lines' echoes do not fall together. 0x140D4CF50.
    static constexpr std::array<float, kMaxLineCount> kLengths = { 13.62f, 15.66f, 17.52f, 19.02f, 20.83f, 22.6f,  24.05f, 24.78f,
                                                                   25.6f,  26.09f, 26.55f, 26.91f, 28.04f, 29.09f, 29.9f,  30.86f };
    static constexpr float kSecondsPerMillisecond = 0.001f;

    const auto Rate = static_cast<float>(m_SampleRate);
    const bool HasLfe = m_ChannelCount == kSurroundCount || m_ChannelCount == kLargeSurroundCount;
    m_ProcessedCount = HasLfe && !m_Params.m_bProcessLfe ? m_ChannelCount - 1 : m_ChannelCount;

    if (m_Params.m_LineCount != kLineCount)
    {
        capgras::NotBuilt(0x140A810A0, "a matrix reverb of 4, 8 or 16 lines");
        m_ProcessedCount = 0;
    }

    m_PreDelay.Reset(static_cast<size_t>(std::max(Rate * m_Params.m_PreDelay, 0.0f)));
    const std::array<float, kMaxLineCount>& Lengths = m_Params.m_LengthsMode == 0 ? kLengths : m_Params.m_Lengths;

    for (uint32_t Line = 0; Line < kLineCount; ++Line)
    {
        m_LineLengths[Line] = GetPrimeLength(static_cast<uint32_t>(std::max(Lengths[Line] * kSecondsPerMillisecond * Rate, 0.0f)));
    }

    std::sort(m_LineLengths.begin(), m_LineLengths.end());

    for (uint32_t Line = 0; Line < kLineCount; ++Line)
    {
        m_Lines[Line].Reset(m_LineLengths[Line]);
    }

    m_LineStates = {};
    m_TonePast = 0.0f;
    m_SteadyStatePastInput = 0.0f;
    m_SteadyStatePastOutput = 0.0f;
    m_DecayTime = 0.0f; // ours: retail keeps the old factors when only the lines' lengths have changed
    m_bIsDirty = false;
}

/**
 * @brief What each line has to lose on its way round, so that all of them are 60 dB quieter after the decay time. Jot's formulas, in
 * 0x140A80C40 (read).
 */
void CAkFDNReverbFX::UpdateDecay(void)
{
    static constexpr double kDecayed = 0.001; // -60 dB
    static constexpr double kQuarterOfLn10 = std::numbers::ln10 / 4.0;

    if (m_DecayTime == m_Params.m_DecayTime && m_HighFrequencyRatio == m_Params.m_HighFrequencyRatio)
    {
        return;
    }

    m_DecayTime = m_Params.m_DecayTime;
    m_HighFrequencyRatio = m_Params.m_HighFrequencyRatio;
    m_TailLength = static_cast<uint32_t>(static_cast<float>(m_SampleRate) * m_DecayTime);

    const double SecondsPerFrame = 1.0 / m_SampleRate;
    const double HighFrequencyShare = 1.0 / m_HighFrequencyRatio;
    double Damping = 1.0 - 1.0 / (HighFrequencyShare * HighFrequencyShare);

    // The longest line loses most; its filter must not be asked for more than it can do.
    const double LongestLoss = std::log10(std::pow(kDecayed, m_LineLengths.back() * SecondsPerFrame / m_DecayTime)) * kQuarterOfLn10;

    if (LongestLoss * Damping > 1.0)
    {
        Damping = 1.0 / LongestLoss;
    }

    for (uint32_t Line = 0; Line < kLineCount; ++Line)
    {
        const double Gain = std::pow(kDecayed, m_LineLengths[Line] * SecondsPerFrame / m_DecayTime);
        const double Feedback = std::log10(Gain) * kQuarterOfLn10 * Damping;
        m_LineGains[Line] = static_cast<float>((1.0 - Feedback) * Gain);
        m_LineFeedbacks[Line] = static_cast<float>(Feedback);
    }

    // The high frequencies that the lines' filters take from the whole are put back in at the start.
    const double Tilt = (1.0 - HighFrequencyShare) / (HighFrequencyShare + 1.0);
    const double ToneGain = 1.0 / (1.0 - Tilt);
    m_ToneGain = static_cast<float>(ToneGain);
    m_TonePastGain = static_cast<float>(-(ToneGain * Tilt));
}

/**
 * @brief How a channel adds up the lines. The tables at 0x140D4CB10 and 0x140D4CF10 (read); 5.0 and 5.1 have loops of their own
 * (0x140A83D40, 0x140A81500), whose right surround channel has two other signs (measured).
 */
const CAkFDNReverbFX::Signs& CAkFDNReverbFX::GetSigns(uint32_t Channel) const noexcept
{
    static constexpr uint32_t kRowCount = 7;
    static constexpr std::array<Signs, kRowCount> kSigns = { {
        { 1, -1, 1, -1, 1, -1, 1, -1, 1, -1, 1, -1 },
        { 1, 1, -1, -1, 1, 1, -1, -1, 1, 1, -1, -1 },
        { -1, 1, 1, -1, -1, 1, 1, -1, -1, 1, 1, -1 },
        { -1, -1, -1, 1, 1, 1, -1, 1, -1, -1, 1, 1 },
        { 1, -1, -1, -1, 1, 1, -1, 1, 1, -1, -1, 1 },
        { 1, -1, 1, 1, 1, -1, -1, -1, -1, 1, 1, -1 },
        { 1, 1, -1, 1, -1, -1, -1, 1, -1, 1, -1, 1 },
    } };
    static constexpr Signs kLfeSigns = { 1, 1, -1, -1, -1, -1, 1, 1, 1, 1, -1, -1 };
    static constexpr Signs kRightSurroundSigns = { 1, -1, -1, -1, 1, 1, 1, -1, 1, -1, -1, 1 };
    static constexpr uint32_t kRightSurround = 4;
    static constexpr uint32_t kStereoCount = 2;

    const bool IsSurround = m_ChannelCount == kSurroundCount || m_ChannelCount == kSurroundCount - 1;

    if (IsSurround && Channel == kRightSurround)
    {
        return kRightSurroundSigns;
    }

    const bool IsLast = Channel + 1 == m_ProcessedCount && m_ProcessedCount > kStereoCount;

    return (IsLast && m_Params.m_bProcessLfe) || Channel >= kRowCount ? kLfeSigns : kSigns[Channel];
}

/** @brief 0x140A80C40 (read); the loop is 0x140A863A0 for one channel, 0x140A8A310 for two and 0x140A87FD0 for any number (read). */
bool CAkFDNReverbFX::Execute(std::span<float* const> Channels, uint32_t FrameCount, bool HasInput)
{
    if (m_bIsDirty)
    {
        Setup();
    }

    const uint32_t ChannelCount = std::min(m_ProcessedCount, static_cast<uint32_t>(Channels.size()));

    if (ChannelCount == 0)
    {
        return HasInput;
    }

    UpdateDecay();

    if (!m_Tail.Advance(HasInput, FrameCount, m_TailLength))
    {
        return false;
    }

    static constexpr float kReflection = -2.0f / kLineCount; // Householder's matrix: every line gets itself and a share of all
    const float DryStep = (m_Params.m_DryGain - m_DryGain) / static_cast<float>(FrameCount);
    const float WetStep = (m_Params.m_WetGain - m_WetGain) / static_cast<float>(FrameCount);

    for (uint32_t Frame = 0; Frame < FrameCount; ++Frame)
    {
        m_DryGain += DryStep;
        m_WetGain += WetStep;

        std::array<float, kLaneCount> Sums = {};

        for (uint32_t Line = 0; Line < kLineCount; ++Line)
        {
            const DelayLine& Delay = m_Lines[Line];
            m_LineStates[Line] = m_LineGains[Line] * Delay.m_Samples[Delay.m_Position] + m_LineFeedbacks[Line] * m_LineStates[Line];
            Sums[Line % kLaneCount] += m_LineStates[Line];
        }

        float Input = 0.0f;

        for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
        {
            const Signs& ChannelSigns = GetSigns(Channel);
            std::array<float, kLaneCount> Wet = {};

            for (uint32_t Line = 0; Line < kLineCount; ++Line)
            {
                Wet[Line % kLaneCount] += ChannelSigns[Line] * m_LineStates[Line];
            }

            float& Sample = Channels[Channel][Frame];
            Input += Sample;
            Sample = Sample * m_DryGain + ((Wet[1] + Wet[3]) + (Wet[0] + Wet[2])) * m_WetGain;
        }

        m_SteadyStatePastOutput = m_SteadyStateFeedback * m_SteadyStatePastOutput + Input - m_SteadyStatePastInput;
        m_SteadyStatePastInput = Input;

        const float Delayed = m_PreDelay.Exchange(m_SteadyStatePastOutput);
        const float Toned = m_ToneGain * Delayed + m_TonePastGain * m_TonePast;
        m_TonePast = Delayed;

        // Each line takes its neighbour's end, less the share of all.
        const float Shared = ((Sums[1] + Sums[3]) + (Sums[0] + Sums[2])) * kReflection;

        for (uint32_t Line = 0; Line < kLineCount; ++Line)
        {
            m_Lines[Line].Exchange(Toned + (Shared + m_LineStates[(Line + 1) % kLineCount]));
        }
    }

    m_DryGain = m_Params.m_DryGain;
    m_WetGain = m_Params.m_WetGain;

    return m_Tail.GoesOn();
}

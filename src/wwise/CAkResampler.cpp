#include "wwise/CAkResampler.h"

#include <algorithm>
#include <cmath>

#include "wwise/AkTypes.h"

/** @brief 0x140A11EE0 (read). */
void CAkResampler::SetPitch(float PitchCents, float RateRatio)
{
    static constexpr float kCentsPerOctave = 1200.0f;
    static constexpr float kMaxStep = 2147483600.0f;

    if (m_StartStep != 0 && PitchCents == m_PitchCents)
    {
        return;
    }

    const float Exact = std::pow(2.0f, PitchCents / kCentsPerOctave) * RateRatio * static_cast<float>(kOne) + 0.5f;
    const uint32_t Step = std::max(static_cast<uint32_t>(std::min(Exact, kMaxStep)), 1u);

    m_StartStep = m_StartStep != 0 ? GetStep() : Step;
    m_TargetStep = Step;
    m_RampPosition = m_StartStep != m_TargetStep ? 0 : kRampLength;
    m_PitchCents = PitchCents;
}

uint32_t CAkResampler::GetStep(void) const noexcept
{
    const int64_t Range = int64_t{ m_TargetStep } - m_StartStep;

    return static_cast<uint32_t>((int64_t{ m_StartStep } * kRampLength + Range * m_RampPosition) / kRampLength);
}

bool CAkResampler::Fetch(CAkVPLSrc& Source)
{
    static constexpr uint32_t kBlock = 256;

    const size_t Kept = m_Input.size();
    m_Input.resize(Kept + size_t{ kBlock } * m_ChannelCount);
    const uint32_t Count = Source.Read(m_Input.data() + Kept, kBlock);
    m_Input.resize(Kept + size_t{ Count } * m_ChannelCount);

    return Count != 0;
}

uint32_t CAkResampler::Process(CAkVPLSrc& Source, float* Output, uint32_t FrameCount, float PitchCents)
{
    m_ChannelCount = Source.GetChannelCount();

    if (m_ChannelCount == 0)
    {
        return 0;
    }

    SetPitch(PitchCents, static_cast<float>(Source.GetSampleRate()) / static_cast<float>(kAkSampleRate));

    // At its own pitch and rate a sound is passed on as it is.
    if (m_TargetStep == kOne && m_RampPosition == kRampLength && m_Input.empty())
    {
        return Source.Read(Output, FrameCount);
    }

    uint32_t Done = 0;

    for (; Done < FrameCount; ++Done)
    {
        const size_t First = size_t{ m_Position >> kFractionBits } * m_ChannelCount;
        const uint32_t Fraction = m_Position & (kOne - 1);
        const size_t Needed = First + (Fraction != 0 ? 2 : 1) * size_t{ m_ChannelCount };

        while (m_Input.size() < Needed && Fetch(Source))
        {
        }

        if (m_Input.size() < Needed)
        {
            break;
        }

        for (uint32_t Channel = 0; Channel < m_ChannelCount; ++Channel)
        {
            const float From = m_Input[First + Channel];
            const float To = Fraction != 0 ? m_Input[First + m_ChannelCount + Channel] : From;
            *Output++ = From + (To - From) * static_cast<float>(Fraction) / static_cast<float>(kOne);
        }

        m_RampPosition += m_RampPosition < kRampLength ? 1 : 0;
        m_Position += GetStep();
    }

    // Only what is still needed stays.
    const size_t Used = std::min(size_t{ m_Position >> kFractionBits } * m_ChannelCount, m_Input.size());
    m_Input.erase(m_Input.begin(), m_Input.begin() + static_cast<ptrdiff_t>(Used));
    m_Position -= static_cast<uint32_t>(Used / m_ChannelCount) << kFractionBits;

    return Done;
}

bool CAkResampler::IsOver(const CAkVPLSrc& Source) const noexcept
{
    return Source.IsOver() && (m_Input.empty() || (m_Position >> kFractionBits) + size_t{ 1 } >= m_Input.size() / m_ChannelCount);
}

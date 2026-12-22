#include "wwise/CAkSrcLpHpFilter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "wwise/AkTypes.h"

float AkGetLowPassFrequency(float Setting) noexcept
{
    static constexpr float kHighest = static_cast<float>(kAkSampleRate) * 0.45f;
    static constexpr float kKnee = 30.0f; // below it the frequency falls evenly, above it by the same factor every time
    static constexpr float kKneeFrequency = 7000.0f;
    static constexpr float kHertzPerStep = 433.33334f;
    static constexpr float kLowest = 16.797443f;
    static constexpr float kDecadesPerStep = 1042939.9f / 27866352.0f;
    static constexpr float kFull = 100.0f;

    const float Frequency =
        Setting < kKnee ? (kKnee - Setting) * kHertzPerStep + kKneeFrequency
                        : kLowest * std::pow(10.0f, (kFull - Setting) * kDecadesPerStep);

    return std::min(Frequency, kHighest);
}

float AkGetHighPassFrequency(float Setting) noexcept
{
    static constexpr float kFull = 100.0f;

    return AkGetLowPassFrequency(kFull - Setting);
}

AkBiquad AkBiquad::CreateLowPass(float Frequency) noexcept
{
    const float Slope = 1.0f / std::tan(std::numbers::pi_v<float> * Frequency / static_cast<float>(kAkSampleRate));
    const float Square = Slope * Slope;
    const float Damping = std::numbers::sqrt2_v<float> * Slope;

    AkBiquad Filter;
    Filter.m_B0 = 1.0f / (1.0f + Damping + Square);
    Filter.m_B1 = 2.0f * Filter.m_B0;
    Filter.m_B2 = Filter.m_B0;
    Filter.m_A1 = 2.0f * (1.0f - Square) * Filter.m_B0;
    Filter.m_A2 = (1.0f - Damping + Square) * Filter.m_B0;

    return Filter;
}

AkBiquad AkBiquad::CreateHighPass(float Frequency) noexcept
{
    const float Slope = std::tan(std::numbers::pi_v<float> * Frequency / static_cast<float>(kAkSampleRate));
    const float Square = Slope * Slope;
    const float Damping = std::numbers::sqrt2_v<float> * Slope;

    AkBiquad Filter;
    Filter.m_B0 = 1.0f / (1.0f + Damping + Square);
    Filter.m_B1 = -2.0f * Filter.m_B0;
    Filter.m_B2 = Filter.m_B0;
    Filter.m_A1 = 2.0f * (Square - 1.0f) * Filter.m_B0;
    Filter.m_A2 = (1.0f - Damping + Square) * Filter.m_B0;

    return Filter;
}

void CAkSrcLpHpFilter::Process(float* Samples, uint32_t ChannelCount, uint32_t FrameCount, float LowPass, float HighPass)
{
    // A sound starts with its filters where they are, not on the way there.
    if (m_bIsFirst)
    {
        m_LowPass.m_Setting = LowPass;
        m_HighPass.m_Setting = HighPass;
        m_bIsFirst = false;
    }

    ProcessStage(m_LowPass, Samples, ChannelCount, FrameCount, LowPass, &AkBiquad::CreateLowPass, &AkGetLowPassFrequency);
    ProcessStage(m_HighPass, Samples, ChannelCount, FrameCount, HighPass, &AkBiquad::CreateHighPass, &AkGetHighPassFrequency);
}

void CAkSrcLpHpFilter::ProcessStage(Stage& State, float* Samples, uint32_t ChannelCount, uint32_t FrameCount, float Setting,
                                    CreateFunction Create, FrequencyFunction GetFrequency) const
{
    static constexpr float kOff = 0.1f;
    static constexpr uint32_t kStepCount = 8;
    static constexpr uint32_t kStepLength = kAkFramesPerTick / kStepCount;
    static constexpr float kFull = 100.0f;

    State.m_Channels.resize(ChannelCount);
    const float From = State.m_Setting;
    const float To = std::clamp(Setting, 0.0f, kFull);
    State.m_Setting = To;

    if (From <= kOff && To <= kOff)
    {
        // Its memory goes on, so that switching it on makes no click.
        for (uint32_t Channel = 0; Channel < ChannelCount && FrameCount >= 2; ++Channel)
        {
            const float Last = Samples[size_t{ FrameCount - 1 } * ChannelCount + Channel];
            const float BeforeLast = Samples[size_t{ FrameCount - 2 } * ChannelCount + Channel];
            State.m_Channels[Channel] = { { Last, BeforeLast }, { Last, BeforeLast } };
        }

        return;
    }

    for (uint32_t Start = 0, Step = 1; Start < FrameCount; Start += kStepLength, ++Step)
    {
        const float Now = From + (To - From) * static_cast<float>(std::min(Step, kStepCount)) / static_cast<float>(kStepCount);
        const AkBiquad Filter = Create(GetFrequency(Now));
        const uint32_t End = std::min(Start + kStepLength, FrameCount);

        for (uint32_t Channel = 0; Channel < ChannelCount; ++Channel)
        {
            Memory& Past = State.m_Channels[Channel];

            for (uint32_t Frame = Start; Frame < End; ++Frame)
            {
                float& Sample = Samples[size_t{ Frame } * ChannelCount + Channel];
                const float Input = Sample;
                Sample = Filter.m_B0 * Input + Filter.m_B1 * Past.m_Input[0] + Filter.m_B2 * Past.m_Input[1] -
                         Filter.m_A1 * Past.m_Output[0] - Filter.m_A2 * Past.m_Output[1];

                Past.m_Input[1] = Past.m_Input[0];
                Past.m_Input[0] = Input;
                Past.m_Output[1] = Past.m_Output[0];
                Past.m_Output[0] = Sample;
            }
        }
    }
}

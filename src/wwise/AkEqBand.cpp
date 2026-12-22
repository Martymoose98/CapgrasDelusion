#include "wwise/AkEqBand.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "wwise/AkFastMath.h"

/** @brief A filter before its first output factor is brought to 1. */
struct AkRawBiquad
{
    float m_B0 = 0.0f;
    float m_B1 = 0.0f;
    float m_B2 = 0.0f;
    float m_A0 = 1.0f;
    float m_A1 = 0.0f;
    float m_A2 = 0.0f;
};

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kSqrt2 = std::numbers::sqrt2_v<float>;

/**
 * @brief The sine as the quick one of the compiler's library gives it, on which retail's shelves and band passes are built. It is off by
 * the last digits of a float. Exact ones make no difference to an equaliser (-123 dB), but behind the guitar distortion's fuzz, whose curve
 * has a crack, single samples come out quite different. 0x140A8C920 (read).
 */
static float GetQuickSine(float Angle) noexcept
{
    static constexpr float kPerHalfTurn = 0.31830987f;
    static constexpr float kPiParts[] = { 3.140625f, 0.0009675026f, 1.5099067e-07f, 5.126688e-12f }; // pi, in pieces that lose nothing
    static constexpr float kPower3 = -0.16666658f;
    static constexpr float kPower5 = 0.008333075f;
    static constexpr float kPower7 = -0.000198107f;
    static constexpr float kPower9 = 2.608e-06f;

    const long HalfTurns = std::lrint(Angle * kPerHalfTurn);
    const auto Count = static_cast<float>(HalfTurns);
    const float Coarse = Angle - Count * kPiParts[0] - Count * kPiParts[1] - Count * kPiParts[2];
    const float Rest = Coarse - Count * kPiParts[3];
    const float Square = Coarse * Coarse;
    const float Sine = (((kPower9 * Square + kPower7) * Square + kPower5) * Square + kPower3) * Square * Rest + Rest;

    return HalfTurns % 2 != 0 ? -Sine : Sine;
}

/** @brief A quarter turn ahead, which costs some digits; for the smallest angles the start of the series. 0x140A8C860 (read). */
static float GetQuickCosine(float Angle) noexcept
{
    static constexpr float kSmallest = 0.00012207031f;
    static constexpr float kQuarterTurn = kPi / 2.0f;

    return std::abs(Angle) < kSmallest ? 1.0f - Angle * Angle * 0.5f : GetQuickSine(std::abs(Angle) + kQuarterTurn);
}

static AkRawBiquad CreateLowPass(float Frequency, float SampleRate) noexcept
{
    const float Slope = 1.0f / std::tan(Frequency * kPi / SampleRate);
    const float Square = Slope * Slope;
    const float Damping = Slope * kSqrt2;

    AkRawBiquad Raw;
    Raw.m_B0 = 1.0f / (Square + 1.0f + Damping);
    Raw.m_B1 = Raw.m_B0 + Raw.m_B0;
    Raw.m_B2 = Raw.m_B0;
    Raw.m_A1 = (1.0f - Square) * Raw.m_B1;
    Raw.m_A2 = (Square + 1.0f - Damping) * Raw.m_B0;

    return Raw;
}

static AkRawBiquad CreateHighPass(float Frequency, float SampleRate) noexcept
{
    const float Slope = std::tan(Frequency * kPi / SampleRate);
    const float Square = Slope * Slope;
    const float Damping = Slope * kSqrt2;

    AkRawBiquad Raw;
    Raw.m_B0 = 1.0f / (Square + 1.0f + Damping);
    Raw.m_B1 = Raw.m_B0 * -2.0f;
    Raw.m_B2 = Raw.m_B0;
    Raw.m_A1 = (1.0f - Square) * Raw.m_B1;
    Raw.m_A2 = (Square + 1.0f - Damping) * Raw.m_B0;

    return Raw;
}

/** @brief For a low shelf Side is 1; the high shelf is its mirror image, with -1. */
static AkRawBiquad CreateShelf(float Sine, float Cosine, float Amplitude, float Side) noexcept
{
    const float Sum = Amplitude + 1.0f;
    const float Difference = Amplitude - 1.0f;
    const float Slope = std::sqrt(Amplitude) * Sine * kSqrt2;
    const float Zeros = Sum - Side * Difference * Cosine;
    const float Poles = Sum + Side * Difference * Cosine;

    AkRawBiquad Raw;
    Raw.m_B0 = (Zeros + Slope) * Amplitude;
    Raw.m_B1 = Side * 2.0f * Amplitude * (Difference - Side * Sum * Cosine);
    Raw.m_B2 = (Zeros - Slope) * Amplitude;
    Raw.m_A0 = Poles + Slope;
    Raw.m_A1 = Side * -2.0f * (Difference + Side * Sum * Cosine);
    Raw.m_A2 = Poles - Slope;

    return Raw;
}

static AkRawBiquad CreatePeak(float Cosine, float Width, float Amplitude) noexcept
{
    AkRawBiquad Raw;
    Raw.m_B0 = 1.0f + Width * Amplitude;
    Raw.m_B1 = Cosine * -2.0f;
    Raw.m_B2 = 1.0f - Width * Amplitude;
    Raw.m_A0 = 1.0f + Width / Amplitude;
    Raw.m_A1 = Raw.m_B1;
    Raw.m_A2 = 1.0f - Width / Amplitude;

    return Raw;
}

static AkRawBiquad CreateBandPass(float Cosine, float Width) noexcept
{
    AkRawBiquad Raw;
    Raw.m_B0 = Width;
    Raw.m_B2 = -Width;
    Raw.m_A0 = 1.0f + Width;
    Raw.m_A1 = Cosine * -2.0f;
    Raw.m_A2 = 1.0f - Width;

    return Raw;
}

static AkRawBiquad CreateNotch(float Cosine, float Width) noexcept
{
    AkRawBiquad Raw;
    Raw.m_B0 = 1.0f;
    Raw.m_B1 = Cosine * -2.0f;
    Raw.m_B2 = 1.0f;
    Raw.m_A0 = 1.0f + Width;
    Raw.m_A1 = Raw.m_B1;
    Raw.m_A2 = 1.0f - Width;

    return Raw;
}

static AkRawBiquad CreateRawFilter(AkFilterType Type, float SampleRate, float Frequency, float GainDb, float Q) noexcept
{
    static constexpr float kHighestOfRate = 0.45f;
    static constexpr float kAmplitudeDecadesPerDecibel = 0.025f; // half of the gain: the other half is in the denominator

    const float Limited = std::min(SampleRate * kHighestOfRate, Frequency);

    if (Type == AkFilterType::LowPass)
    {
        return CreateLowPass(Limited, SampleRate);
    }

    if (Type == AkFilterType::HighPass)
    {
        return CreateHighPass(Limited, SampleRate);
    }

    const float Angle = Limited * (2.0f * kPi) / SampleRate;
    const bool IsPeak = Type == AkFilterType::Peaking; // the one that retail builds with the exact functions
    const float Sine = IsPeak ? std::sin(Angle) : GetQuickSine(Angle);
    const float Cosine = IsPeak ? std::cos(Angle) : GetQuickCosine(Angle);
    const float Width = Sine * (0.5f / Q);
    const float Amplitude = AkFastPow10(GainDb * kAmplitudeDecadesPerDecibel);

    switch (Type)
    {
    case AkFilterType::LowShelf:
        return CreateShelf(Sine, Cosine, Amplitude, 1.0f);

    case AkFilterType::HighShelf:
        return CreateShelf(Sine, Cosine, Amplitude, -1.0f);

    case AkFilterType::Peaking:
        return CreatePeak(Cosine, Width, Amplitude);

    case AkFilterType::BandPass:
        return CreateBandPass(Cosine, Width);

    case AkFilterType::Notch:
        return CreateNotch(Cosine, Width);

    default:
        break;
    }

    // Not a filter at all: the sound as it is. Retail takes whatever lies on its stack as the type.
    AkRawBiquad Raw;
    Raw.m_B0 = 1.0f;

    return Raw;
}

AkBiquad AkCreateFilter(AkFilterType Type, float SampleRate, float Frequency, float GainDb, float Q) noexcept
{
    const AkRawBiquad Raw = CreateRawFilter(Type, SampleRate, Frequency, GainDb, Q);
    const float Scale = 1.0f / Raw.m_A0;

    AkBiquad Filter;
    Filter.m_B0 = Scale * Raw.m_B0;
    Filter.m_B1 = Scale * Raw.m_B1;
    Filter.m_B2 = Scale * Raw.m_B2;
    Filter.m_A1 = Scale * Raw.m_A1;
    Filter.m_A2 = Scale * Raw.m_A2;

    return Filter;
}

void AkBiquadFilterMulti::SetCoefficients(const AkBiquad& Filter) noexcept
{
    const float B0 = Filter.m_B0;
    const float B1 = Filter.m_B1;
    const float B2 = Filter.m_B2;
    const float A1 = -Filter.m_A1;
    const float A2 = -Filter.m_A2;

    // Each is the frame before it, taken through the filter once more. The order of the sums is retail's.
    m_Ahead[0] = B0;
    m_Ahead[1] = A1 * B0 + B1;
    m_Ahead[2] = m_Ahead[1] * A1 + B2 + A2 * B0;
    m_Ahead[3] = m_Ahead[2] * A1 + A1 * A2 * B0 + A2 * B1;

    m_Input1[0] = B1;
    m_Input1[1] = A1 * B1 + B2;
    m_Input1[2] = m_Input1[1] * A1 + A2 * B1;
    m_Input1[3] = (m_Input1[2] + A2 * B1) * A1 + A2 * B2;

    m_Input2[0] = B2;
    m_Input2[1] = A1 * B2;
    m_Input2[2] = m_Input2[1] * A1 + A2 * B2;
    m_Input2[3] = ((B2 + B2) * A2 + m_Input2[1] * A1) * A1;

    m_Output1[0] = A1;
    m_Output1[1] = A1 * A1 + A2;
    m_Output1[2] = (A2 + A2 + A1 * A1) * A1;
    m_Output1[3] = (A2 * 3.0f + A1 * A1) * A1 * A1 + A2 * A2;

    m_Output2[0] = A2;
    m_Output2[1] = A1 * A2;
    m_Output2[2] = m_Output2[1] * A1 + A2 * A2;
    m_Output2[3] = ((A2 + A2) * A2 + m_Output2[1] * A1) * A1;
}

template <uint32_t kFrames>
void AkBiquadFilterMulti::ProcessChannel(Memory& Past, float* Samples, uint32_t FrameCount) const noexcept
{
    Memory Now = Past;

    for (uint32_t Start = 0; Start + kFrames <= FrameCount; Start += kFrames)
    {
        float Input[kFrames];
        float Output[kFrames];
        std::copy_n(Samples + Start, kFrames, Input);

        for (uint32_t Frame = 0; Frame < kFrames; ++Frame)
        {
            float Sum = m_Ahead[0] * Input[Frame];

            if (kFrames == 2 && Frame == 1)
            {
                Sum += m_Ahead[1] * Input[0];
            }

            Sum += m_Input1[Frame] * Now.m_Input[0];
            Sum += m_Input2[Frame] * Now.m_Input[1];
            Sum += m_Output1[Frame] * Now.m_Output[0];
            Sum += m_Output2[Frame] * Now.m_Output[1];

            for (uint32_t Distance = 1; kFrames == kMostFramesAhead && Distance <= Frame; ++Distance)
            {
                Sum += m_Ahead[Distance] * Input[Frame - Distance];
            }

            Output[Frame] = Sum;
        }

        Now.m_Input[1] = kFrames > 1 ? Input[kFrames - 2] : Now.m_Input[0];
        Now.m_Input[0] = Input[kFrames - 1];
        Now.m_Output[1] = kFrames > 1 ? Output[kFrames - 2] : Now.m_Output[0];
        Now.m_Output[0] = Output[kFrames - 1];
        std::copy_n(Output, kFrames, Samples + Start);
    }

    Past = Now;
}

void AkBiquadFilterMulti::Process(std::span<float* const> Channels, uint32_t FrameCount) noexcept
{
    static constexpr size_t kPair = 2;

    const size_t Count = std::min(Channels.size(), m_Channels.size());

    // Four channels at once go frame by frame, two at once in steps of two frames, and a single one in steps of four.
    const size_t Plain = Count / kMostFramesAhead * kMostFramesAhead;
    const size_t Paired = Count / kPair * kPair;

    for (size_t Channel = 0; Channel < Count; ++Channel)
    {
        if (Channel < Plain)
        {
            ProcessChannel<1>(m_Channels[Channel], Channels[Channel], FrameCount);
        }
        else if (Channel < Paired)
        {
            ProcessChannel<kPair>(m_Channels[Channel], Channels[Channel], FrameCount);
        }
        else
        {
            ProcessChannel<kMostFramesAhead>(m_Channels[Channel], Channels[Channel], FrameCount);
        }
    }
}

void AkEqBand::ReadSettings(AkRecordReader& Record) noexcept
{
    m_FilterType = Record.Read<uint32_t>();
    m_GainDb = Record.Read<float>();
    m_Frequency = Record.Read<float>();
    m_Q = Record.Read<float>();
    m_bIsOn = Record.Read<uint8_t>() != 0;
    m_bIsChanged = true;
}

bool AkEqBand::SetParam(uint32_t ParamId, float Value, float GainLimitDb) noexcept
{
    switch (ParamId)
    {
    case Param_FilterType:
        m_FilterType = static_cast<uint32_t>(Value);
        break;

    case Param_Gain:
        m_GainDb = std::clamp(Value, -GainLimitDb, GainLimitDb);
        break;

    case Param_Frequency:
        m_Frequency = Value;
        break;

    case Param_Q:
        m_Q = Value;
        break;

    case Param_IsOn:
        m_bIsOn = Value != 0.0f;
        break;

    default:
        return false;
    }

    m_bIsChanged = true;

    return true;
}

void AkEqBand::Process(AkFilterType Type, float SampleRate, std::span<float* const> Channels, uint32_t FrameCount) noexcept
{
    if (m_bIsChanged)
    {
        m_Filter.SetCoefficients(AkCreateFilter(Type, SampleRate, m_Frequency, m_GainDb, m_Q));
        m_bIsChanged = false;
    }

    if (m_bIsOn)
    {
        m_Filter.Process(Channels, FrameCount);
    }
}

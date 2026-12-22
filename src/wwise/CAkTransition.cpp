#include "wwise/CAkTransition.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "wwise/AkTypes.h"

uint32_t AkGetIdFromString(const char* Name) noexcept
{
    static constexpr uint32_t kFnvOffset = 2166136261;
    static constexpr uint32_t kFnvPrime = 16777619;

    uint32_t Hash = kFnvOffset;

    for (; *Name != 0; ++Name)
    {
        const bool IsCapital = *Name >= 'A' && *Name <= 'Z';
        Hash = Hash * kFnvPrime ^ static_cast<uint8_t>(IsCapital ? *Name - 'A' + 'a' : *Name);
    }

    return Hash;
}

uint32_t AkRandomBits(void) noexcept
{
    static constexpr uint64_t kMultiplier = 0x5851F42D4C957F2D;
    static constexpr uint32_t kUnusedBits = 33;

    static uint64_t s_State = 0; // only the engine's thread asks

    s_State = s_State * kMultiplier + 1;

    return static_cast<uint32_t>(s_State >> kUnusedBits);
}

double AkRandom(void) noexcept
{
    static constexpr double kRange = 2147483648.0; // of 31 bits

    return AkRandomBits() / kRange;
}

// ---- Curves ----------------------------------------------------------------------------------------------------------------------

/** @brief The sine over its first quarter turn, for Progress 0 to 1, as retail approximates it. */
static float QuarterSine(float Progress) noexcept
{
    static constexpr float kPi = std::numbers::pi_v<float>;

    const float Angle = Progress * kPi / 2.0f;
    const float Slope = Progress * Progress * (0.28647888f - Angle * 0.091189057f);

    return Slope * kPi - Slope * Angle + (0.98676056f - Angle * 0.31409565f) * Angle;
}

float AkInterpolate(float Progress, float From, float To, AkCurveInterpolation Curve) noexcept
{
    static constexpr float kPi = std::numbers::pi_v<float>;

    const float Range = To - From;

    switch (Curve)
    {
    case AkCurveInterpolation::Log3:
        return (1.0f - Progress) * (1.0f - Progress) * (1.0f - Progress) * (From - To) + To;

    case AkCurveInterpolation::Sine:
        return QuarterSine(Progress) * Range + From;

    case AkCurveInterpolation::Log1:
        return (Progress - 3.0f) * Progress * 0.5f * (From - To) + From;

    case AkCurveInterpolation::InvSCurve:
    {
        // Half a sine up to the middle, the other half upside down after it.
        const auto HalfSine = [](float Angle)
        {
            const float Square = Angle * Angle;
            return (((0.0041531627f - Square * 0.00009181827f) * Square - 0.083324142f) * Square + 0.4999983f) * Angle;
        };

        const float Angle = Progress * kPi;

        return (Progress > 0.5f ? 1.0f - HalfSine(kPi - Angle) : HalfSine(Angle)) * Range + From;
    }

    case AkCurveInterpolation::Linear:
        return Range * Progress + From;

    case AkCurveInterpolation::SCurve:
    {
        const float Square = Progress * Progress * kPi * kPi;

        return (((Square * 0.00048483399f - 0.01961384f) * Square + 0.24767479f) * Square + 0.00069670216f) * Range + From;
    }

    case AkCurveInterpolation::Exp1:
        return (Progress + 1.0f) * Progress * 0.5f * Range + From;

    case AkCurveInterpolation::SineRecip:
    {
        const float Square = Progress * Progress * (kPi / 2.0f) * (kPi / 2.0f);

        return (((0.04148775f - Square * 0.0012712094f) * Square - 0.49991244f) * Square + 0.99999332f) * (From - To) + To;
    }

    case AkCurveInterpolation::Exp3:
        return Progress * Progress * Progress * Range + From;
    }

    return 0.0f;
}

float AkDecibelsToGain(float Decibels) noexcept
{
    static constexpr float kDecibelsPerDecade = 20.0f;

    return std::pow(10.0f, Decibels / kDecibelsPerDecade);
}

float AkGainToDecibels(float Gain) noexcept
{
    static constexpr float kDecibelsPerDecade = 20.0f;
    static constexpr float kSilenceDb = -764.6f; // what retail's gives for nothing at all: 127 halvings

    return Gain > 0.0f ? std::max(kDecibelsPerDecade * std::log10(Gain), kSilenceDb) : kSilenceDb;
}

// ---- Fades -----------------------------------------------------------------------------------------------------------------------

/** @brief 0x140A05BC0 (read): the two S curves are the same both ways, the others are counted from the other end. */
static AkCurveInterpolation MirrorCurve(AkCurveInterpolation Curve) noexcept
{
    static constexpr uint8_t kLastCurve = static_cast<uint8_t>(AkCurveInterpolation::Exp3);

    if (Curve == AkCurveInterpolation::InvSCurve || Curve == AkCurveInterpolation::SCurve || Curve > AkCurveInterpolation::Exp3)
    {
        return Curve;
    }

    return static_cast<AkCurveInterpolation>(kLastCurve - static_cast<uint8_t>(Curve));
}

void CAkTransition::Start(float To, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick, uint32_t FadeTick) noexcept
{
    const bool IsMirrored = m_Domain != Domain::Unmirrored || IsRunning(FadeTick);

    m_From = GetValue(FadeTick);
    m_To = To;
    m_Curve = IsMirrored && m_From >= m_To ? MirrorCurve(Curve) : Curve;
    m_StartTick = Tick;
    m_HeldTick = FadeTick != Tick ? std::optional(FadeTick) : std::nullopt;
    m_TickCount = (Milliseconds + kAkMillisecondsPerTick - 1) / kAkMillisecondsPerTick;
}

void CAkTransition::StartOrHasten(float To, uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick, uint32_t FadeTick) noexcept
{
    const uint32_t TicksLeft = To == m_To && IsRunning(FadeTick) ? m_StartTick + m_TickCount - Tick : 0;
    Start(To, Milliseconds, Curve, Tick, FadeTick);

    if (TicksLeft != 0)
    {
        m_TickCount = std::min(m_TickCount, TicksLeft);
    }
}

float CAkTransition::GetValue(uint32_t Tick) const noexcept
{
    if (!IsRunning(Tick))
    {
        return m_To;
    }

    if (IsHeld(Tick) || GetElapsed(Tick) <= 0)
    {
        return m_From;
    }

    const float Progress = static_cast<float>(GetElapsed(Tick)) / static_cast<float>(m_TickCount);

    if (m_Domain == Domain::Decibels)
    {
        return AkGainToDecibels(AkInterpolate(Progress, AkDecibelsToGain(m_From), AkDecibelsToGain(m_To), m_Curve));
    }

    return AkInterpolate(Progress, m_From, m_To, m_Curve);
}

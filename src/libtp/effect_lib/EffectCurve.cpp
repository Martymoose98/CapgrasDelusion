#include "libtp/effect_lib/EffectCurve.h"

#include <cmath>
#include <limits>

namespace tp::effect_lib
{

static constexpr int32_t kLastIndex = eft::CurveRecord::kSampleCount - 1;
static constexpr float kPerSample = 0.032258064f; // 1 / 31, in 0x14081B490

CurvePlace CurvePlace::Make(float Place) noexcept
{
    if (std::isnan(Place))
    {
        return { std::numeric_limits<int32_t>::min(), Place };
    }

    const auto Sample = static_cast<int32_t>(Place);

    return { Sample, Place - static_cast<float>(Sample) };
}

CurvePlace CurvePlace::MakeRepeating(float Seconds, float Length) noexcept
{
    const float Period = fabsf(Length);

    return Make(fmodf(Seconds, Period) * kLastSample / Period);
}

/** @brief Pairs of time and value, the times from 0 to 1. */
static float EvaluateKeys(const eft::CurveRecord& Curve, const CurvePlace& Place) noexcept
{
    const float Time = (static_cast<float>(Place.m_Sample) + Place.m_Passed) * kPerSample;
    const int32_t NumberCount = 2 * Curve.m_KeyCount;

    for (int32_t Key = 2; Key < NumberCount; Key += 2)
    {
        const float* const Next = Curve.m_Values + Key;

        if (Next[0] >= Time)
        {
            const float* const Last = Next - 2;
            const float Share = (Next[0] - Time) / (Next[0] - Last[0]);

            return (1.0f - Share) * Next[1] + Share * Last[1];
        }
    }

    // Retail's answer after the last key: the number at the place of the count, not the last value. No file has a curve of this kind.
    return Curve.m_Values[Curve.m_KeyCount - 1];
}

float Evaluate(const eft::CurveRecord& Curve, const CurvePlace& Place) noexcept
{
    if (Place.m_Sample < 0)
    {
        return Curve.m_Values[0];
    }

    if (Place.m_Sample >= kLastIndex)
    {
        return Curve.m_Values[kLastIndex];
    }

    if (Curve.m_KeyCount > 0 && 2 * Curve.m_KeyCount <= static_cast<int32_t>(eft::CurveRecord::kSampleCount))
    {
        return EvaluateKeys(Curve, Place);
    }

    const float Now = Curve.m_Values[Place.m_Sample];

    return Now - (Now - Curve.m_Values[Place.m_Sample + 1]) * Place.m_Passed;
}

Vector4 Evaluate(const eft::ColorRecord& Colors, const CurvePlace& Place) noexcept
{
    const auto Get = [&Colors](int32_t Index) -> Vector4
    { return { Colors.m_Colors[Index].m_X, Colors.m_Colors[Index].m_Y, Colors.m_Colors[Index].m_Z, 0.0f }; };

    if (Place.m_Sample < 0)
    {
        return Get(0);
    }

    if (Place.m_Sample >= kLastIndex)
    {
        return Get(kLastIndex);
    }

    return Get(Place.m_Sample + 1) * Place.m_Passed + Get(Place.m_Sample) * (1.0f - Place.m_Passed);
}

} // namespace tp::effect_lib

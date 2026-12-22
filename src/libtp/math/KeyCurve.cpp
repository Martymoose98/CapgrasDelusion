#include "libtp/math/KeyCurve.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "capgras/Log.h"

namespace tp::K_MATH
{

static constexpr float kNearlyNothing = 1e-7f;

static float GetSlope(const float (&Direction)[2]) noexcept
{
    return std::abs(Direction[0]) > kNearlyNothing ? Direction[1] / Direction[0] : 0.0f;
}

static float Interpolate(const CurveKey& From, const CurveKey& To, float Time) noexcept
{
    const auto IsAt = [&From](float Value)
    { return std::abs(From.m_Out[0] - Value) < kNearlyNothing && std::abs(From.m_Out[1] - Value) < kNearlyNothing; };

    // Two directions stand for a step: none for one at the next point, the greatest number for one at this point.
    if (IsAt(0.0f))
    {
        return From.m_Value;
    }

    if (IsAt(std::numeric_limits<float>::max()))
    {
        return To.m_Value;
    }

    const float Length = To.m_Time - From.m_Time;
    const float Passed = Time - From.m_Time;
    const float Rise = To.m_Value - From.m_Value;
    const float FirstSlope = GetSlope(From.m_Out);
    const float LastSlope = GetSlope(To.m_In);
    const float Cubic = (Length * (FirstSlope + LastSlope) - 2.0f * Rise) / (Length * Length * Length);
    const float Square = (3.0f * Rise - Length * (2.0f * FirstSlope + LastSlope)) / (Length * Length);

    return ((Cubic * Passed + Square) * Passed + FirstSlope) * Passed + From.m_Value;
}

float KeyCurve::Evaluate(float Time) const noexcept
{
    const CurveKey* First = m_Keys.Get();

    if (m_KeyCount <= 0 || First == nullptr)
    {
        return 0.0f;
    }

    const CurveKey* End = First + m_KeyCount;
    const CurveKey& Last = End[-1];

    if ((Time < First->m_Time && m_KindBefore != 0) || (Time > Last.m_Time && m_KindAfter != 0))
    {
        capgras::NotBuilt(0x1407CD690, "a curve that goes on beyond its ends");
    }

    if (Time <= First->m_Time)
    {
        return First->m_Value;
    }

    if (Time >= Last.m_Time)
    {
        return Last.m_Value;
    }

    const CurveKey* Next = std::upper_bound(First, End, Time, [](float Value, const CurveKey& Key) { return Value < Key.m_Time; });

    const CurveKey& Before = Next[-1];

    // A point's own value counts at its place, even where a step begins there.
    return Before.m_Time == Time ? Before.m_Value : Interpolate(Before, *Next, Time);
}

} // namespace tp::K_MATH

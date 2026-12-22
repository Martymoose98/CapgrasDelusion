#include "libtp/math/KeyCurve.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "libtp/math/KMath.h"

namespace tp::K_MATH
{

static float GetSlope(const float (&Direction)[2]) noexcept
{
    return std::abs(Direction[0]) > kEpsilon ? Direction[1] / Direction[0] : 0.0f;
}

static float Interpolate(const CurveKey& From, const CurveKey& To, float Time) noexcept
{
    const auto IsAt = [&From](float Value)
    { return std::abs(From.m_Out[0] - Value) < kEpsilon && std::abs(From.m_Out[1] - Value) < kEpsilon; };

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
    const CurveKey* pFirst = m_Keys.Get();

    if (m_KeyCount <= 0 || pFirst == nullptr)
    {
        return 0.0f;
    }

    const CurveKey& First = *pFirst;
    const CurveKey& Last = pFirst[m_KeyCount - 1];
    const float Length = Last.m_Time - First.m_Time;
    const bool IsBefore = Time < First.m_Time;
    const Outside Kind = IsBefore ? m_Before : m_After;

    if ((!IsBefore && Time <= Last.m_Time) || Kind == Outside::Holds || Length <= 0.0f)
    {
        return EvaluateInside(Time);
    }

    const float Passed = IsBefore ? First.m_Time - Time : Time - Last.m_Time;

    if (Kind == Outside::GoesOn)
    {
        return IsBefore ? First.m_Value - GetSlope(First.m_In) * Passed : Last.m_Value + GetSlope(Last.m_Out) * Passed;
    }

    // Whole lengths of the curve, and what is left of the last one.
    const float Times = std::trunc(Passed / Length);
    const float Rest = Passed - Times * Length;
    const bool RunsForward = Kind == Outside::Swings && static_cast<int32_t>(Times) % 2 == 0 ? IsBefore : !IsBefore;
    const float Value = EvaluateInside(RunsForward ? First.m_Time + Rest : Last.m_Time - Rest);

    if (Kind != Outside::RepeatsOnTop)
    {
        return Value;
    }

    const float Rise = (Last.m_Value - First.m_Value) * (Times + 1.0f);

    return IsBefore ? Value - Rise : Value + Rise;
}

float KeyCurve::EvaluateInside(float Time) const noexcept
{
    const CurveKey* First = m_Keys.Get();
    const CurveKey* End = First + m_KeyCount;
    const CurveKey& Last = End[-1];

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

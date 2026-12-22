#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/fnd/RelPtr.h"

namespace tp::K_MATH
{

/** @brief A point of a curve, with the directions in which the curve comes and goes. */
struct CurveKey
{
    float m_Time;
    float m_Value;
    float m_In[2]; // time, value
    float m_Out[2];
};

static_assert(sizeof(CurveKey) == 24);

/**
 * @brief A curve in a parameter file: points with a cubic curve from each to the next. Retail's class has no type information; the name is
 * ours. Nearly all curves hold the value at their ends (measured on the 164 of color_grading_setting.bxon and those of all scenes).
 */
struct KeyCurve
{
    /** @brief What the curve is before the first and behind the last point. The names are ours. */
    enum class Outside : uint8_t
    {
        Holds = 0,        // the value of that point
        Repeats = 1,      // all of it again
        RepeatsOnTop = 2, // again, and each time from where the last one ended
        Swings = 3,       // back, and there again
        GoesOn = 4,       // straight on, as steep as at that point
    };

    Outside m_Before;
    Outside m_After;
    uint8_t m_bIsInFile; // else retail's object holds a pointer to a list
    uint8_t m_Filler3;
    int32_t m_KeyCount;
    fnd::RelPtr<CurveKey> m_Keys;

    /** @brief 0x1407CD690 (read). 0 for a curve without points. */
    float Evaluate(float Time) const noexcept;

private:
    float EvaluateInside(float Time) const noexcept;
};

static_assert(offsetof(KeyCurve, m_Keys) == 8);
static_assert(sizeof(KeyCurve) == 12);

} // namespace tp::K_MATH

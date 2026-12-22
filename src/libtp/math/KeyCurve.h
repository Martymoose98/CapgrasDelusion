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
 * ours. What happens before the first and behind the last point is one of five kinds; every curve that is read so far has kind 0, in which
 * the value at that end holds on (measured on the 164 curves of color_grading_setting.bxon).
 */
struct KeyCurve
{
    uint8_t m_KindBefore;
    uint8_t m_KindAfter;
    uint8_t m_bIsInFile; // else retail's object holds a pointer to a list
    uint8_t m_Filler3;
    int32_t m_KeyCount;
    fnd::RelPtr<CurveKey> m_Keys;

    /** @brief 0x1407CD690 (read), but for the other kinds. 0 for a curve without points. */
    float Evaluate(float Time) const noexcept;
};

static_assert(offsetof(KeyCurve, m_Keys) == 8);
static_assert(sizeof(KeyCurve) == 12);

} // namespace tp::K_MATH

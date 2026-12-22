#pragma once

#include <cstdint>

#include "libtp/effect_lib/EffectMath.h"
#include "libtp/eft/EfdRecords.h"

namespace tp::effect_lib
{

/** @brief A place in the 32 samples of a curve: the sample before it, and how far it is to the next. */
struct CurvePlace
{
    static constexpr float kLastSample = 31.0f; // 0x140B82B84

    int32_t m_Sample = 0;
    float m_Passed = 0.0f;

    /** @brief @param Place from 0 to kLastSample. What is not a number counts as before the first, as with the processor's conversion. */
    static CurvePlace Make(float Place) noexcept;

    /** @brief A time that begins again after Length. Inlined in 0x1408193A0 (read): with no length it is the first sample. */
    static CurvePlace MakeRepeating(float Seconds, float Length) noexcept;
};

/** @brief 0x14081B490 (read). */
float Evaluate(const eft::CurveRecord& Curve, const CurvePlace& Place) noexcept;

/** @brief 0x1408CE9D0 (read). The fourth number of the answer is 0. */
Vector4 Evaluate(const eft::ColorRecord& Colors, const CurvePlace& Place) noexcept;

} // namespace tp::effect_lib

#pragma once

#include <algorithm>
#include <cmath>

namespace tp::rs
{

/** @brief What light in physical units is multiplied by for an exposure value: 1 / (1.2 * 2^Ev). 0x1408933F0 (read). */
inline float GetExposure(float Ev) noexcept
{
    static constexpr float kSaturation = 1.2f;

    return 1.0f / (kSaturation * std::exp2(Ev));
}

/** @brief The exposure value for a picture of this mean luminance in cd/m2, never below -1. 0x1408933C0 (read). */
inline float LuminanceToEv(float Luminance) noexcept
{
    static constexpr float kLeast = 0.0625f;
    static constexpr float kPerLuminance = 8.0f;

    return std::log2(std::max(kLeast, Luminance) * kPerLuminance);
}

/** @brief The other way round. 0x140893510 (read). */
inline float EvToLuminance(float Ev) noexcept
{
    static constexpr float kEvOfUnitLuminance = 3.0f;

    return std::exp2(Ev - kEvOfUnitLuminance);
}

/** @brief A colour as a picture stores it, to light. Lamps: 0x1408B84B0, the sun: 0x1407E8710 (read). */
inline float ToLinear(float Channel) noexcept
{
    static constexpr float kColorGamma = 2.2f;

    return std::pow(Channel, kColorGamma);
}

} // namespace tp::rs

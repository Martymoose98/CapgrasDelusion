#pragma once

#include <cmath>

namespace tp::rs
{

/** @brief What light in physical units is multiplied by for an exposure value: 1 / (1.2 * 2^Ev). 0x1408933F0 (read). */
inline float GetExposure(float Ev) noexcept
{
    static constexpr float kSaturation = 1.2f;

    return 1.0f / (kSaturation * std::exp2(Ev));
}

/** @brief A colour as a picture stores it, to light. Lamps: 0x1408B84B0 (read). */
inline float ToLinear(float Channel) noexcept
{
    static constexpr float kColorGamma = 2.2f;

    return std::pow(Channel, kColorGamma);
}

} // namespace tp::rs

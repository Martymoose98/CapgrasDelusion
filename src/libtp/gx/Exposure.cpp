#include "libtp/gx/Exposure.h"

#include <algorithm>
#include <cmath>

namespace tp::gx
{

static constexpr float kExposureBase = 1.2f;        // 0x1408933F0; 78 / (100 * 0.65) is the usual formula of a camera
static constexpr float kEvOfUnitLuminance = 3.0f;   // 0x140893510: 1 cd/m2 is EV 3, for a meter calibrated to 12.5
static constexpr float kLeastLuminance = 0.0625f;   // 0x1408933C0
static constexpr float kLuminanceToExposure = 8.0f; // 2 ^ kEvOfUnitLuminance

float GetExposureNormalizeFactor(float Ev) noexcept
{
    return 1.0f / (std::pow(2.0f, Ev) * kExposureBase);
}

float LuminanceToEv(float Luminance) noexcept
{
    return std::log2(std::max(kLeastLuminance, Luminance) * kLuminanceToExposure);
}

float EvToLuminance(float Ev) noexcept
{
    return std::pow(2.0f, Ev - kEvOfUnitLuminance);
}

} // namespace tp::gx

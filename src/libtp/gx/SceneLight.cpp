#include "libtp/gx/SceneLight.h"

#include <cmath>
#include <numbers>

namespace tp::gx
{

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

K_MATH::CVector SceneDirectionalLight::MakeDirection(float FromZenith, float Azimuth) noexcept
{
    const float Zenith = FromZenith * kRadiansPerDegree;
    const float Round = Azimuth * kRadiansPerDegree;

    // Retail normalizes this once more, which changes the last bit at most.
    return { std::cos(Round) * std::sin(Zenith), -std::cos(Zenith), std::sin(Round) * std::sin(Zenith) };
}

} // namespace tp::gx

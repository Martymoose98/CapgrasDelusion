#include "wwise/CAkListener.h"

#include <algorithm>
#include <numbers>

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kRadiansToDegrees = 180.0f / kPi;

/** @brief The arc tangent of Y / X over the whole circle, by one fraction for each half. */
static float ArcTangent(float Y, float X) noexcept
{
    static constexpr float kSquare = 0.28f;

    if (X == 0.0f)
    {
        return Y == 0.0f ? 0.0f : std::copysign(kPi / 2.0f, Y);
    }

    const float Ratio = Y / X;

    if (std::abs(Ratio) >= 1.0f)
    {
        const float Angle = kPi / 2.0f - Ratio / (Ratio * Ratio + kSquare);

        return Y >= 0.0f ? Angle : Angle - kPi;
    }

    const float Angle = Ratio / (kSquare * Ratio * Ratio + 1.0f);

    if (X >= 0.0f)
    {
        return Angle;
    }

    return Y >= 0.0f ? Angle + kPi : Angle - kPi;
}

float CAkListener::GetAzimuth(const AkVector& Place) noexcept
{
    return ArcTangent(Place.m_X, Place.m_Z) * kRadiansToDegrees;
}

float CAkListener::GetElevation(const AkVector& Place) noexcept
{
    static constexpr float kArcSine[] = { 0.032843702f, -1.4518384f, 29.661539f, -131.11235f, 262.81305f, -242.71996f, 84.314659f };

    const float Distance = GetDistance(Place);

    if (Distance <= 0.0f)
    {
        return 0.0f;
    }

    if (Place.m_X == 0.0f && Place.m_Z == 0.0f)
    {
        return std::copysign(kPi / 2.0f, Place.m_Y) * kRadiansToDegrees;
    }

    const float Sine = std::clamp(Place.m_Y / Distance, -1.0f, 1.0f);
    const float Size = std::abs(Sine);
    float Angle = 0.0f;

    for (size_t Index = std::size(kArcSine); Index > 0; --Index)
    {
        Angle = Angle * Size + kArcSine[Index - 1];
    }

    return (Sine < 0.0f ? -Angle : Angle) * kRadiansToDegrees;
}

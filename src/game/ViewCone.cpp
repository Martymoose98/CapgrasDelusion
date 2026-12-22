#include "game/ViewCone.h"

#include <cmath>

bool ViewCone::Contains(const tp::K_MATH::CMatrix& Head, const tp::K_MATH::CVector& Place) const noexcept
{
    static constexpr float kStraightUp = 0.999f; // 0x140AD78B0: there it has no side

    const tp::K_MATH::CVector Way = Place - Head.GetColumn(tp::K_MATH::kTranslationColumn);
    const float Distance = std::hypot(Way.m_X, Way.m_Y, Way.m_Z);

    if (Distance > m_Distance)
    {
        return false;
    }

    const auto GetShare = [&Head, &Way, Distance](int32_t Column)
    {
        const tp::K_MATH::CVector Axis = Head.GetColumn(Column);

        return Distance > 0.0f ? (Way.m_X * Axis.m_X + Way.m_Y * Axis.m_Y + Way.m_Z * Axis.m_Z) / Distance : 0.0f;
    };

    const float Side = GetShare(tp::K_MATH::kLeftColumn);
    const float Up = GetShare(tp::K_MATH::kUpColumn);
    const float Ahead = GetShare(tp::K_MATH::kForwardColumn);
    const float Yaw = std::abs(Up) > kStraightUp ? 0.0f : std::atan2(Side, Ahead);
    const float Pitch = std::atan2(-Up, std::hypot(Side, Ahead));

    return std::abs(Yaw) <= m_HalfYaw && std::abs(Pitch) <= m_HalfPitch;
}

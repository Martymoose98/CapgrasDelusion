#include "game/PlayerInput.h"

#include <algorithm>
#include <cmath>

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static CVector GetLevelDirection(const CVector& Vector) noexcept { return tp::K_MATH::GetDirection({ Vector.m_X, 0.0f, Vector.m_Z }); }

CVector TurnByCamera(const CMatrix& Camera, const StickInput& Stick) noexcept
{
    static constexpr float kDeadZone = 0.05f;

    const float X = std::fabs(Stick.m_X) < kDeadZone ? 0.0f : Stick.m_X;
    const float Y = std::fabs(Stick.m_Y) < kDeadZone ? 0.0f : Stick.m_Y;
    const CVector Left = GetLevelDirection(Camera.GetColumn(tp::K_MATH::kLeftColumn));

    // Looking down, the upper edge of the picture says better where ahead is.
    const CVector Forward = Camera.GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Ahead = GetLevelDirection(Forward.m_Y < 0.0f ? Camera.GetColumn(tp::K_MATH::kUpColumn) : Forward);
    const CVector Direction = tp::K_MATH::GetDirection(Ahead * Y - Left * X);
    const float Length = std::sqrt(Stick.m_X * Stick.m_X + Stick.m_Y * Stick.m_Y);

    return Direction * std::min(Length, 1.0f);
}

StickInput FindStick(const tp::K_MATH::CMatrix& Camera, const tp::K_MATH::CVector& Way) noexcept
{
    const tp::K_MATH::CVector Ahead = TurnByCamera(Camera, { 0.0f, 1.0f });
    const tp::K_MATH::CVector Right = TurnByCamera(Camera, { 1.0f, 0.0f });
    const float Length = std::max(tp::K_MATH::GetLength(Way), tp::K_MATH::kEpsilon);

    return { tp::K_MATH::DotProduct(Way, Right) / Length, tp::K_MATH::DotProduct(Way, Ahead) / Length };
}

} // namespace snow

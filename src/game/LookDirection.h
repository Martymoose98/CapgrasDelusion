#pragma once

#include <cmath>

#include "libtp/math/VectorMath.h"

/** @brief Where something is, seen from a head whose axes are left, up and ahead. Shared by the player's head and those of people. */
namespace look
{

/** @brief The direction along the head's axes; none for the head's own place. */
inline tp::K_MATH::CVector GetDirection(const tp::K_MATH::CMatrix& Head, const tp::K_MATH::CVector& Place) noexcept
{
    const tp::K_MATH::CVector Way = Place - Head.GetColumn(tp::K_MATH::kTranslationColumn);

    return tp::K_MATH::Normalize({ tp::K_MATH::Dot(Head.GetColumn(tp::K_MATH::kLeftColumn), Way),
                                   tp::K_MATH::Dot(Head.GetColumn(tp::K_MATH::kUpColumn), Way),
                                   tp::K_MATH::Dot(Head.GetColumn(tp::K_MATH::kForwardColumn), Way) });
}

/** @brief To the left. 0x1406DBD30 and 0x1400F5910 (read); the second gives 0 for what is right above or below. */
inline float GetYaw(const tp::K_MATH::CVector& Direction) noexcept { return atan2f(Direction.m_X, Direction.m_Z); }

/** @brief Down; below 0 for what is above. 0x1406DB8C0 and a part of 0x140160080 (read). */
inline float GetPitch(const tp::K_MATH::CVector& Direction) noexcept
{
    return atan2f(-Direction.m_Y, sqrtf(Direction.m_X * Direction.m_X + Direction.m_Z * Direction.m_Z));
}

} // namespace look

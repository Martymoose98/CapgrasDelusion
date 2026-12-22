#pragma once

#include "libtp/math/KMath.h"

/** @brief How far and how wide somebody sees. The name is ours; six numbers at +0x15550 of a person are two of them. */
struct ViewCone
{
    float m_Distance = 0.0f;
    float m_HalfYaw = 0.0f; // in radians, to either side
    float m_HalfPitch = 0.0f;

    /**
     * @brief Whether a place is in it, whatever stands between. 0x1402B0020 without its line through the level (read).
     * @param Head where the eyes are, with the axes of an actor: left, up, ahead
     */
    bool Contains(const tp::K_MATH::CMatrix& Head, const tp::K_MATH::CVector& Place) const noexcept;
};

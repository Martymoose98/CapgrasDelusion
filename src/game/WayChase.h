#pragma once

#include <cstddef>
#include <vector>

#include "libtp/math/KMath.h"

/**
 * @brief The way of hands that a program moves, to somebody who may be anywhere in the map: by the nets of its ways, with a jump where it
 * does not get on. Ours, for whoever goes along instead of being played, and for tests.
 */
class WayChase
{
public:
    /** @brief Through the net to a place, which is the last of the points. */
    static std::vector<tp::K_MATH::CVector> MakeRoute(const tp::K_MATH::CVector& From, const tp::K_MATH::CVector& Goal);

    /** @brief The way to go now, over the ground, towards somebody who is this way from the one who goes. */
    tp::K_MATH::CVector GetWay(const tp::K_MATH::CVector& Now, const tp::K_MATH::CVector& Straight, float Seconds);

    /** @brief Whether it is time to jump. */
    bool Jumps(void) const noexcept { return m_bJumps; }

    /** @brief How often in a row it had to. */
    int32_t GetJumpCount(void) const noexcept { return m_JumpCount; }

private:
    std::vector<tp::K_MATH::CVector> m_Route;
    size_t m_Next = 0;
    float m_RouteSeconds = 0.0f; // that the route has been good for
    float m_StuckSeconds = 0.0f;
    tp::K_MATH::CVector m_StuckPlace;
    int32_t m_JumpCount = 0;
    bool m_bJumps = false;
};

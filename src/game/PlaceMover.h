#pragma once

#include "libtp/math/KMath.h"
#include "libtp/mot/Damping.h"

namespace snow
{

/**
 * @brief Takes somebody to a place, and turns them as they have to stand there: to a ladder, a door, whatever has a motion that fits only
 * from one place. In retail a part of the states that do such things, 176 bytes; the name is ours.
 */
class PlaceMover
{
public:
    /** @brief 0x14057F8B0 (read). @param Rate the share of the way that it goes in a frame of 1/60 s */
    void Start(const tp::K_MATH::CMatrix& From, const tp::K_MATH::CMatrix& To, float Rate) noexcept;

    /** @brief 0x14057FA20 (read). False if there was nothing to do. */
    bool Update(float Seconds) noexcept;

    /** @brief Not there yet. */
    bool IsGoing(void) const noexcept { return m_bIsGoing; }

    float GetYaw(void) const noexcept { return m_Yaw.m_Value; }
    const tp::K_MATH::CVector& GetPosition(void) const noexcept { return m_Position.m_Value; }
    tp::K_MATH::CMatrix GetMatrix(void) const noexcept;

private:
    bool m_bIsGoing = false;
    tp::mot::CDampNo<tp::K_MATH::CVector> m_Position; // +0x40
    tp::mot::CDampRad m_Yaw;                          // +0x80
};

} // namespace snow

#pragma once

#include "game/CActor.h"
#include "game/CCamera.h"
#include "libtp/mot/Damping.h"

/**
 * @brief A camera that stands somewhere and looks along a direction or at an actor. Class name from RTTI (vtable 0x140B7DC58). The one that
 * scripts use is at 0x1432C4260.
 */
class CFixPositionCamera final : public CCamera
{
public:
    static CFixPositionCamera& GetInstance(void);

    /** @brief 0x140340F50 (read), without a way there. */
    void SetPlace(const tp::K_MATH::CVector& Place) noexcept { m_Eye = Place; }

    /** @brief 0x140340D60 (read): the direction has a length of 1. */
    void LookAlong(const tp::K_MATH::CVector& Direction) noexcept;

    /** @brief At a place, whoever is there. In 0x1406F93E0 (read). */
    void LookAtPlace(const tp::K_MATH::CVector& Place) noexcept;

    /** @brief 0x140341340 and 0x140341BD0 (read): so high over the actor's place. */
    void LookAt(const CActor& Actor, float Height) noexcept;

    /**
     * @brief The same, but it follows only in part: on the ground a line leads from the camera to Middle, and of the actor's way beside the
     * line, up, and along it only these shares count. 0x140341600 (read).
     */
    void LookAtInPart(const CActor& Actor, float Height, const tp::K_MATH::CVector& Middle, const tp::K_MATH::CVector& Shares) noexcept;

    /** @brief Where that looks, for an actor who is there. In 0x14033E070 (read). */
    static tp::K_MATH::CVector FindTargetInPart(const tp::K_MATH::CVector& Eye, const tp::K_MATH::CVector& Actor,
                                                const tp::K_MATH::CVector& Middle, const tp::K_MATH::CVector& Shares) noexcept;

    /** @brief How much it sees, radians, reached within some seconds. 0x140340FE0 (read). */
    void SetFieldOfView(float Radians, float Seconds) noexcept;

    /** @brief 0x14033F800 (read). */
    void Calculate(bool IsActive, float Seconds) override;

    tp::K_MATH::CVector GetTarget(void) const noexcept override { return m_Target; }
    float GetDistance(void) const noexcept override { return tp::K_MATH::GetLength(m_Target - m_Eye); }

private:
    tp::K_MATH::CVector m_Eye;                 // +0x590
    tp::K_MATH::CVector m_Target;              // +0x3A0
    CActor::Handle m_Watched;                  // +0x4E0
    float m_Height = 0.0f;                     // +0x5F0
    bool m_bFollowsInPart = false;             // +0x618
    tp::K_MATH::CVector m_Shares;              // +0x620
    tp::K_MATH::CVector m_Middle;              // +0x630
    tp::mot::CAtanNoSec<float> m_ViewChanging; // +0xA8
};

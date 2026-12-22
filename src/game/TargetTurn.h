#pragma once

#include "game/CActor.h"
#include "libtp/math/KMath.h"

namespace snow
{

namespace command
{
struct RotateToActionTarget;
}

class ActorActionBody;
class TargetFinder;

/** @brief The body turns to whom a blow is meant for. In retail snow::command::RotateToActionTarget::Work (vtable 0x140C22A80). */
class TargetTurn
{
public:
    /** @brief 0x14069CE90 (read), but for places that are seen from the side only. @param Stick where it points in the world */
    void Start(const command::RotateToActionTarget& Turn, const CActor& Self, const TargetFinder& Targets,
               const tp::K_MATH::CVector& Stick);

    /** @brief 0x140555580 (read). */
    void Update(ActorActionBody& Self, const TargetFinder& Targets, float Seconds) noexcept;

    void Stop(void) noexcept { m_Seconds = 0.0f; }

private:
    /** @brief Where to, or nothing when that is over. */
    tp::K_MATH::CVector FindDirection(const CActor& Self, const TargetFinder& Targets) noexcept;

    const command::RotateToActionTarget* m_pTurn = nullptr; // +0x48
    float m_Seconds = 0.0f;                                 // +0x50, that are left
    bool m_bHasTarget = false;                              // +0x54
    CActor::Handle m_Target;                                // +0x58, which does not change on the way
    tp::K_MATH::CVector m_ByStick;                          // +0x60
};

} // namespace snow

#pragma once

#include "game/StateActionSequential.h"
#include "libtp/math/KMath.h"

namespace snow
{

/**
 * @brief Evading: a chain of actions called "dodge", or "dashdodge" out of a dash, with the side at the end. Class name from RTTI
 * (vtable 0x140C30028). That no hit meets the player meanwhile is in the actions (command 131). Not built: the one that goes round an enemy
 * (snow::StateActionRoundDodge, 0x14058DED0).
 */
class StateActionDodge final : public StateActionSequential
{
public:
    /** @param Stick where to, in the world; without a direction it jumps back */
    StateActionDodge(ActorActionBody& Actor, const tp::K_MATH::CVector& Stick) : StateActionSequential(Actor, "dodge"), m_Stick(Stick) {}

    Wish GetWish(void) const noexcept override { return Wish::Dodge; }

    /** @brief 4 and 5: 0x14058D640 and 0x14058D530 (read). */
    void OnStart(void) override;
    void OnEnd(void) override;

private:
    /** @brief To which side of the body the stick points: 0 front, 1 back, 2 left, 3 right. */
    int32_t FindSide(void) const noexcept;

    tp::K_MATH::CVector m_Stick; // +0xF0
    int32_t m_Side = 0;          // +0xFC
};

} // namespace snow

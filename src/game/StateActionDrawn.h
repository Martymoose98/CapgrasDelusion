#pragma once

#include "game/CollisionWorld.h"
#include "game/StateActionBase.h"

namespace snow
{

/**
 * @brief The player goes under in water or in sand, and the map's script says what follows. Class name from RTTI (vtable 0x140C948D0, over
 * a StateActionSpecial that is not built by itself).
 */
class StateActionDrawn final : public StateActionBase
{
public:
    StateActionDrawn(ActorActionBody& Actor, const CollisionHit& Ground) noexcept : StateActionBase(Actor), m_Ground(Ground) {}

    /** @brief 0x140581E70 with 0x1405830D0 (read). */
    void OnStart(void) override;

    /** @brief 0x140580EC0 (read). */
    void OnEnd(void) override;

    /** @brief 0x1405851E0 (read): it never ends by itself. */
    bool Update(float /*Seconds*/) override { return false; }

private:
    CollisionHit m_Ground; // +0xF0
};

} // namespace snow

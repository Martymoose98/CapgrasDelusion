#pragma once

#include "game/AttackKey.h"
#include "game/StateActionSequential.h"

namespace snow
{

/** @brief A blow or a magic, as a chain of actions with the name of its key. Class name from RTTI (vtable 0x140C2DE10). */
class StateActionAttack final : public StateActionSequential
{
public:
    /** @param Key valid, and known to the actor */
    StateActionAttack(ActorActionBody& Actor, const AttackKey& Key, Wish Asked)
        : StateActionSequential(Actor, Key.GetName()), m_Key(Key), m_Asked(Asked)
    {}

    Wish GetWish(void) const noexcept override { return m_Asked; }

    /** @brief 4 and 5: 0x140587580 and 0x140587430 (read), but for magic. */
    void OnStart(void) override;
    void OnEnd(void) override;

private:
    AttackKey m_Key; // +0xF0
    Wish m_Asked;    // +0x1C
};

} // namespace snow

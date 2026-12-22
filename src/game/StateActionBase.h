#pragma once

#include <cstdint>

#include "game/AttackKey.h"

class CActor;
struct DamageInfo;
struct DamageResult;

namespace snow
{

class ActorActionBody;
class GuardWalk;

/**
 * @brief What an actor is about: moving, turning round, later attacking, dodging and the rest. One of them is on, and it changes at the end
 * of a frame. Class name from RTTI (vtable 0x140C2DBE8).
 */
class StateActionBase
{
public:
    explicit StateActionBase(ActorActionBody& Actor) noexcept : m_Actor(Actor) {}
    virtual ~StateActionBase(void) = default;

    StateActionBase(const StateActionBase&) = delete;
    StateActionBase& operator=(const StateActionBase&) = delete;

    /** @brief 4 and 5. */
    virtual void OnStart(void) {}
    virtual void OnEnd(void) {}

    /** @brief 6: for a state that moves the actor without anybody's hands. */
    virtual void HoldStick(void) {}

    /** @brief 7. True when it is over; then the actor moves again. */
    virtual bool Update(float Seconds) = 0;

    /** @brief What has asked for it. +0x1C. */
    virtual Wish GetWish(void) const noexcept { return Wish::None; }

    /** @brief 12, with the number 1: a blow of the actor has met. */
    virtual void OnOwnHit(const CActor& /*Target*/, const DamageResult& /*Result*/, const DamageInfo& /*Hit*/) {}

    /** @brief 12, with the numbers 5 and 6: Flag_StopsTime and Flag_PushesAttacker, which only a guard just in time understands. */
    virtual void HandleFlag(uint8_t /*Flag*/) {}

    /** @brief Whether the hands belong to it alone: neither blows nor magic, evading or guarding, and nothing else to use. */
    virtual bool HasHands(void) const noexcept { return false; }

    /** @brief What its actions choose the motions of a walk for, or null. */
    virtual GuardWalk* GetGuardWalk(void) noexcept { return nullptr; }

    /** @brief 11: at the end of the frame. */
    virtual void LastUpdate(float /*Seconds*/) {}

protected:
    /** @brief Of a state that a wish has begun: the body is its own, and in the air it counts. 0x14059BB50 and 0x1406C28C0 (read). */
    void TakeBody(void) noexcept;

    ActorActionBody& m_Actor;
};

} // namespace snow

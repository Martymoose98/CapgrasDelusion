#pragma once

#include "game/CActorVehicle.h"
#include "game/CStateMachine.h"

/**
 * @brief What the large shade does when nobody leads it: looks for the player, comes near, strikes, waits. Class name from RTTI; its base,
 * CStateBattle_Human, is the same for all shades. In retail each of its deeds is a state below this one. Not built: the attack in which it
 * rolls, going round the player, jumping over things, and the bullets that two of its blows throw.
 */
class CStateBattle_MML final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    void Enter(CActorVehicle& Who) override;
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401E4A00 (read). It never ends by itself. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    /** @brief Retail's numbers, +0x5C. */
    enum class Deed : int32_t
    {
        Turn = 1,
        Attack = 2,
        Approach = 6,
        Pause = 7,
        IsTooFar = 9,
        Stand = 10,
    };

    /** @brief 0x1402D9070 (read). */
    void Think(CActorVehicle& Who);

    /** @brief The part of 0x1402D9370 (read) that begins a blow, or what has to come before it. */
    void PrepareAttack(CActorVehicle& Who, const CActor& Target);
    void Begin(CActorVehicle& Who, Deed New, float Seconds);

    /** @brief CStateBattleAttackInterval_Human: 0x1401E99C0 (read), without going round. */
    void Pause(CActorVehicle& Who, const CActor& Target);

    void Follow(CActorVehicle& Who, const CActor& Target, bool Runs);

    /** @return whether the deed is over */
    bool Go(CActorVehicle& Who, const CActor& Target, float Seconds);

    Deed m_Deed = Deed::Stand;
    float m_SecondsLeft = 0.0f;
    float m_Reach = 0.0f;       // Approach: from how near it is there
    bool m_bRuns = false;       // Approach
    bool m_bFollows = false;    // Pause: it comes nearer meanwhile
    float m_GoalSeconds = 0.0f; // until it looks where the target is now
    float m_TurnSeconds = 0.0f; // Attack: so long it still turns
};

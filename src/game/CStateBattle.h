#pragma once

#include <memory>
#include <optional>

#include "game/BattleSense.h"
#include "game/CActorVehicle.h"
#include "game/CStateBattlePatrol.h"
#include "game/CStateMachine.h"

/**
 * @brief What a shade with two legs does when nobody leads it: looks for the player, comes near, strikes, waits. Class name from RTTI,
 * where it is a template with the class of the actor. In retail each deed is a state below this one. Not built: going round the player, jumping
 * over things, keeping out of each other's way.
 */
class CStateBattle_Human : public CState<CActorVehicle>
{
public:
    /** @param Start where the actor was put: its home, if that is in the area that it does not leave */
    explicit CStateBattle_Human(const tp::K_MATH::CVector& Start) noexcept : m_Start(Start) {}

    void Enter(CActorVehicle& Who) override;
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401E4A00 (read). It never ends by itself. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief 5: 0x1401E7C80 (read in parts): outside of its area it forgets the player and goes home. */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

protected:
    /** @brief Retail's numbers, +0x5C. */
    enum class Deed : int32_t
    {
        Turn = 1,
        Attack = 2,
        Shoot = 4,
        Approach = 6,
        Pause = 7,
        IsTooFar = 9,
        Stand = 10,
        GoHome = 11,
        Special = 100, // ours: a deed that only one class has. Retail makes a state for it, too, but leaves the number at Attack
    };

    /** @brief 8: with a target that is not too far away. 0x1402D9070 and 0x1402FA710 (read): the same for the leader and the one with a
     * sword. */
    virtual void Think(CActorVehicle& Who, const CActor& Target);

    /** @brief The part of 7 that begins a blow, or what has to come before it. */
    virtual void PrepareAttack(CActorVehicle& Who, const CActor& Target) = 0;

    /** @brief How long it waits until it thinks of another blow; seconds. */
    virtual float DrawPause(const CActorVehicle& Who) const noexcept = 0;

    /** @brief The deed that a class has for itself: begun with BeginSpecial. @return whether it is over */
    virtual bool GoOnSpecially(CActorVehicle& /*Who*/, const CActor& /*Target*/, float /*Seconds*/) { return true; }
    virtual void EndSpecial(CActorVehicle& /*Who*/) {}
    void BeginSpecial(CActorVehicle& Who) { Begin(Who, Deed::Special, 0.0f); }

    Deed GetDeed(void) const noexcept { return m_Deed; }

    /** @brief Whether it looks at the target. If not, it turns round first. */
    bool Aims(CActorVehicle& Who, const CActor& Target, float Angle);

    void Approach(CActorVehicle& Who, const CActor& Target, float Reach);

    /** @brief Another blow that goes on from the first one, before that has ended. */
    struct SecondBlow
    {
        CActorVehicle::MotionNumber m_Motion;
        float m_After;      // the frame of the first one
        float m_StartFrame; // of its own
    };

    /** @brief CStateBattleAttack_Human: 0x1401E56E0 (read). @param TurnRate how fast it goes on turning to the target meanwhile */
    void Strike(CActorVehicle& Who, CActorVehicle::MotionNumber Motion, const Range& TurnRate = kTurnRate,
                const std::optional<SecondBlow>& Second = std::nullopt);

    static constexpr Range kTurnRate = { 0.4f, 0.6f };

    /** @brief CStateBattleAttackInterval_Human: 0x1401E99C0 and 0x1401E3480 (read), without going round. The small ones have another. */
    virtual void Pause(CActorVehicle& Who, const CActor& Target);

    /** @return whether it is over before its time */
    virtual bool GoOnPausing(CActorVehicle& Who, const CActor& Target, float Seconds);

    /** @brief For so long it can come nearer until it thinks again. */
    virtual Range GetApproachSeconds(void) const noexcept { return { 5.0f, 8.0f }; }

    void Begin(CActorVehicle& Who, Deed New, float Seconds);

    /** @brief Whether something of the level is between the two. In 0x1402FA840 and its like (read). */
    static bool IsBlocked(CActorVehicle& Who, const CActor& Target);

private:
    void ThinkAgain(CActorVehicle& Who);
    void Follow(CActorVehicle& Who, const CActor& Target, bool Runs);

    /** @brief CStateBattleReturn_Human: 0x1401E6190 and 0x1401E4010 (read). */
    void GoHome(CActorVehicle& Who);

    /** @brief A part of the pause: it stands, or comes nearer. */
    void SpendTime(CActorVehicle& Who, const CActor& Target);

    /** @brief While it sees nobody. */
    void Patrol(CActorVehicle& Who, float Seconds);
    void EndPatrol(CActorVehicle& Who);

    /** @return whether the deed is over */
    bool Go(CActorVehicle& Who, const CActor& Target, float Seconds);

    tp::K_MATH::CVector m_Start;
    Deed m_Deed = Deed::Stand;
    float m_SecondsLeft = 0.0f;
    float m_Reach = 0.0f;       // Approach: from how near it is there
    bool m_bRuns = false;       // Approach
    bool m_bFollows = false;    // Pause: it comes nearer meanwhile
    float m_PartSeconds = 0.0f; // Pause: until it decides that again
    float m_GoalSeconds = 0.0f; // until it looks where the target is now
    std::optional<SecondBlow> m_Second; // Attack
    std::unique_ptr<CStateBattlePatrol_Human> m_pPatrol;
};

/** @brief The large shade. Class name from RTTI. Not built: the attack in which it rolls, and the bullets that two of its blows throw. */
class CStateBattle_MML final : public CStateBattle_Human
{
public:
    using CStateBattle_Human::CStateBattle_Human;

protected:
    /** @brief 0x1402D9370 (read). */
    void PrepareAttack(CActorVehicle& Who, const CActor& Target) override;
    float DrawPause(const CActorVehicle& Who) const noexcept override;
};

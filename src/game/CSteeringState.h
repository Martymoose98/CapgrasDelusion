#pragma once

#include "game/CStateMachine.h"
#include "libtp/math/KMath.h"

class CActorVehicle;

/**
 * @brief How a person or an enemy moves while a state of theirs wants something. Class name from RTTI (CSteeringState<CActorVehicle>);
 * there are 113 kinds of it, most for one kind of enemy. The fields have retail's defaults (0x140305F90, 0x1401C1200; read).
 */
class CSteeringState : public CState<CActorVehicle>
{
public:
    using CState::CState;

    float m_TimeLimit = -1.0f;  // +0x18, seconds; none below 0
    float m_GoRate = 1.0f;      // +0x1C, parts of the speeds
    float m_TurnRate = 1.0f;    // +0x20
    float m_MotionSpeed = 1.0f; // +0x24
    float m_BlendSeconds = 0.4f; // +0x2C
    bool m_bAtOnce = false;     // +0x30, begins its motion anew

protected:
    bool IsTimeOver(void) const noexcept { return m_TimeLimit >= 0.0f && GetTime() >= m_TimeLimit; }
};

/** @brief Stands still. Class name from RTTI (vtable 0x140B21308). Not built: the gestures of who stands for a while (0x1403084E0). */
class CSteeringStay_Human final : public CSteeringState
{
public:
    /** @brief 0x140311500 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401A6CB0 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;
};

/** @brief Turns round on the spot until it looks at a place. Class name from RTTI (vtable 0x140B21398). */
class CSteeringTurn_Human final : public CSteeringState
{
public:
    explicit CSteeringTurn_Human(const tp::K_MATH::CVector& Goal) noexcept : m_Goal(Goal) {}

    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1403074D0 with 0x140308C80 and 0x140309160 (read), but for the motions of a turn by half a circle. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    tp::K_MATH::CVector m_Goal; // +0x40
    float m_LastSide = 0.0f;    // on which side the goal was a frame ago
};

/** @brief Walks or runs to a place, straight ahead. Class name from RTTI (vtable 0x140B76A20). */
class CSteeringSeek_Human final : public CSteeringState
{
public:
    CSteeringSeek_Human(const tp::K_MATH::CVector& Goal, bool Runs) noexcept : m_Goal(Goal), m_bRuns(Runs) {}

    /** @brief 0x140311440, 0x1403119A0 and 0x140309F20 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140307390 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    float m_Near = -1.0f;        // +0x50, from how near it is there; below 0 only when it has gone past
    bool m_bLimitsTime = false;  // +0x60, to twice the time that the way takes

private:
    /** @brief 6: 0x140307A10 (read). */
    bool IsThere(const CActorVehicle& Who) const noexcept;

    /** @brief 7: slower when it is near and looks elsewhere. 0x1403093B0 (read). */
    void SlowDown(CActorVehicle& Who);

    void Begin(CActorVehicle& Who);

    tp::K_MATH::CVector m_Goal;   // +0x40
    tp::K_MATH::CVector m_Before; // where it was a frame ago; retail's actors keep their last places at +0xE8
    bool m_bRuns;                 // +0x31
};

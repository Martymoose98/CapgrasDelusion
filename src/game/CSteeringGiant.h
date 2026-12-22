#pragma once

#include "game/CSteeringState.h"

/**
 * @brief Stands, and now and then roars instead, when the motion begins once more. Class name from RTTI (vtable 0x140B1B628). The motions
 * of all these are those of GiantMotion.
 */
class CSteeringStay_Giant final : public CSteeringState
{
public:
    /** @brief 0x140311030 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140310E00 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    float m_FrameBefore = 0.0f;
    bool m_bRoars = false;
};

/** @brief Turns with the motion for the side to which it goes. Class name from RTTI (vtable 0x140B1B660). */
class CSteeringTurn_Giant final : public CSteeringTurn
{
public:
    /** @brief 0x140311090 (read): the enemy's own number says how fast the motion is. */
    CSteeringTurn_Giant(const tp::K_MATH::CVector& Goal, float MotionSpeed) noexcept;

protected:
    void PlayTurn(CActorVehicle& Who, bool IsToLeft) override;
};

/** @brief Keeps looking at somebody: stands, and turns whenever they are too far aside. Class name from RTTI (vtable 0x140B766F8). */
class CSteeringLook_Giant final : public CSteeringState
{
public:
    /** @param Angle radians, from which on it turns */
    CSteeringLook_Giant(const CActor& Whom, float Angle) noexcept;

    /** @brief 0x140308230 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140310CF0 with 0x140307030 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    void Look(CActorVehicle& Who);

    CActor::Handle m_Whom; // +0x38
    float m_Angle;
    bool m_bTurns = false;
    bool m_bToLeft = false;
};

/** @brief Walks: there is no faster motion. Class name from RTTI (vtable 0x140B76750). */
class CSteeringSeek_Giant final : public CSteeringSeek
{
public:
    explicit CSteeringSeek_Giant(const tp::K_MATH::CVector& Goal) noexcept : CSteeringSeek(Goal, false) {}

protected:
    int32_t GetGoingMotion(bool Runs) const noexcept override;
};

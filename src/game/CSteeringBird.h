#pragma once

#include "game/CSteeringState.h"

/** @brief The motions of an eagle: the numbers of its list, which the program fills when it starts (0x140005AA0, measured). */
enum class BirdMotion : int32_t
{
    Sit = 0,
    SitOther = 1,
    FlyOff = 6,
    Fly = 8,
    FlyOther = 9,
};

/** @brief Flies in one direction. Class name from RTTI (vtable 0x140B75210). */
class CSteeringFlyDirection_Bird final : public CSteeringState
{
public:
    CSteeringFlyDirection_Bird(const tp::K_MATH::CVector& Direction, BirdMotion Motion) noexcept
        : m_Direction(Direction), m_Motion(Motion) {}

    /** @brief 0x14030BBB0 (read), but for following an actor. */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x14030B9E0 (read), but for its look ahead for walls, which no eagle asks for. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    bool m_bIsFast = false; // +0x31

private:
    tp::K_MATH::CVector m_Direction; // +0x50
    BirdMotion m_Motion;             // +0x38
};

/** @brief Flies round in a circle and lies in the curve. Class name from RTTI (vtable 0x140B75248). */
class CSteeringFlyRoll_Bird final : public CSteeringState
{
public:
    /** @param Lean from -1 to 1, a part of how far it can lean and of how fast it can turn; above 0 to the right */
    CSteeringFlyRoll_Bird(float Lean, BirdMotion Motion) noexcept : m_Lean(Lean), m_Motion(Motion) {}

    /** @brief 0x14030BCE0 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401A6CB0 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    float m_Lean;        // +0x28
    BirdMotion m_Motion; // +0x38
};

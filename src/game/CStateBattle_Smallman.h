#pragma once

#include <cstdint>

#include "game/BattleSense.h"
#include "game/CSteeringState.h"
#include "game/CStateBattle.h"

/**
 * @brief How the small shades fight that strike from near. Between two blows they keep some metres away: they step back as soon as they
 * have struck, watch the player, and jump aside when a blow comes. Class name from RTTI, where it is a template and the time between two
 * blows a state below it (CStateAttackInterval_Smallman).
 */
class CStateBattle_Smallman : public CStateBattle_Human
{
public:
    using CStateBattle_Human::CStateBattle_Human;

protected:
    /** @brief 0x1402F6150 (read). */
    void Pause(CActorVehicle& Who, const CActor& Target) override;

    /** @brief 0x1402F50E0 (read). */
    bool GoOnPausing(CActorVehicle& Who, const CActor& Target, float Seconds) override;

    /** @brief Both in 0x1402F7110 and 0x1402FA840 (read). */
    float DrawPause(const CActorVehicle& Who) const noexcept override;
    Range GetApproachSeconds(void) const noexcept override { return { 2.0f, 3.0f }; }

private:
    /** @brief Retail's numbers, +0x28. */
    enum class Waiting : int32_t
    {
        Stand = 0, // without anybody to look at, which does not happen here
        Look = 1,
        Follow = 2,
        Step = 3,
    };

    void Wait(CActorVehicle& Who, const CActor& Target);

    /** @brief 7: 0x1402F6C00 (read). */
    void Begin(CActorVehicle& Who, const CActor& Target, Waiting New, BattleSense::Quarter Side = BattleSense::Quarter::Nowhere);

    /** @brief Whether it strikes at once: whoever lies there, or has their back to it. */
    static bool SeesChance(CActorVehicle& Who, const CActor& Target);

    /** @brief A step aside from a blow that is on its way. @return false if it stays */
    bool TryToEvade(CActorVehicle& Who, const CActor& Target, float Seconds);

    Waiting m_Waiting = Waiting::Stand;
    float m_NoStepSeconds = 0.0f; // +0x30: for so long it takes the next blow
};

/** @brief The small shade with a sword. Class name from RTTI. */
class CStateBattle_SMS final : public CStateBattle_Smallman
{
public:
    using CStateBattle_Smallman::CStateBattle_Smallman;

protected:
    /** @brief 0x1402FA840 (read). */
    void PrepareAttack(CActorVehicle& Who, const CActor& Target) override;

    /** @brief CStateBattleAttackSpecial_SMS: 0x1402F9870 and 0x1402FA0C0 (read). */
    bool GoOnSpecially(CActorVehicle& Who, const CActor& Target, float Seconds) override;
    void EndSpecial(CActorVehicle& Who) override;

private:
    enum class SpecialStep : uint8_t
    {
        Steps,
        Swings,
        Gathers,
        Strikes,
    };

    /** @brief A step back or aside, then a blow that stops for a moment before it comes down. 0x1402F9CB0 (read). */
    void StartSpecial(CActorVehicle& Who, const CActor& Target);

    SpecialStep m_SpecialStep = SpecialStep::Steps; // +0x4B8
    bool m_bStepsAside = false;                     // +0x4E0
    bool m_bHasShot = false;
    float m_FrameBefore = 0.0f;
};

/** @brief The small shade with bare hands. Class name from RTTI. */
class CStateBattle_SMG final : public CStateBattle_Smallman
{
public:
    using CStateBattle_Smallman::CStateBattle_Smallman;

protected:
    /** @brief 0x1402F7110, and for the second blow 0x1402F65C0 (read). */
    void PrepareAttack(CActorVehicle& Who, const CActor& Target) override;
};

/**
 * @brief The small shades that throw something: the archer (CStateBattle_SMA) and the magician (CStateBattle_SMM), who think alike
 * (0x1402F3980 and 0x1402F8AB0, read). Not built: that they throw it. So they come nearer, and strike whoever is next to them.
 */
class CStateBattle_Thrower final : public CStateBattle_Human
{
public:
    using CStateBattle_Human::CStateBattle_Human;

protected:
    void Think(CActorVehicle& Who, const CActor& Target) override;

    /** @brief 0x1402F3FC0 and 0x1402F8CE0 (read). */
    void PrepareAttack(CActorVehicle& Who, const CActor& Target) override;
    float DrawPause(const CActorVehicle& Who) const noexcept override;
};

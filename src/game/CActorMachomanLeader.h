#pragma once

#include "game/CActorVehicle.h"
#include "game/CStateMachine.h"

/**
 * @brief The large shade (models MML010, MML011 and MML020), the first enemy of the story. Class name from RTTI, 18 functions of its own.
 * Built so far: it comes to the player and strikes with its five plain blows, loses life, flinches, falls down and dies.
 */
class CActorMachomanLeader final : public CActorHuman
{
public:
    /** @brief The sizes are of 0x1401FD120 (read). */
    CActorMachomanLeader(void);

    /** @brief 162: 0x1401FD120 (read): with its model and its numbers it begins to do something. */
    void Begin(void) override;

    /** @brief 331: 0x1401FC870 (read), but for the second hit of the model MML020. */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 70: whom enemies strike. */
    uint32_t GetTargets(void) const noexcept override { return Kind_Player | Kind_Companion | Kind_Unknown10 | Kind_Unknown800; }

    /** @brief 372: 0x1401FCFB0 (read). */
    bool HandleStateMessage(const StateMessage& Message) override { return m_Wishes.HandleMessage(Message); }

    bool IsLed(void) const noexcept override;

    /** @brief 157 and 158: 0x1401FE930 and 0x1401FFA60 (read): first what it wants, then how it moves. */
    bool ExecuteFourth(float Seconds) override;
    void UpdateModel(float Seconds) override;

private:
    CStateMachine<CActorVehicle> m_Wishes; // +0x16E58
};

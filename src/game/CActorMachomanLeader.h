#pragma once

#include "game/CActorShade.h"

/**
 * @brief The large shade (models MML010, MML011 and MML020), the first enemy of the story. Class name from RTTI, 18 functions of its own.
 * Built so far: it comes to the player and strikes with its five plain blows, loses life, flinches, falls down and dies.
 */
class CActorMachomanLeader final : public CActorShade
{
public:
    /** @brief The sizes are of 0x1401FD120, the distances of 0x1401FBD30 (read). */
    CActorMachomanLeader(void);

    /** @brief 331: 0x1401FC870 (read), but for the second hit of the model MML020. */
    bool GetAttackHits(CAttacker::Hits& Hits, MotionNumber Motion, float Frame) const override;

    /** @brief 332: 0x1401FCF20 (run in an emulator). */
    bool GetAttackTrails(CAttacker::Trails& Trails, MotionNumber Motion) const override;

    void StartBattle(CStateMachine<CActorVehicle>& Wishes) override;
};

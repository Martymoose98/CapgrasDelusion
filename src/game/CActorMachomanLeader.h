#pragma once

#include "game/CActorVehicle.h"
#include "game/CStateMachine.h"

/**
 * @brief The large shade (models MML010, MML011 and MML020), the first enemy of the story. Class name from RTTI, 18 functions of its own.
 * Built so far: it stands, loses life, flinches, falls down and dies. Not built: what it does by itself (CStateBattle_MML), and its blows.
 */
class CActorMachomanLeader final : public CActorHuman
{
public:
    /** @brief The sizes are of 0x1401FD120 (read). */
    CActorMachomanLeader(void);

    /** @brief 162: 0x1401FD120 (read): with its model and its numbers it begins to do something. */
    void Begin(void) override;

    /** @brief 372: 0x1401FCFB0 (read). */
    bool HandleStateMessage(const StateMessage& Message) override { return m_Wishes.HandleMessage(Message); }

    bool IsLed(void) const noexcept override;

    /** @brief 157 and 158: 0x1401FE930 and 0x1401FFA60 (read): first what it wants, then how it moves. */
    bool ExecuteFourth(float Seconds) override;
    void UpdateModel(float Seconds) override;

private:
    CStateMachine<CActorVehicle> m_Wishes; // +0x16E58
};

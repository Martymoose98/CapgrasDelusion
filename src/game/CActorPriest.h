#pragma once

#include "game/CActorShade.h"

/**
 * @brief The priest of the shades (FMP010), who floats. Class name from RTTI. Built so far: it stands, is hit and dies. In retail it is no
 * CActorHuman but has states of its own for somebody who floats (CStateDamage_Float and the like).
 */
class CActorPriest final : public CActorShade
{
public:
    /** @brief 0x140222D00 and 0x140225980 (read). */
    CActorPriest(void);

    const char* GetOwnMotionName(MotionNumber Number) const noexcept override;

    void StartBattle(CStateMachine<CActorVehicle>& Wishes) override;
};

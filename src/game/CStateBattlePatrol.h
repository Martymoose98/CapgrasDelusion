#pragma once

#include <cstdint>

#include "game/CStateMachine.h"
#include "libtp/math/KMath.h"

class CActor;
class CActorVehicle;

/**
 * @brief What somebody does who sees nobody: stands, wanders about, turns back from a wall or an edge, and notices who comes near. Class
 * name from RTTI (CStateBattlePatrol_Human), where it is a template that 25 classes have, giants and armoured ones with small changes.
 */
class CStateBattlePatrol_Human final : public CState<CActorVehicle>
{
public:
    /** @brief Retail's numbers, +0x2C. */
    enum class Deed : int32_t
    {
        Stand = 0,
        LookAway = 1, // from whoever has run into it
        Notice = 2,   // somebody to fight: it turns to them, and then the fight begins
        TurnBack = 3, // from what is in its way
        Wander = 4,
    };

    using CState::CState;

    /** @brief 0x1401E5F80 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401A8D40 (read). */
    void Exit(CActorVehicle& Who) override;

    /**
     * @brief 0x1401A5750 (read). Retail looks farther, and at what is ahead of its feet, only once in twelve seconds on average.
     * @return whether it is time to fight
     */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /**
     * @brief 0x1401A9230 (read) but for the message of the last hit, and for players who sneak: those are noticed only when their slot 71
     * gives a number above 0.
     */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

    Deed GetDeed(void) const noexcept { return m_Deed; }

    /** @brief Where to go from something in the way; no length if the way is free. 0x1402AF000 (read), 0x1402AF3B0 (run in an emulator). */
    static tp::K_MATH::CVector FindWayBack(CActorVehicle& Who);

private:
    /** @brief 7: 0x1401EA5E0 (read). @param Way where it looks then, for LookAway and TurnBack */
    void Begin(CActorVehicle& Who, Deed New, const tp::K_MATH::CVector& Way = {});

    void OnNear(CActorVehicle& Who, const CActor& Other);

    Deed m_Deed = Deed::Stand;
    float m_Eagerness = 0.0f;    // +0x28, percent
    float m_NearDistance = 0.0f; // +0xA0, what it was before
};

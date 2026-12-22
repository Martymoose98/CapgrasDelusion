#pragma once

#include <functional>

#include "game/CStateMachine.h"
#include "game/ScriptAction.h"

class CActorVehicle;

/**
 * @brief A script says what somebody does, one thing after the other. Class name from RTTI: CStateScript_Human<...>, which is one and the
 * same code for people (vtable 0x140B72980) and for the shades with two legs (0x140B2BBE8), so it is no template here. Its messages come
 * from CActorVehicle::DoForScript. Not built: going on when somebody is in the way (the messages 0x3D and 0x3E).
 */
class CStateScript_Human final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    /** @brief 0x1401CDFF0 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401CE5F0 (read). */
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401A69A0 (read): when a thing is done, the script hears of it. It ends only with another state. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief 0x1401D1340 (read). */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    /** @brief One turn of a motion that a script counts. @return whether it was the last one */
    bool HasMotionEnded(CActorVehicle& Who);

    /** @brief What was to be told at the end. Once. */
    void TellScript(void);

    void Stay(CActorVehicle& Who);

    int32_t m_Doing = 0;                // +0x28, the number of the message, 0 for nothing
    std::function<void(void)> m_OnDone; // +0x30, there the number of a waiting call
    int32_t m_CountLeft = 0;            // +0x38, how often the motion still plays; 0 without an end
    bool m_bKeepsPose = false;          // +0x3C, the last one of the motion
    int32_t m_Motion = 0;
    tp::K_MATH::CVector m_Goal;         // +0x40
};

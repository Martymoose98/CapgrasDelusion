#pragma once

#include <cstdint>
#include <optional>

#include "game/CStateMachine.h"

class CActorVehicle;

/**
 * @brief Somebody is spoken to: they turn to the player, then the talk begins, and they stay with it until it is over. Class name from
 * RTTI: CStateEventTalk_Human<CActorHumanNpc> (vtable 0x140B728C0).
 */
class CStateEventTalk_Human final : public CState<CActorVehicle>
{
public:
    /** @param Turns whether they turn at all: who sits or lies does not */
    CStateEventTalk_Human(CActor::Handle Other, int32_t Talk, bool Turns) noexcept
        : CState(kPriority), m_Talk(Talk), m_Other(Other), m_bTurns(Turns)
    {
    }

    /** @brief 0x1402FE4F0 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1402FE6A0 (read). */
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1402FE380 (read). Nothing of this state may be used after it has returned true. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief 0x1402FE720 (read): the motions for a page wait until the turn is over. */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    static constexpr int32_t kPriority = 1;

    enum class Step : int32_t
    {
        Turns = 0,
        Talks = 1,
        IsOver = 2,
        IsLeft = 3, // before it begins, and when another state has taken over
    };

    /** @brief 0x1402FE170 (read). */
    void Begin(CActorVehicle& Who);

    /** @brief 0x1402FE230 (read). */
    void End(CActorVehicle& Who);

    static void HoldGame(bool IsHeld);

    int32_t m_Talk;                      // +0x28
    CActor::Handle m_Other;              // +0x2C
    bool m_bTurns;                       // +0x38
    Step m_Step = Step::IsLeft;          // +0x3C
    std::optional<int32_t> m_NextMotion; // for a page; +0x44 is the message, and retail asks for the name again
};

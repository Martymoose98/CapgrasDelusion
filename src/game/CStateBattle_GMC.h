#pragma once

#include <cstdint>

#include "game/BattleSense.h"
#include "game/CActorGiant.h"
#include "game/CStateMachine.h"
#include "libtp/effect_lib/CEffect.h"

/**
 * @brief How the giant with one eye fights. Class name from RTTI (vtable 0x140B1E6F8), where it is a CStateBattle_Giant and each deed is a
 * state below it: Stay, Approach, Interval, Caution, Patrol, CStateBattleAttack_GMC and CStateBattleRoar_GMC. Not built: Down and
 * FaceBreak, for which this giant counts blows, but nobody tells it of any (nothing in the program sends it the messages 0x32 to 0x35,
 * measured); the shake of the camera when it strikes the ground.
 */
class CStateBattle_GMC final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    /** @brief 0x1401BC180 (read). */
    void Enter(CActorVehicle& Who) override;
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401BA910 (read). It never ends by itself. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    /** @brief Retail's numbers, +0x50. */
    enum class Deed : int32_t
    {
        Stay = 1,
        Attack = 2,
        Approach = 3,
        Pause = 4,
        IsTooFar = 7,
        LookRound = 8,
        Roar = 9,
    };

    /** @brief What a blow does beside its hits, for each of the six. */
    struct Swing;

    static const Swing* FindSwing(GiantMotion Motion) noexcept;

    /** @brief 6: 0x1402D55D0 (read). */
    void Think(CActorVehicle& Who);

    /** @brief 7: 0x1402D5840 and 0x1401BD190 (read). */
    void Begin(CActorVehicle& Who, Deed New, const CActor* pTarget);

    /**
     * @brief CStateBattleApproach_Giant, 0x1401B50E0 and 0x1401B6920, and CStateBattleInterval_Giant, 0x1401B5370 and 0x1401B71A0 (read).
     * They differ only in how long they last.
     */
    void ComeNearer(CActorVehicle& Who, const CActor& Target, Range Seconds);

    /** @brief CStateBattleAttack_GMC: 0x1402D4E60 (read) chooses a blow. */
    GiantMotion ChooseBlow(CActorVehicle& Who, const CActor& Target);

    void Strike(CActorVehicle& Who, GiantMotion Motion, float FromFrame);

    /** @brief 0x1402D2870 (read): what happens at its frames. @return whether the blow is over */
    bool GoOnStriking(CActorVehicle& Who, const CActor* pTarget, float Seconds);

    /** @brief The next blow out of this one, if somebody is still near. In 0x1402D2870 (read). @return whether there is one */
    bool StrikeAgain(CActorVehicle& Who, const CActor& Target, GiantMotion Now);

    void Throw(CActorVehicle& Who, const CActor* pTarget, const Swing& Which) const;
    void Slam(CActorVehicle& Who, const Swing& Which) const;
    void UpdateTrail(CActorVehicle& Who, const Swing& Which);
    void StopTrail(void);

    /** @brief CStateBattleRoar_GMC: 0x1402D4590 (read). @return whether it is over */
    bool GoOnRoaring(CActorVehicle& Who, const CActor* pTarget, float Seconds);
    void Spit(CActorVehicle& Who, const CActor& Target, float Share);

    bool HasPassed(float Frame) const noexcept { return m_FrameBefore < Frame && Frame <= m_Frame; }

    Deed m_Deed = Deed::Stay;
    float m_SecondsLeft = 0.0f;

    // Attack and Roar.
    float m_FrameBefore = 0.0f;
    float m_Frame = 0.0f;
    bool m_bThrows = false;        // +0x4B0: somebody is too far away for its hands
    int32_t m_BlowsInRow = 0;      // +0x4B4
    float m_SparkSeconds = 0.0f;   // since the last one of what burns round its hand
    float m_SpitSeconds = 0.0f;
    bool m_bHasAimed = false;      // +0x2C of CStateBattleRoar_GMC
    tp::effect_lib::CEffectHandle m_Trail;
};

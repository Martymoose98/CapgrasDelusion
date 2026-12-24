#pragma once

#include "game/CActorVehicle.h"
#include "game/CStateMachine.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

struct DamageResult;

/**
 * @brief Somebody with two legs has been hit: flinches, or falls down, lies there for a while and gets up. Class name from RTTI:
 * CStateDamage_Human<...>, whose functions are the same for all shades, so it is no template here. In retail each way of being hit is a
 * state of its own below this one (CStateDamageNormal_Human, CStateDamageDown_Human and so on). Not built: being thrown through the air,
 * which is a fall here; guarding; the electric blows and the lances of magic.
 */
class CStateDamage_Human final : public CState<CActorVehicle>
{
public:
    /** @brief Takes out of the hit what counts. 0x1401AAC90 (read). */
    CStateDamage_Human(const DamageResult& Result, const CActorVehicle& Who);

    /** @brief 0x1401FD470 and 0x1401FF710 (read). */
    void Enter(CActorVehicle& Who) override;
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401A5B60 (read): then the actor goes back to its own state. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    enum class Step : uint8_t
    {
        Flinches,
        Falls,
        Lies,
        GetsUp,
        Over,
    };

    /** @brief 0x1401CC6D0 (read). */
    void Flinch(CActorVehicle& Who);

    /** @brief 0x1401A7DD0 and 0x1401C37A0 (read). */
    void Fall(CActorVehicle& Who);

    tp::K_MATH::CVector m_Push; // +0x70, away from whoever has hit it
    int32_t m_LostLife = 0;     // +0xA0
    Step m_Step = Step::Flinches;
    float m_LieSeconds = 0.0f; // +0x140 of CStateDamageDown_Human
    bool m_bFromBehind = false;
};

/**
 * @brief Somebody has lost their last life: the last motion, a moment, and then they fade away. Class name from RTTI: CStateDead_Human<...>
 * with CStateDeadNormal_Human<...> in it. Not built: the ways to die in the air, by a lance and as a stone.
 */
class CStateDead_Human final : public CState<CActorVehicle>
{
public:
    explicit CStateDead_Human(const CActorVehicle& Who);

    /** @brief 0x1401FD660, 0x1401E6790 and 0x1401E6AF0 (read), but for what it leaves behind. */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401A62B0 (read). True never: the actor is gone before that. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    static constexpr float kFadeSeconds = 3.0f; // 0x1401FBAF0

    bool m_bWasLying = false;
    bool m_bHasEnded = false;
    /** @brief Ours, for people: who has no fall of their own gets that of the guards, fitted to their bones. */
    void BorrowFall(CActorVehicle& Who);

    bool m_bStaysLying = false;                                // ours, for people
    bool m_bBorrows = false;                                   // ours: waits for the guards' model
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Lender;     // it
    float m_WaitSeconds = 0.0f; // +0x8C
    float m_FadeSeconds = kFadeSeconds;
    float m_FadeLeft = kFadeSeconds;
};

/** @brief Its blow was turned back: it staggers for a motion. Class name from RTTI, 0x1401CDD90 and 0x1401A68F0 (read). */
class CStateFlick_Human final : public CState<CActorVehicle>
{
public:
    using CState::CState;

    void Enter(CActorVehicle& Who) override;
    bool Execute(CActorVehicle& Who, float Seconds) override;
};

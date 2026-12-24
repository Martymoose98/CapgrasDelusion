#pragma once

#include <cstdint>

#include "game/CActorHansel.h"
#include "game/CStateMachine.h"

/**
 * @brief Hears what no other state has heard. Class name from RTTI, where it is a template with the class of the actor, and one for this one
 * below it (CStateGlobal_HANSEL, vtable 0x140B23A78).
 */
class CStateGlobal_Hansel final : public CState<CActorVehicle>
{
public:
    explicit CStateGlobal_Hansel(CActorHansel& Whose) noexcept : m_Whose(Whose) {}

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }

    /** @brief 0x1402B7FC0 and 0x1401DC5A0 (read). */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    void TakeBlow(CActorVehicle& Who, int32_t Number, const DamageResult& Result);

    CActorHansel& m_Whose;
};

/**
 * @brief A blow has met its guard, which only shakes it, or has broken it. Class name from RTTI: CStateGuardHit_Hansel and
 * CStateGuardBreak_Human, both below CStateDamage_Hansel there.
 */
class CStateGuardHit_Hansel final : public CState<CActorVehicle>
{
public:
    CStateGuardHit_Hansel(CActorHansel& Whose, bool IsBroken) noexcept : CState(kPriority), m_Whose(Whose), m_bIsBroken(IsBroken) {}

    /** @brief 0x1401CDEA0 and 0x1401CDDF0 (read). */
    void Enter(CActorVehicle& Who) override;
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief 0x1401D11D0 (read): one more blow, and it may strike back at once. */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    static constexpr int32_t kPriority = 4;

    CActorHansel& m_Whose;
    bool m_bIsBroken;
};

/**
 * @brief It is blown away and lies there with a mark on it. Once that is broken the script goes on; once its time is over it gets up with a
 * part of its life. Class names from RTTI: CStateActionMarker_Hansel with CStateActionMarkerTumble_Hansel and CStateActionMarkerDown_Hansel
 * in it.
 */
class CStateActionMarker_Hansel final : public CState<CActorVehicle>
{
public:
    /** @param Percent the strength of the mark, by the full life. @param ShareAfterwards of the life, when its time is over */
    CStateActionMarker_Hansel(CActorHansel& Whose, const DamageResult& Result, int32_t Percent, float ShareAfterwards);

    /** @brief 0x1401DB040, 0x1401CACA0 and 0x1401CC8B0 (read, but for hits that say themselves how far they throw). */
    void Enter(CActorVehicle& Who) override;
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401C73D0 and 0x1401D8230 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief 0x1401CE7F0 (read). */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    enum class Step : uint8_t
    {
        Flies,
        Lands,
        Lies,
        Rises,
        Over,
    };

    static constexpr int32_t kPriority = 6;

    void BringMark(void) const;

    CActorHansel& m_Whose;
    tp::K_MATH::CVector m_Direction; // away from whoever has hit it
    float m_Force;                   // of that blow, 0 to 1
    int32_t m_Percent;               // +0x90
    float m_ShareAfterwards;         // +0x94
    Step m_Step = Step::Flies;
    bool m_bIsOtherWay = false; // of the two ways to be blown away
    bool m_bIsBroken = false;
    bool m_bIsOver = false;
};

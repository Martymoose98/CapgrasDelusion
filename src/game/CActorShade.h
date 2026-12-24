#pragma once

#include "game/CActorVehicle.h"
#include "game/CStateMachine.h"

/**
 * @brief What the shades that are built have in common: they want something, are hit, and die. Ours: in retail each class has the same code
 * once more, out of templates (CMainState<CActorSmallmanSword>, CStateGlobal_SMS and so on).
 */
class CActorShade : public CActorHuman
{
public:
    /** @brief The numbers that a class gives to its actors: its constructor, and slot 162. */
    struct Build
    {
        float m_WaistHeight = 0.0f; // +0x1C4
        float m_Radius = 0.0f;      // +0x14B0
        float m_HitRadius = 0.0f;   // +0x14B4
        float m_Weight = 0.0f;      // +0x14C0
        CParamSetForVehicle::Distances m_Distances;
        Bulk m_Bulk = Bulk::Small;
        float m_NearDistance = 0.0f; // +0x14BC, metres
    };

    /** @brief 162: with its model and its numbers it begins to do something. */
    void Begin(void) override;

    /** @brief 70: whom enemies strike. */
    uint32_t GetTargets(void) const noexcept override { return Kind_Player | Kind_Companion | Kind_Unknown10 | Kind_Unknown800; }

    /** @brief 180: 0x140199A50 (read), of its messages only the one for a blow that was turned back. */
    int32_t HandleMessage(const ActorMessage& Message) override;

    /** @brief 372: 0x1401FCFB0 (read). */
    bool HandleStateMessage(const StateMessage& Message) override { return m_Wishes.HandleMessage(Message); }

    bool IsLed(void) const noexcept override;

    /** @brief 157 and 158: 0x1401FE930 and 0x1401FFA60 (read): first what it wants, then how it moves. */
    bool ExecuteFourth(float Seconds) override;
    void UpdateModel(float Seconds) override;

    /** @brief It fights. Not for one whose numbers say that it does not. */
    virtual void StartBattle(CStateMachine<CActorVehicle>& Wishes) = 0;

protected:
    explicit CActorShade(const Build& Numbers);

    /** @brief Whether each hit that costs life makes it flinch, and not only one of some weight. */
    virtual bool FlinchesAlways(void) const noexcept { return false; }

    friend class CStateGlobal_Shade;

    /** @brief A hit with the actor's own strength, from one place of its model to another. In every class's 331. */
    EnemyHit MakeHit(int32_t FirstPart, int32_t LastPart, int32_t BallCount) const;

    /** @brief Where it was put. */
    const tp::K_MATH::CVector& GetStart(void) const noexcept { return m_Start; }

private:
    CStateMachine<CActorVehicle> m_Wishes; // +0x16E50 and on, by the class
    tp::K_MATH::CVector m_Start;
};

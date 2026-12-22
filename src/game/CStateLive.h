#pragma once

#include <cstdint>
#include <optional>

#include "game/CStateMachine.h"
#include "libtp/math/KMath.h"

class CActorVehicle;

/** @brief How somebody spends the time when nobody wants anything of them. Columns 15 to 17 of the people's sheet; +0x16920. */
struct LifePlan
{
    /** @brief Retail's numbers. Of 450 people 374 have none, which is Stays, 49 wander, 23 go between two places, 4 circle (measured). */
    enum class Kind : int32_t
    {
        Stays = 0,
        Wanders = 1,
        GoesBetween = 2, // two places of the net of paths, both in one number
        Circles = 3,     // round a point of the map's table
    };

    static constexpr uint32_t kNoGoal = 0xFFFFFFFF;

    /** @brief The point of the net that they go to now: at first one of the two by chance. 0x1402A5B90 (read). */
    uint32_t GetGoal(void) noexcept;

    /** @brief And then back to the other. 0x1402A5A60 (read). */
    void TurnRound(void) noexcept;

    Kind m_Kind = Kind::Stays;
    int32_t m_Place = 0; // the number of a point; of two places in the net: 712 for its points 7 and 12
    float m_Size = 0.0f; // the radius of a circle; of wandering how many seconds, 0 for ten
    float m_Yaw = 0.0f;  // where they look when they stand. +0x1692C
    tp::K_MATH::CVector m_Home; // where they were put. +0x14FE0
    uint32_t m_Goal = kNoGoal;  // the upper half of retail's m_Place
};

/**
 * @brief What people do by themselves, one of the four plans. Class name from RTTI: CStateLive_Human<CActorHumanNpc> (vtable 0x140B28030).
 * It has a machine of its own for the state of the plan.
 */
class CStateLive_Human final : public CState<CActorVehicle>
{
public:
    /** @param AfterTalk then they stand from the first frame of their motion on, else from any. +0x50 */
    CStateLive_Human(CActorVehicle& Who, LifePlan& Plan, bool AfterTalk) noexcept
        : m_Ways(Who), m_Plan(Plan), m_bIsAfterTalk(AfterTalk)
    {
    }

    void Enter(CActorVehicle& Who) override;
    void Exit(CActorVehicle& Who) override;

    /** @brief 0x1401EC9E0 (read). It is never over. */
    bool Execute(CActorVehicle& Who, float Seconds) override;
    void LastUpdate(CActorVehicle& Who) override;
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    /** @brief 6: 0x1401EFDC0 (read). */
    void Choose(void);

    CStateMachine<CActorVehicle> m_Ways; // +0x18
    LifePlan& m_Plan;
    float m_Seconds = 0.0f; // of this frame
    bool m_bIsAfterTalk;
};

/** @brief Stands, and turns back when somebody has turned them. Class name from RTTI (vtable 0x140B28070). */
class CStateLiveStay_Human final : public CState<CActorVehicle>
{
public:
    CStateLiveStay_Human(const LifePlan& Plan, bool AfterTalk) noexcept : m_Plan(Plan), m_bIsAfterTalk(AfterTalk) {}

    /** @brief 0x1401EE9B0 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401ECCB0 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    /** @brief 6: 0x1401F0540 (read), its two numbers. */
    void Stand(CActorVehicle& Who, bool BeginsAnywhere);
    void TurnBack(CActorVehicle& Who, bool BeginsAnywhere);

    const LifePlan& m_Plan;
    bool m_bIsAfterTalk;   // +0x30
    bool m_bTurns = false; // +0x28
};

/**
 * @brief Stands a while, turns, walks a while, and looks out for walls and drops. Class name from RTTI (vtable 0x140B28140). Not built: that
 * they stand or turn first when somebody is in their way (0x140195EA0 keeps a list of who is near).
 */
class CStateLiveWander_Human final : public CState<CActorVehicle>
{
public:
    explicit CStateLiveWander_Human(const LifePlan& Plan) noexcept : m_Plan(Plan) {}

    /** @brief 0x1401EE9F0 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401ED030 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief 0x1401EEEC0 (read): what they do at a wall, when somebody has run into them, and when they have left their area. */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override;

private:
    /** @brief +0x28. */
    enum class Doing : int32_t
    {
        Stands = 0,
        Turns = 1,
        Walks = 2,
        GoesHome = 3,
        StepsAside = 4,
    };

    /** @brief Whether a wall or a drop is near ahead, and which way leads out. 0x1402AF000 and 0x1402AF3B0 (read). */
    static std::optional<tp::K_MATH::CVector> FeelAhead(CActorVehicle& Who);

    /** @brief 6: 0x1401F0010 (read). */
    void Choose(CActorVehicle& Who);

    /** @brief 7: 0x1401F0750 (read). */
    void Begin(CActorVehicle& Who, Doing What);

    float GetInterval(void) const noexcept;

    const LifePlan& m_Plan;
    Doing m_Doing = Doing::Stands;
    tp::K_MATH::CVector m_Way;  // +0x90, where to turn
    float m_WalkSeconds = 0.0f; // +0xA0
    uint32_t m_Frame = 0;       // retail has one count for all, and each their own turn in it
};

/** @brief Runs round a point. Class name from RTTI (vtable 0x140B28188). */
class CStateLiveCircle_Human final : public CState<CActorVehicle>
{
public:
    CStateLiveCircle_Human(const LifePlan& Plan, const tp::K_MATH::CVector& Center) noexcept : m_Plan(Plan), m_Center(Center) {}

    void Enter(CActorVehicle& Who) override { Choose(Who); }

    /** @brief 0x1401ECA70 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    /** @brief +0x28. */
    enum class Doing : int32_t
    {
        TurnsToRing = 2,
        GoesToRing = 3,
        TurnsAlong = 4,
        Circles = 5,
    };

    /** @brief 6: 0x1401EFF00 (read). */
    void Choose(CActorVehicle& Who);

    /** @brief 7: 0x1401F0240 (read). */
    void Begin(CActorVehicle& Who, Doing What);

    float GetDistance(const CActorVehicle& Who) const noexcept;

    const LifePlan& m_Plan;
    tp::K_MATH::CVector m_Center;
    Doing m_Doing = Doing::TurnsToRing;
};

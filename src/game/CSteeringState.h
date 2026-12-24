#pragma once

#include "game/CActor.h"
#include "game/CStateMachine.h"
#include "libtp/math/KMath.h"

class CActorVehicle;

/**
 * @brief How a person or an enemy moves while a state of theirs wants something. Class name from RTTI (CSteeringState<CActorVehicle>);
 * there are 113 kinds of it, most for one kind of enemy. The fields have retail's defaults (0x140305F90, 0x1401C1200; read).
 */
class CSteeringState : public CState<CActorVehicle>
{
public:
    using CState::CState;

    float m_TimeLimit = -1.0f;  // +0x18, seconds; none below 0
    float m_GoRate = 1.0f;      // +0x1C, parts of the speeds
    float m_TurnRate = 1.0f;    // +0x20
    float m_MotionSpeed = 1.0f; // +0x24
    float m_BlendSeconds = 0.4f; // +0x2C
    bool m_bAtOnce = false;     // +0x30, begins its motion anew

protected:
    bool IsTimeOver(void) const noexcept { return m_TimeLimit >= 0.0f && GetTime() >= m_TimeLimit; }
};

/**
 * @brief Plays one motion, a little faster or slower than others do, so that people who stand together do not move as one. Class name from
 * RTTI (vtable 0x140B17DC8).
 */
class CSteeringStay final : public CSteeringState
{
public:
    /** @param BeginsAnywhere in the motion, by chance, or at its first frame. +0x40 */
    CSteeringStay(int32_t Motion, bool BeginsAnywhere) noexcept : m_Motion(Motion), m_bBeginsAnywhere(BeginsAnywhere) {}

    /** @brief 0x1403084E0 (read). */
    void Enter(CActorVehicle& Who) override;
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    int32_t m_Motion; // +0x38, among those of the model
    bool m_bBeginsAnywhere;
};

/** @brief Stands still. Class name from RTTI (vtable 0x140B21308). */
class CSteeringStay_Human final : public CSteeringState
{
public:
    /** @brief 0x140311500 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1401A6CB0 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;
};

/** @brief Turns round on the spot until it looks at a place. Class name from RTTI. */
class CSteeringTurn : public CSteeringState
{
public:
    explicit CSteeringTurn(const tp::K_MATH::CVector& Goal) noexcept : m_Goal(Goal) {}

    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1403074D0 with 0x140308C80 and 0x140309160 (read), but for the motions of a turn by half a circle. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

protected:
    /** @brief 6: 0x1403111F0 and 0x140310C30 (read) say which motions there are for it. */
    virtual void PlayTurn(CActorVehicle& Who, bool IsToLeft) = 0;

private:
    tp::K_MATH::CVector m_Goal; // +0x40
    float m_LastSide = 0.0f;    // on which side the goal was a frame ago
};

/** @brief That of who has two legs. Class name from RTTI (vtable 0x140B21398). */
class CSteeringTurn_Human final : public CSteeringTurn
{
public:
    using CSteeringTurn::CSteeringTurn;

protected:
    void PlayTurn(CActorVehicle& Who, bool IsToLeft) override;
};

/**
 * @brief Keeps turning to somebody while a motion of whoever moves goes on: how a blow follows the one it is meant for. Class name from
 * RTTI (vtable 0x140B74518). Its kinds can also turn on the spot, and end when they look there; those have classes of their own here.
 */
class CSteeringLook : public CSteeringState
{
public:
    explicit CSteeringLook(const CActor& Whom) noexcept : m_Whom(Whom.GetHandle()), m_Place(Whom.GetPosition()) {}
    explicit CSteeringLook(const tp::K_MATH::CVector& Place) noexcept : m_Place(Place) {}

    bool m_bGoesByMotion = true; // +0x34, or stands where it is
    float m_NearEnough = -1.0f;  // +0x50, radians: it is done as soon as it looks there but for so much; never below 0

    /** @brief 0x140308230 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140307030 with 0x140308C10 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    CActor::Handle m_Whom;       // +0x38
    tp::K_MATH::CVector m_Place; // +0x40, where that one was last, or the place itself
};

/**
 * @brief The same on the spot: the legs move only while the body turns. Class name from RTTI (vtable 0x140B21340), of who has two legs.
 */
class CSteeringLook_Human final : public CSteeringLook
{
public:
    using CSteeringLook::CSteeringLook;

    /** @brief 0x140311390 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140308C80 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    float m_YawBefore = 0.0f;
    float m_FrameBefore = 0.0f; // of the motion
    bool m_bIsBackwards = false;
};

/**
 * @brief One step back or aside, the eyes on somebody. Class name from RTTI (vtable 0x140B6F308), of the small shades; other classes have
 * steps of their own.
 */
class CSteeringStep_Smallman final : public CSteeringLook
{
public:
    /** @brief Retail's numbers, +0x70, those of BattleSense::Quarter with the ones that do not come from there. */
    enum class Side : int32_t
    {
        Back = 1,
        Left = 2,
        Right = 3,
    };

    /** @brief 0x1402F2720 (read). */
    CSteeringStep_Smallman(const CActor& Whom, Side Where) noexcept;

    /** @brief 0x1402F3420 with 0x140308230 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x1402DFDB0 with 0x140307030 (read): until the motion is over. */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    Side m_Side; // +0x70
};

/**
 * @brief Walks on, a little to the left and to the right by chance. Class name from RTTI (vtable 0x140B25EB0): Reynolds' wandering, with a
 * goal on a small circle far ahead.
 */
class CSteeringWander_Human final : public CSteeringState
{
public:
    /** @brief 0x1403116D0 with 0x140308AD0 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140307710 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    tp::K_MATH::CVector m_Offset; // +0x70, on the circle
};

/** @brief Walks on and turns to a direction meanwhile, until it looks there. Class name from RTTI (vtable 0x140B25F00). */
class CSteeringAvoid_Human final : public CSteeringState
{
public:
    /** @param Way of the length 1. 0x140305CD0 (read) */
    explicit CSteeringAvoid_Human(const tp::K_MATH::CVector& Way) noexcept;

    /** @brief 0x140311310 with 0x140307E50 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140306C10 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

private:
    tp::K_MATH::CVector m_Way; // +0x40
    float m_NearEnough;        // +0x50, a cosine
};

/** @brief Runs round a place, always at the same distance. Class name from RTTI (vtable 0x140B25E70). */
class CSteeringCircle_Human final : public CSteeringState
{
public:
    CSteeringCircle_Human(const tp::K_MATH::CVector& Center, float Radius) noexcept : m_Center(Center), m_Radius(Radius) {}

    /** @brief 0x1403117D0 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140306CD0 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief Back onto the circle, by a little. 0x14030A080 (read). */
    void LastUpdate(CActorVehicle& Who) override;

    /** @brief Where to go for who has the middle in this direction: the one side of two that children take (0x1401F0240, read). */
    static tp::K_MATH::CVector GetWayAlong(const tp::K_MATH::CVector& ToCenter) noexcept { return { ToCenter.m_Z, 0.0f, -ToCenter.m_X }; }

private:
    tp::K_MATH::CVector m_Center; // +0x40
    float m_Radius;               // +0x54
};

/** @brief Walks or runs to a place, straight ahead. Class name from RTTI. */
class CSteeringSeek : public CSteeringState
{
public:
    CSteeringSeek(const tp::K_MATH::CVector& Goal, bool Runs) noexcept : m_Goal(Goal), m_bRuns(Runs) {}

    /** @brief 0x140311440, 0x1403119A0 and 0x140309F20 (read). */
    void Enter(CActorVehicle& Who) override;

    /** @brief 0x140307390 (read). */
    bool Execute(CActorVehicle& Who, float Seconds) override;

    /** @brief Another goal, all else as it is. */
    void SetGoal(const tp::K_MATH::CVector& Goal) noexcept { m_Goal = Goal; }

    float m_Near = -1.0f;        // +0x50, from how near it is there; below 0 only when it has gone past
    bool m_bLimitsTime = false;  // +0x60, to twice the time that the way takes
    bool m_bGoesByMotion = true; // +0x34, or as fast as its class walks or runs, whatever the motion does

protected:
    /** @brief The number of the motion for it, as CActorVehicle::MotionNumber. */
    virtual int32_t GetGoingMotion(bool Runs) const noexcept = 0;

private:
    /** @brief 6: 0x140307A10 (read). */
    bool IsThere(const CActorVehicle& Who) const noexcept;

    /** @brief 7: slower when it is near and looks elsewhere. 0x1403093B0 (read). */
    void SlowDown(CActorVehicle& Who);

    void Begin(CActorVehicle& Who);

    tp::K_MATH::CVector m_Goal;   // +0x40
    tp::K_MATH::CVector m_Before; // where it was a frame ago; retail's actors keep their last places at +0xE8
    bool m_bRuns;                 // +0x31
};

/** @brief That of who has two legs. Class name from RTTI (vtable 0x140B76A20). */
class CSteeringSeek_Human final : public CSteeringSeek
{
public:
    using CSteeringSeek::CSteeringSeek;

protected:
    int32_t GetGoingMotion(bool Runs) const noexcept override;
};

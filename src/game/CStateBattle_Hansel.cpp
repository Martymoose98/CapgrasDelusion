#include "game/CStateBattle_Hansel.h"

#include <algorithm>
#include <numbers>
#include <utility>

#include "capgras/Log.h"
#include "game/ActionMarkers.h"
#include "game/ActorMotion.h"
#include "game/BattleSense.h"
#include "game/BulletAims.h"
#include "game/BulletMan.h"
#include "game/CAudioMan.h"
#include "game/CSteeringState.h"
#include "game/CameraShaker.h"
#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/DamageMan.h"
#include "game/GameRandom.h"
#include "game/PlaceMath.h"
#include "game/ScreenEffects.h"
#include "game/ScriptCallbacks.h"
#include "game/SnowEffectMan.h"
#include "game/StateMessages.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;
using Quarter = BattleSense::Quarter;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

static constexpr float kThirtyDegrees = kPi / 6.0f;
static constexpr float kFortyFiveDegrees = kPi / 4.0f;

// Places of its model.
static constexpr int32_t kGrip = 0; // of the spear, which points along the third axis
static constexpr int32_t kPoint = 1;
static constexpr int32_t kOtherFist = 3;
static constexpr int32_t kElbow = 52;
static constexpr int32_t kTip = 57;

static constexpr uint32_t kSpark = 180;
static constexpr uint32_t kSparkSound = 52058;
static constexpr uint32_t kGatherSound = 52072;

// What scripts hear.
static constexpr int32_t kChangesGuard = 244;
static constexpr int32_t kCriesOut = 245;
static constexpr int32_t kShoots = 246;
static constexpr int32_t kDashes = 247;

static CVector GetAhead(const CActor& Who) noexcept { return Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn); }

static CVector GetPlaceOf(const CMatrix& Matrix) noexcept { return Matrix.GetColumn(tp::K_MATH::kTranslationColumn); }

/** @brief As strong as its magic. */
static float GetStrength(const CActorVehicle& Who) noexcept
{
    static constexpr float kLeast = 0.1f;

    return std::max(static_cast<float>(Who.GetNumbers().GetMagicAttack_maybe()), kLeast);
}

/** @brief A camera that feels the ground shake: 0x1402B0B10 (read) asks for its motion 6, the weaker the farther it is. */
static void ShakeGround(void)
{
    capgras::NotBuilt(0x1403466D0, "the motions of the camera that the program holds itself (a boss that strikes the ground)");
}

/** @brief A deed of its own, below the battle. */
class HanselDeedState : public CState<CActorVehicle>
{
public:
    explicit HanselDeedState(CActorHansel& Whose) noexcept : m_Whose(Whose) {}

    bool Execute(CActorVehicle& Who, float Seconds) final
    {
        m_Frame = Who.GetMotionFrame();
        const bool IsOver = GoOn(Who, Seconds);
        m_FrameBefore = Who.GetMotionFrame();

        return IsOver;
    }

protected:
    /** @return whether it is over */
    virtual bool GoOn(CActorVehicle& Who, float Seconds) = 0;

    /** @brief Whether the motion has gone over a frame since the last picture. */
    bool HasPassed(float Which) const noexcept { return m_FrameBefore < Which && m_Frame >= Which; }
    bool IsBetween(float From, float To) const noexcept { return m_Frame >= From && m_Frame <= To; }

    static void Play(CActorVehicle& Who, MotionNumber Number, float BlendSeconds, float Speed = 1.0f)
    {
        Who.PlayNumber(Number, { .m_Speed = Speed, .m_BlendSeconds = BlendSeconds, .m_bLoops = false, .m_bAnew = true });
    }

    /** @brief Keeps its eyes on the target while a motion of its own goes on. @return null without a target */
    static CSteeringLook* LookAtTarget(CActorVehicle& Who, bool GoesByMotion)
    {
        const CActor* const pTarget = Who.FindTarget();

        if (pTarget == nullptr)
        {
            Who.GetSteering().Stop();

            return nullptr;
        }

        CSteeringLook& Look = Who.GetSteering().Change<CSteeringLook>(*pTarget);
        Look.m_bGoesByMotion = GoesByMotion;

        return &Look;
    }

    CActorHansel& m_Whose;

private:
    float m_Frame = 0.0f;
    float m_FrameBefore = -1.0f;
};

// ---- waiting ---------------------------------------------------------------------------------------------------------------------------

static constexpr Range kStaySeconds = { 1.0f, 2.0f };

/** @brief CStateBattleStay_Hansel: 0x1401CBB10 (read). */
class CStateBattleStay_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    void Enter(CActorVehicle& Who) override
    {
        if (const CActor* const pTarget = Who.FindTarget())
        {
            Who.GetSteering().Change<CSteeringLook_Human>(*pTarget).m_TimeLimit = kStaySeconds.Draw();
        }
        else
        {
            Who.GetSteering().Change<CSteeringStay_Human>().m_TimeLimit = kStaySeconds.Draw();
        }
    }

protected:
    bool GoOn(CActorVehicle& Who, float /*Seconds*/) override { return Who.GetSteering().IsDone(); }
};

/** @brief CStateBattleWait_Hansel: 0x1401CBE40 (read). It is of stone, until the script says otherwise. */
class CStateBattleWait_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    void Enter(CActorVehicle& Who) override
    {
        Who.PlayNumber(MotionNumber::Stand, { .m_BlendSeconds = 0.0f, .m_bAnew = true });
        Who.GetRunner().SetMotionSpeed(0.0f, true);
    }

    void Exit(CActorVehicle& Who) override { Who.GetRunner().SetMotionSpeed(1.0f, true); }

protected:
    bool GoOn(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }
};

/** @brief In 0x1401DDEA0 (read): the class 41 while the other one still fights. It does not fade away. */
class HanselLiesDead final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    void Enter(CActorVehicle& Who) override
    {
        Who.PlayIndexAndStop(Who.GetMotion().Find("_ev_dead01"), { .m_BlendSeconds = 0.0f });

        if (Who.IsAlive())
        {
            Who.Kill();
        }
    }

protected:
    bool GoOn(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }
};

/** @brief CStateBattleApproach_Hansel: 0x1401CB1A0 with 0x1402B8F90 (read), but for the messages 61 and 62: who is in the way makes room. */
class CStateBattleApproach_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    void Enter(CActorVehicle& Who) override
    {
        static constexpr Range kNear = { 0.9f, 1.0f }; // parts of the reach of its blows
        static constexpr Range kSeconds = { 2.0f, 5.0f };

        const CActor* const pTarget = Who.FindTarget();

        if (pTarget == nullptr)
        {
            Who.GetSteering().Change<CSteeringStay_Human>().m_TimeLimit = kStaySeconds.Draw();

            return;
        }

        CSteeringSeek_Human& Seek = Who.GetSteering().Change<CSteeringSeek_Human>(pTarget->GetPosition(), true);
        Seek.m_Near = Who.GetNumbers().GetAttackReach() * kNear.Draw();
        Seek.m_TimeLimit = kSeconds.Draw();
        Seek.m_MotionSpeed = m_Whose.GetApproachSpeed();
    }

protected:
    bool GoOn(CActorVehicle& Who, float /*Seconds*/) override
    {
        // Retail's steering knows whom it follows.
        auto* const pSeek = dynamic_cast<CSteeringSeek*>(Who.GetSteering().GetCurrent());

        if (const CActor* const pTarget = Who.FindTarget(); pSeek != nullptr && pTarget != nullptr)
        {
            pSeek->SetGoal(pTarget->GetPosition());
        }

        return Who.GetSteering().IsDone();
    }
};

// ---- blows -----------------------------------------------------------------------------------------------------------------------------

/** @brief CStateBattleAttack_HANSEL (vtable 0x140B61640): one of three blows, and what comes out of the ground when it is in a rage. */
class CStateBattleAttack_Hansel final : public HanselDeedState
{
public:
    CStateBattleAttack_Hansel(CActorHansel& Whose, MotionNumber Blow) noexcept : HanselDeedState(Whose), m_Blow(Blow) {}

    /** @brief 0x1401CB4D0 (read). */
    void Enter(CActorVehicle& Who) override
    {
        static constexpr Range kTurnRate = { 0.2f, 0.3f };
        static constexpr float kBlendSeconds = 0.4f;

        Who.GetSteering().Stop();
        Who.GetRunner().GoByMotion(1.0f, true);
        Play(Who, m_Blow, kBlendSeconds);
        Who.GetAttacker().Start();

        if (CSteeringLook* const pLook = LookAtTarget(Who, true))
        {
            pLook->m_TurnRate = kTurnRate.Draw();
        }
    }

    void Exit(CActorVehicle& Who) override { Who.GetAttacker().Stop(); }

    /** @brief 0x1402B5640 (read). */
    bool HandleMessage(CActorVehicle& /*Who*/, const StateMessage& Message) override
    {
        m_bHasHit = m_bHasHit || Message.m_Number == StateMessage::kHasHit;

        return false;
    }

protected:
    /** @brief 0x1402B6B00 (read). */
    bool GoOn(CActorVehicle& Who, float /*Seconds*/) override
    {
        static constexpr auto kDown = static_cast<MotionNumber>(10);
        static constexpr auto kRound = static_cast<MotionNumber>(11);
        static constexpr float kGround = 128.0f; // frames
        static constexpr float kRoundEnd = 100.0f;
        static constexpr float kThrustEnd = 120.0f;
        static constexpr float kSparkFrames = 20.0f;

        if (m_Whose.GetMood() != CActorHansel::Mood::Rages)
        {
            return Who.HasMotionEnded();
        }

        if (m_Blow == kDown)
        {
            if (HasPassed(kGround))
            {
                RaisePillars(Who);
            }

            return Who.HasMotionEnded();
        }

        const float End = m_Blow == kRound ? kRoundEnd : kThrustEnd;

        if (IsBetween(End - kSparkFrames, End) || HasPassed(End))
        {
            const CMatrix Place = Who.GetPartPlace(kTip);
            const CVector Point = GetPlaceOf(Place);
            SnowEffectMan::GetInstance().CreateByNumber(kSpark, Place);
            CAudioMan::GetInstance().PlaySe(kSparkSound, &Point);
        }

        if (HasPassed(End) && GoesOn(Who))
        {
            m_Blow = kDown;
            m_bHasHit = false;
            Enter(Who);

            return false;
        }

        return Who.HasMotionEnded();
    }

private:
    /** @brief Whoever is out of reach of a blow that has missed gets one that reaches further, at once. */
    bool GoesOn(CActorVehicle& Who) const
    {
        static constexpr float kFar = 2.0f; // times its reach

        const CActor* const pTarget = Who.FindTarget();

        return !m_bHasHit && pTarget != nullptr && Who.GetHabits().m_AttackWish >= BattleSense::DrawPercent() &&
               BattleSense::GetDistance(Who, *pTarget) > Who.GetNumbers().GetAttackReach() * kFar &&
               BattleSense::GetQuarter(Who, pTarget->GetPosition()) == Quarter::Ahead;
    }

    static void RaisePillar(const CActorVehicle& Who, const CMatrix& Place, float Delay)
    {
        static constexpr int32_t kPillar = 213;

        BulletOrder Order;
        Order.m_Flags = DamageFlag_HasDirection;

        BulletShot Shot;
        Shot.m_Number = kPillar;
        Shot.m_Strength = GetStrength(Who);
        Shot.m_Shooter = Who.GetHandle();
        Shot.m_Place = Place;
        Shot.m_pOrder = &Order;
        Shot.m_Delay = Delay;
        BulletMan::GetInstance().Make(Shot);
    }

    static void RaisePillars(CActorVehicle& Who)
    {
        static constexpr float kAbove = 1.0f;
        static constexpr float kDepth = 3.0f;
        static constexpr float kNearEnough = 1.2f; // times the distance at which it keeps

        const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(GetPlaceOf(Who.GetPartPlace(kTip)), kAbove, kDepth);

        if (!Floor.m_bHit)
        {
            return;
        }

        ShakeGround();

        const CActor* const pTarget = Who.FindTarget();
        const CVector Way = tp::K_MATH::Normalize(tp::K_MATH::Cross(tp::K_MATH::Cross(Floor.m_Normal, GetAhead(Who)), Floor.m_Normal));

        if (pTarget != nullptr && BattleSense::GetDistance(Who, *pTarget) <= Who.GetNumbers().GetRollDistance() * kNearEnough)
        {
            RaiseAround(Who, Floor, Way);
        }
        else
        {
            RaiseInRow(Who, Floor, Way, pTarget);
        }
    }

    /** @brief One where the spear has struck, three before it, and three more further away. */
    static void RaiseAround(const CActorVehicle& Who, const CollisionHit& Floor, const CVector& Way)
    {
        static constexpr Range kStep = { 1.8f, 2.2f };
        static constexpr float kEachRing = 0.2f; // seconds
        static constexpr int32_t kRings = 2;

        const CVector Left = tp::K_MATH::Cross(kUp, Way);
        const CVector Ways[] = { Way, tp::K_MATH::Normalize(Way + Left), tp::K_MATH::Normalize(Way - Left) };
        RaisePillar(Who, LookAlong(Way, Floor.m_Normal, Floor.m_Point), 0.0f);

        for (int32_t Ring = 1; Ring <= kRings; ++Ring)
        {
            const auto Steps = static_cast<float>(Ring);

            for (const CVector& Next : Ways)
            {
                RaisePillar(Who, LookAlong(Way, Floor.m_Normal, Floor.m_Point + Next * (kStep.Draw() * Steps)), Steps * kEachRing);
            }
        }
    }

    /** @brief One after the other, each a little further to the target. Without one they go straight ahead. */
    static void RaiseInRow(const CActorVehicle& Who, const CollisionHit& Floor, CVector Way, const CActor* pTarget)
    {
        static constexpr Range kStep = { 1.8f, 2.2f };
        static constexpr Range kBlindStep = { 1.5f, 1.8f };
        static constexpr float kEach = 0.1f; // second
        static constexpr int32_t kCount = 7;
        static constexpr int32_t kBlindCount = 5;
        static constexpr float kMostTurn = kPi / 9.0f; // in one step
        static constexpr float kBehind = -0.7f;        // a cosine: whoever is there is left alone

        CVector Place = Floor.m_Point;

        for (int32_t Index = 0; Index < (pTarget != nullptr ? kCount : kBlindCount); ++Index)
        {
            RaisePillar(Who, LookAlong(Way, Floor.m_Normal, Place), static_cast<float>(Index) * kEach);

            CVector ToTarget = pTarget != nullptr ? pTarget->GetPosition() - Place : CVector{};
            ToTarget.m_Y = 0.0f;

            if (tp::K_MATH::HasLength(ToTarget))
            {
                ToTarget = tp::K_MATH::Normalize(ToTarget);
                Way = tp::K_MATH::DotProduct(ToTarget, Way) > kBehind ? CRunner::StepDirection(Way, ToTarget, kMostTurn) : Way;
            }

            Place = Place + Way * (pTarget != nullptr ? kStep : kBlindStep).Draw();
        }
    }

    MotionNumber m_Blow;    // +0x490
    bool m_bHasHit = false; // +0x4B0
};

/** @brief CStateBattleStrongAttack01_Hansel: its free hand comes down, then the spear. */
class CStateBattleStrongAttack01_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    /** @brief 0x1401CBBB0 (read). */
    void Enter(CActorVehicle& Who) override
    {
        static constexpr auto kStrong = static_cast<MotionNumber>(13);
        static constexpr Range kSpeed = { 1.0f, 1.2f };
        static constexpr float kBlendSeconds = 0.4f;

        Who.GetSteering().Stop();
        Who.GetRunner().GoByMotion(1.0f, true);
        Play(Who, kStrong, kBlendSeconds, kSpeed.Draw());
        Who.GetAttacker().Start();
        LookAtTarget(Who, true);
    }

    void Exit(CActorVehicle& Who) override { Who.GetAttacker().Stop(); }

protected:
    /** @brief 0x1401C6660 (read). */
    bool GoOn(CActorVehicle& Who, float /*Seconds*/) override
    {
        static constexpr float kHandFrame = 130.0f;
        static constexpr float kSpearFrame = 174.0f;

        if (HasPassed(kHandFrame))
        {
            StrikeGround(Who, kOtherFist);
        }

        if (HasPassed(kSpearFrame))
        {
            StrikeGround(Who, kTip);
        }

        return Who.HasMotionEnded();
    }

private:
    static void StrikeGround(const CActorVehicle& Who, int32_t Part)
    {
        static constexpr uint32_t kEffect = 1201;
        static constexpr float kAbove = 1.0f;
        static constexpr float kDepth = 2.0f;

        const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(GetPlaceOf(Who.GetPartPlace(Part)), kAbove, kDepth);

        if (Floor.m_bHit)
        {
            SnowEffectMan::GetInstance().CreateByNumber(kEffect, LookAlong(GetAhead(Who), Floor.m_Normal, Floor.m_Point));
            ShakeGround();
        }
    }
};

// ---- the guard -------------------------------------------------------------------------------------------------------------------------

/**
 * @brief CStateBattleAbsoluteDefense_HANSEL (vtable 0x140B61688): nothing hurts it, until the other one has had enough and takes its place.
 */
class CStateBattleAbsoluteDefense_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    /** @brief 0x1402B7E30 (read). */
    void Enter(CActorVehicle& Who) override
    {
        static constexpr float kBlendSeconds = 0.2f;

        if (const CActorHansel* const pOther = m_Whose.GetOther())
        {
            StateMessages::GetInstance().Send(StateMessage::kOtherGuards, Who, *pOther);
        }

        Who.GetSteering().Stop();
        Who.GetRunner().GoByMotion(1.0f, true);
        Who.GetRunner().StopTurning();

        if (Who.GetPlayingNumber() != ToNumber(HanselMotion::GuardHold))
        {
            Play(Who, ToNumber(HanselMotion::GuardRise), kBlendSeconds);
        }

        m_Whose.RaiseGuard();
        ScriptCallbacks::GetInstance().AnnounceMessage(kChangesGuard);
    }

    /** @brief 0x1401CE2D0 (read). */
    void Exit(CActorVehicle& Who) override
    {
        Who.GetOwnEffects().Remove(kShield);
        m_Whose.LowerGuard();
    }

    /** @brief 0x1402B7F40 (read). */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        if (Message.m_Number == StateMessage::kMayFight)
        {
            m_bIsRelieved = true;
        }

        if (Message.m_Number != StateMessage::kOtherGuards || Message.m_From == Who.GetHandle())
        {
            return false;
        }

        if (m_Whose.GetPhase() == CActorHansel::Phase::Both)
        {
            m_Whose.SetMood(CActorHansel::Mood::Calm);
        }

        m_bIsRelieved = true;

        return true;
    }

protected:
    /** @brief 0x1401C4770 (read). */
    bool GoOn(CActorVehicle& Who, float /*Seconds*/) override
    {
        static constexpr float kBlendSeconds = 0.1f;

        switch (m_Step)
        {
        case Step::Rises:
            if (Who.GetPlayingNumber() == ToNumber(HanselMotion::GuardHold) || Who.HasMotionEnded())
            {
                Who.PlayNumber(ToNumber(HanselMotion::GuardHold), { .m_BlendSeconds = kBlendSeconds });
                Who.GetOwnEffects().Add(Who, kShield, OwnEffects::kAtWaist);
                m_Step = Step::Holds;
            }

            return false;

        case Step::Holds:
            if (const CActor* const pTarget = m_Whose.GuardsOnlyNear() ? Who.FindTarget() : nullptr)
            {
                m_bIsRelieved = m_bIsRelieved || BattleSense::GetDistance(Who, *pTarget) >= Who.GetNumbers().GetDashDistance();
            }

            if (m_bIsRelieved)
            {
                Who.GetOwnEffects().Remove(kShield);
                Play(Who, ToNumber(HanselMotion::GuardFall), kBlendSeconds);
                m_Step = Step::Falls;
            }

            return false;

        case Step::Falls:
            return Who.HasMotionEnded();
        }

        return true;
    }

private:
    enum class Step : uint8_t
    {
        Rises,
        Holds,
        Falls,
    };

    static constexpr uint32_t kShield = 1207;

    Step m_Step = Step::Rises;
    bool m_bIsRelieved = false; // +0x58
};

// ---- the dash --------------------------------------------------------------------------------------------------------------------------

/**
 * @brief CStateBattleDashStab_Hansel (vtable 0x140B24288): it cries out, gathers strength, and dashes at the player with the spear ahead.
 * Whoever strikes the spear back with a strong blow stops it; so does the other one, if that holds its guard in the way.
 */
class CStateBattleDashStab_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    /** @brief 0x1401CB710 (read). */
    void Enter(CActorVehicle& Who) override
    {
        Play(Who, ToNumber(HanselMotion::HowlStart), kBlendSeconds);
        LookAtTarget(Who, false);
        ScriptCallbacks::GetInstance().AnnounceMessage(kCriesOut);
    }

    /** @brief 0x1401DBBC0 (read). */
    void Exit(CActorVehicle& Who) override
    {
        Who.GetOwnEffects().Remove(kStorm);
        Who.GetOwnEffects().Remove(kGathers);
        Who.SetKeepsOthersOut(true);
        m_Whose.SetSpearOut(false);
    }

    /** @brief 0x1401CF1E0 (read). */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        if (Message.m_Number == StateMessage::kHurt)
        {
            const auto& Result = *static_cast<const DamageResult*>(Message.m_pDetails);
            const bool IsParried = Who.IsAlive() && Result.m_Ball == CActorHansel::kSpearBall && Result.m_pHit != nullptr &&
                                   Result.m_pHit->Has(DamageFlag_Throws | DamageFlag_ThrowsFar);

            if (IsParried)
            {
                m_Whose.SetParried();
                BeThrownBack(Who);
            }

            return IsParried;
        }

        if (Message.m_Number == StateMessage::kTouched)
        {
            const CActorHansel* const pOther = m_Whose.GetOther();

            m_bHasMetGuard = m_bHasMetGuard || (pOther != nullptr && Message.m_From == pOther->GetHandle() && pOther->HasGuardUp() &&
                                                IsInWay(Who, *pOther));
        }

        return false;
    }

protected:
    /** @brief 0x1401D84F0 (read). */
    bool GoOn(CActorVehicle& Who, float Seconds) override
    {
        switch (m_Step)
        {
        case Step::Howls:
            if (Who.HasMotionEnded())
            {
                Who.PlayNumber(ToNumber(HanselMotion::Howl), {});
                Who.GetOwnEffects().Add(Who, kGathers, kElbow);
                PlaySoundAt(Who, kGatherSound, kElbow);
                m_Step = Step::Gathers;
            }

            return false;

        case Step::Gathers:
            m_GatherSeconds -= Seconds;

            if (m_GatherSeconds <= 0.0f)
            {
                Who.GetOwnEffects().Remove(kGathers);
                Play(Who, ToNumber(HanselMotion::StabStart), kBlendSeconds);
                m_Step = Step::Starts;
            }

            return false;

        case Step::Starts:
            if (Who.HasMotionEnded())
            {
                Start(Who);
            }

            return false;

        case Step::Dashes:
            Dash(Who, Seconds);

            return false;

        case Step::Slides:
            ShowDust(Who, Seconds);

            if (!tp::K_MATH::HasLength(Who.GetPush()))
            {
                Who.GetOwnEffects().Remove(kStorm);
                Play(Who, ToNumber(HanselMotion::StabEnd), kBlendSeconds);
                m_Step = Step::Ends;
            }

            return false;

        case Step::Bounces:
        case Step::Ends:
            return Who.HasMotionEnded();
        }

        return true;
    }

private:
    enum class Step : uint8_t
    {
        Howls,
        Gathers,
        Starts,
        Dashes,
        Slides,
        Bounces,
        Ends,
    };

    static constexpr uint32_t kGathers = 174;
    static constexpr uint32_t kStorm = 172;
    static constexpr float kBlendSeconds = 0.1f;

    static void PlaySoundAt(const CActorVehicle& Who, uint32_t Number, int32_t Part)
    {
        const CVector Place = GetPlaceOf(Who.GetPartPlace(Part));
        CAudioMan::GetInstance().PlaySe(Number, &Place);
    }

    static bool IsInWay(const CActorVehicle& Who, const CActor& Other)
    {
        static constexpr float kNear = 1.5f;

        const Quarter Where = BattleSense::GetQuarter(Who, Other.GetPosition());

        return (Where != Quarter::Left && Where != Quarter::Right) || BattleSense::GetDistance(Who, Other) < kNear;
    }

    void Start(CActorVehicle& Who)
    {
        static constexpr uint32_t kSound = 52071;
        static constexpr float kBeforeSpear = 3.0f;
        static constexpr float kTurnRate = 0.1f;
        static constexpr int32_t kKind = 2;

        Who.PlayNumber(ToNumber(HanselMotion::Stab), { .m_BlendSeconds = kBlendSeconds });
        ScriptCallbacks::GetInstance().AnnounceMessage(kDashes);
        Who.GetOwnEffects().Add(Who, kStorm, OwnEffects::kAtWaist);
        PlaySoundAt(Who, kSound, OwnEffects::kAtWaist);

        CMatrix Front = Who.GetPartPlace(kPoint);
        Front.SetColumn(tp::K_MATH::kTranslationColumn, GetPlaceOf(Front) + Front.GetColumn(tp::K_MATH::kForwardColumn) * kBeforeSpear);
        SnowEffectMan::GetInstance().CreateByNumber(kStorm, Front);

        if (CSteeringLook* const pLook = LookAtTarget(Who, true))
        {
            pLook->m_TurnRate = kTurnRate;
        }

        Who.SetKeepsOthersOut(false);
        m_Whose.SetSpearOut(true);
        m_Blow = DamageMan::GetInstance().MakeBlow(kKind);
        m_Step = Step::Dashes;
    }

    void Dash(CActorVehicle& Who, float Seconds)
    {
        static constexpr float kTooNear = 3.0f;
        static constexpr float kPush = 0.7f; // metres in 1/60 s
        static constexpr float kPushRate = 0.07f;
        static constexpr float kSparkSeconds = 0.3f; // once in so long, by chance

        Who.SetPush(GetAhead(Who) * kPush, kPushRate);
        Strike(Who);
        ShowDust(Who, Seconds);

        if (m_Whose.GetMood() == CActorHansel::Mood::Rages && BattleSense::HappensWithin(kSparkSeconds, Seconds))
        {
            SnowEffectMan::GetInstance().CreateByNumber(kSpark, Who.GetPartPlace(kPoint));
            PlaySoundAt(Who, kSparkSound, kPoint);
        }

        const CActor* const pTarget = Who.FindTarget();
        const bool GoesOn = pTarget != nullptr && BattleSense::GetQuarter(Who, pTarget->GetPosition()) == Quarter::Ahead &&
                            BattleSense::GetDistance(Who, *pTarget) > kTooNear;

        if (!GoesOn)
        {
            m_Step = Step::Slides;
        }
        else if (m_bHasMetGuard)
        {
            Bounce(Who);
        }
    }

    /** @brief Three balls along the spear; only the first one if the other one's guard is before it, so that nobody is hit behind that. */
    void Strike(CActorVehicle& Who) const
    {
        static constexpr float kNearGuard = 2.5f;
        static constexpr CVector kGuardAhead = { 0.0f, 0.0f, 2.2f };

        struct Ball
        {
            CVector m_Offset; // from the grip; the first axis is mirrored for who has the spear on the other side
            float m_Radius;
        };

        static constexpr Ball kBalls[] = {
            { { 1.0f, 0.1f, -1.5f }, 2.0f },
            { { 0.5f, -0.1f, 1.6f }, 1.2f },
            { { 0.6f, 0.0f, 4.0f }, 1.2f },
        };

        const CMatrix Grip = Who.GetPartPlace(kGrip);
        const CActorHansel* const pOther = m_Whose.GetOther();
        const bool IsBeforeGuard =
            pOther != nullptr && pOther->HasGuardUp() &&
            tp::K_MATH::GetLength(tp::K_MATH::Transform(Grip, kGuardAhead) - pOther->GetWaist()) < kNearGuard;

        DamageInfo Hit;
        Hit.m_Attacker = Who.GetHandle();
        Hit.m_Kind = 2;
        Hit.m_Reach = DamageInfo::Reach::Near;
        Hit.m_Blow = m_Blow;
        Hit.m_Life = Who.GetNumbers().GetAttack();
        Hit.m_ThrowForce = 1.0f;
        Hit.m_Bonus = 1.0f;
        Hit.m_Direction = GetAhead(Who);
        Hit.m_Flags = DamageFlag_Throws | DamageFlag_SparesGuard | DamageFlag_InWorld;
        Hit.m_Teams = Who.GetTargets();

        for (const Ball& Next : kBalls)
        {
            Hit.m_Point =
                tp::K_MATH::Transform(Grip, CVector{ Next.m_Offset.m_X * m_Whose.GetSide(), Next.m_Offset.m_Y, Next.m_Offset.m_Z });
            Hit.m_Size = Next.m_Radius;
            DamageMan::GetInstance().Add(Hit);

            if (IsBeforeGuard)
            {
                break;
            }
        }
    }

    static void ShowDust(const CActorVehicle& Who, float Seconds)
    {
        static constexpr uint32_t kDust = 170;
        static constexpr float kEvery = 3.0f; // once in so long, by chance

        if (BattleSense::HappensWithin(kEvery, Seconds))
        {
            SnowEffectMan::GetInstance().CreateByNumber(kDust, Who.GetMatrix());
        }
    }

    /** @brief The guard of the other one holds, and it is the one that staggers. */
    void Bounce(CActorVehicle& Who)
    {
        static constexpr uint32_t kSound = 52185;
        static constexpr uint32_t kEffect = 9965;
        static constexpr float kSize = 2.5f;
        static constexpr float kHalf = 0.5f;

        Play(Who, MotionNumber::Flick, kBlendSeconds);
        Who.ClearPush();
        PlaySoundAt(Who, kSound, OwnEffects::kAtWaist);
        m_Whose.SetSpearOut(false);
        m_Step = Step::Bounces;

        const CActorHansel* const pOther = m_Whose.GetOther();

        if (pOther == nullptr)
        {
            return;
        }

        const CVector Way = tp::K_MATH::Normalize(pOther->GetWaist() - Who.GetWaist());
        const CMatrix Place = LookAlong(Way, kUp, Who.GetWaist() + Way * (Who.GetRadius() * kHalf));
        SnowEffectMan& Effects = SnowEffectMan::GetInstance();

        if (tp::effect_lib::CEffect* const pEffect = Effects.Find(Effects.CreateByNumber(kEffect, Place)))
        {
            pEffect->SetScale({ kSize, kSize, kSize, kSize });
        }
    }

    static void BeThrownBack(CActorVehicle& Who)
    {
        static constexpr uint32_t kEffect = 42;
        static constexpr uint32_t kSound = 5181;
        static constexpr float kBack = -0.1f;
        static constexpr float kBackRate = 0.1f;
        static constexpr float kMiddle = 0.5f; // of the picture
        static constexpr float kBlurLength = 0.02f;
        static constexpr float kBlurStrength = 0.6f;
        static constexpr float kBlurSeconds = 1.0f;

        SnowEffectMan::GetInstance().CreateByNumber(kEffect, Who.GetPartPlace(kPoint));
        PlaySoundAt(Who, kSound, kPoint);
        ShakeGround();
        snow::ScreenEffects::GetInstance().SetRadialBlurOnScreen(kMiddle, kMiddle, { kBlurLength, kBlurStrength, 1.0f }, kBlurSeconds);
        Who.SetPush(GetAhead(Who) * kBack, kBackRate);
        StateMessages::GetInstance().Send(StateMessage::kTurnedBack, Who, Who);
    }

    Step m_Step = Step::Howls;
    float m_GatherSeconds = 1.5f; // +0x58
    uint32_t m_Blow = 0;         // +0x38, one for the whole dash
    bool m_bHasMetGuard = false; // +0x5C
};

// ---- shots -----------------------------------------------------------------------------------------------------------------------------

/**
 * @brief CStateBattleHomingShoot_Hansel and CStateBattleGatlingShoot_Hansel: balls of magic that come down round the player, or one after
 * the other straight at them.
 */
class CStateBattleShoot_Hansel final : public HanselDeedState
{
public:
    CStateBattleShoot_Hansel(CActorHansel& Whose, bool IsInRow) noexcept : HanselDeedState(Whose), m_bIsInRow(IsInRow) {}

    /** @brief 0x1401CB980 (read). */
    void Enter(CActorVehicle& Who) override
    {
        const CVector Place = GetPlaceOf(Who.GetPartPlace(kElbow));

        Play(Who, ToNumber(HanselMotion::AimStart), kBlendSeconds);
        LookAtTarget(Who, true);
        Who.GetOwnEffects().Add(Who, kCircle, OwnEffects::kAtFeet);
        CAudioMan::GetInstance().PlaySe(kGatherSound, &Place);
        ScriptCallbacks::GetInstance().AnnounceMessage(kShoots);
    }

    /** @brief 0x1401CE430 (read). */
    void Exit(CActorVehicle& Who) override
    {
        Who.GetOwnEffects().Remove(kCircle);
        Who.GetOwnEffects().Remove(kGlow);
    }

protected:
    /** @brief 0x1401C63C0 (read). */
    bool GoOn(CActorVehicle& Who, float Seconds) override
    {
        static constexpr float kEveryAtPlaces = 0.5f;
        static constexpr float kEveryInRow = 0.2f;

        switch (m_Step)
        {
        case Step::Raises:
            Who.GetOwnEffects().Add(Who, kGlow, kElbow);

            if (Who.HasMotionEnded())
            {
                Exit(Who);
                Who.PlayNumber(ToNumber(HanselMotion::Aim), { .m_BlendSeconds = kBlendSeconds });
                m_Step = Step::Shoots;
            }

            return false;

        case Step::Shoots:
        {
            const float Every = m_bIsInRow ? kEveryInRow : kEveryAtPlaces;
            m_SecondsLeft -= Seconds;

            for (m_ShotSeconds += Seconds; m_ShotSeconds >= Every; m_ShotSeconds -= Every)
            {
                m_bIsInRow ? ShootAhead(Who) : ShootAtPlaces(Who);
            }

            if (m_SecondsLeft <= 0.0f)
            {
                Play(Who, ToNumber(HanselMotion::AimEnd), kBlendSeconds);
                m_Step = Step::Lowers;
            }

            return false;
        }

        case Step::Lowers:
            return Who.HasMotionEnded();
        }

        return true;
    }

private:
    enum class Step : uint8_t
    {
        Raises,
        Shoots,
        Lowers,
    };

    static constexpr uint32_t kCircle = 171;
    static constexpr uint32_t kGlow = 167;
    static constexpr float kBlendSeconds = 0.1f;

    static void Shoot(const CActorVehicle& Who, int32_t Number, const CMatrix& Place, const BulletAims* pAims)
    {
        BulletShot Shot;
        Shot.m_Number = Number;
        Shot.m_Strength = GetStrength(Who);
        Shot.m_Shooter = Who.GetHandle();
        Shot.m_Place = Place;
        Shot.m_pAims = pAims;
        BulletMan::GetInstance().Make(Shot);
    }

    /** @brief 0x1401C8A30 (read). */
    static void ShootAtPlaces(CActorVehicle& Who)
    {
        static constexpr int32_t kBullet = 212;
        static constexpr int32_t kPlaces = 5;
        static constexpr float kFarthest = 2.0f;

        const CActor* const pTarget = Who.FindTarget();
        BulletAims Aims;

        for (int32_t Index = 0; Index < kPlaces && pTarget != nullptr; ++Index)
        {
            Aims.AddPlace(pTarget->GetPosition() + GameRandom::GetDirection() * GameRandom::GetFloat(0.0f, kFarthest));
        }

        Shoot(Who, kBullet, Who.GetPartPlace(kElbow), pTarget != nullptr ? &Aims : nullptr);
    }

    /** @brief 0x1401C82C0 (read), but for the direction that it keeps for a while (+0x80). */
    static void ShootAhead(CActorVehicle& Who)
    {
        static constexpr int32_t kBullet = 211;
        static constexpr float kMostTurn = kPi / 3.0f;

        const CVector From = GetPlaceOf(Who.GetPartPlace(kElbow));
        CVector Way = GetAhead(Who);

        if (const CActor* const pTarget = Who.FindTarget())
        {
            Way = CRunner::StepDirection(Way, tp::K_MATH::Normalize(pTarget->GetWaist() - From), kMostTurn);
        }

        Shoot(Who, kBullet, LookAlong(Way, kUp, From), nullptr);
    }

    bool m_bIsInRow;
    Step m_Step = Step::Raises;
    float m_SecondsLeft = 2.0f; // +0x28
    float m_ShotSeconds = 0.0f; // +0x70
};

// ---- of the class 43 alone --------------------------------------------------------------------------------------------------------------

/** @brief CStateBattleBodyPress_Hansel (vtable 0x140B21BA8): it jumps at somebody, and comes down on its head. */
class CStateBattleBodyPress_Hansel final : public HanselDeedState
{
public:
    explicit CStateBattleBodyPress_Hansel(CActorHansel& Whose) noexcept : HanselDeedState(Whose), m_pJumper(dynamic_cast<CActorGretel*>(&Whose))
    {}

    /** @brief 0x1401CB610 (read). */
    void Enter(CActorVehicle& Who) override
    {
        Play(Who, kJump, 0.2f);
        LookAtTarget(Who, false);
        SetJumping(true);
    }

    /** @brief 0x1401CE340 (read). */
    void Exit(CActorVehicle& Who) override
    {
        Who.GetAttacker().Stop();
        Who.GetOwnEffects().Remove(kRush);
        Who.GetRunner().SetMotionSpeed(1.0f, true);
        SetJumping(false);
    }

protected:
    /** @brief 0x1401C4B00 and 0x1401CF0E0 (read). */
    bool GoOn(CActorVehicle& Who, float Seconds) override
    {
        static constexpr float kLeaves = 58.0f; // frames
        static constexpr float kHangs = 123.0f;

        switch (m_Step)
        {
        case Step::Gathers:
            if (HasPassed(kLeaves))
            {
                Leave(Who);
                m_Step = Step::Flies;
            }

            return false;

        case Step::Flies:
            if (!Who.IsInAir() && Who.GetRiseSpeed() <= 0.0f)
            {
                Who.GetOwnEffects().Remove(kRush);
                Who.ClearPush();
                Who.PlayNumber(kJump, { .m_BlendSeconds = 0.1f, .m_StartFrame = kHangs, .m_bLoops = false, .m_bAnew = true });
                Who.GetRunner().SetMotionSpeed(1.0f, true);
                Who.GetAttacker().Start();
                m_Step = Step::Lies;
            }
            else if (HasPassed(kHangs))
            {
                Who.GetRunner().SetMotionSpeed(0.0f, true);
            }

            return false;

        case Step::Lies:
            ShowDust(Who, Seconds);

            return Who.HasMotionEnded();
        }

        return true;
    }

private:
    enum class Step : uint8_t
    {
        Gathers,
        Flies,
        Lies,
    };

    static constexpr auto kJump = static_cast<MotionNumber>(14);
    static constexpr uint32_t kRush = 3797;

    void SetJumping(bool Value) const noexcept
    {
        if (m_pJumper != nullptr)
        {
            m_pJumper->SetJumping(Value);
        }
    }

    /** @brief The further away somebody is the higher, and the further. */
    static void Leave(CActorVehicle& Who)
    {
        static constexpr float kFrameInAir = 93.0f;
        static constexpr float kRisePerMetre = 0.05f;
        static constexpr float kLeastRise = 0.32f; // metres in 1/60 s, as the next ones
        static constexpr float kMostRise = 0.48f;
        static constexpr float kRiseWithoutTarget = 0.5f;
        static constexpr Range kPushPerMetre = { 0.15f, 0.2f };
        static constexpr float kLeastPush = 0.1f;
        static constexpr float kMostPush = 1.5f;
        static constexpr float kPart = 0.1f;
        static constexpr float kPushRate = 0.007f;
        static constexpr float kSize = 5.0f;
        static constexpr uint32_t kSounds[] = { 52026, 52074 };

        const CActor* const pTarget = Who.FindTarget();
        const float Distance = pTarget != nullptr ? BattleSense::GetDistance(Who, *pTarget) : 0.0f;
        const float Rise = pTarget != nullptr ? std::clamp(Distance * kRisePerMetre, kLeastRise, kMostRise) : kRiseWithoutTarget;

        Who.GetAttacker().Start();
        Who.PlayNumber(kJump, { .m_BlendSeconds = 0.0f, .m_StartFrame = kFrameInAir, .m_bLoops = false, .m_bAnew = true });
        Who.SetRiseSpeed(Rise);
        Who.SetPush(GetAhead(Who) * (std::clamp(kPushPerMetre.Draw() * Distance, kLeastPush, kMostPush) * kPart), kPushRate);
        Who.GetOwnEffects().Add(Who, kRush, OwnEffects::kAtFeet, { 1.0f, 1.0f, 1.0f }, kSize);

        for (const uint32_t Sound : kSounds)
        {
            const CVector Place = Who.GetPosition();
            CAudioMan::GetInstance().PlaySe(Sound, &Place);
        }
    }

    void ShowDust(const CActorVehicle& Who, float Seconds)
    {
        static constexpr uint32_t kDust = 1202;
        static constexpr float kAbove = 0.1f;

        const float Before = std::exchange(m_DustSeconds, m_DustSeconds - Seconds);

        if (Before <= 0.0f || m_DustSeconds > 0.0f)
        {
            return;
        }

        CMatrix Place = Who.GetMatrix();
        const CVector Middle = Who.GetPosition() + kUp * kAbove;
        Place.SetColumn(tp::K_MATH::kTranslationColumn, Middle);
        SnowEffectMan::GetInstance().CreateByNumber(kDust, Place);
        camera_shaker::GetInstance().ShakeByName("Enemy_Land_BodyPress", ShakeLayer::Enemy, &Middle);
    }

    CActorGretel* m_pJumper;
    Step m_Step = Step::Gathers;
    float m_DustSeconds = 0.22f; // +0xA4
};

/** @brief CStateBattleTornadoTackle_Hansel (vtable 0x140B21E98): it spins, the spear out, and goes after somebody for ten seconds. */
class CStateBattleTornadoTackle_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    /** @brief 0x1401CBD50 (read). */
    void Enter(CActorVehicle& Who) override
    {
        Who.GetSteering().Stop();
        Who.GetRunner().GoByMotion(1.0f, true);
        Play(Who, ToNumber(HanselMotion::SpinStart), kBlendSeconds);
    }

    /** @brief 0x1401CE480 (read). */
    void Exit(CActorVehicle& Who) override
    {
        Who.GetOwnEffects().Remove(kStorm);
        Who.GetAttacker().Stop();
        Who.GetRunner().SetMotionSpeed(1.0f, true);
    }

    /** @brief 0x1401CF620 (read): a wall throws it back. */
    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        static constexpr float kFastest = 0.4f; // metres in 1/60 s
        static constexpr float kRate = 0.15f;
        static constexpr uint32_t kSound = 52041;

        if (m_Step != Step::Spins || Message.m_Number != StateMessage::kAtWall)
        {
            return false;
        }

        const auto& Wall = *static_cast<const CollisionHit*>(Message.m_pDetails);
        const CVector Way = GetAhead(Who);
        CVector Back = Way - Wall.m_Normal * (2.0f * tp::K_MATH::DotProduct(Way, Wall.m_Normal));
        Back.m_Y = 0.0f;
        Back = tp::K_MATH::Normalize(Back);

        Who.SetMatrix(LookAlong(Back, kUp, Who.GetPosition()));
        Who.SetPush(Back * (std::min(m_WayPerFrame, kFastest) * 2.0f), kRate);
        CAudioMan::GetInstance().PlaySe(kSound, &Wall.m_Point);

        return true;
    }

protected:
    /** @brief 0x1401C6BE0 (read). */
    bool GoOn(CActorVehicle& Who, float Seconds) override
    {
        switch (m_Step)
        {
        case Step::Starts:
            if (Who.HasMotionEnded())
            {
                Who.PlayNumber(ToNumber(HanselMotion::Spin), { .m_BlendSeconds = kBlendSeconds });
                Who.GetOwnEffects().Add(Who, kStorm, OwnEffects::kAtFeet);
                Who.GetAttacker().Start();
                m_LastPlace = Who.GetPosition();
                m_Step = Step::Spins;
            }

            return false;

        case Step::Spins:
            m_SecondsLeft -= Seconds;
            Follow(Who, Seconds);

            if (m_SecondsLeft <= 0.0f)
            {
                Exit(Who);
                Play(Who, ToNumber(HanselMotion::SpinEnd), kBlendSeconds);
                Who.GetSteering().Stop();
                Who.GetRunner().GoByMotion(1.0f, true);
                m_Step = Step::Ends;
            }

            return false;

        case Step::Ends:
            if (Who.HasMotionEnded())
            {
                Who.GetSteering().Change<CSteeringStay_Human>().m_TimeLimit = kStaySeconds.Draw();
                m_Step = Step::Rests;
            }

            return false;

        case Step::Rests:
            return Who.GetSteering().IsDone();
        }

        return true;
    }

private:
    enum class Step : uint8_t
    {
        Starts,
        Spins,
        Ends,
        Rests,
    };

    static constexpr uint32_t kStorm = 4102;
    static constexpr float kBlendSeconds = 0.1f;

    /** @brief 0x1401C8F20 (read): to a place beside and behind somebody, and then to the next; it spins as fast as it goes. */
    void Follow(CActorVehicle& Who, float Seconds)
    {
        static constexpr Range kBeside = { 3.0f, 5.0f }; // metres
        static constexpr float kSeconds = 2.0f;
        static constexpr float kGoRate = 2.0f;
        static constexpr float kTurnRate = 0.5f;
        static constexpr float kNear = 1.0f;
        static constexpr float kSlowest = 0.5f;
        static constexpr float kFastest = 3.0f;
        static constexpr float kSpin = 3.0f;
        static constexpr float kFramesPerSecond = 60.0f;

        const CActor* const pTarget = Who.FindTarget();

        if (pTarget != nullptr && Who.GetSteering().IsDone())
        {
            const CVector Past = tp::K_MATH::Normalize(pTarget->GetPosition() - Who.GetPosition()) * kBeside.Draw();
            CVector Goal = pTarget->GetPosition() + GameRandom::GetDirection() * kBeside.Draw() + Past;
            Goal.m_Y = pTarget->GetPosition().m_Y;

            CSteeringSpin& Seek = Who.GetSteering().Change<CSteeringSpin>(Goal, true);
            Seek.m_Near = kNear;
            Seek.m_TimeLimit = kSeconds;
            Seek.m_GoRate = kGoRate;
            Seek.m_TurnRate = kTurnRate;
            Seek.m_bGoesByMotion = false;
        }

        const float Way = tp::K_MATH::GetLength(Who.GetPosition() - std::exchange(m_LastPlace, Who.GetPosition()));
        const float Speed = Way / std::max(Seconds, 1.0f / kFramesPerSecond / kFramesPerSecond);
        m_WayPerFrame = Speed / kFramesPerSecond;
        Who.GetRunner().SetMotionSpeed(std::clamp(Speed / Who.GetRunner().GetSpeeds().m_Walk, kSlowest, kFastest) * kSpin, false);
    }

    /** @brief Goes to a place while its own motion goes on. */
    class CSteeringSpin final : public CSteeringSeek
    {
    public:
        using CSteeringSeek::CSteeringSeek;

    protected:
        int32_t GetGoingMotion(bool /*Runs*/) const noexcept override { return static_cast<int32_t>(HanselMotion::Spin); }
    };

    Step m_Step = Step::Starts;
    float m_SecondsLeft = 10.0f;     // +0x48
    float m_WayPerFrame = 0.0f;
    CVector m_LastPlace;
};

/** @brief CStateBattleDown_Hansel (vtable 0x140B21B08): it lies there, and a mark on it that waits as long as it takes. */
class CStateBattleDown_Hansel final : public HanselDeedState
{
public:
    using HanselDeedState::HanselDeedState;

    /** @brief 0x1401CB890 (read). */
    void Enter(CActorVehicle& Who) override
    {
        static constexpr int32_t kLife = 2000;
        static constexpr float kForEver = 0.0f;

        ActionMarker Mark;
        Mark.m_Part = OwnEffects::kAtWaist;
        Mark.m_Radius = Who.GetHitBallRadius(0);
        Mark.m_Size = ActionMarker::Size::Middle;
        Mark.m_MaxLife = kLife;

        Who.PlayNumber(MotionNumber::Stand, { .m_BlendSeconds = 0.0f, .m_bAnew = true });
        ActionMarkers::GetInstance().SetLife(ActionMarkers::GetInstance().Make(Mark), kLife);
        ActionMarkers::GetInstance().Start(Who, kForEver);
        m_Whose.SetMarked(true);
    }

    /** @brief 0x1401CE400 (read). */
    void Exit(CActorVehicle& Who) override
    {
        if (ActionMarkers::GetInstance().IsOn(Who))
        {
            ActionMarkers::GetInstance().End();
        }

        m_Whose.SetMarked(false);
    }

    /** @brief 0x1401CF590 (read). */
    bool HandleMessage(CActorVehicle& /*Who*/, const StateMessage& Message) override
    {
        static constexpr int32_t kBroken = 241; // for scripts

        if (Message.m_Number == StateMessage::kMarkIsBroken)
        {
            ScriptCallbacks::GetInstance().AnnounceMessage(kBroken);
        }

        return Message.m_Number == StateMessage::kMarkIsBroken || Message.m_Number == StateMessage::kMarkIsOver;
    }

protected:
    bool GoOn(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }
};

// ---- the battle ------------------------------------------------------------------------------------------------------------------------

void CStateBattle_Hansel::Enter(CActorVehicle& Who) { Begin(m_First != HanselDeed::Think ? m_First : Choose(Who)); }

void CStateBattle_Hansel::Exit(CActorVehicle& Who)
{
    m_Deeds.Stop();
    Who.GetAttacker().Stop();
    Who.GetSteering().Stop();
}

bool CStateBattle_Hansel::Execute(CActorVehicle& Who, float Seconds)
{
    m_FrameSeconds = Seconds;
    m_Deeds.Execute(Seconds);

    if (m_Deeds.IsDone())
    {
        Begin(Choose(Who));
    }

    return false;
}

void CStateBattle_Hansel::LastUpdate(CActorVehicle& /*Who*/) { m_Deeds.LastUpdate(m_FrameSeconds); }

bool CStateBattle_Hansel::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    using HitFlag = CActorVehicle::HitFlag;

    if (m_Deeds.HandleMessage(Message))
    {
        return true;
    }

    if (Message.m_Number != StateMessage::kHurt || !Who.IsAlive())
    {
        return false;
    }

    // Only a strong blow from behind makes it flinch, and none while it strikes or lies.
    const auto& Result = *static_cast<const DamageResult*>(Message.m_pDetails);
    const bool IsStrong = Who.HasHitFlag(HitFlag::Middle) || Who.HasHitFlag(HitFlag::Heavy);
    const CVector From = Result.m_pHit != nullptr ? Who.GetPosition() - Result.m_pHit->GetPush(Who) : Who.GetPosition() + GetAhead(Who);

    if (!Who.IsStriking() && !Who.IsDown() && IsStrong && BattleSense::GetQuarter(Who, From) == Quarter::Behind)
    {
        return false;
    }

    m_Whose.Suffer(Result);

    return true;
}

HanselDeed CStateBattle_Hansel::Choose(CActorVehicle& Who)
{
    using Phase = CActorHansel::Phase;

    const CActor* const pTarget = Who.FindTarget();

    switch (m_Whose.GetPhase())
    {
    case Phase::Statue:
        return HanselDeed::Statue;

    case Phase::Both:
        if (m_Whose.GetMood() == CActorHansel::Mood::Guards || m_Whose.IsToChange())
        {
            return HanselDeed::Guard;
        }

        return pTarget != nullptr ? ChooseTogether(Who, *pTarget) : HanselDeed::Stay;

    case Phase::First:
    case Phase::Second:
        if (m_Whose.IsFirst() != (m_Whose.GetPhase() == Phase::First))
        {
            return m_Whose.IsFirst() ? HanselDeed::LieDead : HanselDeed::Guard;
        }

        return pTarget != nullptr ? ChooseAlone(Who, *pTarget) : HanselDeed::Stay;

    case Phase::Over:
        break;
    }

    return HanselDeed::LieDead;
}

HanselDeed CStateBattle_Hansel::ChooseBlow(const CActorVehicle& Who, float Distance, float Angle, float WidestAngle, Blows Which)
{
    static constexpr float kNearEnough = 1.5f; // times its reach
    static constexpr float kFar = 2.0f;
    static constexpr int32_t kBlows = 3;

    const float Reach = Who.GetNumbers().GetAttackReach();
    const bool IsAhead = Angle <= kFortyFiveDegrees;

    if (Which == Blows::None || !Who.WantsToAttack())
    {
        const bool Comes = Distance > Reach * kNearEnough && IsAhead && BattleSense::GetEagerness(Who) >= BattleSense::DrawPercent();

        return Comes ? HanselDeed::Approach : HanselDeed::Stay;
    }

    // Retail throws the dice for each deed that counts, and the greatest wins: 0x1402B55A0 (read).
    const int32_t Dice = GameRandom::Get();
    const auto Strike = [this](int32_t Number)
    {
        m_Blow = static_cast<MotionNumber>(static_cast<int32_t>(MotionNumber::FirstAttack) + Number);

        return HanselDeed::Attack;
    };

    if (Distance <= Reach && Angle <= WidestAngle)
    {
        return Strike(Which == Blows::Any ? Dice % kBlows : 1 + Dice % (kBlows - 1));
    }

    if (Which == Blows::DownFromAfar && Distance > Reach * kFar && Dice % 2 != 0)
    {
        return Strike(0);
    }

    return IsAhead ? HanselDeed::Approach : HanselDeed::Stay;
}

/** @brief From afar it comes nearer, if it likes. @param Rate how much of its eagerness counts */
static HanselDeed ComeFromAfar(const CActorVehicle& Who, float Rate = 1.0f)
{
    return BattleSense::GetEagerness(Who) * Rate >= BattleSense::DrawPercent() ? HanselDeed::Approach : HanselDeed::Stay;
}

static constexpr float kHalf = 0.5f;
static constexpr float kShootsInRowPercent = 60.0f;

HanselDeed CStateBattle_Hansel::ChooseTogether(const CActorVehicle& Who, const CActor& Target)
{
    const CActorHansel* const pOther = m_Whose.GetOther();
    const float Distance = BattleSense::GetDistance(Who, Target);
    const float Angle = BattleSense::GetAngleTo(Who, Target);

    if (Distance < Who.GetNumbers().GetRollDistance())
    {
        // They do not strike both at once.
        const Blows Which = pOther != nullptr && pOther->IsStriking() ? Blows::None : Blows::Any;

        return ChooseBlow(Who, Distance, Angle, kThirtyDegrees, Which);
    }

    if (Angle > kThirtyDegrees)
    {
        return HanselDeed::Stay;
    }

    const bool HasWayFree = pOther == nullptr || pOther->HasGuardUp();

    return HasWayFree && Who.WantsToAttackFromAfar() ? HanselDeed::DashStab : ComeFromAfar(Who);
}

HanselDeed CStateBattle_Hansel::ChooseAlone(const CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kDashesPercent = 25.0f;
    static constexpr float kAngleOfFirst = kPi * 35.0f / 180.0f;
    static constexpr float kAngleOfSecond = kPi * 40.0f / 180.0f;

    const float Distance = BattleSense::GetDistance(Who, Target);
    const float Angle = BattleSense::GetAngleTo(Who, Target);

    if (Distance >= Who.GetNumbers().GetDashDistance())
    {
        if (Angle > kThirtyDegrees)
        {
            return HanselDeed::Stay;
        }

        if (!Who.WantsToAttackFromAfar())
        {
            return ComeFromAfar(Who, kHalf);
        }

        if (m_Whose.IsFirst())
        {
            return BattleSense::DrawPercent() < kDashesPercent ? HanselDeed::DashStab : HanselDeed::ShootAtPlaces;
        }

        return BattleSense::DrawPercent() < kShootsInRowPercent ? HanselDeed::ShootInRow : HanselDeed::ShootAtPlaces;
    }

    return ChooseBlow(Who, Distance, Angle, m_Whose.IsFirst() ? kAngleOfFirst : kAngleOfSecond, Blows::DownFromAfar);
}

HanselDeed CStateBattle_Gretel::Choose(CActorVehicle& Who)
{
    const CActor* const pTarget = Who.FindTarget();

    switch (m_Whose.GetPhase())
    {
    case CActorHansel::Phase::Statue:
        return HanselDeed::Statue;

    case CActorGretel::kFights:
        if (m_Whose.GetMood() != CActorHansel::Mood::Guards)
        {
            return pTarget != nullptr ? ChooseCalmly(Who, *pTarget) : HanselDeed::Stay;
        }

        // 0x1402B5E10 (read): its guard and shots take turns; from afar there are only shots.
        return m_Deed == HanselDeed::Guard ||
                       (pTarget != nullptr && BattleSense::GetDistance(Who, *pTarget) >= Who.GetNumbers().GetDashDistance())
                   ? HanselDeed::ShootAtPlaces
                   : HanselDeed::Guard;

    case CActorGretel::kRages:
        return pTarget != nullptr ? ChooseRaging(Who, *pTarget) : HanselDeed::Stay;

    case CActorGretel::kLiesWithMark:
        return HanselDeed::LieWithMark;

    default:
        return HanselDeed::LieDead;
    }
}

HanselDeed CStateBattle_Gretel::ChooseCalmly(const CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kDashesPercent = 50.0f;

    const float Distance = BattleSense::GetDistance(Who, Target);
    const float Angle = BattleSense::GetAngleTo(Who, Target);

    if (Distance < Who.GetNumbers().GetDashDistance())
    {
        return ChooseBlow(Who, Distance, Angle, kThirtyDegrees, Blows::Any);
    }

    if (Angle > kThirtyDegrees)
    {
        return HanselDeed::Stay;
    }

    if (!Who.WantsToAttackFromAfar())
    {
        return ComeFromAfar(Who);
    }

    return BattleSense::DrawPercent() <= kDashesPercent ? HanselDeed::DashStab : HanselDeed::BodyPress;
}

HanselDeed CStateBattle_Gretel::ChooseRaging(const CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kSpinsPercent = 50.0f;
    static constexpr float kAngle = kPi * 40.0f / 180.0f;

    const float Distance = BattleSense::GetDistance(Who, Target);
    const float Angle = BattleSense::GetAngleTo(Who, Target);

    if (Distance < Who.GetNumbers().GetRollDistance())
    {
        return ChooseBlow(Who, Distance, Angle, kAngle, Blows::Any);
    }

    if (Angle > kThirtyDegrees)
    {
        return HanselDeed::Stay;
    }

    if (!Who.WantsToAttackFromAfar())
    {
        return ComeFromAfar(Who, kHalf);
    }

    if (BattleSense::DrawPercent() <= kSpinsPercent)
    {
        return HanselDeed::Tornado;
    }

    return BattleSense::DrawPercent() < kShootsInRowPercent ? HanselDeed::ShootInRow : HanselDeed::ShootAtPlaces;
}

void CStateBattle_Hansel::Begin(HanselDeed New)
{
    m_Deed = New;

    switch (New)
    {
    case HanselDeed::Think:
    case HanselDeed::Stay:
        m_Deeds.Change<CStateBattleStay_Hansel>(m_Whose);
        break;

    case HanselDeed::Statue:
        m_Deeds.Change<CStateBattleWait_Hansel>(m_Whose);
        break;

    case HanselDeed::Approach:
        m_Deeds.Change<CStateBattleApproach_Hansel>(m_Whose);
        break;

    case HanselDeed::Attack:
        m_Deeds.Change<CStateBattleAttack_Hansel>(m_Whose, m_Blow);
        break;

    case HanselDeed::Guard:
        m_Deeds.Change<CStateBattleAbsoluteDefense_Hansel>(m_Whose);
        break;

    case HanselDeed::DashStab:
        m_Deeds.Change<CStateBattleDashStab_Hansel>(m_Whose);
        break;

    case HanselDeed::ShootAtPlaces:
    case HanselDeed::ShootInRow:
        m_Deeds.Change<CStateBattleShoot_Hansel>(m_Whose, New == HanselDeed::ShootInRow);
        break;

    case HanselDeed::StrongAttack:
        m_Deeds.Change<CStateBattleStrongAttack01_Hansel>(m_Whose);
        break;

    case HanselDeed::LieDead:
        m_Deeds.Change<HanselLiesDead>(m_Whose);
        break;

    case HanselDeed::BodyPress:
        m_Deeds.Change<CStateBattleBodyPress_Hansel>(m_Whose);
        break;

    case HanselDeed::Tornado:
        m_Deeds.Change<CStateBattleTornadoTackle_Hansel>(m_Whose);
        break;

    case HanselDeed::LieWithMark:
        m_Deeds.Change<CStateBattleDown_Hansel>(m_Whose);
        break;
    }
}

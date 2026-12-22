#include "game/CStateBattle.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "game/CCamera.h"
#include "game/CSteeringState.h"
#include "game/CollisionWorld.h"
#include "game/GameRandom.h"

using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;

static constexpr float kPercent = 100.0f;

/** @brief Between which two numbers the dice fall. Drawn where they are used: 0x1402D9070, 0x1402D9370, 0x1401E99C0, 0x1401E56E0. */
struct Range
{
    float m_Least;
    float m_Most;

    float Draw(void) const noexcept { return GameRandom::GetFloat(m_Least, m_Most); }
};

static constexpr Range kPauseSeconds = { 1.0f, 2.0f };
static constexpr Range kApproachSeconds = { 5.0f, 8.0f };
static constexpr Range kApproachReach = { 1.0f, 1.2f }; // parts of the reach of its blows
static constexpr Range kReachAfterBlow = { 0.8f, 1.2f };
static constexpr Range kAimSeconds = { 0.4f, 0.6f }; // so long a blow still turns to the target

/** @brief On the ground. 0x1402B2A80 (read). */
static float GetDistance(const CActor& From, const CActor& To) noexcept
{
    const CVector Way = To.GetPosition() - From.GetPosition();

    return std::hypot(Way.m_X, Way.m_Z);
}

/** @brief How far it would have to turn to look at the other one; radians. 0x1402B2D00 (read at its caller). */
static float GetAngleTo(const CActor& From, const CActor& To) noexcept
{
    const float Way = CCamera::GetYawOf(To.GetPosition() - From.GetPosition());
    const float Ahead = CCamera::GetYawOf(From.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn));

    return std::fabs(std::remainder(Way - Ahead, 2.0f * std::numbers::pi_v<float>));
}

/** @brief Whether something of the level is between the two. In the place of 0x140195700, which also looks for other enemies. */
static bool IsBlocked(const CActor& From, const CActor& To)
{
    return CollisionWorld::GetInstance().CheckLine(From.GetWaist(), To.GetWaist(), ToMask(CollisionGroup::Wall)).m_bHit;
}

void CStateBattle_MML::Enter(CActorVehicle& Who)
{
    Begin(Who, Deed::Stand, 0.0f);
}

void CStateBattle_MML::Exit(CActorVehicle& Who)
{
    Who.GetAttacker().Stop();
    Who.GetSteering().Stop();
}

void CStateBattle_MML::Begin(CActorVehicle& Who, Deed New, float Seconds)
{
    m_Deed = New;
    m_SecondsLeft = Seconds;
    m_GoalSeconds = 0.0f;
    m_bFollows = false;

    if (New == Deed::Stand || New == Deed::IsTooFar || New == Deed::Pause)
    {
        Who.GetSteering().Change<CSteeringStay_Human>();
    }
}

void CStateBattle_MML::Follow(CActorVehicle& Who, const CActor& Target, bool Runs)
{
    Who.GetSteering().Change<CSteeringSeek_Human>(Target.GetPosition(), Runs);
}

void CStateBattle_MML::Pause(CActorVehicle& Who, const CActor& Target)
{
    // Of three ways to spend the time retail also has going round; whether it stands or comes nearer goes by the room between them.
    capgras::NotBuilt(0x1401E3480, "shades that go round the player between two blows");
    Begin(Who, Deed::Pause, kPauseSeconds.Draw());
    m_bFollows = GetDistance(Who, Target) > Who.GetNumbers().GetAttackReach();

    if (m_bFollows)
    {
        m_SecondsLeft += 1.0f;
        Follow(Who, Target, false);
    }
}

void CStateBattle_MML::PrepareAttack(CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kWellAimed = 0.174533f; // 0x140AF7DB4, ten degrees
    static constexpr int32_t kBlows = 4;
    static constexpr int32_t kBlowsOfFirst = 3; // of a model whose number ends in 1

    const float Distance = GetDistance(Who, Target);
    const CParamSetForVehicle& Numbers = Who.GetNumbers();

    if (GetAngleTo(Who, Target) > kWellAimed)
    {
        static constexpr float kLongestTurn = 3.0f; // ours: the turn ends by itself before

        Begin(Who, Deed::Turn, kLongestTurn);
        Who.GetSteering().Change<CSteeringTurn_Human>(Target.GetPosition());

        return;
    }

    if (Distance <= Numbers.GetRollDistance())
    {
        capgras::NotBuilt(0x1402D7240, "the attack in which the large shade rolls (CStateBattleRollingAttack_MML)");
    }

    if (Distance > Numbers.GetAttackReach())
    {
        Begin(Who, Deed::Approach, kApproachSeconds.Draw());
        m_Reach = Numbers.GetAttackReach() * kApproachReach.Draw();
        m_bRuns = std::max(Who.GetHabits().m_Eagerness, 1.0f) >= GameRandom::GetFloat(0.0f, kPercent);
        Follow(Who, Target, m_bRuns);

        return;
    }

    if (IsBlocked(Who, Target))
    {
        Pause(Who, Target);

        return;
    }

    // 0x1401E56E0 (read): it goes on turning for a moment.
    const int32_t Blow = GameRandom::Get() % (Who.GetVariant() == 1 ? kBlowsOfFirst : kBlows);
    Begin(Who, Deed::Attack, 0.0f);
    m_TurnSeconds = kAimSeconds.Draw();
    Who.GetSteering().Stop();
    Who.PlayNumber(static_cast<MotionNumber>(static_cast<int32_t>(MotionNumber::FirstAttack) + Blow),
                   { .m_bLoops = false, .m_bAnew = true });
    Who.GetRunner().GoByMotion(1.0f, true);
    Who.GetAttacker().Start();
}

void CStateBattle_MML::Think(CActorVehicle& Who)
{
    const CActor* const pTarget = Who.FindTarget();

    if (pTarget == nullptr)
    {
        Begin(Who, Deed::Stand, 0.0f);

        return;
    }

    const float Distance = GetDistance(Who, *pTarget);
    const CParamSetForVehicle& Numbers = Who.GetNumbers();

    if (Distance > Numbers.GetFarDistance())
    {
        Begin(Who, Deed::IsTooFar, kPauseSeconds.Draw());
    }
    else if ((m_Deed == Deed::Attack && Distance > Numbers.GetAttackReach() * kReachAfterBlow.Draw()) || !Who.WantsToAttack())
    {
        Pause(Who, *pTarget);
    }
    else
    {
        PrepareAttack(Who, *pTarget);
    }
}

bool CStateBattle_MML::Go(CActorVehicle& Who, const CActor& Target, float Seconds)
{
    static constexpr float kGoalSeconds = 0.5f; // ours: retail's steering follows whoever it is after by itself

    m_SecondsLeft -= Seconds;
    m_GoalSeconds += Seconds;

    switch (m_Deed)
    {
    case Deed::Attack:
    {
        m_TurnSeconds -= Seconds;

        if (m_TurnSeconds > 0.0f)
        {
            Who.GetRunner().TurnTo(tp::K_MATH::GetDirection(Target.GetPosition() - Who.GetPosition()), 1.0f, false);
        }
        else
        {
            Who.GetRunner().StopTurning();
        }

        return Who.HasMotionEnded();
    }

    case Deed::Turn:
        return m_SecondsLeft <= 0.0f || Who.GetSteering().IsDone();

    case Deed::Approach:
        if (GetDistance(Who, Target) <= m_Reach || m_SecondsLeft <= 0.0f)
        {
            return true;
        }

        break;

    default:
        break;
    }

    if ((m_Deed == Deed::Approach || m_bFollows) && m_GoalSeconds >= kGoalSeconds)
    {
        m_GoalSeconds = 0.0f;
        Follow(Who, Target, m_Deed == Deed::Approach && m_bRuns);
    }

    return m_SecondsLeft <= 0.0f;
}

bool CStateBattle_MML::Execute(CActorVehicle& Who, float Seconds)
{
    const CActor* const pTarget = Who.FindTarget();

    // Whoever has lost sight of the player finishes the blow and then stands.
    if (pTarget == nullptr)
    {
        const bool IsStriking = m_Deed == Deed::Attack && !Who.HasMotionEnded();

        if (!IsStriking && m_Deed != Deed::Stand)
        {
            Begin(Who, Deed::Stand, 0.0f);
        }

        return false;
    }

    if (m_Deed == Deed::Stand || Go(Who, *pTarget, Seconds))
    {
        Think(Who);
    }

    return false;
}

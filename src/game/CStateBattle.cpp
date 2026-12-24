#include "game/CStateBattle.h"

#include "capgras/Log.h"
#include "game/BattleSense.h"
#include "game/CSteeringState.h"
#include "game/GameRandom.h"

using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;

// Drawn where they are used: 0x1402D9070, 0x1402D9370, 0x1401E3480, 0x1401E56E0.
static constexpr Range kWaitSeconds = { 1.0f, 2.0f };
static constexpr Range kApproachReach = { 1.0f, 1.2f }; // parts of the reach of its blows
static constexpr Range kReachOfBlow = { 0.8f, 1.2f };

static constexpr float kTenDegrees = 0.174533f;    // 0x140AF7DB4

// ---- what all of them do -----------------------------------------------------------------------------------------------------------

void CStateBattle_Human::Enter(CActorVehicle& Who)
{
    Begin(Who, Deed::Stand, 0.0f);
}

void CStateBattle_Human::Exit(CActorVehicle& Who)
{
    if (m_Deed == Deed::Special)
    {
        EndSpecial(Who);
    }

    EndPatrol(Who);
    Who.GetAttacker().Stop();
    Who.GetSteering().Stop();
}

bool CStateBattle_Human::IsBlocked(CActorVehicle& Who, const CActor& Target)
{
    return BattleSense::FindObstacle(Who, Target, BattleSense::GetDistance(Who, Target)) == BattleSense::Obstacle::Wall;
}

void CStateBattle_Human::Begin(CActorVehicle& Who, Deed New, float Seconds)
{
    m_Deed = New;
    m_SecondsLeft = Seconds;
    m_GoalSeconds = 0.0f;
    m_bFollows = false;

    if (New == Deed::Stand || New == Deed::IsTooFar)
    {
        Who.GetSteering().Change<CSteeringStay_Human>();
    }
}

void CStateBattle_Human::Follow(CActorVehicle& Who, const CActor& Target, bool Runs)
{
    Who.GetSteering().Change<CSteeringSeek_Human>(Target.GetPosition(), Runs);
}

bool CStateBattle_Human::Aims(CActorVehicle& Who, const CActor& Target, float Angle)
{
    static constexpr float kLongestTurn = 3.0f; // ours: the turn ends by itself before

    if (BattleSense::GetAngleTo(Who, Target) <= Angle)
    {
        return true;
    }

    Begin(Who, Deed::Turn, kLongestTurn);
    Who.GetSteering().Change<CSteeringTurn_Human>(Target.GetPosition());

    return false;
}

void CStateBattle_Human::Approach(CActorVehicle& Who, const CActor& Target, float Reach)
{
    Begin(Who, Deed::Approach, GetApproachSeconds().Draw());
    m_Reach = Reach;
    m_bRuns = BattleSense::GetEagerness(Who) >= BattleSense::DrawPercent();
    Follow(Who, Target, m_bRuns);
}

void CStateBattle_Human::Strike(CActorVehicle& Who, MotionNumber Motion, const Range& TurnRate, const std::optional<SecondBlow>& Second)
{
    Begin(Who, Deed::Attack, 0.0f);
    m_Second = Second;
    Who.GetSteering().Stop();
    Who.PlayNumber(Motion, { .m_bLoops = false, .m_bAnew = true });
    Who.GetRunner().GoByMotion(1.0f, true);
    Who.GetAttacker().Start();

    if (const CActor* const pTarget = Who.FindTarget())
    {
        Who.GetSteering().Change<CSteeringLook>(*pTarget).m_TurnRate = TurnRate.Draw();
    }
}

void CStateBattle_Human::Pause(CActorVehicle& Who, const CActor& Target)
{
    capgras::NotBuilt(0x1401E3480, "shades that go round the player between two blows");
    Begin(Who, Deed::Pause, DrawPause(Who));
    SpendTime(Who, Target);
}

bool CStateBattle_Human::GoOnPausing(CActorVehicle& Who, const CActor& Target, float Seconds)
{
    m_PartSeconds -= Seconds;

    if (m_PartSeconds <= 0.0f || (m_bFollows && BattleSense::GetDistance(Who, Target) <= Who.GetNumbers().GetAttackReach()))
    {
        SpendTime(Who, Target);
    }

    return false;
}

void CStateBattle_Human::SpendTime(CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kMoreOnTheWay = 1.0f;

    m_PartSeconds = kWaitSeconds.Draw();
    m_GoalSeconds = 0.0f;
    m_bFollows = BattleSense::GetDistance(Who, Target) > Who.GetNumbers().GetAttackReach();

    if (m_bFollows)
    {
        m_PartSeconds += kMoreOnTheWay;
        Follow(Who, Target, false);
    }
    else
    {
        Who.GetSteering().Change<CSteeringStay_Human>();
    }
}

void CStateBattle_Human::GoHome(CActorVehicle& Who)
{
    static constexpr float kNear = 0.5f;
    static constexpr float kAside = 5.0f; // so far from it at most, so that not all of them go to the same place
    static constexpr Range kSeconds = { 3.0f, 5.0f };

    EndPatrol(Who);
    Begin(Who, Deed::GoHome, kSeconds.Draw());
    Who.ForgetTarget();

    const CVector Direction = GameRandom::GetDirection();
    const CVector Aside = tp::K_MATH::GetDirection({ Direction.m_X, 0.0f, Direction.m_Z }) * (GameRandom::GetShare() * kAside);
    Who.GetSteering().Change<CSteeringSeek_Human>(Who.GetHome(m_Start) + Aside, true).m_Near = kNear;
}

void CStateBattle_Human::Patrol(CActorVehicle& Who, float Seconds)
{
    if (m_pPatrol == nullptr)
    {
        m_pPatrol = std::make_unique<CStateBattlePatrol_Human>();
        m_pPatrol->Enter(Who);

        return;
    }

    if (m_pPatrol->Execute(Who, Seconds))
    {
        EndPatrol(Who);
    }
}

void CStateBattle_Human::EndPatrol(CActorVehicle& Who)
{
    if (m_pPatrol != nullptr)
    {
        m_pPatrol->Exit(Who);
        m_pPatrol.reset();
    }
}

bool CStateBattle_Human::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    if (m_pPatrol != nullptr && m_pPatrol->HandleMessage(Who, Message))
    {
        return true;
    }

    if (Message.m_Number != StateMessage::kOutside)
    {
        return false;
    }

    if (m_Deed != Deed::GoHome && m_Deed != Deed::Attack && m_Deed != Deed::Special)
    {
        GoHome(Who);
    }

    return true;
}

void CStateBattle_Human::ThinkAgain(CActorVehicle& Who)
{
    const CActor* const pTarget = Who.FindTarget();

    if (pTarget == nullptr)
    {
        Begin(Who, Deed::Stand, 0.0f);
    }
    else if (BattleSense::GetDistance(Who, *pTarget) > Who.GetNumbers().GetFarDistance())
    {
        Begin(Who, Deed::IsTooFar, kWaitSeconds.Draw());
    }
    else
    {
        Think(Who, *pTarget);
    }
}

void CStateBattle_Human::Think(CActorVehicle& Who, const CActor& Target)
{
    const bool HasMissed =
        (m_Deed == Deed::Attack || m_Deed == Deed::Special) &&
        BattleSense::GetDistance(Who, Target) > Who.GetNumbers().GetAttackReach() * kReachOfBlow.Draw();

    if (HasMissed || !Who.WantsToAttack())
    {
        Pause(Who, Target);
    }
    else
    {
        PrepareAttack(Who, Target);
    }
}

bool CStateBattle_Human::Go(CActorVehicle& Who, const CActor& Target, float Seconds)
{
    static constexpr float kGoalSeconds = 0.5f; // ours: retail's steering follows whoever it is after by itself

    m_SecondsLeft -= Seconds;
    m_GoalSeconds += Seconds;

    switch (m_Deed)
    {
    case Deed::Special:
        if (!GoOnSpecially(Who, Target, Seconds))
        {
            return false;
        }

        EndSpecial(Who);

        return true;

    case Deed::Attack:
        if (m_Second.has_value() && Who.GetMotionFrame() >= m_Second->m_After)
        {
            Who.PlayNumber(m_Second->m_Motion, { .m_StartFrame = m_Second->m_StartFrame, .m_bLoops = false, .m_bAnew = true });
            m_Second.reset();

            return false;
        }

        return Who.HasMotionEnded();

    case Deed::Turn:
        return m_SecondsLeft <= 0.0f || Who.GetSteering().IsDone();

    case Deed::Approach:
        if (BattleSense::GetDistance(Who, Target) <= m_Reach)
        {
            return true;
        }

        break;

    case Deed::Pause:
        if (GoOnPausing(Who, Target, Seconds))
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

bool CStateBattle_Human::Execute(CActorVehicle& Who, float Seconds)
{
    if (m_Deed == Deed::GoHome)
    {
        m_SecondsLeft -= Seconds;

        if (m_SecondsLeft <= 0.0f || Who.GetSteering().IsDone())
        {
            ThinkAgain(Who);
        }

        return false;
    }

    // Whoever has just noticed somebody turns to them first.
    if (m_pPatrol != nullptr)
    {
        Patrol(Who, Seconds);

        if (m_pPatrol != nullptr)
        {
            return false;
        }
    }

    const CActor* const pTarget = Who.FindTarget();

    // Whoever has lost sight of the player finishes the blow, and then stands or wanders about.
    if (pTarget == nullptr)
    {
        const bool IsStriking = (m_Deed == Deed::Attack || m_Deed == Deed::Special) && !Who.HasMotionEnded();

        if (!IsStriking && m_Deed != Deed::Stand)
        {
            if (m_Deed == Deed::Special)
            {
                EndSpecial(Who);
            }

            Begin(Who, Deed::Stand, 0.0f);
        }
        else if (!IsStriking)
        {
            Patrol(Who, Seconds);
        }

        return false;
    }

    if (m_Deed == Deed::Stand || Go(Who, *pTarget, Seconds))
    {
        ThinkAgain(Who);
    }

    return false;
}

// ---- the large shade -------------------------------------------------------------------------------------------------------------------

float CStateBattle_MML::DrawPause(const CActorVehicle& Who) const noexcept
{
    static constexpr float kSlowness = 150.0f;
    static constexpr Range kMood = { 0.7f, 1.3f };
    static constexpr Range kLonger = { 1.0f, 2.0f };

    return kSlowness / (kMood.Draw() * BattleSense::GetEagerness(Who)) * kLonger.Draw();
}

void CStateBattle_MML::PrepareAttack(CActorVehicle& Who, const CActor& Target)
{
    static constexpr int32_t kBlows = 4;
    static constexpr int32_t kBlowsOfFirst = 3; // of a model whose number ends in 1

    const float Distance = BattleSense::GetDistance(Who, Target);
    const CParamSetForVehicle& Numbers = Who.GetNumbers();

    if (!Aims(Who, Target, kTenDegrees))
    {
        return;
    }

    if (Distance <= Numbers.GetRollDistance())
    {
        capgras::NotBuilt(0x1402D7240, "the attack in which the large shade rolls (CStateBattleRollingAttack_MML)");
    }

    if (Distance > Numbers.GetAttackReach())
    {
        Approach(Who, Target, Numbers.GetAttackReach() * kApproachReach.Draw());
    }
    else if (IsBlocked(Who, Target))
    {
        Pause(Who, Target);
    }
    else
    {
        const int32_t Blow = GameRandom::Get() % (Who.GetVariant() == 1 ? kBlowsOfFirst : kBlows);
        Strike(Who, static_cast<MotionNumber>(static_cast<int32_t>(MotionNumber::FirstAttack) + Blow));
    }
}

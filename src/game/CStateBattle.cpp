#include "game/CStateBattle.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/BattleSense.h"
#include "game/CSteeringState.h"
#include "game/CollisionWorld.h"
#include "game/GameRandom.h"

using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;

// Drawn where they are used: 0x1402D9070, 0x1402D9370, 0x1401E3480, 0x1401E56E0.
static constexpr Range kWaitSeconds = { 1.0f, 2.0f };
static constexpr Range kApproachSeconds = { 5.0f, 8.0f };
static constexpr Range kApproachReach = { 1.0f, 1.2f }; // parts of the reach of its blows
static constexpr Range kReachOfBlow = { 0.8f, 1.2f };

static constexpr float kTenDegrees = 0.174533f;    // 0x140AF7DB4
static constexpr float kTwentyDegrees = 0.349066f; // 0x140B57458
static constexpr float kThirtyDegrees = 0.523599f; // 0x140B1BCE8

/** @brief Whether something of the level is between the two. In the place of 0x140195700, which also looks for other enemies. */
static bool IsBlocked(const CActor& From, const CActor& To)
{
    return CollisionWorld::GetInstance().CheckLine(From.GetWaist(), To.GetWaist(), ToMask(CollisionGroup::Wall)).m_bHit;
}

// ---- what all of them do -----------------------------------------------------------------------------------------------------------

void CStateBattle_Human::Enter(CActorVehicle& Who)
{
    Begin(Who, Deed::Stand, 0.0f);
}

void CStateBattle_Human::Exit(CActorVehicle& Who)
{
    Who.GetAttacker().Stop();
    Who.GetSteering().Stop();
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
    Begin(Who, Deed::Approach, kApproachSeconds.Draw());
    m_Reach = Reach;
    m_bRuns = BattleSense::GetEagerness(Who) >= BattleSense::DrawPercent();
    Follow(Who, Target, m_bRuns);
}

void CStateBattle_Human::Strike(CActorVehicle& Who, MotionNumber Motion, const Range& AimSeconds, const std::optional<SecondBlow>& Second)
{
    Begin(Who, Deed::Attack, 0.0f);
    m_TurnSeconds = AimSeconds.Draw();
    m_Second = Second;
    Who.GetSteering().Stop();
    Who.PlayNumber(Motion, { .m_bLoops = false, .m_bAnew = true });
    Who.GetRunner().GoByMotion(1.0f, true);
    Who.GetAttacker().Start();
}

void CStateBattle_Human::Pause(CActorVehicle& Who, const CActor& Target)
{
    capgras::NotBuilt(0x1401E3480, "shades that go round the player between two blows");
    Begin(Who, Deed::Pause, DrawPause(BattleSense::GetEagerness(Who)));
    SpendTime(Who, Target);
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

    Begin(Who, Deed::GoHome, kSeconds.Draw());
    Who.ForgetTarget();

    const CVector Direction = GameRandom::GetDirection();
    const CVector Aside = tp::K_MATH::GetDirection({ Direction.m_X, 0.0f, Direction.m_Z }) * (GameRandom::GetShare() * kAside);
    Who.GetSteering().Change<CSteeringSeek_Human>(Who.GetHome(m_Start) + Aside, true).m_Near = kNear;
}

bool CStateBattle_Human::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    if (Message.m_Number != StateMessage::kOutside)
    {
        return false;
    }

    if (m_Deed != Deed::GoHome && m_Deed != Deed::Attack)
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
        capgras::NotBuilt(0x1401A5750, "shades that wander about as long as they see nobody (CStateBattlePatrol_Human)");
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
        m_Deed == Deed::Attack && BattleSense::GetDistance(Who, Target) > Who.GetNumbers().GetAttackReach() * kReachOfBlow.Draw();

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

        if (m_Second.has_value() && Who.GetMotionFrame() >= m_Second->m_After)
        {
            Who.PlayNumber(m_Second->m_Motion, { .m_StartFrame = m_Second->m_StartFrame, .m_bLoops = false, .m_bAnew = true });
            m_Second.reset();

            return false;
        }

        return Who.HasMotionEnded();
    }

    case Deed::Turn:
        return m_SecondsLeft <= 0.0f || Who.GetSteering().IsDone();

    case Deed::Approach:
        if (BattleSense::GetDistance(Who, Target) <= m_Reach)
        {
            return true;
        }

        break;

    case Deed::Pause:
        m_PartSeconds -= Seconds;

        if (m_PartSeconds <= 0.0f || (m_bFollows && BattleSense::GetDistance(Who, Target) <= Who.GetNumbers().GetAttackReach()))
        {
            SpendTime(Who, Target);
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
        ThinkAgain(Who);
    }

    return false;
}

// ---- the large shade -------------------------------------------------------------------------------------------------------------------

float CStateBattle_MML::DrawPause(float Eagerness) const noexcept
{
    static constexpr float kSlowness = 150.0f;
    static constexpr Range kMood = { 0.7f, 1.3f };
    static constexpr Range kLonger = { 1.0f, 2.0f };

    return kSlowness / (kMood.Draw() * Eagerness) * kLonger.Draw();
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

// ---- the small ones --------------------------------------------------------------------------------------------------------------------

/** @brief 0x1402FA840 and 0x1402F3FC0 (read). */
static float DrawPauseOfSmall(float Eagerness) noexcept
{
    static constexpr float kSlowness = 100.0f;
    static constexpr Range kMood = { 1.2f, 2.0f };
    static constexpr Range kMore = { 0.5f, 1.5f };

    return kSlowness / (kMood.Draw() * Eagerness) + kMore.Draw();
}

float CStateBattle_SMS::DrawPause(float Eagerness) const noexcept
{
    return DrawPauseOfSmall(Eagerness);
}

void CStateBattle_SMS::PrepareAttack(CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kReaches[] = { 2.0f, 1.5f, 4.0f, 4.0f, 2.5f, 1.0f }; // metres, of its six blows
    static constexpr float kReachOfSpecial = 4.5f;
    static constexpr int32_t kNone = -1;

    const float Distance = BattleSense::GetDistance(Who, Target);

    if (Distance <= kReachOfSpecial)
    {
        capgras::NotBuilt(0x1402F93A0, "the special attack of the small shade (CStateBattleAttackSpecial_SMS)");
    }

    if (!Aims(Who, Target, kTwentyDegrees))
    {
        return;
    }

    // Among those that reach far enough the dice decide.
    int32_t Best = kNone;
    float BestDice = 0.0f;

    for (int32_t Blow = 0; Blow < static_cast<int32_t>(std::size(kReaches)); ++Blow)
    {
        if (kReaches[Blow] * kReachOfBlow.Draw() < Distance)
        {
            continue;
        }

        const float Dice = GameRandom::GetShare();

        if (Best == kNone || Dice > BestDice)
        {
            Best = Blow;
            BestDice = Dice;
        }
    }

    if (Best == kNone)
    {
        Approach(Who, Target, Who.GetNumbers().GetAttackReach() * kReachOfBlow.Draw());
    }
    else if (IsBlocked(Who, Target))
    {
        Pause(Who, Target);
    }
    else
    {
        Strike(Who, static_cast<MotionNumber>(static_cast<int32_t>(MotionNumber::FirstAttack) + Best));
    }
}

float CStateBattle_SMG::DrawPause(float Eagerness) const noexcept
{
    return DrawPauseOfSmall(Eagerness);
}

void CStateBattle_SMG::PrepareAttack(CActorVehicle& Who, const CActor& Target)
{
    static constexpr int32_t kBlows = 6;
    static constexpr Range kLongerAim = { 0.6f, 0.8f };

    // What may follow on the first four.
    static constexpr SecondBlow kSeconds[] = {
        { static_cast<MotionNumber>(11), 58.0f, 26.0f },
        { static_cast<MotionNumber>(14), 56.0f, 24.0f },
        { static_cast<MotionNumber>(13), 64.0f, 19.0f },
        { static_cast<MotionNumber>(12), 60.0f, 18.0f },
    };

    if (!Aims(Who, Target, kThirtyDegrees))
    {
        return;
    }

    const float Reach = Who.GetNumbers().GetAttackReach();

    if (BattleSense::GetDistance(Who, Target) > Reach)
    {
        Approach(Who, Target, Reach * kReachOfBlow.Draw());
    }
    else if (IsBlocked(Who, Target))
    {
        Pause(Who, Target);
    }
    else
    {
        const int32_t Blow = GameRandom::Get() % kBlows;
        const bool HasSecond =
            Blow < static_cast<int32_t>(std::size(kSeconds)) && Who.GetHabits().m_SpecialChance >= BattleSense::DrawPercent();

        Strike(Who, static_cast<MotionNumber>(static_cast<int32_t>(MotionNumber::FirstAttack) + Blow), kLongerAim,
               HasSecond ? std::optional(kSeconds[Blow]) : std::nullopt);
    }
}

float CStateBattle_Thrower::DrawPause(float Eagerness) const noexcept
{
    return DrawPauseOfSmall(Eagerness);
}

void CStateBattle_Thrower::Think(CActorVehicle& Who, const CActor& Target)
{
    const CParamSetForVehicle& Numbers = Who.GetNumbers();
    const float Distance = BattleSense::GetDistance(Who, Target);

    if (Distance <= Numbers.GetAttackReach() && Who.WantsToAttack())
    {
        PrepareAttack(Who, Target);

        return;
    }

    if (Distance <= Numbers.GetDashDistance())
    {
        capgras::NotBuilt(0x1402F2560, "what the small shades throw (CStateBattleShoot_SMA, CStateBattleShot_SMM)");
    }

    if (Distance > Numbers.GetRollDistance() && BattleSense::GetEagerness(Who) >= BattleSense::DrawPercent())
    {
        Approach(Who, Target, GameRandom::GetFloat(Numbers.GetRollDistance(), Numbers.GetDashDistance()));
    }
    else
    {
        Pause(Who, Target);
    }
}

void CStateBattle_Thrower::PrepareAttack(CActorVehicle& Who, const CActor& Target)
{
    if (Aims(Who, Target, kTwentyDegrees))
    {
        Strike(Who, MotionNumber::BlowOfThrower);
    }
}

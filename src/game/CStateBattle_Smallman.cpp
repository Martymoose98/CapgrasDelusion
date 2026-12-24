#include "game/CStateBattle_Smallman.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/BulletMan.h"
#include "game/CAudioMan.h"
#include "game/GameDifficult.h"
#include "game/GameRandom.h"
#include "game/PlaceMath.h"

using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;
using Quarter = BattleSense::Quarter;

static constexpr Range kReachOfBlow = { 0.8f, 1.2f };

static constexpr float kTwentyDegrees = 0.349066f; // 0x140B57458
static constexpr float kThirtyDegrees = 0.523599f; // 0x140B1BCE8

// ---- between two blows -----------------------------------------------------------------------------------------------------------------

/** @brief 0x1402FA840 and 0x1402F3FC0 (read). */
static float DrawPauseOfSmall(float Eagerness) noexcept
{
    static constexpr float kSlowness = 100.0f;
    static constexpr Range kMood = { 1.2f, 2.0f };
    static constexpr Range kMore = { 0.5f, 1.5f };

    return kSlowness / (kMood.Draw() * Eagerness) + kMore.Draw();
}

float CStateBattle_Smallman::DrawPause(const CActorVehicle& Who) const noexcept
{
    static constexpr Range kInRage = { 0.5f, 1.2f };

    return Who.IsEnraged() ? kInRage.Draw() : DrawPauseOfSmall(BattleSense::GetEagerness(Who));
}

void CStateBattle_Smallman::Pause(CActorVehicle& Who, const CActor& Target)
{
    CStateBattle_Human::Begin(Who, Deed::Pause, DrawPause(Who));
    m_NoStepSeconds = 0.0f;
    Wait(Who, Target);
}

void CStateBattle_Smallman::Wait(CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kStep = 4.5f; // metres that have to be free
    static constexpr float kFarAway = 2.0f; // times the distance at which it keeps
    static constexpr Quarter kLeftThenBack[] = { Quarter::Left, Quarter::Behind };
    static constexpr Quarter kRightThenBack[] = { Quarter::Right, Quarter::Behind };

    const float Distance = BattleSense::GetDistance(Who, Target);
    const CParamSetForVehicle& Numbers = Who.GetNumbers();

    if (Distance > Numbers.GetRollDistance() * kFarAway)
    {
        Begin(Who, Target, BattleSense::GetEagerness(Who) >= BattleSense::DrawPercent() ? Waiting::Follow : Waiting::Look);

        return;
    }

    Quarter Side = Quarter::Nowhere;

    if (Distance <= Numbers.GetAttackReach())
    {
        switch (BattleSense::GetQuarter(Who, Target.GetPosition()))
        {
        case Quarter::Ahead:
            Side = BattleSense::FindStepBack(Who, kStep);
            break;

        case Quarter::Left:
            Side = BattleSense::FindFreeSide(Who, kRightThenBack, kStep);
            break;

        case Quarter::Right:
            Side = BattleSense::FindFreeSide(Who, kLeftThenBack, kStep);
            break;

        default:
            break;
        }
    }

    // One that has yet to take shape does not jump about.
    const bool Steps = Side != Quarter::Nowhere && Who.GetHitBallCount() > 0;
    Begin(Who, Target, Steps ? Waiting::Step : Waiting::Look, Side);
}

void CStateBattle_Smallman::Begin(CActorVehicle& Who, const CActor& Target, Waiting New, Quarter Side)
{
    static constexpr float kSlowness = 100.0f;
    static constexpr Range kMood = { 1.5f, 2.0f };
    static constexpr Range kLookSeconds = { 1.0f, 2.0f };
    static constexpr Range kFollowSeconds = { 1.5f, 3.0f };
    static constexpr Range kFollowMore = { 1.0f, 2.0f };
    static constexpr Range kNear = { 0.8f, 1.1f }; // parts of the distance at which it keeps
    static constexpr float kLookSpeed = 1.5f;

    const float Eagerness = BattleSense::GetEagerness(Who);
    m_Waiting = New;

    switch (New)
    {
    case Waiting::Step:
        Who.GetSteering().Change<CSteeringStep_Smallman>(Target, static_cast<CSteeringStep_Smallman::Side>(Side));
        break;

    case Waiting::Follow:
    {
        CSteeringSeek_Human& Seek = Who.GetSteering().Change<CSteeringSeek_Human>(Target.GetPosition(), false);
        Seek.m_Near = Who.GetNumbers().GetRollDistance() * kNear.Draw();
        Seek.m_TimeLimit = kFollowMore.Draw() * Eagerness / kSlowness + kFollowSeconds.Draw();
        break;
    }

    case Waiting::Look:
    {
        CSteeringLook_Human& Look = Who.GetSteering().Change<CSteeringLook_Human>(Target);
        Look.m_MotionSpeed = kLookSpeed;
        Look.m_TimeLimit = kSlowness / (kMood.Draw() * Eagerness) + kLookSeconds.Draw();
        break;
    }

    case Waiting::Stand:
        break;
    }
}

bool CStateBattle_Smallman::SeesChance(CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kPercentAtLying = 50.0f;
    static constexpr float kHalf = 0.5f;

    if (BattleSense::IsBehind(Who, Target.GetPosition()))
    {
        return false;
    }

    if (BattleSense::GetQuarter(Target, Who.GetPosition()) == Quarter::Behind)
    {
        return (BattleSense::GetEagerness(Who) + Who.GetHabits().m_AttackWish) * kHalf >= BattleSense::DrawPercent();
    }

    return Target.IsHelpless() && kPercentAtLying >= BattleSense::DrawPercent();
}

bool CStateBattle_Smallman::TryToEvade(CActorVehicle& Who, const CActor& Target, float Seconds)
{
    static constexpr float kSeesBlow = 0.5f; // second, on average
    static constexpr float kStep = 4.5f;
    static constexpr float kNear = 4.0f;
    static constexpr Range kNoStepSeconds = { 0.8f, 1.2f };

    const bool Sees = BattleSense::GetDistance(Who, Target) <= kNear && !BattleSense::IsBehind(Target, Who.GetPosition()) &&
                      !BattleSense::IsBehind(Who, Target.GetPosition()) && BattleSense::HappensWithin(kSeesBlow, Seconds) &&
                      Target.IsStriking() && m_NoStepSeconds <= 0.0f;

    if (!Sees)
    {
        return false;
    }

    if (Who.GetHabits().m_EvadeChance < BattleSense::DrawPercent())
    {
        m_NoStepSeconds = kNoStepSeconds.Draw();

        return false;
    }

    const Quarter Side = BattleSense::FindStepBack(Who, kStep);

    if (Side == Quarter::Nowhere)
    {
        return false;
    }

    Begin(Who, Target, Waiting::Step, Side);

    return true;
}

bool CStateBattle_Smallman::GoOnPausing(CActorVehicle& Who, const CActor& Target, float Seconds)
{
    static constexpr float kSeesChance = 0.5f; // second, on average

    const bool IsFree = m_Waiting != Waiting::Step;

    if (IsFree && snow::GameDifficult::GetInstance().Get().m_bStrikesLying != 0 &&
        BattleSense::GetQuarter(Who, Target.GetPosition()) == Quarter::Ahead && (Target.IsHelpless() || Who.IsEnraged()))
    {
        return true;
    }

    if (m_Waiting == Waiting::Follow && BattleSense::HappensWithin(kSeesChance, Seconds))
    {
        if (BattleSense::GetDistance(Who, Target) <= Who.GetNumbers().GetRollDistance())
        {
            Wait(Who, Target);

            return false;
        }

        if (SeesChance(Who, Target))
        {
            return true;
        }
    }
    else if (m_Waiting == Waiting::Look && TryToEvade(Who, Target, Seconds))
    {
        return false;
    }

    m_NoStepSeconds -= m_NoStepSeconds > 0.0f ? Seconds : 0.0f;

    // Retail's steering knows whom it follows.
    if (auto* const pSeek = dynamic_cast<CSteeringSeek*>(Who.GetSteering().GetCurrent()); pSeek != nullptr)
    {
        pSeek->SetGoal(Target.GetPosition());
    }

    if (Who.GetSteering().IsDone())
    {
        Wait(Who, Target);
    }

    return false;
}

// ---- the sword -------------------------------------------------------------------------------------------------------------------------

void CStateBattle_SMS::PrepareAttack(CActorVehicle& Who, const CActor& Target)
{
    static constexpr float kReaches[] = { 2.0f, 1.5f, 4.0f, 4.0f, 2.5f, 1.0f }; // metres, of its six blows
    static constexpr float kReachOfSpecial = 4.5f;
    static constexpr int32_t kNone = -1;

    const float Distance = BattleSense::GetDistance(Who, Target);

    // In a rage more often. Retail asks for it with the same words once more after each such blow (+0x68), but never sets that.
    const float SpecialChance = Who.GetHabits().m_SpecialChance * (Who.IsEnraged() ? CActorVehicle::kRageFactor : 1.0f);

    if (Distance <= kReachOfSpecial && BattleSense::GetQuarter(Who, Target.GetPosition()) == BattleSense::Quarter::Ahead &&
        SpecialChance >= BattleSense::DrawPercent())
    {
        StartSpecial(Who, Target);

        return;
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

void CStateBattle_SMS::StartSpecial(CActorVehicle& Who, const CActor& Target)
{
    using Side = CSteeringStep_Smallman::Side;

    static constexpr float kNear = 2.1f;        // metres: then it steps aside, else back
    static constexpr float kStep = 2.0f;        // so long the way has to be free
    static constexpr float kTurnRateAside = 5.0f;
    static constexpr float kRageSeconds = 3.0f;
    static constexpr Quarter kLeftFirst[] = { Quarter::Left, Quarter::Right };
    static constexpr Quarter kRightFirst[] = { Quarter::Right, Quarter::Left };

    BeginSpecial(Who);
    m_SpecialStep = SpecialStep::Steps;
    m_bHasShot = false;
    m_FrameBefore = Who.GetMotionFrame(); // of the motion before it, which goes on until the step begins
    Who.GetAttacker().Start();

    const bool IsNear = BattleSense::GetDistance(Who, Target) <= kNear;
    const Quarter Free = BattleSense::FindFreeSide(Who, (GameRandom::Get() & 1) == 0 ? kLeftFirst : kRightFirst, kStep);
    m_bStepsAside = IsNear && Free != Quarter::Nowhere;

    const Side Where = !m_bStepsAside ? Side::Back : Free == Quarter::Left ? Side::Left : Side::Right;
    CSteeringStep_Smallman& Step = Who.GetSteering().Change<CSteeringStep_Smallman>(Target, Where);

    if (m_bStepsAside)
    {
        Step.m_TurnRate = kTurnRateAside;
        Step.m_bAtOnce = true;
        Who.Enrage(kRageSeconds);
        capgras::NotBuilt(0x1406C4E60, "what the player hears when somebody steps round them (message 22)");
    }
}

bool CStateBattle_SMS::GoOnSpecially(CActorVehicle& Who, const CActor& Target, float /*Seconds*/)
{
    static constexpr auto kHeavyBlow = static_cast<MotionNumber>(15); // the last of the six
    static constexpr uint32_t kFlash = 5005;
    static constexpr uint32_t kFlashSound = 5085;
    static constexpr int32_t kWave = 102;
    static constexpr float kStepEnd = 75.0f; // frames, first of the step and then of the blow
    static constexpr float kGatherFrame = 77.0f;
    static constexpr float kStrikeFrame = 85.0f;
    static constexpr float kWaveFrame = 93.0f;
    static constexpr float kBlendSeconds = 0.2f;
    static constexpr float kGatherSpeed = 0.1f;
    static constexpr float kStrikeSpeed = 1.5f;
    static constexpr Range kPush = { 0.01f, 0.02f }; // metres in 1/60 s
    static constexpr float kPushRate = 0.1f;

    if (m_SpecialStep != SpecialStep::Steps && Who.GetPlayingNumber() != kHeavyBlow)
    {
        return true; // a model without that motion, which there is none of
    }

    const float Frame = Who.GetMotionFrame();
    const auto HasPassed = [&](float Which) { return m_FrameBefore < Which && Frame >= Which; };

    switch (m_SpecialStep)
    {
    case SpecialStep::Steps:
        if (m_bStepsAside)
        {
            Who.SetPush(Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn) * kPush.Draw(), kPushRate);
        }

        if (!Who.GetSteering().IsDone() && !HasPassed(kStepEnd))
        {
            break;
        }

        // Whoever has stepped aside is on its way already.
        Who.PlayNumber(kHeavyBlow, { .m_Speed = kStrikeSpeed,
                                     .m_BlendSeconds = kBlendSeconds,
                                     .m_StartFrame = m_bStepsAside ? kGatherFrame : 0.0f,
                                     .m_bLoops = false,
                                     .m_bAnew = true });
        Who.GetSteering().Change<CSteeringLook>(Target);
        m_SpecialStep = SpecialStep::Swings;
        m_FrameBefore = 0.0f;

        return false;

    case SpecialStep::Swings:
        if (Frame >= kGatherFrame)
        {
            const CVector Place = Who.GetPosition();
            Who.GetOwnEffects().Add(Who, kFlash, OwnEffects::kAtWaist);
            CAudioMan::GetInstance().PlaySe(kFlashSound, &Place);
            Who.GetRunner().SetMotionSpeed(kGatherSpeed, true);
            m_SpecialStep = SpecialStep::Gathers;
        }

        break;

    case SpecialStep::Gathers:
        if (Frame >= kStrikeFrame)
        {
            Who.GetOwnEffects().Remove(kFlash);
            Who.GetRunner().SetMotionSpeed(kStrikeSpeed, true);
            m_SpecialStep = SpecialStep::Strikes;
        }

        break;

    case SpecialStep::Strikes:
        if (HasPassed(kWaveFrame) && !m_bHasShot)
        {
            static constexpr float kLeastStrength = 0.1f;

            BulletShot Shot;
            Shot.m_Number = kWave;
            Shot.m_Strength = std::max(static_cast<float>(Who.GetNumbers().GetMagicAttack_maybe()), kLeastStrength);
            Shot.m_Shooter = Who.GetHandle();
            Shot.m_Place = LookAlong(Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), { 0.0f, 1.0f, 0.0f }, Who.GetWaist());
            BulletMan::GetInstance().Make(Shot);
            m_bHasShot = true;
        }

        m_FrameBefore = Frame;

        return Who.HasMotionEnded();
    }

    m_FrameBefore = Frame;

    return false;
}

void CStateBattle_SMS::EndSpecial(CActorVehicle& Who)
{
    static constexpr uint32_t kFlash = 5005;

    Who.GetOwnEffects().Remove(kFlash);
}

void CStateBattle_SMG::PrepareAttack(CActorVehicle& Who, const CActor& Target)
{
    static constexpr int32_t kBlows = 6;
    static constexpr Range kFasterTurn = { 0.6f, 0.8f };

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

        Strike(Who, static_cast<MotionNumber>(static_cast<int32_t>(MotionNumber::FirstAttack) + Blow), kFasterTurn,
               HasSecond ? std::optional(kSeconds[Blow]) : std::nullopt);
    }
}

float CStateBattle_Thrower::DrawPause(const CActorVehicle& Who) const noexcept
{
    return DrawPauseOfSmall(BattleSense::GetEagerness(Who));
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

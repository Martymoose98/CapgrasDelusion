#include "game/CStateDamage_Hansel.h"

#include <algorithm>

#include "game/ActionMarkers.h"
#include "game/BattleSense.h"
#include "game/CStateBattle_Hansel.h"
#include "game/CStateDamage.h"
#include "game/CStateScript.h"
#include "game/DamageInfo.h"
#include "game/GameRandom.h"
#include "game/PlaceMath.h"
#include "game/ScriptCallbacks.h"
#include "game/StateMessages.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;
using HitFlag = CActorVehicle::HitFlag;

static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

// ---- what no other state has heard -----------------------------------------------------------------------------------------------------

void CStateGlobal_Hansel::TakeBlow(CActorVehicle& Who, int32_t Number, const DamageResult& Result)
{
    if (!Who.IsAlive())
    {
        m_Whose.GetWishes().Change<CStateDead_Human>(Who);

        return;
    }

    const bool IsBroken = Number == StateMessage::kGuardBroken;

    if (!IsBroken && !(Result.m_pHit != nullptr && Result.m_pHit->Has(DamageFlag_Middle | DamageFlag_Heavy)))
    {
        return;
    }

    if (IsBroken || Number == StateMessage::kGuardHeld)
    {
        m_Whose.GetWishes().Change<CStateGuardHit_Hansel>(m_Whose, IsBroken);
    }
    else
    {
        m_Whose.GetWishes().Change<CStateDamage_Human>(Result, Who);
    }
}

bool CStateGlobal_Hansel::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    switch (Message.m_Number)
    {
    case StateMessage::kHurt:
        m_Whose.Suffer(*static_cast<const DamageResult*>(Message.m_pDetails));
        [[fallthrough]];

    case StateMessage::kGuardHeld:
    case StateMessage::kGuardBroken:
        TakeBlow(Who, Message.m_Number, *static_cast<const DamageResult*>(Message.m_pDetails));

        return true;

    case StateMessage::kBackToOwnState:
    case StateMessage::kOtherGuards:
        m_Whose.StartBattle(HanselDeed::Think);

        return true;

    case StateMessage::kMayFight:
        if (m_Whose.GetPhase() == CActorHansel::Phase::Both)
        {
            m_Whose.SetMood(CActorHansel::Mood::Calm);
        }

        return true;

    case StateMessage::kDies:
        m_Whose.GetWishes().Change<CStateDead_Human>(Who);

        return true;

    case StateMessage::kTurnedBack:
        if (Who.IsAlive())
        {
            m_Whose.GetWishes().Change<CStateFlick_Human>();
        }

        return true;

    case StateMessage::kStartScript:
        m_Whose.GetWishes().SetCurrent(std::make_unique<CStateScript_Human>()); // at once: what it shall do follows in the same frame

        return true;

    default:
        return false;
    }
}

// ---- its guard -------------------------------------------------------------------------------------------------------------------------

void CStateGuardHit_Hansel::Enter(CActorVehicle& Who)
{
    static constexpr float kBlendSeconds = 0.1f;

    Who.GetSteering().Stop();
    Who.GetRunner().GoByMotion(1.0f, true);
    Who.GetRunner().StopTurning();
    Who.PlayNumber(m_bIsBroken ? MotionNumber::GuardBroken : MotionNumber::GuardHeld,
                   { .m_BlendSeconds = kBlendSeconds, .m_bLoops = false, .m_bAnew = true });
}

bool CStateGuardHit_Hansel::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    if (Who.HasMotionEnded())
    {
        StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);
    }

    return false;
}

bool CStateGuardHit_Hansel::HandleMessage(CActorVehicle& /*Who*/, const StateMessage& Message)
{
    static constexpr float kStrikesBackPercent = 40.0f;

    if (m_bIsBroken || Message.m_Number != StateMessage::kGuardHeld || kStrikesBackPercent < BattleSense::DrawPercent())
    {
        return false;
    }

    m_Whose.LowerGuard();
    m_Whose.StartBattle(HanselDeed::StrongAttack);

    return true;
}

// ---- its mark --------------------------------------------------------------------------------------------------------------------------

CStateActionMarker_Hansel::CStateActionMarker_Hansel(CActorHansel& Whose, const DamageResult& Result, int32_t Percent, float ShareAfterwards)
    : CState(kPriority), m_Whose(Whose), m_Direction(Whose.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn) * -1.0f),
      m_Force(Result.m_pHit != nullptr ? Result.m_pHit->m_ThrowForce : 0.0f), m_Percent(Percent), m_ShareAfterwards(ShareAfterwards)
{
    if (const CVector Push = Result.m_pHit != nullptr ? Result.m_pHit->GetPush(Whose) : CVector{}; tp::K_MATH::HasLength(Push))
    {
        m_Direction = Push;
    }
}

void CStateActionMarker_Hansel::Enter(CActorVehicle& Who)
{
    static constexpr float kLeastForce = 0.3f;
    static constexpr float kPart = 0.3f;
    static constexpr float kLeastRise = 0.1f; // metres in 1/60 s, as the next ones
    static constexpr Range kPush = { 0.35f, 0.6f };
    static constexpr Range kRise = { 0.08f, 0.1f };
    static constexpr float kPushRate = 0.05f;

    const float Force = std::max(m_Force, kLeastForce);

    m_Whose.SetMarked(true);
    Who.GetAttacker().Stop();
    Who.GetSteering().Stop();
    Who.GetRunner().GoByMotion(1.0f, true);
    Who.GetRunner().StopTurning();

    // It looks at whoever has hit it, and flies backwards.
    Who.SetMatrix(LookAlong(m_Direction * -1.0f, kUp, Who.GetPosition()));
    Who.SetPush(m_Direction * (kPush.Draw() * Force * kPart), kPushRate);
    Who.SetRiseSpeed(kRise.Draw() * Force + kLeastRise);

    m_bIsOtherWay = (GameRandom::Get() & 1) != 0;
    Who.PlayNumber(m_bIsOtherWay ? MotionNumber::SecondBlown : MotionNumber::FirstBlown,
                   { .m_BlendSeconds = 0.0f, .m_bLoops = false, .m_bAnew = true });
}

void CStateActionMarker_Hansel::Exit(CActorVehicle& Who)
{
    if (ActionMarkers::GetInstance().IsOn(Who))
    {
        ActionMarkers::GetInstance().End();
    }

    Who.ClearPush();
    m_Whose.SetMarked(false);
}

void CStateActionMarker_Hansel::BringMark(void) const
{
    static constexpr int32_t kAtWaist = -2;
    static constexpr float kPerCent = 0.01f;
    static constexpr float kSeconds = 9.6f;
    static constexpr int32_t kMarkIsThere = 299; // for scripts

    ActionMarker Mark;
    Mark.m_Part = kAtWaist;
    Mark.m_Radius = m_Whose.GetHitBallRadius(0);
    Mark.m_Size = ActionMarker::Size::Middle;
    Mark.m_MaxLife = std::max(m_Whose.GetPartOfLife(static_cast<float>(m_Percent) * kPerCent), 1);

    ActionMarkers& Marks = ActionMarkers::GetInstance();
    const int32_t Number = Marks.Make(Mark);
    Marks.SetLife(Number, Mark.m_MaxLife - m_Whose.GetMarkDamage());
    Marks.Start(m_Whose, kSeconds);
    ScriptCallbacks::GetInstance().AnnounceMessage(kMarkIsThere);
}

bool CStateActionMarker_Hansel::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    static constexpr float kLongestFlight = 5.0f;

    // Each of the two ways to be blown away has its own fall, and its own way to lie and to get up.
    static constexpr int32_t kLands = 1;
    static constexpr int32_t kLies = 2;
    static constexpr int32_t kRises = 3;

    const auto GetNext = [this](int32_t Step)
    { return static_cast<MotionNumber>(static_cast<int32_t>(m_bIsOtherWay ? MotionNumber::SecondBlown : MotionNumber::FirstBlown) + Step); };

    switch (m_Step)
    {
    case Step::Flies:
        if ((!Who.IsInAir() && Who.GetRiseSpeed() <= 0.0f) || GetTime() > kLongestFlight)
        {
            Who.PlayNumber(GetNext(kLands), { .m_BlendSeconds = 0.1f, .m_bLoops = false, .m_bAnew = true });
            m_Step = Step::Lands;
        }

        break;

    case Step::Lands:
        if (Who.HasMotionEnded())
        {
            Who.PlayNumber(GetNext(kLies), {});
            BringMark();
            m_Step = Step::Lies;
        }

        break;

    case Step::Lies:
        if (m_bIsOver)
        {
            Who.PlayNumber(GetNext(kRises), { .m_bLoops = false, .m_bAnew = true });
            Who.GetNumbers().SetLife(m_Whose.GetPartOfLife(m_ShareAfterwards));
            m_Step = Step::Rises;
        }

        break;

    case Step::Rises:
        if (Who.HasMotionEnded())
        {
            StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);
            m_Step = Step::Over;
        }

        break;

    case Step::Over:
        break;
    }

    return false;
}

bool CStateActionMarker_Hansel::HandleMessage(CActorVehicle& /*Who*/, const StateMessage& Message)
{
    static constexpr int32_t kBroken = 241; // for scripts, which say what comes next: until then it lies there

    switch (Message.m_Number)
    {
    case StateMessage::kMarkIsBroken:
        m_bIsBroken = true;
        ScriptCallbacks::GetInstance().AnnounceMessage(kBroken);

        return true;

    case StateMessage::kMarkIsOver:
        m_bIsOver = !m_bIsBroken;

        return true;

    case StateMessage::kHurt:
        m_Whose.Suffer(*static_cast<const DamageResult*>(Message.m_pDetails));

        return true;

    case StateMessage::kGuardHeld:
    case StateMessage::kGuardBroken:
    case StateMessage::kOtherGuards:
        return true;

    default:
        return false;
    }
}

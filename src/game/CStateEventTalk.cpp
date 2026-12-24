#include "game/CStateEventTalk.h"

#include <cmath>
#include <numbers>
#include <utility>

#include "game/CActorVehicle.h"
#include "game/CScriptMan.h"
#include "game/CSteeringState.h"
#include "game/CTalkWindow.h"

using tp::K_MATH::CVector;

/** @brief Between the way they look and the way to a place, on the ground, in radians. 0x1402B2D00 (read). */
static float GetAngleTo(const CActorVehicle& Who, const CVector& Place)
{
    const CVector Ahead = Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Way = Place - Who.GetPosition();
    const float Side = Ahead.m_Z * Way.m_X - Ahead.m_X * Way.m_Z;
    const float Along = Ahead.m_X * Way.m_X + Ahead.m_Z * Way.m_Z;

    return std::abs(std::atan2(Side, Along));
}

/** @brief Retail sets the bits 0x20 and 0x80 (0x1404DFD50, read); what the second is for was not seen. */
void CStateEventTalk_Human::HoldGame(bool IsHeld)
{
    CScriptMan& Scripts = CScriptMan::GetInstance();
    const uint32_t Others = Scripts.GetPause() & ~static_cast<uint32_t>(CScriptMan::Pause_Timers);
    Scripts.SetPause(IsHeld ? Others | CScriptMan::Pause_Timers : Others);
}

void CStateEventTalk_Human::Enter(CActorVehicle& Who)
{
    static constexpr float kStraightEnough = std::numbers::pi_v<float> / 12.0f; // 0x140B6CBB8
    static constexpr float kMotionSpeed = 1.5f;
    static constexpr float kLongestTurn = 5.0f; // seconds

    CActor* const pOther = CActor::Find(m_Other);
    HoldGame(true);

    if (pOther != nullptr)
    {
        pOther->HandleMessage({ ActorMessage::kPersonTalks, &Who });
    }

    if (m_bTurns && pOther != nullptr && GetAngleTo(Who, pOther->GetPosition()) > kStraightEnough)
    {
        CSteeringTurn_Human& Turn = Who.GetSteering().Change<CSteeringTurn_Human>(pOther->GetPosition());
        Turn.m_MotionSpeed = kMotionSpeed;
        Turn.m_TimeLimit = kLongestTurn;
        m_Step = Step::Turns;

        return;
    }

    Who.GetSteering().Stop();
    Who.GetRunner().Stand(true);
    Who.GetRunner().StopTurning();
    Begin(Who);
}

void CStateEventTalk_Human::Exit(CActorVehicle& Who)
{
    if (m_Step != Step::IsOver && m_Step != Step::IsLeft)
    {
        m_Step = Step::IsLeft;
        End(Who);
    }
}

void CStateEventTalk_Human::Begin(CActorVehicle& Who)
{
    if (Who.GetSteering().IsDone())
    {
        Who.StandIdly();
    }

    m_Step = Step::Talks;

    if (m_Talk >= 0)
    {
        CTalkWindow::GetInstance().Start(m_Talk);
    }
}

void CStateEventTalk_Human::End(CActorVehicle& Who)
{
    CTalkWindow::GetInstance().Close(false);
    HoldGame(false);

    if (CActor* const pOther = CActor::Find(m_Other))
    {
        pOther->HandleMessage({ ActorMessage::kPersonIsDone, &Who });
    }

    // Whoever has taken over needs no word that it is over. The message deletes this state, so it is the last thing.
    if (std::exchange(m_Step, Step::IsOver) != Step::IsLeft)
    {
        StateMessages::GetInstance().Send(StateMessage::kEndScript, Who, Who, &StateMessage::kAfterTalk);
    }
}

bool CStateEventTalk_Human::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    switch (m_Step)
    {
    case Step::Turns:
        if (Who.GetSteering().IsDone())
        {
            Begin(Who);
        }

        return false;

    case Step::Talks:
        if (!CTalkWindow::GetInstance().IsOpen())
        {
            End(Who);

            return true;
        }

        if (m_NextMotion && Who.GetSteering().IsDone())
        {
            Who.PlayIndexAndStop(*std::exchange(m_NextMotion, std::nullopt), { .m_BlendSeconds = CActorVehicle::kTalkBlendSeconds });
        }

        return false;

    default:
        return true;
    }
}

bool CStateEventTalk_Human::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    switch (Message.m_Number)
    {
    case StateMessage::kTalkMotion:
    case StateMessage::kStandMotion:
        if (Message.m_pDetails != nullptr)
        {
            m_NextMotion = *static_cast<const int32_t*>(Message.m_pDetails);
        }

        return false;

    case StateMessage::kEndTalk:
        End(Who);

        return true;

    default:
        return false;
    }
}

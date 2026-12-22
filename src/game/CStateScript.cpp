#include "game/CStateScript.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorMotion.h"
#include "game/CActorVehicle.h"
#include "game/CSteeringState.h"

using snow::ScriptAction;
using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;

void CStateScript_Human::Enter(CActorVehicle& Who)
{
    m_Doing = 0;
    Who.StandIdly();
}

void CStateScript_Human::Exit(CActorVehicle& Who)
{
    m_OnDone = {};
    Who.GetRunner().SetTurnRate(1.0f, true);
    Who.StandIdly();
}

void CStateScript_Human::TellScript(void)
{
    if (const auto Tell = std::exchange(m_OnDone, {}))
    {
        Tell();
    }
}

void CStateScript_Human::Stay(CActorVehicle& Who)
{
    const ScriptAction Rest = { .m_Kind = ScriptAction::Kind::Stand };
    StateMessages::GetInstance().Send(StateMessage::kScriptStay, Who, Who, &Rest);
}

bool CStateScript_Human::HasMotionEnded(CActorVehicle& Who)
{
    if (!Who.GetMotion().IsCreated() || Who.GetMotion().GetChannel(0)->HasEnded())
    {
        if (m_CountLeft <= 1)
        {
            return true;
        }

        --m_CountLeft;
        Who.PlayIndex(m_Motion, { .m_BlendSeconds = 0.0f, .m_bLoops = false, .m_bAnew = true });
    }

    return false;
}

bool CStateScript_Human::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    static constexpr float kNearEnough = 0.5f; // 0x140D4F070, metres

    switch (m_Doing)
    {
    case StateMessage::kScriptMotion:
        if (m_CountLeft == 0 || !HasMotionEnded(Who))
        {
            return false;
        }

        TellScript();

        if (m_bKeepsPose)
        {
            m_Doing = 0;
            return false;
        }

        break;

    case StateMessage::kScriptStay:
    case StateMessage::kScriptTurn:
    case StateMessage::kScriptSeek:
    {
        if (!Who.GetSteering().IsDone())
        {
            return false;
        }

        TellScript();
        Who.GetRunner().SetGoRate(1.0f, true);
        Who.GetRunner().SetTurnRate(1.0f, true);

        // Who did not come through is put there, so that the script finds everybody in their places.
        const CVector Left = m_Goal - Who.GetPosition();

        if (m_Doing == StateMessage::kScriptSeek && std::hypot(Left.m_X, Left.m_Z) > kNearEnough)
        {
            tp::K_MATH::CMatrix Place = Who.GetMatrix();
            Place.SetColumn(tp::K_MATH::kTranslationColumn, m_Goal);
            Who.PlaceAt(Place, true);
        }

        break;
    }

    default:
        return false;
    }

    // What the script was told may have asked for the next thing already, but only as a call for the next frame.
    Stay(Who);

    return false;
}

bool CStateScript_Human::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    static constexpr float kNearWalking = 0.05f; // 0x140ABE628
    static constexpr float kNearRunning = 0.1f;  // 0x140D4F044
    static constexpr float kFastTurn = 3.0f;

    if (Message.m_pDetails != nullptr && (Message.m_Number == StateMessage::kTalkMotion || Message.m_Number == StateMessage::kStandMotion))
    {
        Who.PlayIndexAndStop(*static_cast<const int32_t*>(Message.m_pDetails), { .m_BlendSeconds = CActorVehicle::kTalkBlendSeconds });
        m_Doing = Message.m_Number;

        return true;
    }

    if (Message.m_pDetails == nullptr || Message.m_Number < StateMessage::kScriptStay || Message.m_Number > StateMessage::kScriptMotion)
    {
        return false;
    }

    const auto& Wanted = *static_cast<const ScriptAction*>(Message.m_pDetails);

    switch (Message.m_Number)
    {
    case StateMessage::kScriptStay:
        Who.GetSteering().Change<CSteeringStay_Human>();
        break;

    case StateMessage::kScriptTurn:
        Who.GetSteering().Change<CSteeringTurn_Human>(Who.GetPosition() + CVector{ std::sin(Wanted.m_Yaw), 0.0f, std::cos(Wanted.m_Yaw) });
        break;

    case StateMessage::kScriptSeek:
    {
        CSteeringSeek_Human& Way = Who.GetSteering().Change<CSteeringSeek_Human>(Wanted.m_Goal, Wanted.m_bRuns);
        Way.m_GoRate = Wanted.m_SpeedRate;
        Way.m_MotionSpeed = Wanted.m_SpeedRate;
        Way.m_TurnRate = kFastTurn;
        Way.m_Near = Wanted.m_bRuns ? kNearRunning : kNearWalking;
        Way.m_bLimitsTime = true;
        m_Goal = Wanted.m_Goal;
        break;
    }

    default:
        m_Motion = Who.GetMotion().IsCreated() ? Who.GetMotion().Find(Wanted.m_Motion) : tp::mot::MotionPackages::kNoMotion;
        m_CountLeft = std::abs(Wanted.m_Count);
        m_bKeepsPose = Wanted.m_Count < 0;
        m_CountLeft = m_Motion == tp::mot::MotionPackages::kNoMotion ? 1 : m_CountLeft; // then it is over with the one that is on

        if (!Who.PlayIndexAndStop(m_Motion, { .m_BlendSeconds = Wanted.m_BlendFrames / kFramesPerSecond, .m_bLoops = m_CountLeft == 0,
                                              .m_bAnew = true }))
        {
            capgras::Log("a script asks for the motion %s, which is not there", Wanted.m_Motion.c_str());
        }

        break;
    }

    m_Doing = Message.m_Number;
    m_OnDone = Wanted.m_OnDone;

    return true;
}

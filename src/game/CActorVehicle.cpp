#include "game/CActorVehicle.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/ActorMotion.h"

using tp::K_MATH::CVector;
using tp::mot::MotionPackages;

CActorVehicle::CActorVehicle(int32_t ChannelCount) noexcept : CActorBodyBase(ChannelCount), m_Runner(*this), m_Steering(*this) {}

int32_t CActorVehicle::FindNumber(MotionNumber Number)
{
    static constexpr const char* kNames[] = {
        "_01_stay^lo_01",        "_01_walk^lo_01", "_01_dash^lo_01",        "_01_run^lo_01", "_01_stayrot^l^lo_01",
        "_01_stayturn^l^lo_01", "_01_stay^lo_04", "_01_stayrot^l^lo_04", "_01_stayturn^l^lo_04",
    };
    static_assert(std::size(kNames) == static_cast<size_t>(MotionNumber::Count));

    const auto Index = static_cast<size_t>(Number);
    std::optional<int32_t>& Known = m_MotionsByNumber[Index];

    if (!GetMotion().IsCreated())
    {
        return MotionPackages::kNoMotion;
    }

    if (!Known)
    {
        Known = GetMotion().Find(kNames[Index]);
    }

    return *Known;
}

bool CActorVehicle::HasMotion(MotionNumber Number) { return FindNumber(Number) != MotionPackages::kNoMotion; }

bool CActorVehicle::PlayNumber(MotionNumber Number, const MotionWish& Wish) { return PlayIndex(FindNumber(Number), Wish); }

bool CActorVehicle::PlayIndex(int32_t Motion, const MotionWish& Wish)
{
    if (Motion == MotionPackages::kNoMotion || !GetMotion().IsCreated())
    {
        return false;
    }

    // The speed goes over to a new one little by little, but not from forwards to backwards.
    const float Before = m_Runner.GetMotionSpeed();
    const bool IsOtherWay = Before * Wish.m_Speed < 0.0f;
    const bool IsAtOnce = Wish.m_bAnew || IsOtherWay;

    tp::mot::MotionOrder Order;
    Order.m_Motion = Motion;
    Order.m_bLoops = Wish.m_bLoops;
    Order.m_BlendTime = Wish.m_BlendSeconds;
    Order.m_Start = Wish.m_bAnew ? tp::mot::MotionOrder::Start::Anew : tp::mot::MotionOrder::Start::GoOn;
    Order.m_Speed = IsAtOnce ? Wish.m_Speed : Before;
    m_Runner.SetMotionSpeed(Wish.m_Speed, IsAtOnce);

    return Play(0, Order);
}

bool CActorVehicle::PlayIndexAndStop(int32_t Motion, const MotionWish& Wish)
{
    m_Steering.Stop();
    m_Runner.Stand(true);
    m_Runner.StopTurning();

    return PlayIndex(Motion, Wish);
}

void CActorVehicle::SetScriptMode(bool IsOn)
{
    StateMessages::GetInstance().Send(IsOn ? StateMessage::kStartScript : StateMessage::kEndScript, *this, *this);
}

void CActorVehicle::DoForScript(const snow::ScriptAction& Action)
{
    using Kind = snow::ScriptAction::Kind;

    int32_t Number = StateMessage::kScriptStay;

    switch (Action.m_Kind)
    {
    case Kind::Look:
        Number = StateMessage::kScriptTurn;
        break;
    case Kind::Seek:
        Number = StateMessage::kScriptSeek;
        break;
    case Kind::PlayMotion:
        Number = StateMessage::kScriptMotion;
        break;
    default:
        break;
    }

    if (!HandleStateMessage({ GetHandle(), GetHandle(), Number, 0.0f, &Action }) && Action.m_OnDone)
    {
        capgras::Log("a script wants something of somebody whom it does not lead");
        Action.m_OnDone();
    }
}

void CActorVehicle::OnTouch(CActor& Other)
{
    static constexpr TouchDetails kStops = { true };

    StateMessages::GetInstance().Send(StateMessage::kTouched, Other, *this, &kStops);
}

void CActorVehicle::OnBlocked(CActor& Other)
{
    static constexpr TouchDetails kGoesOn = { false };

    StateMessages::GetInstance().Send(StateMessage::kTouched, Other, *this, &kGoesOn);
}

bool CActorVehicle::ExecuteFourth(float Seconds)
{
    m_Steering.Execute(Seconds);
    m_Runner.Execute();

    return CActorBodyBase::ExecuteFourth(Seconds);
}

void CActorVehicle::UpdateModel(float Seconds)
{
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kGravity = 0.0091000004f; // metres a frame, each frame
    static constexpr float kFastestFall = -1.0f;     // metres a frame

    m_Runner.LastUpdate(Seconds);
    m_Steering.LastUpdate(Seconds);

    if (!IsFlying_maybe())
    {
        const float Frames = Seconds * kFramesPerSecond;

        if (IsInAir() || m_RiseSpeed > 0.0f)
        {
            AddWay({ 0.0f, m_RiseSpeed * Frames, 0.0f });
        }

        m_RiseSpeed = std::max(m_RiseSpeed - kGravity * Frames, kFastestFall);
    }

    CActorBodyBase::UpdateModel(Seconds);
}

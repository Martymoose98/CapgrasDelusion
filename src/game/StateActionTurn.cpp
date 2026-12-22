#include "game/StateActionTurn.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/ActorActionBody.h"
#include "game/CCamera.h"

namespace snow
{

using tp::K_MATH::CVector;
using tp::K_MATH::GetDirection;
using tp::K_MATH::GetLength;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kFullTurn = 2.0f * kPi;

static float GetYawOf(const CVector& Direction) noexcept { return std::atan2(Direction.m_X, Direction.m_Z); }

/** @brief -pi to pi. */
static float WrapAngle(float Angle) noexcept { return std::remainder(Angle, kFullTurn); }

void StateActionTurn::OnStart(void)
{
    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_BodyUse = BodyUse::State;
    Controller.m_bMayNotJump = true;

    const tp::K_MATH::CMatrix& Camera = CameraManager::GetInstance().GetMatrix();
    const CVector From = TurnByCamera(Camera, m_Throw.m_From);
    const CVector To = TurnByCamera(Camera, m_Throw.m_To);

    if (GetLength(From) > 0.0f && GetLength(To) > 0.0f)
    {
        const CVector Ahead = GetDirection(From);
        m_Actor.SetSpeedVector(Ahead * GetLength(m_Actor.GetSpeedVector()));
        m_Actor.SetYaw(GetYawOf(Ahead));
        m_Yaw = GetYawOf(To);
    }
    else if (const CVector& Speed = m_Actor.GetSpeedVector(); GetLength(Speed) > 0.0f)
    {
        m_Actor.SetYaw(GetYawOf(Speed));
        m_Yaw = GetYawOf(Speed * -1.0f);
    }

    StateActionSequential::OnStart();
}

void StateActionTurn::UpdatePart(float Seconds)
{
    static constexpr float kSecondsPerFrame = 1.0f / 60.0f;

    const command::RaiseFlag* const pFlag = m_Actor.GetFlag(command::RaiseFlag::Flag_TurnRound);

    if (pFlag == nullptr || Seconds <= 0.0f)
    {
        return;
    }

    m_Seconds += Seconds;

    // Always to the same side, as the motion does, however far it is.
    const float Way = WrapAngle(m_Yaw - m_Actor.GetYaw());
    const float Left = Way < 0.0f ? Way + kFullTurn : Way;
    const float SecondsLeft = pFlag->m_Number * kSecondsPerFrame - m_Seconds;
    const float Step = SecondsLeft > 0.0f ? Left / SecondsLeft * Seconds : Left;

    // The goal follows the stick, as fast as somebody turns who dashes.
    if (const CVector& Stick = m_Actor.GetWeightedStick(); GetLength(Stick) > 0.0f)
    {
        const float Most = m_Actor.GetRate(Rate::TurnSpeed) * m_Actor.GetDashStage().m_TurnSpeed * Seconds;
        m_Yaw = WrapAngle(m_Yaw + std::clamp(WrapAngle(GetYawOf(Stick) - m_Yaw), -Most, Most));
    }

    const float ToGoal = WrapAngle(m_Yaw - m_Actor.GetYaw());
    m_Actor.SetYaw(std::fabs(ToGoal) <= Step ? m_Yaw : WrapAngle(m_Actor.GetYaw() + Step));
}

void StateActionRunTurn::OnStart(void)
{
    m_Actor.GetController().m_Setting = MoveSetting::Run;
    StateActionTurn::OnStart();
}

void StateActionRunTurn::OnEnd(void) { m_Actor.GetController().m_GoOnAfter = GoOn::InTheMiddle; }

void StateActionDashTurn::OnStart(void)
{
    if (m_Actor.IsFastDash())
    {
        SetName("dash2_turn");
    }

    ActionStateController& Controller = m_Actor.GetController();
    Controller.m_bDashes = true;
    Controller.m_Setting = MoveSetting::Dash;
    StateActionTurn::OnStart();
}

void StateActionDashTurn::OnEnd(void)
{
    ActionStateController& Controller = m_Actor.GetController();

    if (Controller.m_bDashes)
    {
        Controller.m_GoOnAfter = GoOn::Anew;
    }
}

} // namespace snow

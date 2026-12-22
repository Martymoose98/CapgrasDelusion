#include "game/CRunner.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/CActorVehicle.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kFramesPerSecond = 60.0f;
static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr int kForwardColumn = 2;

/** @brief How quickly the three values come to their goals: 0x1402A76C0 (read). */
static constexpr float kGoShare = 0.3f;
static constexpr float kTurnShare = 0.2f;
static constexpr float kMotionShare = 0.1f;

CRunner::CRunner(CActorVehicle& Owner) noexcept : m_Owner(Owner), m_GoRate(kGoShare), m_TurnRate(kTurnShare), m_MotionSpeed(kMotionShare)
{
    m_TurnRate.m_Value = m_TurnRate.m_Goal = 1.0f;
    m_MotionSpeed.m_Value = m_MotionSpeed.m_Goal = 1.0f;
}

void CRunner::SetGoRate(float Rate, bool Now) noexcept
{
    m_GoRate.m_Goal = Rate;
    m_GoRate.m_Value = Now ? Rate : m_GoRate.m_Value;
}

void CRunner::SetTurnRate(float Rate, bool Now) noexcept
{
    m_TurnRate.m_Goal = Rate;
    m_TurnRate.m_Value = Now ? Rate : m_TurnRate.m_Value;
}

void CRunner::SetMotionSpeed(float Speed, bool Now) noexcept
{
    m_MotionSpeed.m_Goal = Speed;
    m_MotionSpeed.m_Value = Now ? Speed : m_MotionSpeed.m_Value;
}

void CRunner::Stand(bool Now) noexcept
{
    m_Going = Going::No;
    SetGoRate(0.0f, Now);
}

void CRunner::GoByMotion(float Rate, bool Now) noexcept
{
    m_Going = Going::ByMotion;
    SetGoRate(Rate, Now);
}

void CRunner::GoAhead(bool Runs, float Rate, bool Now) noexcept
{
    m_Going = Going::Ahead;
    m_bRuns = Runs;
    SetGoRate(Rate, Now);
}

void CRunner::TurnTo(const CVector& Direction, float Rate, bool Now) noexcept
{
    m_bTurns = true;
    m_Wanted = Direction;
    SetTurnRate(Rate, Now);
}

void CRunner::Execute(void)
{
    if (m_Going != Going::ByMotion || !m_Owner.GetMotion().IsCreated())
    {
        return;
    }

    const CVector Step = m_Owner.GetMotion().GetRootStep(0).GetColumn(tp::K_MATH::kTranslationColumn) * m_GoRate.m_Value;

    if (tp::K_MATH::GetLength(Step) > 0.0f)
    {
        m_Owner.AddWay(Step);
    }
}

float CRunner::StepAngle(float Yaw, float Wanted, float Step) noexcept
{
    const float Whole = std::remainder(Wanted - Yaw, 2.0f * kPi);

    return std::fabs(Whole) <= Step ? Wanted : Yaw + std::copysign(Step, Whole);
}

void CRunner::LastUpdate(float Seconds)
{
    const CVector Ahead = m_Owner.GetMatrix().GetColumn(kForwardColumn);

    if (m_bTurns && (m_Wanted.m_X != 0.0f || m_Wanted.m_Z != 0.0f))
    {
        const float Step = m_Speeds.m_Turn * m_TurnRate.m_Value * Seconds;
        const float Yaw = StepAngle(std::atan2(Ahead.m_X, Ahead.m_Z), std::atan2(m_Wanted.m_X, m_Wanted.m_Z), Step);

        CMatrix Turned = tp::K_MATH::MakeRotationY(Yaw);
        Turned.SetColumn(tp::K_MATH::kTranslationColumn, m_Owner.GetPosition());
        m_Owner.SetMatrix(Turned);
    }

    if (m_Going == Going::Ahead)
    {
        m_Owner.AddWay(Ahead * ((m_bRuns ? m_Speeds.m_Run : m_Speeds.m_Walk) * m_GoRate.m_Value * Seconds));
    }

    const float Frames = Seconds * kFramesPerSecond;
    m_GoRate.Step(Frames);
    m_TurnRate.Step(Frames);
    m_MotionSpeed.Step(Frames);

    if (m_Owner.GetMotion().IsCreated())
    {
        m_Owner.GetMotion().GetChannel(0)->SetSpeed(m_MotionSpeed.m_Value);
    }
}

#include "game/CSteeringGiant.h"

#include <cmath>
#include <numbers>

#include "game/BattleSense.h"
#include "game/CActorGiant.h"

using tp::K_MATH::CVector;

void CSteeringStay_Giant::Enter(CActorVehicle& Who)
{
    Who.PlayNumber(ToNumber(GiantMotion::Stand), { .m_Speed = m_MotionSpeed, .m_BlendSeconds = m_BlendSeconds, .m_bAnew = m_bAtOnce });
    Who.GetRunner().GoByMotion(m_GoRate, m_bAtOnce);
    Who.GetRunner().StopTurning();
}

bool CSteeringStay_Giant::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    static constexpr float kRoarPercent = 5.0f;
    static constexpr float kRoarBlendSeconds = 0.2f;

    const float Frame = Who.GetMotionFrame();
    const bool BeginsAgain = Frame < m_FrameBefore;
    m_FrameBefore = Frame;

    if (m_bRoars && Who.HasMotionEnded())
    {
        m_bRoars = false;
        m_FrameBefore = 0.0f;
        Who.PlayNumber(ToNumber(GiantMotion::Stand), { .m_BlendSeconds = m_BlendSeconds });
    }
    else if (!m_bRoars && BeginsAgain && BattleSense::DrawPercent() <= kRoarPercent)
    {
        m_bRoars = true;
        Who.PlayNumber(ToNumber(GiantMotion::Roar), { .m_BlendSeconds = kRoarBlendSeconds, .m_bLoops = false, .m_bAnew = true });
    }

    return !m_bRoars && IsTimeOver();
}

/** @brief The motions of 0x140310C30 (read). */
static void PlayTurnOfGiant(CActorVehicle& Who, bool IsToLeft, float Speed, float BlendSeconds)
{
    Who.PlayNumber(ToNumber(IsToLeft ? GiantMotion::RotateLeft : GiantMotion::RotateRight),
                   { .m_Speed = Speed, .m_BlendSeconds = BlendSeconds });
}

CSteeringTurn_Giant::CSteeringTurn_Giant(const CVector& Goal, float MotionSpeed) noexcept : CSteeringTurn(Goal)
{
    m_MotionSpeed = MotionSpeed > 0.0f ? MotionSpeed : m_MotionSpeed;
}

void CSteeringTurn_Giant::PlayTurn(CActorVehicle& Who, bool IsToLeft) { PlayTurnOfGiant(Who, IsToLeft, m_MotionSpeed, m_BlendSeconds); }

CSteeringLook_Giant::CSteeringLook_Giant(const CActor& Whom, float Angle) noexcept : m_Whom(Whom.GetHandle()), m_Angle(Angle) {}

void CSteeringLook_Giant::Enter(CActorVehicle& Who)
{
    Who.GetRunner().Stand(m_bAtOnce);
    Who.GetRunner().StopTurning();
    Who.PlayNumber(ToNumber(GiantMotion::Stand), { .m_BlendSeconds = m_BlendSeconds });
    Look(Who);
}

void CSteeringLook_Giant::Look(CActorVehicle& Who)
{
    static constexpr float kNearEnough = 0.14153947f; // radians, of which 0x140AF4CC8 has the cosine: 0.99

    const CActor* const pWhom = CActor::Find(m_Whom);
    const float Angle = pWhom != nullptr ? BattleSense::GetAngleTo(Who, *pWhom) : 0.0f;

    if (Angle <= (m_bTurns ? kNearEnough : m_Angle))
    {
        if (m_bTurns)
        {
            m_bTurns = false;
            Who.GetRunner().StopTurning();
            Who.PlayNumber(ToNumber(GiantMotion::Stand), { .m_BlendSeconds = m_BlendSeconds });
        }

        return;
    }

    const CVector Way = pWhom->GetPosition() - Who.GetPosition();
    const bool IsToLeft = BattleSense::IsToLeft(Who, pWhom->GetPosition());

    if (!m_bTurns || IsToLeft != m_bToLeft)
    {
        PlayTurnOfGiant(Who, IsToLeft, m_MotionSpeed, m_BlendSeconds);
    }

    m_bTurns = true;
    m_bToLeft = IsToLeft;
    Who.GetRunner().TurnTo(tp::K_MATH::GetDirection({ Way.m_X, 0.0f, Way.m_Z }), m_TurnRate, false);
}

bool CSteeringLook_Giant::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    Look(Who);

    return IsTimeOver();
}

int32_t CSteeringSeek_Giant::GetGoingMotion(bool /*Runs*/) const noexcept { return static_cast<int32_t>(GiantMotion::Walk); }

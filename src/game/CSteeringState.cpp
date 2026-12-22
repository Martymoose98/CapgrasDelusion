#include "game/CSteeringState.h"

#include <algorithm>
#include <cmath>

#include "capgras/Log.h"
#include "game/CActorVehicle.h"
#include "game/GameRandom.h"

using tp::K_MATH::CVector;
using Number = CActorVehicle::MotionNumber;

static constexpr int kForwardColumn = 2;

/** @brief On the ground from one place to another. */
static CVector GetFlatWay(const CVector& From, const CVector& To) noexcept { return { To.m_X - From.m_X, 0.0f, To.m_Z - From.m_Z }; }

/** @brief The same with a length of 1, or along z if there is no way. 0x1402B1AB0 (read). */
static CVector GetFlatDirection(const CVector& From, const CVector& To) noexcept
{
    const CVector Way = GetFlatWay(From, To);

    return tp::K_MATH::GetLength(Way) > 0.0f ? tp::K_MATH::GetDirection(Way) : CVector{ 0.0f, 0.0f, 1.0f };
}

// ---- standing ----------------------------------------------------------------------------------------------------------

void CSteeringStay::Enter(CActorVehicle& Who)
{
    static constexpr float kSlowest = 0.8f; // 0x140D4F088
    static constexpr float kRange = 0.4f;   // 0x140AE9F4C

    CActorVehicle::MotionWish Wish = { .m_Speed = kSlowest + GameRandom::GetShare() * kRange, .m_BlendSeconds = m_BlendSeconds };
    Wish.m_StartShare = m_bBeginsAnywhere ? GameRandom::GetShare() : 0.0f;
    Who.PlayIndex(m_Motion, Wish);
    Who.GetRunner().GoByMotion(m_GoRate, m_bAtOnce);
    Who.GetRunner().StopTurning();
}

bool CSteeringStay::Execute(CActorVehicle& /*Who*/, float /*Seconds*/) { return IsTimeOver(); }

void CSteeringStay_Human::Enter(CActorVehicle& Who)
{
    Who.PlayNumber(Who.GetStandNumber(), { .m_Speed = m_MotionSpeed, .m_BlendSeconds = m_BlendSeconds, .m_bAnew = m_bAtOnce });
}

bool CSteeringStay_Human::Execute(CActorVehicle& /*Who*/, float /*Seconds*/) { return IsTimeOver(); }

// ---- turning -----------------------------------------------------------------------------------------------------------

/** @brief Above 0 if the goal is to the left. */
static float GetSide(const CActorVehicle& Who, const CVector& Direction) noexcept
{
    const CVector Ahead = Who.GetMatrix().GetColumn(kForwardColumn);

    return Ahead.m_Z * Direction.m_X - Ahead.m_X * Direction.m_Z;
}

/** @brief There is only a motion for the turn to the left; to the right it runs backwards. */
void CSteeringTurn_Human::PlayTurn(CActorVehicle& Who, bool IsToLeft)
{
    if (Who.HasMotion(Number::RotateLeft))
    {
        Who.PlayNumber(Number::RotateLeft, { .m_Speed = IsToLeft ? m_MotionSpeed : -m_MotionSpeed, .m_BlendSeconds = m_BlendSeconds });
    }
}

void CSteeringTurn::Enter(CActorVehicle& Who)
{
    const CVector Direction = GetFlatDirection(Who.GetPosition(), m_Goal);
    m_LastSide = GetSide(Who, Direction);

    Who.GetRunner().Stand(false);
    Who.GetRunner().TurnTo(Direction, m_TurnRate, false);
    PlayTurn(Who, m_LastSide >= 0.0f);

    capgras::NotBuilt(0x1403086C0, "the motions for a turn by half a circle: everybody turns step by step");
}

bool CSteeringTurn::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    static constexpr float kNearEnough = 0.99f; // 0x140AF4CC8, a cosine

    const CVector Direction = GetFlatDirection(Who.GetPosition(), m_Goal);
    const float Side = GetSide(Who, Direction);
    const float Cosine = tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(kForwardColumn), Direction);
    const bool IsPast = Cosine > 0.0f && Side * m_LastSide < 0.0f;
    m_LastSide = Side;
    Who.GetRunner().SetWanted(Direction);

    if (Cosine < kNearEnough && !IsPast)
    {
        return IsTimeOver();
    }

    // The last bit at once.
    tp::K_MATH::CMatrix Turned = tp::K_MATH::MakeRotationY(std::atan2(Direction.m_X, Direction.m_Z));
    Turned.SetColumn(tp::K_MATH::kTranslationColumn, Who.GetPosition());
    Who.SetMatrix(Turned);
    Who.GetRunner().Stand(true);
    Who.GetRunner().StopTurning();
    Who.PlayNumber(Who.GetStandNumber(), { .m_BlendSeconds = m_BlendSeconds });

    return true;
}

// ---- going on ---------------------------------------------------------------------------------------------------------

static constexpr float kFramesPerSecond = 60.0f;

/** @brief 0x140305FF0 (read), in metres. */
static constexpr float kWanderRadius = 0.5f;
static constexpr float kWanderAhead = 40.0f;
static constexpr float kWanderStep = 0.1f; // a frame

void CSteeringWander_Human::Enter(CActorVehicle& Who)
{
    const CVector Ahead = Who.GetMatrix().GetColumn(kForwardColumn);
    m_Offset = Ahead * kWanderStep;

    Who.GetRunner().GoByMotion(m_GoRate, m_bAtOnce);
    Who.GetRunner().TurnTo(Ahead, m_TurnRate, m_bAtOnce);
    Who.PlayNumber(Number::Walk, { .m_Speed = m_MotionSpeed, .m_BlendSeconds = m_BlendSeconds, .m_bAnew = m_bAtOnce });
}

bool CSteeringWander_Human::Execute(CActorVehicle& Who, float Seconds)
{
    const auto DrawStep = [Seconds](void) { return (2.0f * GameRandom::GetShare() - 1.0f) * kWanderStep * Seconds * kFramesPerSecond; };

    const CVector Ahead = Who.GetMatrix().GetColumn(kForwardColumn);
    m_Offset.m_Z += DrawStep();
    m_Offset.m_X += DrawStep();
    m_Offset = (tp::K_MATH::GetLength(m_Offset) > 0.0f ? tp::K_MATH::GetDirection(m_Offset) : Ahead) * kWanderRadius;
    Who.GetRunner().SetWanted(GetFlatDirection(Who.GetPosition(), Who.GetPosition() + Ahead * kWanderAhead + m_Offset));

    return IsTimeOver();
}

// ---- going round -------------------------------------------------------------------------------------------------------

void CSteeringCircle_Human::Enter(CActorVehicle& Who)
{
    static constexpr float kFastTurn = 3.0f; // 0x1401F0240 gives it

    Who.GetRunner().GoByMotion(m_GoRate, m_bAtOnce);
    Who.GetRunner().TurnTo(GetWayAlong(GetFlatDirection(Who.GetPosition(), m_Center)), kFastTurn, m_bAtOnce);
    Who.PlayNumber(Number::Dash, { .m_Speed = m_MotionSpeed, .m_BlendSeconds = m_BlendSeconds, .m_bAnew = m_bAtOnce });
}

bool CSteeringCircle_Human::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    Who.GetRunner().SetWanted(GetWayAlong(GetFlatDirection(Who.GetPosition(), m_Center)));

    return IsTimeOver();
}

void CSteeringCircle_Human::LastUpdate(CActorVehicle& Who)
{
    static constexpr float kMostOff = 0.5f; // 0x140D4F070: further away it does not pull

    const CVector Position = Who.GetPosition();
    const CVector Next = Position + Who.GetWay();

    if (std::fabs(tp::K_MATH::GetLength(GetFlatWay(Next, m_Center)) - m_Radius) <= kMostOff)
    {
        const CVector OnCircle = m_Center - GetFlatDirection(Next, m_Center) * m_Radius;
        Who.SetWay({ OnCircle.m_X - Position.m_X, Who.GetWay().m_Y, OnCircle.m_Z - Position.m_Z });
    }
}

// ---- going somewhere --------------------------------------------------------------------------------------------------

int32_t CSteeringSeek_Human::GetGoingMotion(bool Runs) const noexcept { return static_cast<int32_t>(Runs ? Number::Dash : Number::Walk); }

void CSteeringSeek::Begin(CActorVehicle& Who)
{
    Who.GetRunner().GoByMotion(m_GoRate, m_bAtOnce);
    Who.GetRunner().TurnTo(GetFlatDirection(Who.GetPosition(), m_Goal), m_TurnRate, m_bAtOnce);
    Who.PlayNumber(static_cast<Number>(GetGoingMotion(m_bRuns)),
                   { .m_Speed = m_MotionSpeed, .m_BlendSeconds = m_BlendSeconds, .m_bAnew = m_bAtOnce });
}

void CSteeringSeek::Enter(CActorVehicle& Who)
{
    static constexpr float kPatience = 2.0f;

    if (m_bLimitsTime)
    {
        const RunnerSpeeds& Speeds = Who.GetRunner().GetSpeeds();
        const float Speed = m_bRuns ? Speeds.m_Run : Speeds.m_Walk;
        m_TimeLimit = Speed > 0.0f ? kPatience * tp::K_MATH::GetLength(GetFlatWay(Who.GetPosition(), m_Goal)) / Speed : m_TimeLimit;
    }

    m_Before = Who.GetPosition();
    Begin(Who);
}

bool CSteeringSeek::IsThere(const CActorVehicle& Who) const noexcept
{
    static constexpr float kPastRadii = 2.0f;
    static constexpr float kStillAhead = 0.5f; // 0x140D4F070, a cosine

    const float Distance = tp::K_MATH::GetLength(GetFlatWay(Who.GetPosition(), m_Goal));

    if (m_Near < 0.0f || Distance <= m_Near)
    {
        return m_Near >= 0.0f;
    }

    // Has it gone past? Then the goal lies in another direction than a frame ago. Here the height counts, unlike in the distance.
    return Distance <= kPastRadii * Who.GetRadius() &&
           tp::K_MATH::DotProduct(tp::K_MATH::GetDirection(m_Goal - m_Before), tp::K_MATH::GetDirection(m_Goal - Who.GetPosition())) <=
               kStillAhead;
}

void CSteeringSeek::SlowDown(CActorVehicle& Who)
{
    static constexpr float kNearRadii = 3.0f;
    static constexpr float kLeastRate = 0.1f;     // 0x140D4F044
    static constexpr float kFastestTurn = 3.0f;   // looking the other way it turns five times as fast
    static constexpr float kWalksInstead = 0.3f;  // 0x140ACE430

    if (tp::K_MATH::GetLength(GetFlatWay(Who.GetPosition(), m_Goal)) > kNearRadii * Who.GetRadius())
    {
        return;
    }

    const float Cosine =
        tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(kForwardColumn), GetFlatDirection(Who.GetPosition(), m_Goal));
    Who.GetRunner().SetGoRate(std::clamp(Cosine, kLeastRate, 1.0f) * m_GoRate, false);
    Who.GetRunner().SetTurnRate(std::max(kFastestTurn - 2.0f * Cosine, 1.0f) * m_TurnRate, false);

    if (m_bRuns && Cosine <= kWalksInstead)
    {
        m_bRuns = false;
        Begin(Who);
    }
}

bool CSteeringSeek::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    Who.GetRunner().SetWanted(GetFlatDirection(Who.GetPosition(), m_Goal));

    if (IsTimeOver() || IsThere(Who))
    {
        return true;
    }

    SlowDown(Who);
    m_Before = Who.GetPosition();

    return false;
}

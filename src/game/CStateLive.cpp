#include "game/CStateLive.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <utility>

#include "game/CActorVehicle.h"
#include "game/CScriptMan.h"
#include "game/CStateSeekByPath.h"
#include "game/CSteeringState.h"
#include "game/CollisionWorld.h"
#include "game/GameRandom.h"
#include "game/MapPaths.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr int kSideColumn = 0;
static constexpr int kForwardColumn = 2;
static constexpr float kTurnPatience = 5.0f; // seconds
static constexpr float kFarAhead = 10.0f;    // metres, to have a goal in a direction: 0x140AD8D80

/** @brief How long they stand or go on: 3 to 5 seconds. */
static float DrawPause(void) noexcept
{
    static constexpr float kLeast = 3.0f;
    static constexpr float kRange = 2.0f;

    return kLeast + GameRandom::GetShare() * kRange;
}

static CVector GetDirection(float Yaw) noexcept { return { std::sin(Yaw), 0.0f, std::cos(Yaw) }; }

static float GetYaw(const CActorVehicle& Who) noexcept
{
    const CVector Ahead = Who.GetMatrix().GetColumn(kForwardColumn);

    return std::atan2(Ahead.m_X, Ahead.m_Z);
}

// ---- the plan ----------------------------------------------------------------------------------------------------------

/** @brief The two points of the net in one number. */
static std::pair<uint32_t, uint32_t> GetEnds(int32_t Place) noexcept
{
    static constexpr uint32_t kPart = 100;
    const auto Both = static_cast<uint32_t>(Place) & 0xFFFF;

    return { Both / kPart % kPart, Both % kPart };
}

uint32_t LifePlan::GetGoal(void) noexcept
{
    static constexpr float kFirst = 0.5f; // a chance

    if (m_Goal == kNoGoal)
    {
        const auto [First, Second] = GetEnds(m_Place);
        m_Goal = GameRandom::GetShare() <= kFirst ? First : Second;
    }

    return m_Goal;
}

void LifePlan::TurnRound(void) noexcept
{
    const auto [First, Second] = GetEnds(m_Place);
    m_Goal = m_Goal == First ? Second : First;
}

void CStateLive_Human::Choose(void)
{
    switch (m_Plan.m_Kind)
    {
    case LifePlan::Kind::Wanders:
        m_Ways.Change<CStateLiveWander_Human>(m_Plan);
        return;

    case LifePlan::Kind::Circles:
        if (CMatrix Point; CScriptMan::GetInstance().FindPoint(m_Plan.m_Place, Point))
        {
            m_Ways.Change<CStateLiveCircle_Human>(m_Plan, Point.GetColumn(tp::K_MATH::kTranslationColumn));
            return;
        }

        break;

    case LifePlan::Kind::GoesBetween:
        if (const PathGraph& Net = MapPaths::GetInstance().Get(MapPaths::Net::People); !Net.IsEmpty())
        {
            m_Ways.Change<CStateSeekByPath_Human>(Net, m_Plan.GetGoal(), m_Plan.m_Size != 0.0f);
            return;
        }

        m_Plan.m_Kind = LifePlan::Kind::Stays; // for good, in retail as well
        break;

    default:
        break;
    }

    m_Ways.Change<CStateLiveStay_Human>(m_Plan, m_bIsAfterTalk);
}

void CStateLive_Human::Enter(CActorVehicle& /*Who*/) { Choose(); }

void CStateLive_Human::Exit(CActorVehicle& /*Who*/) { m_Ways.Stop(); }

bool CStateLive_Human::Execute(CActorVehicle& /*Who*/, float Seconds)
{
    m_Seconds = Seconds;
    m_Ways.Execute(Seconds);

    if (m_Ways.IsDone())
    {
        if (m_Plan.m_Kind == LifePlan::Kind::GoesBetween)
        {
            m_Plan.TurnRound();
        }

        Choose();
    }

    return false;
}

void CStateLive_Human::LastUpdate(CActorVehicle& /*Who*/) { m_Ways.LastUpdate(m_Seconds); }

bool CStateLive_Human::HandleMessage(CActorVehicle& /*Who*/, const StateMessage& Message) { return m_Ways.HandleMessage(Message); }

// ---- staying -----------------------------------------------------------------------------------------------------------

/** @brief To look where they look at home. Retail builds the whole matrix anew, so that nothing leans any more. */
static void TurnAtOnce(CActorVehicle& Who, float Yaw) noexcept
{
    CMatrix Turned = tp::K_MATH::MakeRotationY(Yaw);
    Turned.SetColumn(tp::K_MATH::kTranslationColumn, Who.GetPosition());
    Who.SetMatrix(Turned);
}

void CStateLiveStay_Human::Enter(CActorVehicle& Who)
{
    if (Who.IsSitting())
    {
        Stand(Who, !m_bIsAfterTalk);
    }
    else
    {
        TurnBack(Who, !m_bIsAfterTalk);
    }
}

void CStateLiveStay_Human::Stand(CActorVehicle& Who, bool BeginsAnywhere)
{
    m_bTurns = false;
    Who.GetSteering().Change<CSteeringStay>(Who.GetIdleMotion(), BeginsAnywhere);
}

void CStateLiveStay_Human::TurnBack(CActorVehicle& Who, bool BeginsAnywhere)
{
    static constexpr float kNearEnough = 0.99f; // a cosine

    const CVector Home = GetDirection(m_Plan.m_Yaw);

    if (tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(kForwardColumn), Home) > kNearEnough)
    {
        TurnAtOnce(Who, m_Plan.m_Yaw);
        Stand(Who, BeginsAnywhere);
        return;
    }

    m_bTurns = true;
    Who.GetSteering().Change<CSteeringTurn_Human>(Who.GetPosition() + Home * kFarAhead).m_TimeLimit = kTurnPatience;
}

bool CStateLiveStay_Human::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    static constexpr float kNearEnough = 0.05f; // radians

    if (m_bTurns)
    {
        if (Who.GetSteering().IsDone())
        {
            Stand(Who, false);
        }

        return false;
    }

    if (std::fabs(std::remainder(GetYaw(Who) - m_Plan.m_Yaw, 2.0f * std::numbers::pi_v<float>)) <= kNearEnough)
    {
        return false;
    }

    if (Who.IsSitting())
    {
        TurnAtOnce(Who, m_Plan.m_Yaw);
    }
    else
    {
        TurnBack(Who, false);
    }

    return false;
}

// ---- wandering ---------------------------------------------------------------------------------------------------------

float CStateLiveWander_Human::GetInterval(void) const noexcept
{
    static constexpr float kUsual = 10.0f;

    return m_Plan.m_Size > 0.0f ? m_Plan.m_Size : kUsual;
}

/** @brief Over the ground, with a length of 1. */
static CVector GetFlatDirection(const CVector& Way) noexcept
{
    const CVector Flat = { Way.m_X, 0.0f, Way.m_Z };

    return tp::K_MATH::GetLength(Flat) > 0.0f ? tp::K_MATH::GetDirection(Flat) : CVector{ 0.0f, 0.0f, 1.0f };
}

/** @brief Whether it lies in the quarter ahead of them. 0x1400E0910 (read). */
static bool LooksThere(const CActorVehicle& Who, const CVector& Way) noexcept
{
    const float Ahead = tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(kForwardColumn), Way);

    return Ahead >= std::fabs(tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(kSideColumn), Way));
}

/** @brief About the vertical. */
static CVector TurnBy(const CVector& Way, float Angle) noexcept
{
    const float Sine = std::sin(Angle);
    const float Cosine = std::cos(Angle);

    return { Way.m_X * Cosine + Way.m_Z * Sine, Way.m_Y, Way.m_Z * Cosine - Way.m_X * Sine };
}

std::optional<CVector> CStateLiveWander_Human::FeelAhead(CActorVehicle& Who)
{
    /** @brief Three feelers, one straight on: how long in radii, and to which side. 0x1401EE9F0 (read). */
    struct Feeler
    {
        float m_Radii;
        float m_Angle;
    };

    static constexpr float kEighthTurn = 0.25f * std::numbers::pi_v<float>;
    static constexpr Feeler kFeelers[] = { { 5.0f, 0.0f }, { 2.5f, kEighthTurn }, { 2.5f, -kEighthTurn } };
    static constexpr float kDrop = 2.5f;        // metres; deeper is no way
    static constexpr uint32_t kObstacles = 0x26; // of the groups of the level

    CollisionWorld& World = CollisionWorld::GetInstance();
    const CVector From = Who.GetShin();
    const CVector Ahead = Who.GetMatrix().GetColumn(kForwardColumn);

    for (const Feeler& Next : kFeelers)
    {
        const float Length = Next.m_Radii * Who.GetRadius();
        const CVector Way = TurnBy(Ahead, Next.m_Angle);
        CVector Out;

        if (const CollisionHit Wall = World.CheckRay(From, Way, Length, kObstacles); Wall.m_bHit)
        {
            Out = Way - Wall.m_Normal * (2.0f * tp::K_MATH::DotProduct(Way, Wall.m_Normal)); // as light is thrown back
        }
        else if (!Who.IsFlying_maybe() && !World.CheckFloor(From + Way * Length, Who.GetRadius(), kDrop).m_bHit)
        {
            Out = Next.m_Angle == 0.0f ? Way * -1.0f : TurnBy(Ahead, -Next.m_Angle);
        }
        else
        {
            continue;
        }

        const CVector Flat = { Out.m_X, 0.0f, Out.m_Z };

        return tp::K_MATH::GetLength(Flat) > 0.0f ? Flat : Ahead * -1.0f;
    }

    return std::nullopt;
}

void CStateLiveWander_Human::Enter(CActorVehicle& Who) { Begin(Who, Doing::Stands); }

void CStateLiveWander_Human::Choose(CActorVehicle& Who)
{
    static constexpr float kPercent = 100.0f;
    static constexpr float kLeast = 5.0f; // percent for each second of the interval, up to twice as many
    const float WalksBelow = (kLeast + GameRandom::GetShare() * kLeast) * GetInterval();

    Begin(Who, WalksBelow < GameRandom::GetShare() * kPercent ? Doing::Stands : Doing::Walks);
}

void CStateLiveWander_Human::Begin(CActorVehicle& Who, Doing What)
{
    m_Doing = What;

    switch (What)
    {
    case Doing::Stands:
        Who.GetSteering().Change<CSteeringStay_Human>().m_TimeLimit = DrawPause();
        break;

    case Doing::Turns:
        Who.GetSteering().Change<CSteeringTurn_Human>(Who.GetPosition() + m_Way * kFarAhead).m_TimeLimit = kTurnPatience;
        break;

    case Doing::Walks:
        Who.GetSteering().Change<CSteeringWander_Human>();
        m_WalkSeconds = GetInterval() / 2.0f;
        break;

    case Doing::GoesHome:
    {
        static constexpr float kLeast = 3.0f; // seconds
        static constexpr float kRange = 4.0f;
        CSteeringSeek_Human& Seek = Who.GetSteering().Change<CSteeringSeek_Human>(Who.GetHome(m_Plan.m_Home), false);
        Seek.m_Near = 1.0f;
        Seek.m_TimeLimit = kLeast + GameRandom::GetShare() * kRange;
        break;
    }

    case Doing::StepsAside:
    {
        CSteeringSeek_Human& Seek = Who.GetSteering().Change<CSteeringSeek_Human>(Who.GetPosition() + m_Way * kFarAhead, false);
        Seek.m_TurnRate = 0.5f;
        Seek.m_TimeLimit = DrawPause();
        break;
    }
    }
}

bool CStateLiveWander_Human::Execute(CActorVehicle& Who, float Seconds)
{
    static constexpr float kStops = 1.0f;     // times a second, on average
    static constexpr uint32_t kFeelsEach = 16; // frames

    if (m_Doing != Doing::StepsAside && m_Doing != Doing::Turns && (++m_Frame ^ Who.GetHandle().m_Index) % kFeelsEach == 0)
    {
        if (const std::optional<CVector> Out = FeelAhead(Who))
        {
            m_Way = *Out;
            Begin(Who, Doing::StepsAside);

            return false;
        }
    }

    switch (m_Doing)
    {
    case Doing::StepsAside:
        if (Who.GetSteering().IsDone() || LooksThere(Who, m_Way))
        {
            Begin(Who, Doing::Walks);
        }

        break;

    case Doing::Stands:
    case Doing::GoesHome:
        if (Who.GetSteering().IsDone())
        {
            Choose(Who);
        }

        break;

    case Doing::Turns:
        if (Who.GetSteering().IsDone())
        {
            Begin(Who, Doing::Walks);
        }

        break;

    case Doing::Walks:
        if (m_WalkSeconds > 0.0f)
        {
            m_WalkSeconds -= Seconds;
        }
        else if (GameRandom::GetShare() <= kStops * Seconds)
        {
            Begin(Who, Doing::Stands);
        }

        break;
    }

    return false;
}

bool CStateLiveWander_Human::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    const bool IsOnTheWay = m_Doing == Doing::Walks || m_Doing == Doing::GoesHome;

    switch (Message.m_Number)
    {
    case StateMessage::kAtWall:
        if (IsOnTheWay && Message.m_pDetails != nullptr)
        {
            const CVector Normal = static_cast<const CollisionHit*>(Message.m_pDetails)->m_Normal;
            const CVector Flat = { Normal.m_X, 0.0f, Normal.m_Z };
            m_Way = tp::K_MATH::GetLength(Flat) > 0.0f ? tp::K_MATH::GetDirection(Flat) : Who.GetMatrix().GetColumn(kForwardColumn) * -1.0f;
            Begin(Who, Doing::Turns);
        }

        break;

    case StateMessage::kTouched:
        if (const CActor* const pOther = CActor::Find(Message.m_From); pOther != nullptr && (IsOnTheWay || m_Doing == Doing::StepsAside))
        {
            const CVector Way = pOther->GetPosition() - Who.GetPosition();

            if (!LooksThere(Who, Way))
            {
                break;
            }

            m_Way = GetFlatDirection(Way * -1.0f);
            Begin(Who, (pOther->GetKind() & CActor::Kind_Player) != 0 ? Doing::Stands : Doing::Turns);
        }

        break;

    case StateMessage::kOutside:
        if (m_Doing == Doing::Walks)
        {
            Begin(Who, Doing::GoesHome);
        }

        break;

    default:
        break;
    }

    return false;
}

// ---- circling ----------------------------------------------------------------------------------------------------------

float CStateLiveCircle_Human::GetDistance(const CActorVehicle& Who) const noexcept
{
    const CVector Way = m_Center - Who.GetPosition();

    return std::hypot(Way.m_X, Way.m_Z);
}

void CStateLiveCircle_Human::Choose(CActorVehicle& Who)
{
    static constexpr float kNearEnough = 0.5f;

    Begin(Who, std::fabs(GetDistance(Who) - m_Plan.m_Size) > kNearEnough ? Doing::TurnsToRing : Doing::TurnsAlong);
}

void CStateLiveCircle_Human::Begin(CActorVehicle& Who, Doing What)
{
    const CVector Position = Who.GetPosition();
    const CVector Way = { m_Center.m_X - Position.m_X, 0.0f, m_Center.m_Z - Position.m_Z };
    const CVector ToCenter = tp::K_MATH::GetLength(Way) > 0.0f ? tp::K_MATH::GetDirection(Way) : CVector{ 0.0f, 0.0f, 1.0f };
    const bool IsInside = GetDistance(Who) < m_Plan.m_Size;
    m_Doing = What;

    switch (What)
    {
    case Doing::TurnsToRing:
        Who.GetSteering().Change<CSteeringTurn_Human>(Position + ToCenter * (IsInside ? -kFarAhead : kFarAhead)).m_TimeLimit = kTurnPatience;
        break;

    case Doing::GoesToRing:
    {
        // From inside retail flees from the middle (CSteeringFlee_Human); ours goes to the place on the ring that lies there.
        const CVector Goal = IsInside ? m_Center - ToCenter * m_Plan.m_Size : m_Center;
        Who.GetSteering().Change<CSteeringSeek_Human>(Goal, true).m_Near = IsInside ? 0.1f : m_Plan.m_Size;
        break;
    }

    case Doing::TurnsAlong:
        Who.GetSteering().Change<CSteeringTurn_Human>(Position + CSteeringCircle_Human::GetWayAlong(ToCenter) * kFarAhead).m_TimeLimit =
            kTurnPatience;
        break;

    case Doing::Circles:
        Who.GetSteering().Change<CSteeringCircle_Human>(m_Center, m_Plan.m_Size);
        break;
    }
}

bool CStateLiveCircle_Human::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    static constexpr float kTooFarOff = 0.6f; // 0x3F19999A, metres

    if (m_Doing == Doing::Circles)
    {
        if (std::fabs(GetDistance(Who) - m_Plan.m_Size) > kTooFarOff)
        {
            Choose(Who);
        }

        return false;
    }

    if (Who.GetSteering().IsDone())
    {
        Begin(Who, static_cast<Doing>(static_cast<int32_t>(m_Doing) + 1));
    }

    return false;
}

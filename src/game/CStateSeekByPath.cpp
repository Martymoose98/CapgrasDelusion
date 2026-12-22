#include "game/CStateSeekByPath.h"

#include <algorithm>
#include <cmath>

#include "game/CActorVehicle.h"
#include "game/CSteeringState.h"
#include "game/CollisionWorld.h"
#include "game/GameRandom.h"
#include "game/StateMessages.h"

using tp::K_MATH::CVector;

static constexpr int kSideColumn = 0;
static constexpr int kForwardColumn = 2;
static constexpr float kPatience = 5.0f; // seconds
static constexpr float kFarAhead = 5.0f; // metres: 0x140AEA090
static constexpr float kFarOff = 2.0f;   // metres beside the line

static CVector GetFlat(const CVector& Place) noexcept { return { Place.m_X, 0.0f, Place.m_Z }; }

static CVector GetWay(const CVector& From, const CVector& To) noexcept
{
    const CVector Way = To - From;

    return tp::K_MATH::GetLength(Way) > 0.0f ? tp::K_MATH::GetDirection(Way) : CVector{ 0.0f, 0.0f, 1.0f };
}

/** @brief In which quarter round somebody a place lies. 0x1402B1E20 with 0x1400E0910 (read). */
enum class Quarter
{
    Ahead,
    Behind,
    Beside,
};

static Quarter GetQuarter(const CActorVehicle& Who, const CVector& Place) noexcept
{
    const CVector Way = GetWay(GetFlat(Who.GetPosition()), GetFlat(Place));
    const float Ahead = tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(kForwardColumn), Way);
    const float Side = tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(kSideColumn), Way);

    if (std::fabs(Ahead) < std::fabs(Side))
    {
        return Quarter::Beside;
    }

    return Ahead < 0.0f ? Quarter::Behind : Quarter::Ahead;
}

// ---- lines -------------------------------------------------------------------------------------------------------------

CVector CStateSeekByPath_Human::Line::GetNearest(const CVector& Place) const noexcept
{
    const CVector Way = m_To - m_From;
    const float Length = tp::K_MATH::DotProduct(Way, Way);

    return Length > 0.0f ? m_From + Way * std::clamp(tp::K_MATH::DotProduct(Place - m_From, Way) / Length, 0.0f, 1.0f) : m_From;
}

float CStateSeekByPath_Human::Line::GetDistance(const CVector& Place) const noexcept
{
    return tp::K_MATH::GetLength(Place - GetNearest(Place));
}

CVector CStateSeekByPath_Human::Line::GetDirection(void) const noexcept { return GetWay(m_From, m_To); }

bool CStateSeekByPath_Human::Line::IsAtBegin(const CVector& Place) const noexcept
{
    return tp::K_MATH::GetLength(Place - m_From) <= m_FromRadius;
}

bool CStateSeekByPath_Human::Line::IsAtEnd(const CVector& Place) const noexcept
{
    return tp::K_MATH::GetLength(Place - m_To) <= m_ToRadius;
}

CStateSeekByPath_Human::Line CStateSeekByPath_Human::GetNext(void) const noexcept
{
    const PathGraph::Point& Next = m_Net.GetPoints()[m_Way[m_Next]];

    return { m_Line.m_To, GetFlat(Next.m_Position), m_Line.m_ToRadius, Next.m_Radius };
}

void CStateSeekByPath_Human::Advance(void) noexcept
{
    m_Line = GetNext();
    ++m_Next;
}

// ---- the way -----------------------------------------------------------------------------------------------------------

bool CStateSeekByPath_Human::Plan(const CActorVehicle& Who)
{
    static constexpr uint32_t kWalls = 2; // of the groups of the level: 0x140351FE0

    const auto IsFree = [](const CVector& From, const CVector& To)
    { return !CollisionWorld::GetInstance().CheckLine(From, To, kWalls).m_bHit; };
    m_Way = m_Net.FindWay(Who.GetShin(), m_Goal, IsFree);
    m_Next = 0;

    if (m_Way.empty())
    {
        return false;
    }

    const PathGraph::Point& First = m_Net.GetPoints()[m_Way.front()];
    m_Line = { GetFlat(First.m_Position), GetFlat(First.m_Position), First.m_Radius, First.m_Radius };
    ++m_Next;

    if (HasNext())
    {
        Advance();
    }

    return true;
}

void CStateSeekByPath_Human::Choose(const CActorVehicle& Who)
{
    const CVector Place = GetFlat(Who.GetPosition());

    if (HasNext())
    {
        const Line Next = GetNext();

        if (m_Line.GetDistance(Place) >= Next.GetDistance(Place))
        {
            Advance();
        }
        else if (m_Line.IsAtEnd(Place))
        {
            m_Corner = Next;
            m_Doing = Doing::RoundsCorner;
            return;
        }
    }

    const bool IsPoint = tp::K_MATH::GetLength(m_Line.m_To - m_Line.m_From) <= 0.0f;

    if (IsPoint || m_Line.GetDistance(Place) <= (m_Line.m_FromRadius + m_Line.m_ToRadius) * 0.5f)
    {
        m_Doing = GetQuarter(Who, m_Line.m_To) == Quarter::Ahead ? Doing::Goes : Doing::Turns;
    }
    else
    {
        m_Doing = Doing::GoesBack;
    }
}

// ---- doing it ----------------------------------------------------------------------------------------------------------

void CStateSeekByPath_Human::Begin(CActorVehicle& Who, Doing What, float Seconds)
{
    m_Doing = What;

    switch (What)
    {
    case Doing::Plans:
    case Doing::Stands:
        Who.GetSteering().Change<CSteeringStay_Human>().m_TimeLimit = Seconds;
        break;

    case Doing::Turns:
        Who.GetSteering().Change<CSteeringTurn_Human>(m_Line.m_To).m_TimeLimit = kPatience;
        break;

    case Doing::Goes:
        m_Ahead.m_Value = m_bGlides ? m_Ahead.m_Value : m_Line.m_To;
        m_Ahead.m_Goal = m_Line.m_To;
        Who.GetSteering().Change<CSteeringSeek_Human>(m_Ahead.m_Value, m_bRuns).m_Near = Who.GetRadius();
        break;

    case Doing::GoesBack:
    {
        const CVector Place = GetFlat(Who.GetPosition());
        const CVector Goal = m_Line.GetNearest(Place);
        CSteeringSeek_Human& Seek = Who.GetSteering().Change<CSteeringSeek_Human>(m_Line.IsAtEnd(Goal) ? m_Line.m_To : Goal, m_bRuns);
        Seek.m_Near = m_Line.m_ToRadius;
        Seek.m_TimeLimit = kPatience;
        break;
    }

    default:
        break; // FollowCorner steers from frame to frame
    }

    m_bGlides = false;
}

bool CStateSeekByPath_Human::FollowCorner(CActorVehicle& Who)
{
    static constexpr float kBeside = 0.5f;
    static constexpr float kOnLine = 0.1f;

    const CVector Place = GetFlat(Who.GetPosition());
    const float Distance = m_Corner.GetDistance(Place);

    if (!m_Corner.IsAtBegin(Place))
    {
        if (Distance <= m_Corner.m_FromRadius * 0.5f)
        {
            return true;
        }

        GoOn(Who);

        return false;
    }

    const CVector Along = m_Corner.GetDirection();
    CVector Goal = m_Corner.m_From + Along * (m_Corner.m_FromRadius - Distance);
    Goal = Goal + (Distance > kBeside ? GetWay(Place, Goal) : Along) * kFarAhead;

    if (Distance <= kOnLine)
    {
        return true;
    }

    m_Ahead.m_Value = m_bGlides ? m_Ahead.m_Value : Goal;
    m_Ahead.m_Goal = Goal;
    m_bGlides = true;

    const Quarter Where = GetQuarter(Who, m_Ahead.m_Value);

    if (Where == Quarter::Behind)
    {
        Who.GetSteering().Change<CSteeringTurn_Human>(m_Ahead.m_Value).m_TimeLimit = kPatience;
    }
    else
    {
        Who.GetSteering().Change<CSteeringSeek_Human>(m_Ahead.m_Value, m_bRuns && Where == Quarter::Ahead);
    }

    return false;
}

void CStateSeekByPath_Human::GoOn(CActorVehicle& Who)
{
    Choose(Who);
    Begin(Who, m_Doing);
}

void CStateSeekByPath_Human::RoundCorner(CActorVehicle& Who)
{
    m_Corner = GetNext();
    Begin(Who, Doing::RoundsCorner);
}

void CStateSeekByPath_Human::Enter(CActorVehicle& Who)
{
    static constexpr float kAtOnce = 0.5f; // a chance
    static constexpr float kLeastPause = 1.0f;
    static constexpr float kPauseRange = 3.0f;

    if (GameRandom::GetShare() <= kAtOnce)
    {
        Begin(Who, Doing::Plans);
    }
    else
    {
        Begin(Who, Doing::Stands, kLeastPause + GameRandom::GetShare() * kPauseRange);
    }
}

bool CStateSeekByPath_Human::Execute(CActorVehicle& Who, float Seconds)
{
    static constexpr float kFramesPerSecond = 60.0f;

    const CVector Place = GetFlat(Who.GetPosition());
    const bool IsDone = Who.GetSteering().IsDone();
    m_Frames = Seconds * kFramesPerSecond;

    if (m_ThroughSeconds > 0.0f)
    {
        m_ThroughSeconds -= Seconds;

        if (m_ThroughSeconds <= 0.0f)
        {
            Who.SetInWay(true);
        }
    }

    switch (m_Doing)
    {
    case Doing::Plans:
        if (!Plan(Who))
        {
            return true;
        }

        GoOn(Who);
        return false;

    case Doing::Stands:
        if (IsDone)
        {
            Begin(Who, Doing::Plans);
        }

        return false;

    case Doing::Turns:
        if (IsDone)
        {
            Begin(Who, Doing::Goes);
        }

        return false;

    case Doing::Goes:
        if (auto* const pSeek = dynamic_cast<CSteeringSeek_Human*>(Who.GetSteering().GetCurrent()))
        {
            pSeek->SetGoal(m_Ahead.m_Value);
        }

        if (IsDone && !HasNext())
        {
            return true;
        }

        if (IsDone)
        {
            Advance();
            Begin(Who, Doing::Goes);
        }
        else if (HasNext() && m_Line.IsAtEnd(Place))
        {
            RoundCorner(Who);
        }
        else if (m_Line.GetDistance(Place) > kFarOff)
        {
            Begin(Who, Doing::GoesBack);
        }

        return false;

    case Doing::GoesBack:
        if (m_Line.IsAtEnd(Place) && !HasNext())
        {
            return true;
        }

        if (m_Line.IsAtEnd(Place))
        {
            RoundCorner(Who);
        }
        else if (IsDone && m_Line.GetDistance(Place) > kFarOff)
        {
            Begin(Who, Doing::GoesBack);
        }
        else if (IsDone)
        {
            m_Corner = { m_Line.GetNearest(Place), m_Line.m_To, m_Line.m_ToRadius, m_Line.m_ToRadius };
            Begin(Who, Doing::JoinsLine);
        }
        else if (m_Line.GetDistance(Place) <= kFarOff)
        {
            GoOn(Who);
        }

        return false;

    case Doing::RoundsCorner:
    case Doing::JoinsLine:
        if (!FollowCorner(Who))
        {
            return false;
        }

        if (m_Doing == Doing::RoundsCorner)
        {
            if (!HasNext())
            {
                return true;
            }

            Advance();
        }

        // Where they are heading goes over to the end of the line little by little.
        Choose(Who);
        m_bGlides = true;
        Begin(Who, m_Doing);

        return false;
    }

    return true;
}

void CStateSeekByPath_Human::LastUpdate(CActorVehicle& /*Who*/) { m_Ahead.Step(m_Frames); }

void CStateSeekByPath_Human::Exit(CActorVehicle& Who) { Who.SetInWay(true); }

bool CStateSeekByPath_Human::HandleMessage(CActorVehicle& Who, const StateMessage& Message)
{
    static constexpr float kThroughSeconds = 3.0f;

    const CActor* const pOther = Message.m_Number == StateMessage::kTouched ? CActor::Find(Message.m_From) : nullptr;

    if (pOther == nullptr || GetQuarter(Who, pOther->GetPosition()) != Quarter::Ahead)
    {
        return false;
    }

    if (!m_Way.empty() && (pOther->GetKind() & CActor::Kind_Player) == 0)
    {
        Who.SetInWay(false);
        m_ThroughSeconds = kThroughSeconds;
    }
    else
    {
        Begin(Who, Doing::Stands);
    }

    return true;
}

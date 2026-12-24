#include "game/WayChase.h"

#include <cmath>
#include <limits>

#include "game/MapPaths.h"

using tp::K_MATH::CVector;

static float GetFlatLength(const CVector& Way) noexcept { return std::hypot(Way.m_X, Way.m_Z); }

std::vector<CVector> WayChase::MakeRoute(const CVector& From, const CVector& Goal)
{
    static constexpr float kFartherThanNet = 0.7f; // of the straight way: else the net is a way round
    static constexpr float kStraight = 8.0f;       // metres that need no net

    std::vector<CVector> Route;

    for (const MapPaths::Net Which : { MapPaths::Net::Enemies, MapPaths::Net::People })
    {
        const PathGraph& Net = MapPaths::GetInstance().Get(Which);
        uint32_t Nearest = 0;
        float Distance = std::numeric_limits<float>::max();

        for (uint32_t Index = 0; Index < Net.GetPoints().size(); ++Index)
        {
            const float Now = GetFlatLength(Net.GetPoints()[Index].m_Position - Goal);
            Nearest = Now < Distance ? Index : Nearest;
            Distance = std::min(Distance, Now);
        }

        if (Net.IsEmpty() || GetFlatLength(Goal - From) < kStraight || Distance > kFartherThanNet * GetFlatLength(Goal - From))
        {
            continue;
        }

        for (const uint32_t Point : Net.FindWay(From, Nearest, [](const CVector&, const CVector&) { return true; }))
        {
            Route.push_back(Net.GetPoints()[Point].m_Position);
        }

        if (!Route.empty())
        {
            break;
        }
    }

    Route.push_back(Goal);

    return Route;
}

CVector WayChase::GetWay(const CVector& Now, const CVector& Straight, float Seconds)
{
    static constexpr float kGoodFor = 3.0f; // seconds: whoever is chased does not stay where they are
    static constexpr float kThere = 1.5f;
    static constexpr float kFarEnough = 0.3f; // metres that it should have come in
    static constexpr float kPatience = 1.0f;  // so many seconds

    m_RouteSeconds += Seconds;
    m_StuckSeconds += Seconds;
    m_bJumps = false;

    if (m_Route.empty() || m_RouteSeconds > kGoodFor)
    {
        m_Route = MakeRoute(Now, Now + Straight);
        m_Next = 0;
        m_RouteSeconds = 0.0f;
    }

    if (GetFlatLength(Now - m_StuckPlace) > kFarEnough)
    {
        m_StuckSeconds = 0.0f;
        m_StuckPlace = Now;
        m_JumpCount = 0;
    }
    else if (m_StuckSeconds > kPatience)
    {
        m_StuckSeconds = 0.0f;
        m_bJumps = true;
        ++m_JumpCount;
    }

    while (m_Next + 1 < m_Route.size() && GetFlatLength(m_Route[m_Next] - Now) < kThere)
    {
        ++m_Next;
    }

    return m_Next + 1 < m_Route.size() ? m_Route[m_Next] - Now : Straight;
}

#include "TestWay.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "capgras/Log.h"
#include "game/ActionTargets.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/CCamera.h"
#include "game/CGameTask.h"
#include "game/CScriptMan.h"
#include "game/DropItems.h"
#include "game/MapPaths.h"

using tp::K_MATH::CVector;

static float GetFlatLength(const CVector& Way) noexcept { return std::hypot(Way.m_X, Way.m_Z); }

/** @brief Whether the button would use what is at a place, and not something else beside it. */
static bool IsTargetAt(const CVector& Place) noexcept
{
    static constexpr float kNear = 2.0f;

    const ActionTarget* const pTarget = ActionTargets::GetInstance().GetCurrent();

    return pTarget != nullptr && GetFlatLength(pTarget->m_Place.GetColumn(tp::K_MATH::kTranslationColumn) - Place) < kNear;
}

static bool IsEnemyNear(const CVector& Place) noexcept
{
    static constexpr float kNear = 40.0f;

    return std::ranges::any_of(ActorMan::GetInstance().GetActors(),
                               [&Place](const std::unique_ptr<CActor>& Actor)
                               {
                                   return (Actor->GetKind() & (CActor::Kind_Enemy | CActor::Kind_Unknown800)) != 0 && Actor->IsAlive() &&
                                          GetFlatLength(Actor->GetPosition() - Place) < kNear;
                               });
}

/** @brief Through the net to a place, which is the last of the points. */
static std::vector<CVector> MakeRoute(const CVector& From, const CVector& Goal)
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

CVector TestChase::GetWay(const CVector& Now, const CVector& Straight, float Seconds)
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
    }
    else if (m_StuckSeconds > kPatience)
    {
        m_StuckSeconds = 0.0f;
        m_bJumps = true;
    }

    while (m_Next + 1 < m_Route.size() && GetFlatLength(m_Route[m_Next] - Now) < kThere)
    {
        ++m_Next;
    }

    return m_Next + 1 < m_Route.size() ? m_Route[m_Next] - Now : Straight;
}

void TestWay::FindRoute(const CVector& From)
{
    m_Route = MakeRoute(From, m_Places[m_Next].m_Place);
    m_RouteNext = 0;
}

void TestWay::GoOn(const CVector& Now, const char* pWhy)
{
    capgras::Log("way: %.1f s, place %zu of %zu, (%.1f %.1f %.1f) in %s: %s", m_Played, m_Next + 1, m_Places.size(), Now.m_X, Now.m_Y, Now.m_Z,
                 CGameTask::GetInstance().GetMapName(), pWhy);
    ++m_Next;
    m_DoneAt = m_Played;
    m_Route.clear();
    m_StuckCount = 0;
}

bool TestWay::Fight(const CVector& Now, float Seconds)
{
    static constexpr float kLongest = 90.0f;

    m_FightSeconds += Seconds;
    const bool IsDone = !IsEnemyNear(m_Places[m_Next].m_Place) && !DropItems::GetInstance().FindOnGround(Now);

    if (IsDone || m_FightSeconds > kLongest)
    {
        GoOn(Now, IsDone ? "nobody is left" : "has fought long enough");
        m_FightSeconds = 0.0f;

        return false;
    }

    return true;
}

PlayerInput TestWay::Update(const snow::ActorPlayable& Player, float Seconds)
{
    static constexpr float kThere = 0.5f;
    static constexpr float kThereOnWay = 1.2f;
    static constexpr float kFarEnough = 0.3f; // metres that it should have come in
    static constexpr float kPatience = 1.5f;  // so many seconds
    static constexpr int32_t kGivesUpAfter = 20;
    static constexpr float kLongestWait = 15.0f;

    PlayerInput Input;
    const CVector Now = Player.GetPosition();
    m_Played += Seconds;
    m_bFights = false;

    if (m_Next >= m_Places.size() || !Player.AreHandsFree() || CScriptMan::GetInstance().GetPause() != 0)
    {
        m_StuckSeconds = 0.0f;
        m_StuckPlace = Now;
        return Input;
    }

    if (m_FightSeconds > 0.0f)
    {
        m_bFights = Fight(Now, Seconds);
        return Input;
    }

    if (m_Route.empty() || m_Map != CGameTask::GetInstance().GetMapName())
    {
        m_Map = CGameTask::GetInstance().GetMapName();
        FindRoute(Now);
    }

    const WayPlace& Place = m_Places[m_Next];
    const bool IsLast = m_RouteNext + 1 >= m_Route.size();
    const CVector Way = m_Route[m_RouteNext] - Now;

    if (Place.m_bUses && IsTargetAt(Place.m_Place))
    {
        Input.m_bUsePressed = true;
        GoOn(Now, "uses what is there");
        return Input;
    }

    if (GetFlatLength(Way) < (IsLast ? kThere : kThereOnWay))
    {
        if (!IsLast)
        {
            ++m_RouteNext;
        }
        else if (Place.m_bFights)
        {
            m_bFights = Fight(Now, Seconds);
        }
        else if (!Place.m_bUses)
        {
            GoOn(Now, "is there");
        }
        else if (m_StuckSeconds += Seconds; m_StuckSeconds > kLongestWait)
        {
            GoOn(Now, "finds nothing to use");
        }

        return Input;
    }

    // The two directions of the stick, as the camera has them.
    const tp::K_MATH::CMatrix& Camera = CameraManager::GetInstance().GetMatrix();
    const CVector Ahead = snow::TurnByCamera(Camera, { 0.0f, 1.0f });
    const CVector Right = snow::TurnByCamera(Camera, { 1.0f, 0.0f });
    const float Length = GetFlatLength(Way);
    Input.m_Move = { tp::K_MATH::DotProduct({ Way.m_X, 0.0f, Way.m_Z }, Right) / Length,
                     tp::K_MATH::DotProduct({ Way.m_X, 0.0f, Way.m_Z }, Ahead) / Length };

    m_StuckSeconds += Seconds;

    if (GetFlatLength(Now - m_StuckPlace) > kFarEnough)
    {
        m_StuckSeconds = 0.0f;
        m_StuckPlace = Now;
    }
    else if (m_StuckSeconds > kPatience)
    {
        m_StuckSeconds = 0.0f;
        capgras::Log("way: %.1f s, does not get on at (%.1f %.1f %.1f), on the way to (%.1f %.1f)", m_Played, Now.m_X, Now.m_Y, Now.m_Z,
                     m_Route[m_RouteNext].m_X, m_Route[m_RouteNext].m_Z);
        Input.m_bJumpPressed = Input.m_bJumpHeld = true;

        if (++m_StuckCount >= kGivesUpAfter)
        {
            GoOn(Now, "gives up");
        }
    }

    return Input;
}

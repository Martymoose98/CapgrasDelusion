#include "game/BattleSense.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/CActorVehicle.h"
#include "game/CCamera.h"
#include "game/CollisionWorld.h"
#include "game/GameRandom.h"

using tp::K_MATH::CVector;

float Range::Draw(void) const noexcept { return GameRandom::GetFloat(m_Least, m_Most); }

float BattleSense::DrawPercent(void) noexcept { return GameRandom::GetFloat(0.0f, kPercent); }

float BattleSense::GetEagerness(const CActorVehicle& Who) noexcept { return std::max(Who.GetHabits().m_Eagerness, 1.0f); }

float BattleSense::GetDistance(const CActor& From, const CActor& To) noexcept
{
    const CVector Way = To.GetPosition() - From.GetPosition();

    return std::hypot(Way.m_X, Way.m_Z);
}

float BattleSense::GetAngleTo(const CActor& From, const CActor& To) noexcept
{
    const float Way = CCamera::GetYawOf(To.GetPosition() - From.GetPosition());
    const float Ahead = CCamera::GetYawOf(From.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn));

    return std::fabs(std::remainder(Way - Ahead, 2.0f * std::numbers::pi_v<float>));
}

/** @brief How much of the way to a place is along one of the axes of somebody. */
static float GetPartAlong(const CActor& From, const CVector& Place, int32_t Column) noexcept
{
    const CVector Way = Place - From.GetPosition();

    return tp::K_MATH::DotProduct(From.GetMatrix().GetColumn(Column), { Way.m_X, 0.0f, Way.m_Z });
}

BattleSense::Quarter BattleSense::GetQuarter(const CActor& From, const CVector& Place) noexcept
{
    const float Ahead = GetPartAlong(From, Place, tp::K_MATH::kForwardColumn);
    const float Left = GetPartAlong(From, Place, tp::K_MATH::kLeftColumn);

    if (std::fabs(Ahead) >= std::fabs(Left))
    {
        return Ahead < 0.0f ? Quarter::Behind : Quarter::Ahead;
    }

    return Left > 0.0f ? Quarter::Left : Quarter::Right;
}

bool BattleSense::IsToLeft(const CActor& From, const CVector& Place) noexcept
{
    return GetPartAlong(From, Place, tp::K_MATH::kLeftColumn) > 0.0f;
}

bool BattleSense::IsBehind(const CActor& From, const CVector& Place) noexcept
{
    return GetPartAlong(From, Place, tp::K_MATH::kForwardColumn) < 0.0f;
}

BattleSense::Obstacle BattleSense::FindObstacle(CActorVehicle& Who, const CVector& Direction, float Length)
{
    static constexpr float kFlatEnough = 0.6f; // the height of the normal of a slope that one can go up
    static constexpr float kRadiiAbove = 3.0f;
    static constexpr float kDepth = 10.0f;
    static constexpr uint32_t kGroups = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::CharacterWall);

    CollisionWorld& World = CollisionWorld::GetInstance();
    const CVector From = Who.GetShin();
    Who.SetCollisionEnabled(false);
    const CollisionHit InWay = World.CheckRay(From, Direction, Length, kGroups);

    const bool HasFloor =
        Who.IsFlying_maybe() || World.CheckFloor(From + Direction * Length, Who.GetRadius() * kRadiiAbove, kDepth).m_bHit;
    Who.SetCollisionEnabled(true);

    if (InWay.m_bHit && InWay.m_Normal.m_Y <= kFlatEnough)
    {
        return Obstacle::Wall;
    }

    return HasFloor ? Obstacle::None : Obstacle::NoFloor;
}

BattleSense::Obstacle BattleSense::FindObstacle(CActorVehicle& Who, const CActor& Target, float Length)
{
    CVector Way = Target.GetWaist() - Who.GetShin();
    Way.m_Y = Who.IsFlying_maybe() ? Way.m_Y : 0.0f;

    return tp::K_MATH::GetLength(Way) > 0.0f ? FindObstacle(Who, tp::K_MATH::GetDirection(Way), Length) : Obstacle::None;
}

BattleSense::Quarter BattleSense::FindFreeSide(CActorVehicle& Who, std::span<const Quarter> Sides, float Length)
{
    const CVector Ahead = Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn);
    const CVector Left = Who.GetMatrix().GetColumn(tp::K_MATH::kLeftColumn);

    for (const Quarter Side : Sides)
    {
        const CVector Way = Side == Quarter::Ahead ? Ahead : Side == Quarter::Behind ? Ahead * -1.0f : Side == Quarter::Left ? Left : Left * -1.0f;

        if (FindObstacle(Who, Way, Length) == Obstacle::None)
        {
            return Side;
        }
    }

    return Quarter::Nowhere;
}

BattleSense::Quarter BattleSense::FindStepBack(CActorVehicle& Who, float Length)
{
    static constexpr Quarter kOrders[][3] = { { Quarter::Behind, Quarter::Left, Quarter::Right },
                                              { Quarter::Behind, Quarter::Right, Quarter::Left } };

    return FindFreeSide(Who, kOrders[GameRandom::Get() & 1], Length);
}

bool BattleSense::HappensWithin(float Seconds, float FrameSeconds) noexcept
{
    return FrameSeconds / Seconds * kPercent >= DrawPercent();
}

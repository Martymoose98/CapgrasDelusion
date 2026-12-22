#include "game/BattleSense.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/CActorVehicle.h"
#include "game/CCamera.h"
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

#include "game/PlaceMover.h"

#include <algorithm>
#include <cmath>

#include "game/CollisionWorld.h"

namespace snow
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static float GetYawOf(const CMatrix& Place) noexcept
{
    const CVector Forward = Place.GetColumn(tp::K_MATH::kForwardColumn);

    return std::atan2(Forward.m_X, Forward.m_Z);
}

void PlaceMover::Start(const CMatrix& From, const CMatrix& To, float Rate, bool KeepsToFloor) noexcept
{
    static constexpr float kLeastPart = 0.2f; // of its first step

    m_bIsGoing = true;
    m_bKeepsToFloor = KeepsToFloor;
    m_Position.m_Value = From.GetColumn(tp::K_MATH::kTranslationColumn);
    m_Position.m_Goal = To.GetColumn(tp::K_MATH::kTranslationColumn);
    m_Position.m_Rate = Rate;
    m_Yaw.m_Value = GetYawOf(From);
    m_Yaw.m_Goal = GetYawOf(To);
    m_Yaw.m_Rate = Rate;

    // The height does not count here.
    const CVector Way = m_Position.m_Goal - m_Position.m_Value;
    m_Place = m_Position.m_Value;
    m_Position.m_MinStep = std::hypot(Way.m_X, Way.m_Z) * Rate * kLeastPart;
}

bool PlaceMover::Update(float Seconds) noexcept
{
    static constexpr float kFramesPerSecond = 60.0f;
    static constexpr float kNear = 0.01f;           // metres
    static constexpr float kNearAngle = 0.01745329f; // a degree

    if (!m_bIsGoing)
    {
        return false;
    }

    m_Position.Step(Seconds * kFramesPerSecond);
    m_Yaw.Step(Seconds * kFramesPerSecond);

    const bool IsThere = std::max(m_Position.m_MinStep, kNear) > tp::K_MATH::GetLength(m_Position.m_Goal - m_Position.m_Value);

    // Retail does not ask how far it is but whether it is ahead: whoever has to turn the other way round has done so at once.
    const bool IsTurned = std::max(m_Yaw.m_MinStep, kNearAngle) > tp::mot::GetShorterWay(m_Yaw.m_Goal - m_Yaw.m_Value);

    m_Position.m_Value = IsThere ? m_Position.m_Goal : m_Position.m_Value;
    m_Yaw.m_Value = IsTurned ? m_Yaw.m_Goal : m_Yaw.m_Value;
    m_bIsGoing = !IsThere || !IsTurned;
    m_Place = m_Position.m_Value;

    if (m_bKeepsToFloor)
    {
        static constexpr float kAbove = 1.0f;
        static constexpr float kDepth = 2.0f;

        const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(m_Place, kAbove, kDepth);
        m_Place = Floor.m_bHit ? Floor.m_Point : m_Place;
    }

    return true;
}

CMatrix PlaceMover::GetMatrix(void) const noexcept
{
    CMatrix Place = tp::K_MATH::MakeRotationY(m_Yaw.m_Value);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, m_Place);

    return Place;
}

} // namespace snow

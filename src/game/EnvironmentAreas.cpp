#include "game/EnvironmentAreas.h"

#include <cmath>

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

bool EnvironmentArea::Contains(const CVector& Point) const noexcept
{
    const CMatrix Rotation = tp::K_MATH::MakeRotationZ(m_Angles.m_Z) * tp::K_MATH::MakeRotationX(m_Angles.m_X) *
                             tp::K_MATH::MakeRotationY(m_Angles.m_Y);
    const CVector Offset = Point - m_Center;

    // The columns are the box's own axes.
    const auto GetDistance = [&](int Axis)
    {
        const CVector Direction = Rotation.GetColumn(Axis);

        return fabsf(Direction.m_X * Offset.m_X + Direction.m_Y * Offset.m_Y + Direction.m_Z * Offset.m_Z);
    };

    return GetDistance(0) <= m_HalfSize.m_X && GetDistance(1) <= m_HalfSize.m_Y && GetDistance(2) <= m_HalfSize.m_Z;
}

EnvironmentAreas& EnvironmentAreas::GetInstance(void)
{
    static EnvironmentAreas s_Instance;

    return s_Instance;
}

const EnvironmentArea* EnvironmentAreas::Find(const CVector& Point) const noexcept
{
    for (const EnvironmentArea& Area : m_Areas)
    {
        if (Area.m_Pattern != kMapPattern && Area.Contains(Point))
        {
            return &Area;
        }
    }

    return nullptr;
}

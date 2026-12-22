#include "libtp/gx/SceneCulling.h"

#include <cmath>
#include <numbers>

namespace tp::gx
{

float CullView::GetDistance(float Radius, float Size) const noexcept
{
    const float Scaled = m_Lod.m_Scale * Size;
    const float Area = std::numbers::pi_v<float> * Radius * Radius * std::abs(m_Projection.m_Rows[0][0] * m_Projection.m_Rows[1][1]);

    return std::sqrt(Area / (2.0f * Scaled * Scaled));
}

bool CullView::CanSee(const K_MATH::OrientedBox& Box, float LeastSize) const noexcept
{
    const float Radius = Box.GetRadius();
    const K_MATH::CVector& Center = Box.m_Center;

    if (LeastSize > 0.0f)
    {
        const float Distance = std::sqrt(Center.m_X * Center.m_X + Center.m_Y * Center.m_Y + Center.m_Z * Center.m_Z);

        if (Distance > GetDistance(Radius, LeastSize))
        {
            return false;
        }
    }

    return m_Frustum.HasSphere(Center, Radius) && m_Frustum.HasBox(Box);
}

uint32_t CullView::SelectLevel(const K_MATH::OrientedBox& Box, std::span<const float> LevelSizes) const noexcept
{
    const float Depth = -Box.m_Center.m_Z;
    const float Radius = Box.GetRadius();
    uint32_t Level = 0;

    while (m_Lod.m_bEnabled && Level + 1 < LevelSizes.size() && GetDistance(Radius, LevelSizes[Level + 1]) <= Depth)
    {
        ++Level;
    }

    return Level;
}

CullView MakeCameraCullView(const K_MATH::CMatrix& View, const K_MATH::CMatrix& Projection, const LodOption& Lod) noexcept
{
    return { SceneView::kCamera, View, Projection, K_MATH::MakeFrustum(Projection), Lod };
}

CullView MakeCascadeCullView(const CullView& Camera, const K_MATH::CMatrix& WorldToMap, uint32_t Cascade) noexcept
{
    CullView Result = Camera;
    Result.m_Index = SceneView::kFirstCascade + Cascade;
    Result.m_Frustum = K_MATH::ToView(Camera.m_View, K_MATH::MakeParallelFrustum(WorldToMap));

    return Result;
}

} // namespace tp::gx

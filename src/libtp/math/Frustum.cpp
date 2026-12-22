#include "libtp/math/Frustum.h"

#include <algorithm>
#include <cmath>

namespace tp::K_MATH
{

static float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

static CQuaternion Conjugate(const CQuaternion& Rotation) noexcept
{
    return { -Rotation.m_X, -Rotation.m_Y, -Rotation.m_Z, Rotation.m_W };
}

/** @brief A plane with a normal of length 1. */
static Plane MakePlane(const CVector& Normal, float Distance) noexcept
{
    const float Factor = 1.0f / std::sqrt(Dot(Normal, Normal));

    return { Normal * Factor, Distance * Factor };
}

float OrientedBox::GetRadius(void) const noexcept
{
    return std::sqrt(Dot(m_HalfSize, m_HalfSize));
}

bool OrientedBox::Contains(const CVector& Point) const noexcept
{
    const CVector Local = Rotate(Conjugate(m_Rotation), Point - m_Center);

    return std::abs(Local.m_X) <= m_HalfSize.m_X && std::abs(Local.m_Y) <= m_HalfSize.m_Y && std::abs(Local.m_Z) <= m_HalfSize.m_Z;
}

bool OrientedBox::Encloses(const OrientedBox& Other) const noexcept
{
    const std::array<CVector, BoundingBox::kCornerCount> Corners = Other.GetCorners();

    return std::all_of(Corners.begin(), Corners.end(), [this](const CVector& Corner) { return Contains(Corner); });
}

float OrientedBox::GetDistance(const CVector& Point) const noexcept
{
    const CVector Local = Rotate(Conjugate(m_Rotation), Point - m_Center);
    const CVector Nearest = { std::clamp(Local.m_X, -m_HalfSize.m_X, m_HalfSize.m_X),
                              std::clamp(Local.m_Y, -m_HalfSize.m_Y, m_HalfSize.m_Y),
                              std::clamp(Local.m_Z, -m_HalfSize.m_Z, m_HalfSize.m_Z) };
    const CVector Offset = Local - Nearest;

    return std::sqrt(Dot(Offset, Offset));
}

std::array<CVector, BoundingBox::kCornerCount> OrientedBox::GetCorners(void) const noexcept
{
    const BoundingBox Local = { m_HalfSize * -1.0f, m_HalfSize };
    std::array<CVector, BoundingBox::kCornerCount> Corners = Local.GetCorners();

    for (CVector& Corner : Corners)
    {
        Corner = m_Center + Rotate(m_Rotation, Corner);
    }

    return Corners;
}

OrientedBox MakeOrientedBox(const BoundingBox& Box, const CMatrix& World) noexcept
{
    static constexpr float kLeastScale = 0.0001f; // in 0x1407D9490 (read): below it a matrix has no direction any more

    const CVector Scale = GetScale(World);
    const CVector HalfSize = (Box.m_Max - Box.m_Min) * 0.5f;

    OrientedBox Result;
    Result.m_Center = Transform(World, (Box.m_Min + Box.m_Max) * 0.5f);
    Result.m_HalfSize = { HalfSize.m_X * Scale.m_X, HalfSize.m_Y * Scale.m_Y, HalfSize.m_Z * Scale.m_Z };

    if (Scale.m_X >= kLeastScale && Scale.m_Y >= kLeastScale && Scale.m_Z >= kLeastScale)
    {
        Result.m_Rotation = GetRotation(RemoveScale(World));
    }

    return Result;
}

bool Frustum::HasSphere(const CVector& Center, float Radius) const noexcept
{
    return std::all_of(m_Planes.begin(), m_Planes.end(),
                       [&](const Plane& One) { return Dot(One.m_Normal, Center) + Radius + One.m_Distance >= 0.0f; });
}

bool Frustum::HasBox(const OrientedBox& Box) const noexcept
{
    const CQuaternion ToBox = Conjugate(Box.m_Rotation);

    // The corner that lies farthest along the normal decides.
    const auto IsInside = [&](const Plane& One)
    {
        const CVector Normal = Rotate(ToBox, One.m_Normal);
        const CVector Reach = { std::abs(Normal.m_X), std::abs(Normal.m_Y), std::abs(Normal.m_Z) };

        return Dot(One.m_Normal, Box.m_Center) + Dot(Reach, Box.m_HalfSize) + One.m_Distance >= 0.0f;
    };

    return std::all_of(m_Planes.begin(), m_Planes.end(), IsInside);
}

Frustum MakeFrustum(const CMatrix& Projection) noexcept
{
    const auto& Rows = Projection.m_Rows;
    const float Near = Rows[2][3] / Rows[2][2];
    const float Far = Rows[2][3] / (Rows[2][2] + 1.0f);

    // How far it sees to the four sides, a metre before it.
    const float Left = (Rows[0][2] - 1.0f) / Rows[0][0];
    const float Right = (Rows[0][2] + 1.0f) / Rows[0][0];
    const float Bottom = (Rows[1][2] - 1.0f) / Rows[1][1];
    const float Top = (Rows[1][2] + 1.0f) / Rows[1][1];

    return { { { { { 0.0f, 0.0f, -1.0f }, -Near },
                 { { 0.0f, 0.0f, 1.0f }, Far },
                 MakePlane({ 1.0f, 0.0f, Left }, 0.0f),
                 MakePlane({ -1.0f, 0.0f, -Right }, 0.0f),
                 MakePlane({ 0.0f, 1.0f, Bottom }, 0.0f),
                 MakePlane({ 0.0f, -1.0f, -Top }, 0.0f) } } };
}

Frustum MakeParallelFrustum(const CMatrix& WorldToMap) noexcept
{
    const auto GetPlane = [&WorldToMap](int Row, float Sign, float Edge)
    {
        const float (&Values)[4] = WorldToMap.m_Rows[Row];

        return MakePlane(CVector{ Values[0], Values[1], Values[2] } * Sign, Values[kTranslationColumn] * Sign + Edge);
    };

    return { { GetPlane(2, 1.0f, 0.0f), GetPlane(2, -1.0f, 1.0f), GetPlane(0, 1.0f, 1.0f), GetPlane(0, -1.0f, 1.0f),
               GetPlane(1, 1.0f, 1.0f), GetPlane(1, -1.0f, 1.0f) } };
}

Frustum ToView(const CMatrix& View, const Frustum& Source) noexcept
{
    const CVector Origin = Transform(View, CVector());
    Frustum Result;

    for (size_t Index = 0; Index < Source.m_Planes.size(); ++Index)
    {
        const CVector Normal = Transform(View, Source.m_Planes[Index].m_Normal) - Origin;
        Result.m_Planes[Index] = { Normal, Source.m_Planes[Index].m_Distance - Dot(Normal, Origin) };
    }

    return Result;
}

OrientedBox ToView(const CMatrix& View, const OrientedBox& Box) noexcept
{
    return { GetRotation(View) * Box.m_Rotation, Transform(View, Box.m_Center), Box.m_HalfSize };
}

} // namespace tp::K_MATH

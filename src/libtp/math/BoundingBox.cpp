#include "libtp/math/BoundingBox.h"

#include <algorithm>

namespace tp::K_MATH
{

std::array<CVector, BoundingBox::kCornerCount> BoundingBox::GetCorners(void) const noexcept
{
    std::array<CVector, kCornerCount> Corners;

    for (uint32_t Index = 0; Index < kCornerCount; ++Index)
    {
        Corners[Index] = { (Index & 1) != 0 ? m_Max.m_X : m_Min.m_X, (Index & 2) != 0 ? m_Max.m_Y : m_Min.m_Y,
                           (Index & 4) != 0 ? m_Max.m_Z : m_Min.m_Z };
    }

    return Corners;
}

void BoundingBox::Add(const CVector& Point) noexcept
{
    m_Min = { std::min(m_Min.m_X, Point.m_X), std::min(m_Min.m_Y, Point.m_Y), std::min(m_Min.m_Z, Point.m_Z) };
    m_Max = { std::max(m_Max.m_X, Point.m_X), std::max(m_Max.m_Y, Point.m_Y), std::max(m_Max.m_Z, Point.m_Z) };
}

void BoundingBox::Add(const BoundingBox& Other) noexcept
{
    if (!Other.IsEmpty())
    {
        Add(Other.m_Min);
        Add(Other.m_Max);
    }
}

BoundingBox MakeBox(std::span<const CVector> Points, const CMatrix& Matrix) noexcept
{
    BoundingBox Box;

    for (const CVector& Point : Points)
    {
        Box.Add(Transform(Matrix, Point));
    }

    return Box;
}

} // namespace tp::K_MATH

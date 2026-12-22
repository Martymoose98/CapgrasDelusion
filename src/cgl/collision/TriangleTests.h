#pragma once

#include "cgl/collision/Volumes.h"

namespace cgl::collision
{

/** @brief Where in a triangle something is: Corner A + Edge1 * m_U + Edge2 * m_V. */
struct TrianglePlace
{
    float m_U = 0.0f;
    float m_V = 0.0f;
};

/** @brief Distances along two segments, from the start of each. */
struct SegmentPlaces
{
    float m_OnFirst;
    float m_OnSecond;
};

/**
 * @brief The place in a triangle that is nearest to a point. 0x1400A5FB0 (read).
 * @param FromPoint the way from the point to corner A
 */
TrianglePlace FindNearestInTriangle(const CVector& FromPoint, const CVector& Edge1, const CVector& Edge2) noexcept;

/** @brief Where two segments come nearest to each other, as used for triangles. 0x1400A5820 (read). */
SegmentPlaces FindNearestOnSegments(const Segment& First, const Segment& Second) noexcept;

/** @brief The same with a tolerance ten times as large, as used for capsules. 0x1400AAA20 (read). */
SegmentPlaces FindNearestOnSegmentsCoarse(const Segment& First, const Segment& Second) noexcept;

/** @brief Where a segment that lies in the plane of a triangle first meets one of its edges. 0x1400A62F0 (read). */
bool CrossTriangleInPlane(const Segment& Ray, const CVector& A, const CVector& B, const CVector& C, float& Distance,
                          TrianglePlace& Place) noexcept;

/** @brief How far along a segment it comes nearest to a triangle. 0x1400A5B00 and, for one along its plane, 0x1400A5280 (read). */
float FindNearestToTriangle(const Segment& Ray, const CVector& A, const CVector& B, const CVector& C) noexcept;

} // namespace cgl::collision

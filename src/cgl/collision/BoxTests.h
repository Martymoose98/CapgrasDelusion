#pragma once

#include <cstdint>

#include "cgl/collision/Volumes.h"

namespace cgl::collision
{

/** @brief The part of a line that is inside a box whose middle is at 0, and through which side the line comes in. */
struct BoxClip
{
    float m_Near;
    float m_Far;
    CVector m_NearByAxis;
    uint32_t m_Backwards; // a bit an axis, 1 for x: the line runs from the larger side to the smaller one
};

/**
 * @brief Clips a line to a box round 0. Inlined in 0x1400ABA00 and 0x140098160 (read).
 * @param Parallel a direction smaller than this along an axis counts as none
 * @return false if the line misses the box, or if it meets it before its start or after Length
 */
bool ClipToBox(const CVector& Origin, const CVector& Direction, float Length, const CVector& HalfSize, float Parallel,
               BoxClip& Clip) noexcept;

/** @brief Where a thing is touched: a place on its surface and the way out. */
struct SurfacePoint
{
    CVector m_Point;
    CVector m_Normal;
};

/** @brief Where a segment enters a box. 0x1400ABA00 (read). */
bool CrossBox(const Segment& Ray, const TurnedBox& Box, float& Distance, CVector& Normal) noexcept;

/** @brief A capsule as it stands in a set of shapes: along the x axis of its turn. */
struct TurnedCapsule
{
    CQuaternion m_Rotation;
    CVector m_Start;
    float m_Length = 0.0f;
    float m_Radius = 0.0f;
};

/** @brief The turn that takes the x axis to a direction. 0x140095CF0 (read). */
CQuaternion MakeTurnFromX(const CVector& Direction) noexcept;

/** @brief Where a segment enters a capsule. 0x1400ABF50 (read). AxisPoint is the place on the capsule's middle line that belongs to it. */
bool CrossCapsule(const Segment& Ray, const TurnedCapsule& Capsule, float& Distance, CVector& AxisPoint) noexcept;

/**
 * @brief The place on a box round 0 that is nearest to a point, and how far that is, below 0 inside. 0x1400AAD10 (read). For a point inside
 * retail has the choice the wrong way round: it keeps one axis and moves the other two, each to the side that is farther away.
 */
float FindNearestOnBox(const CVector& Point, const CVector& HalfSize, SurfacePoint& Surface) noexcept;

/** @brief A capsule against a box. 0x1400AB090 (read). */
bool TouchBox(const Capsule& Moved, const TurnedBox& Box, SurfacePoint& Surface, float& Along, float& Distance) noexcept;

/** @brief Any direction square to one: Direction x the x axis, or x the y axis if that is the same. Inlined in 0x1400AC460 (read). */
CVector MakeSquareTo(const CVector& Direction) noexcept;

} // namespace cgl::collision

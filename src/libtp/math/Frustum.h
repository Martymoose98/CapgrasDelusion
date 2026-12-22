#pragma once

#include <array>
#include <cstdint>

#include "libtp/math/BoundingBox.h"
#include "libtp/math/KMath.h"

namespace tp::K_MATH
{

/** @brief A box that is turned: the 40 bytes by which retail knows where a mesh is (0x1407D9490, read). The name is ours. */
struct OrientedBox
{
    CQuaternion m_Rotation;
    CVector m_Center;
    CVector m_HalfSize;

    /** @brief Of the sphere round it. */
    float GetRadius(void) const noexcept;

    /** @brief 0x1407DA2E0 (read). */
    bool Contains(const CVector& Point) const noexcept;

    /** @brief All corners of Other are in it. In 0x1407D4D10 (read). */
    bool Encloses(const OrientedBox& Other) const noexcept;

    /** @brief 0 for a point in the box, where retail counts below 0. 0x14086B420 (read). */
    float GetDistance(const CVector& Point) const noexcept;

    std::array<CVector, BoundingBox::kCornerCount> GetCorners(void) const noexcept;

    bool operator==(const OrientedBox&) const noexcept = default;
};

static_assert(sizeof(OrientedBox) == 40);

/** @brief The box of a mesh at its place in the world. In 0x1407D9490 and 0x140868010 (read). */
OrientedBox MakeOrientedBox(const BoundingBox& Box, const CMatrix& World) noexcept;

/** @brief Where Dot(m_Normal, Point) + m_Distance is not below 0, a point is inside. */
struct Plane
{
    CVector m_Normal;
    float m_Distance = 0.0f;
};

/** @brief What a camera or a shadow map sees: the space inside six planes. The name is ours; retail passes an array. */
struct Frustum
{
    std::array<Plane, 6> m_Planes;

    /** @brief Whether some of the sphere may be inside. In 0x1407D5C30 (read). */
    bool HasSphere(const CVector& Center, float Radius) const noexcept;

    /** @brief The same for a box. 0x1407D9F30 (read). */
    bool HasBox(const OrientedBox& Box) const noexcept;
};

/** @brief What a projection sees, in the space of the camera, for one with a vanishing point. 0x140879AE0 with 0x14065B960 (read). */
Frustum MakeFrustum(const CMatrix& Projection) noexcept;

/**
 * @brief What a shadow map of the sun covers, in the world. 0x140720C30 (read), which works the planes out of the eight corners.
 * @param WorldToMap has a fourth row of 0 0 0 1; the map is from -1 to 1 in x and y, and from 0 to 1 deep.
 */
Frustum MakeParallelFrustum(const CMatrix& WorldToMap) noexcept;

/** @brief The same space for a camera whose View neither scales nor shears. 0x1408B6E90 (read). */
Frustum ToView(const CMatrix& View, const Frustum& Source) noexcept;

/** @brief A box in the space of a camera. 0x14003FF70 and in 0x1407D5C30 (read). */
OrientedBox ToView(const CMatrix& View, const OrientedBox& Box) noexcept;

} // namespace tp::K_MATH

#pragma once

#include <cstdint>
#include <span>

#include "cgl/collision/VectorMath.h"

namespace cgl::collision
{

struct Sphere
{
    CVector m_Center;
    float m_Radius = 0.0f;
};

/** @brief A box along the axes of the world. */
struct AxisBox
{
    CVector m_Min;
    CVector m_Max;
};

/** @brief A box with a turn of its own. */
struct TurnedBox
{
    CQuaternion m_Rotation;
    CVector m_Center;
    CVector m_HalfSize;
};

/** @brief The three volumes that every mesh and every placed thing carries, 80 bytes in retail. The names are ours. */
struct Bounds
{
    Sphere m_Sphere;    // +0x00, for the test against each thing found
    AxisBox m_Box;      // +0x10, for the grid
    TurnedBox m_Turned; // +0x28, only to find the other two after a turn
};

/** @brief Part of a line. A direction without a length is the x axis. */
struct Segment
{
    CVector m_Origin;
    CVector m_Direction;
    float m_Length = 0.0f;
};

/** @brief What is nearer to a segment than the radius: a sphere that is moved from one end to the other. */
struct Capsule : Segment
{
    float m_Radius = 0.0f;
};

/** @brief From one point to another. 0x1400B1810 (read). */
Segment MakeSegment(const CVector& From, const CVector& To) noexcept;

/** @brief A box that holds nothing: its corners are the wrong way round. 0x14130DE70 (read). */
extern const AxisBox kEmptyBox;

/** @brief The box round a turned box. 0x1400920B0 (read). */
AxisBox MakeAxisBox(const TurnedBox& Box) noexcept;

/** @brief What two boxes share, a little larger; kEmptyBox if they do not touch. 0x140092350 (read). */
AxisBox Intersect(const AxisBox& Left, const AxisBox& Right) noexcept;

/** @brief The box round points. 0x1407B60F0 (read). */
AxisBox MakeAxisBox(std::span<const CVector> Points) noexcept;

/**
 * @brief The smallest sphere round points, by Welzl's method: a point that is outside moves to the front of the list and has to lie on the
 * sphere of those before it. 0x1407B83C0 with 0x1407B7D20 (read).
 */
Sphere MakeSmallestSphere(std::span<const CVector> Points);

/** @brief A sphere round the middle of all points, larger than need be but quick. 0x1407B80C0 (read), for meshes that change. */
Sphere MakeQuickSphere(std::span<const CVector> Points) noexcept;

/**
 * @brief A box along the main directions of the points. 0x1400B0810 with 0x1400B0470, 0x1400AFDE0 and 0x1400AFAE0 (read). Retail writes
 * the directions into the rows of the matrix it makes the turn from, and then takes its columns, so the box holds all points but is not
 * the tight one that the method is for. Kept: the boxes of moving things follow from it.
 */
TurnedBox MakeTurnedBox(std::span<const CVector> Points) noexcept;

/** @brief The volumes of a thing after it was moved. 0x140095380 (read); the matrix has no scaling. */
Bounds TransformBounds(const CMatrix& Matrix, const Bounds& Local) noexcept;

} // namespace cgl::collision

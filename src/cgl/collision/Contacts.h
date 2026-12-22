#pragma once

#include <cstdint>
#include <span>

#include "cgl/collision/BoxTests.h"
#include "cgl/collision/CgoData.h"
#include "cgl/collision/TriangleTests.h"

namespace cgl::collision
{

/** @brief Where a thing stands, and the way back. 128 bytes in retail. */
struct Placement
{
    CMatrix m_Matrix;
    CMatrix m_Inverse;
};

/** @brief The nearest thing that a question has found so far; every test looks for something nearer. Retail has a layout a question. */
struct Contact
{
    /** @brief What the bits of m_Face from 12 on say in a set of shapes; the others count the shapes of that kind. */
    enum FaceKind : uint16_t
    {
        FaceKind_Sphere = 0x1000,
        FaceKind_Capsule = 0x2000,
        FaceKind_Box = 0x3000,
    };

    bool m_bHit = false;
    float m_Distance = FLT_MAX; // for a segment: how far along it. Else from the sphere's middle, or the capsule's middle line, to m_Point
    float m_Along = FLT_MAX;    // for a capsule: how far along its middle line
    CVector m_Point;
    CVector m_Normal;
    uint32_t m_Instance = 0;
    uint16_t m_Face = 0; // the triangle, or the shape and its kind
    uint16_t m_Surface = 0;
    TrianglePlace m_Place;
    float m_Rest = 0.0f; // 1 - u - v
};

/** @brief A mesh as the tests want it, with how far its sphere is. */
struct MeshCandidate
{
    float m_Distance;
    uint32_t m_Instance;
    const Placement* m_pPlacement; // null for one that stands where it was made
    std::span<const CgoTriangle> m_Triangles;
    const CVector* m_pVertices;
};

/** @brief A sphere, a capsule or a box, and what its surface is. */
struct SphereShape
{
    Sphere m_Sphere;
    uint16_t m_Surface = 0;
};

struct CapsuleShape
{
    TurnedCapsule m_Capsule;
    uint16_t m_Surface = 0;
};

struct BoxShape
{
    TurnedBox m_Box;
    uint16_t m_Surface = 0;
};

struct ShapesCandidate
{
    float m_Distance;
    uint32_t m_Instance;
    const Placement* m_pPlacement;
    std::span<const SphereShape> m_Spheres;
    std::span<const CapsuleShape> m_Capsules;
    std::span<const BoxShape> m_Boxes;
};

/**
 * @brief The three questions, each against meshes and against shapes. The candidates are in order, the nearest sphere first, and a test
 * stops at the first one whose sphere is farther away than what it has. Only the front of a triangle counts: retail has a second set of the
 * mesh tests (0x1400A8C10, 0x1400AA0C0, 0x1400A7530) for both sides, which nothing in the game asks for (read).
 */
void CastSegment(const Segment& Ray, std::span<const MeshCandidate> Meshes, Contact& Nearest) noexcept;   // 0x1400A80A0 (read)
void CastSegment(const Segment& Ray, std::span<const ShapesCandidate> Shapes, Contact& Nearest) noexcept; // 0x1400AD240 (read)

void TouchSphere(const Sphere& Ball, std::span<const MeshCandidate> Meshes, Contact& Nearest) noexcept;   // 0x1400A96C0 (read)
void TouchSphere(const Sphere& Ball, std::span<const ShapesCandidate> Shapes, Contact& Nearest) noexcept; // 0x1400ADB30 (read)

void TouchCapsule(const Capsule& Moved, std::span<const MeshCandidate> Meshes, Contact& Nearest) noexcept; // 0x1400A69C0 (read)

/**
 * @brief 0x1400AC460 (read). Retail has a mistake here: instead of copying the capsule it empties it, so that every set of shapes is asked
 * about a sphere at 0 (measured, by running it). Kept, because that is how the game plays.
 */
void TouchCapsule(const Capsule& Moved, std::span<const ShapesCandidate> Shapes, Contact& Nearest) noexcept;

} // namespace cgl::collision

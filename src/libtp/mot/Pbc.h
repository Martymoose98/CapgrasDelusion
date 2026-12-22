#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"

namespace tp::mot
{

/**
 * @brief The payload of a .pbc: spheres and capsules that hang on joints and keep swinging bones out. The type's name and id are retail's
 * (0x1408DFEB0), those of the fields ours. Read in 0x1408474A0; docs/formats/swinging_bones.md.
 */
struct tpMotPhyBoneCollision
{
    static constexpr uint32_t kTypeId = 0x2A37DEC9;

    struct Point
    {
        fnd::RelPtr<char> m_Joint;
        float m_Position[3]; // seen from the joint
    };

    /** @brief A list of joints by name. */
    struct Joints
    {
        int32_t m_Count;
        fnd::RelPtr<fnd::RelPtr<char>> m_Names;
    };

    /** @brief What every shape begins with: the id of its type. The four types have no names in the game. */
    struct Shape
    {
        enum Type : uint32_t
        {
            Type_Sphere = 0xAE11DEC7,         // a ShapeOfRadius
            Type_SphereByPoint = 0x177CD1DC,  // a ShapeOfPoints, in no file
            Type_Capsule = 0x2D6D1064,        // a ShapeOfRadius
            Type_CapsuleByPoint = 0x12F97743, // a ShapeOfPoints, in no file
        };

        Type m_Type;
    };

    struct ShapeOfRadius : Shape
    {
        float m_Radius;
        uint8_t m_Points[4]; // the sphere uses the first, the capsule two; the rest is filler
        Joints m_Spared;     // the bones that go through it
    };

    /** @brief Its radius is the way from the first point to the last one. */
    struct ShapeOfPoints : Shape
    {
        uint8_t m_Points[4]; // the sphere uses two, the capsule three
        Joints m_Spared;
    };

    float m_Friction; // what is left of the speed of a bone that touches a shape, for each 1/60 s
    int32_t m_PointCount;
    fnd::RelPtr<Point> m_Points;
    int32_t m_ShapeCount;
    fnd::RelPtr<fnd::RelPtr<Shape>> m_Shapes;
    Joints m_AfterLimits; // the bones that are held against the shapes once more when their limits have moved them
};

static_assert(sizeof(tpMotPhyBoneCollision::Point) == 16);
static_assert(sizeof(tpMotPhyBoneCollision::ShapeOfRadius) == 20);
static_assert(sizeof(tpMotPhyBoneCollision::ShapeOfPoints) == 16);
static_assert(sizeof(tpMotPhyBoneCollision) == 28);

/** @brief The payload of a .pbc, or null if it is none or something in it reaches past its end. The checks are ours. */
const tpMotPhyBoneCollision* ReadPbc(std::span<const uint8_t> File) noexcept;

} // namespace tp::mot

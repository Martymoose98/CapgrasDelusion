#pragma once

#include <bitset>
#include <cstdint>
#include <vector>

#include "libtp/math/KMath.h"
#include "libtp/mot/Cjf.h"
#include "libtp/mot/Pbc.h"

namespace tp::mot
{

class CMotionManagerBase;

/**
 * @brief The spheres and capsules of a .pbc, carried along by their joints: they keep swinging bones out. Class name from RTTI (vtable
 * 0x140AF4D70). 0x1408474A0 (read) sets it up.
 */
class CPhysicalBoneCollision
{
public:
    static constexpr int32_t kMaxJoints = 256;

    /** @brief Where a bone's end was pushed to, and the way out of the shape. */
    struct Hit
    {
        K_MATH::CVector m_Point;
        K_MATH::CVector m_Normal;
    };

    CPhysicalBoneCollision(const tpMotPhyBoneCollision& Data, const Cjf& Skeleton);

    /** @brief Brings the shapes to where their joints are; a radius stays as it is, whatever size a joint has. 0x1408470B0 (read). */
    void UpdateShapes(const CMotionManagerBase& Manager);

    /** @brief Pushes the end of a joint's bone out of the first shape that it is in. False if it is in none. 0x1408478F0 (read). */
    bool TestPoint(const K_MATH::CVector& Point, int32_t Joint, Hit& Result) const noexcept;

    /** @brief Whether the bone is tested once more after its limits. 0x140847860 (read). */
    bool HasSecondPass(int32_t Joint) const noexcept { return Joint < kMaxJoints && m_AfterLimits[static_cast<size_t>(Joint)]; }

    float GetFriction(void) const noexcept { return m_Friction; }

private:
    /** @brief A joint without a number leaves its point where it was first: at 0, as in retail. */
    struct Point
    {
        int32_t m_Joint;
        K_MATH::CVector m_Local;
        K_MATH::CVector m_World;
    };

    struct Shape
    {
        std::bitset<kMaxJoints> m_Joints; // those that are held out
        tpMotPhyBoneCollision::Shape::Type m_Type;
        uint8_t m_Points[4];
        float m_Radius;
        K_MATH::CVector m_Center;
        K_MATH::CVector m_Direction; // of a capsule
        float m_Length = 0.0f;       //
        float m_WorldRadius = 0.0f;
    };

    static bool TestSphere(const Shape& Which, const K_MATH::CVector& Point, Hit& Result) noexcept;
    static bool TestCapsule(const Shape& Which, const K_MATH::CVector& Point, Hit& Result) noexcept;

    std::vector<Point> m_Points;           // +0x08
    std::vector<Shape> m_Shapes;           // +0x10
    float m_Friction;                      // +0x20
    std::bitset<kMaxJoints> m_AfterLimits; // +0x44
};

} // namespace tp::mot

#include "libtp/mot/CPhysicalBoneCollision.h"

#include <algorithm>

#include "libtp/math/VectorMath.h"
#include "libtp/mot/CMotionManagerBase.h"

namespace tp::mot
{

using K_MATH::CVector;
using ShapeData = tpMotPhyBoneCollision::Shape;

static constexpr float kSmallestDistance = 0.0000001f; // 0x140D4F018: nearer than that to the middle there is no way out
static constexpr CVector kAxisZ = { 0.0f, 0.0f, 1.0f };

/** @brief The numbers of joints in a list; one that the skeleton does not have is left out. */
static std::bitset<CPhysicalBoneCollision::kMaxJoints> FindJoints(const tpMotPhyBoneCollision::Joints& List, const Cjf& Skeleton)
{
    std::bitset<CPhysicalBoneCollision::kMaxJoints> Found;

    for (int32_t Index = 0; Index < List.m_Count; ++Index)
    {
        const int32_t Joint = Skeleton.FindBone(List.m_Names.Get()[Index].Get());

        if (Joint >= 0 && Joint < CPhysicalBoneCollision::kMaxJoints)
        {
            Found.set(static_cast<size_t>(Joint));
        }
    }

    return Found;
}

CPhysicalBoneCollision::CPhysicalBoneCollision(const tpMotPhyBoneCollision& Data, const Cjf& Skeleton)
    : m_Friction(Data.m_Friction), m_AfterLimits(FindJoints(Data.m_AfterLimits, Skeleton))
{
    for (int32_t Index = 0; Index < Data.m_PointCount; ++Index)
    {
        const tpMotPhyBoneCollision::Point& Next = Data.m_Points.Get()[Index];
        m_Points.push_back({ Skeleton.FindBone(Next.m_Joint.Get()), { Next.m_Position[0], Next.m_Position[1], Next.m_Position[2] }, {} });
    }

    for (int32_t Index = 0; Index < Data.m_ShapeCount; ++Index)
    {
        const ShapeData* Next = Data.m_Shapes.Get()[Index].Get();
        const bool HasRadius = Next->m_Type == ShapeData::Type_Sphere || Next->m_Type == ShapeData::Type_Capsule;
        const auto* ByRadius = static_cast<const tpMotPhyBoneCollision::ShapeOfRadius*>(Next);
        const auto* ByPoints = static_cast<const tpMotPhyBoneCollision::ShapeOfPoints*>(Next);
        const uint8_t (&Points)[4] = HasRadius ? ByRadius->m_Points : ByPoints->m_Points;

        Shape Made = {};
        Made.m_Joints = ~FindJoints(HasRadius ? ByRadius->m_Spared : ByPoints->m_Spared, Skeleton);
        Made.m_Type = Next->m_Type;
        Made.m_Radius = HasRadius ? ByRadius->m_Radius : 0.0f;
        std::copy(std::begin(Points), std::end(Points), Made.m_Points);
        m_Shapes.push_back(Made);
    }
}

void CPhysicalBoneCollision::UpdateShapes(const CMotionManagerBase& Manager)
{
    for (Point& Next : m_Points)
    {
        if (Next.m_Joint >= 0)
        {
            Next.m_World = K_MATH::Transform(Manager.GetBoneMatrix(Next.m_Joint), Next.m_Local);
        }
    }

    for (Shape& Next : m_Shapes)
    {
        const auto GetPoint = [&](size_t Index) -> const CVector& { return m_Points[Next.m_Points[Index]].m_World; };
        const bool IsCapsule = Next.m_Type == ShapeData::Type_Capsule || Next.m_Type == ShapeData::Type_CapsuleByPoint;

        Next.m_Center = GetPoint(0);

        if (IsCapsule)
        {
            // The same as 0x1400B1810: the x axis if the two are one.
            const CVector Way = GetPoint(1) - GetPoint(0);
            const float Squared = K_MATH::Dot(Way, Way);
            const float Factor = Squared > 0.0f ? 1.0f / sqrtf(Squared) : 0.0f;

            Next.m_Direction = Squared > 0.0f ? Way * Factor : CVector{ 1.0f, 0.0f, 0.0f };
            Next.m_Length = Factor * Squared;
        }

        switch (Next.m_Type)
        {
        case ShapeData::Type_SphereByPoint:
            Next.m_WorldRadius = K_MATH::GetLength(GetPoint(0) - GetPoint(1));
            break;

        case ShapeData::Type_CapsuleByPoint:
            Next.m_WorldRadius = K_MATH::GetLength(GetPoint(0) - GetPoint(2));
            break;

        default:
            Next.m_WorldRadius = Next.m_Radius;
            break;
        }
    }
}

bool CPhysicalBoneCollision::TestPoint(const CVector& Point, int32_t Joint, Hit& Result) const noexcept
{
    for (const Shape& Next : m_Shapes)
    {
        if (Joint >= kMaxJoints || !Next.m_Joints[static_cast<size_t>(Joint)])
        {
            continue;
        }

        const bool IsSphere = Next.m_Type == ShapeData::Type_Sphere || Next.m_Type == ShapeData::Type_SphereByPoint;

        if (IsSphere ? TestSphere(Next, Point, Result) : TestCapsule(Next, Point, Result))
        {
            return true;
        }
    }

    return false;
}

/** @brief Out of a ball: straight away from its middle, or along Inside when the point is just there. */
static bool TestBall(const CVector& Center, float Radius, const CVector& Point, const CVector& Inside,
                     CPhysicalBoneCollision::Hit& Result) noexcept
{
    const CVector Way = Point - Center;
    const float Distance = K_MATH::GetLength(Way);

    if (Distance > Radius)
    {
        return false;
    }

    const bool IsInMiddle = Distance <= kSmallestDistance;

    Result.m_Point = (IsInMiddle ? Inside * Radius : Way * (Radius / Distance)) + Center;
    Result.m_Normal = IsInMiddle ? Inside : Way * (1.0f / Distance);

    return true;
}

bool CPhysicalBoneCollision::TestSphere(const Shape& Which, const CVector& Point, Hit& Result) noexcept
{
    return TestBall(Which.m_Center, Which.m_WorldRadius, Point, kAxisZ, Result);
}

/** @brief A direction square to one: where the z axis goes when the y axis is turned to it. Inlined in 0x140847CB0 (read). */
static CVector MakeSide(const CVector& Direction) noexcept
{
    static constexpr float kNearlyOne = 0.99999f;

    if (fabsf(Direction.m_Y) > kNearlyOne)
    {
        return Direction.m_Y > 0.0f ? kAxisZ : CVector{ 0.0f, 0.0f, -1.0f }; // the turn about x that retail keeps at 0x14130D9C8
    }

    const float Sum = Direction.m_Y + Direction.m_Y + 2.0f;
    const float Factor = 1.0f / sqrtf(Sum);

    return K_MATH::Rotate({ Factor * Direction.m_Z, 0.0f, -(Factor * Direction.m_X), Sum * 0.5f * Factor }, kAxisZ);
}

/** @brief 0x140847CB0 (read). */
bool CPhysicalBoneCollision::TestCapsule(const Shape& Which, const CVector& Point, Hit& Result) noexcept
{
    const float Along = K_MATH::Dot(Point - Which.m_Center, Which.m_Direction);

    if (Along < -Which.m_WorldRadius || Along > Which.m_WorldRadius + Which.m_Length)
    {
        return false;
    }

    const CVector Nearest = Which.m_Direction * std::clamp(Along, 0.0f, Which.m_Length) + Which.m_Center;

    return TestBall(Nearest, Which.m_WorldRadius, Point, MakeSide(Which.m_Direction), Result);
}

} // namespace tp::mot

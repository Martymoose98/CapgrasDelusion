#include "libtp/mot/Pbc.h"

#include "capgras/ByteRange.h"
#include "libtp/xon/Bxon.h"

namespace tp::mot
{

using Shape = tpMotPhyBoneCollision::Shape;

static bool IsIntact(const capgras::ByteRange& Bytes, const tpMotPhyBoneCollision::Joints& Joints) noexcept
{
    const fnd::RelPtr<char>* Names = Joints.m_Names.Get();

    if (Joints.m_Count < 0 || !Bytes.ContainsArray(Names, static_cast<uint32_t>(Joints.m_Count)))
    {
        return false;
    }

    for (int32_t Index = 0; Index < Joints.m_Count; ++Index)
    {
        if (!Bytes.ContainsText(Names[Index].Get()))
        {
            return false;
        }
    }

    return true;
}

static bool HasPoints(const uint8_t* Points, int32_t Count, int32_t PointCount) noexcept
{
    for (int32_t Index = 0; Index < Count; ++Index)
    {
        if (Points[Index] >= PointCount)
        {
            return false;
        }
    }

    return true;
}

static bool IsIntact(const capgras::ByteRange& Bytes, const Shape* Which, int32_t PointCount) noexcept
{
    static constexpr int32_t kOnePoint = 1;
    static constexpr int32_t kTwoPoints = 2;
    static constexpr int32_t kThreePoints = 3;

    if (!Bytes.Contains(Which, sizeof(tpMotPhyBoneCollision::ShapeOfPoints)))
    {
        return false;
    }

    const auto* ByRadius = static_cast<const tpMotPhyBoneCollision::ShapeOfRadius*>(Which);
    const auto* ByPoints = static_cast<const tpMotPhyBoneCollision::ShapeOfPoints*>(Which);

    switch (Which->m_Type)
    {
    case Shape::Type_Sphere:
    case Shape::Type_Capsule:
        return Bytes.Contains(ByRadius, sizeof(*ByRadius)) &&
               HasPoints(ByRadius->m_Points, Which->m_Type == Shape::Type_Sphere ? kOnePoint : kTwoPoints, PointCount) &&
               IsIntact(Bytes, ByRadius->m_Spared);

    case Shape::Type_SphereByPoint:
    case Shape::Type_CapsuleByPoint:
        return HasPoints(ByPoints->m_Points, Which->m_Type == Shape::Type_SphereByPoint ? kTwoPoints : kThreePoints, PointCount) &&
               IsIntact(Bytes, ByPoints->m_Spared);

    default:
        return false;
    }
}

const tpMotPhyBoneCollision* ReadPbc(std::span<const uint8_t> File) noexcept
{
    const capgras::ByteRange Bytes(File.data(), File.size());

    if (!xon::IsBxon(Bytes, File.data(), sizeof(tpMotPhyBoneCollision)))
    {
        return nullptr;
    }

    const auto* Data = reinterpret_cast<const xon::BxonHeader*>(File.data())->GetPayload<tpMotPhyBoneCollision>();

    if (Data == nullptr || Data->m_PointCount < 0 || Data->m_ShapeCount < 0 ||
        !Bytes.ContainsArray(Data->m_Points.Get(), static_cast<uint32_t>(Data->m_PointCount)) ||
        !Bytes.ContainsArray(Data->m_Shapes.Get(), static_cast<uint32_t>(Data->m_ShapeCount)) || !IsIntact(Bytes, Data->m_AfterLimits))
    {
        return nullptr;
    }

    for (int32_t Index = 0; Index < Data->m_PointCount; ++Index)
    {
        if (!Bytes.ContainsText(Data->m_Points.Get()[Index].m_Joint.Get()))
        {
            return nullptr;
        }
    }

    for (int32_t Index = 0; Index < Data->m_ShapeCount; ++Index)
    {
        if (!IsIntact(Bytes, Data->m_Shapes.Get()[Index].Get(), Data->m_PointCount))
        {
            return nullptr;
        }
    }

    return Data;
}

} // namespace tp::mot

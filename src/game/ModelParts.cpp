#include "game/ModelParts.h"

#include <algorithm>
#include <cstring>

#include "capgras/ByteRange.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

ModelParts::ModelParts(std::span<const uint8_t> File) noexcept
{
    static constexpr char kMagic[4] = { 'C', 'C', 'F', 1 };

    const auto* const pHeader = reinterpret_cast<const CcfHeader*>(File.data());

    if (File.size() < sizeof(CcfHeader) || memcmp(pHeader->m_Magic, kMagic, sizeof(kMagic)) != 0 || pHeader->m_Parts > File.size())
    {
        return;
    }

    const capgras::ByteRange Range(File.data(), File.size());
    const auto* const pNumbers = reinterpret_cast<const CcfHeader::Number*>(pHeader + 1);
    const auto* const pParts = reinterpret_cast<const CcfHeader::Part*>(File.data() + pHeader->m_Parts);

    if (Range.ContainsArray(pNumbers, pHeader->m_Count) && Range.ContainsArray(pParts, pHeader->m_Count))
    {
        m_Numbers = { pNumbers, pHeader->m_Count };
        m_Parts = { pParts, pHeader->m_Count };
    }
}

int32_t ModelParts::Find(int32_t Number) const noexcept
{
    const auto Found =
        std::find_if(m_Numbers.begin(), m_Numbers.end(), [Number](const CcfHeader::Number& Next) { return Next.m_Number == Number; });

    return Found != m_Numbers.end() ? static_cast<int32_t>(Found - m_Numbers.begin()) : kNone;
}

/** @brief A place from its three points. */
static CMatrix MakePlace(const CVector& Origin, const CVector& ToAhead, const CVector& ToAbove) noexcept
{
    const CVector Ahead = tp::K_MATH::Normalize(ToAhead - Origin);
    const CVector Left = tp::K_MATH::Normalize(tp::K_MATH::Cross(ToAbove - Origin, Ahead));

    if (tp::K_MATH::Dot(Ahead, Ahead) <= 0.0f || tp::K_MATH::Dot(Left, Left) <= 0.0f)
    {
        return {};
    }

    CMatrix Place;
    Place.SetColumn(tp::K_MATH::kLeftColumn, Left);
    Place.SetColumn(tp::K_MATH::kUpColumn, tp::K_MATH::Cross(Ahead, Left));
    Place.SetColumn(tp::K_MATH::kForwardColumn, Ahead);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Origin);

    return Place;
}

CMatrix ModelParts::GetPlace(int32_t Index, const ActorMotion& Motion) const noexcept
{
    const tp::mot::Cjf* const pSkeleton = Motion.GetSkeleton();

    if (Index < 0 || Index >= GetCount() || pSkeleton == nullptr)
    {
        return {};
    }

    const CcfHeader::Part& Part = m_Parts[static_cast<size_t>(Index)];

    const auto GetPoint = [&Motion, pSkeleton](const CcfHeader::Point& Point)
    {
        const CVector AtRest = { Point.m_Position[0], Point.m_Position[1], Point.m_Position[2] };
        CVector Sum;

        for (size_t Place = 0; Place < CcfHeader::Point::kMaxBones; ++Place)
        {
            if (const int32_t Bone = Point.m_Bones[Place]; Bone >= 0 && Bone < pSkeleton->GetBoneCount())
            {
                Sum = Sum + tp::K_MATH::Transform(Motion.GetBoneMatrix(Bone) * pSkeleton->GetInverseRestMatrix(Bone), AtRest) *
                                Point.m_Weights[Place];
            }
        }

        return Sum;
    };

    return MakePlace(GetPoint(Part.m_Origin), GetPoint(Part.m_Ahead), GetPoint(Part.m_Above));
}

CMatrix ModelParts::GetPlaceAtRest(int32_t Index) const noexcept
{
    if (Index < 0 || Index >= GetCount())
    {
        return {};
    }

    const CcfHeader::Part& Part = m_Parts[static_cast<size_t>(Index)];
    const auto GetPoint = [](const CcfHeader::Point& Point)
    { return CVector{ Point.m_Position[0], Point.m_Position[1], Point.m_Position[2] }; };

    return MakePlace(GetPoint(Part.m_Origin), GetPoint(Part.m_Ahead), GetPoint(Part.m_Above));
}

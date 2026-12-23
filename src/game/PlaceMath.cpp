#include "game/PlaceMath.h"

#include <algorithm>
#include <cmath>

#include "libtp/effect_lib/EffectMath.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

CMatrix LookAlong(const CVector& Direction, const CVector& Up, const CVector& Place) noexcept
{
    using tp::effect_lib::Vector4;

    CMatrix Matrix = tp::effect_lib::LookAlong(Vector4{ Direction.m_X, Direction.m_Y, Direction.m_Z }, Vector4{ Up.m_X, Up.m_Y, Up.m_Z });
    Matrix.SetColumn(tp::K_MATH::kTranslationColumn, Place);

    return Matrix;
}

CMatrix StandAt(const CVector& Normal, const CVector& Place) noexcept
{
    static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };
    static constexpr CVector kHint = { 0.0f, 0.0f, 1.0f }; // 0x140D4F0F0

    const CVector Side = tp::K_MATH::Cross(tp::K_MATH::Normalize(Normal), kHint);

    return LookAlong(tp::K_MATH::Cross(tp::K_MATH::HasLength(Side) ? tp::K_MATH::Normalize(Side) : kUp, Normal), Normal, Place);
}

CVector GetAnglesYxz(const CMatrix& Matrix) noexcept
{
    static constexpr float kUpright = 0.99999f; // ours: then only the sum of the other two is known, and all of it is the second

    const auto& Rows = Matrix.m_Rows;
    const float Sine = std::clamp(-Rows[1][2], -1.0f, 1.0f);

    if (std::fabs(Sine) > kUpright)
    {
        return { std::asin(Sine), std::atan2(-Rows[2][0], Rows[0][0]), 0.0f };
    }

    return { std::asin(Sine), std::atan2(Rows[0][2], Rows[2][2]), std::atan2(Rows[1][0], Rows[1][1]) };
}

CMatrix MakePlaceYxz(const CVector& Position, const CVector& Angles) noexcept
{
    CMatrix Place = tp::K_MATH::MakeRotationY(Angles.m_Y) * tp::K_MATH::MakeRotationX(Angles.m_X) * tp::K_MATH::MakeRotationZ(Angles.m_Z);
    Place.SetColumn(tp::K_MATH::kTranslationColumn, Position);

    return Place;
}

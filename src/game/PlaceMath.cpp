#include "game/PlaceMath.h"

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

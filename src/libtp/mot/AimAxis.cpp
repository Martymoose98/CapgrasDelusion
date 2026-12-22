#include "libtp/mot/AimAxis.h"

#include <cmath>
#include <cstdlib>
#include <numbers>

#include "libtp/math/VectorMath.h"

namespace tp::mot
{

using K_MATH::CMatrix;
using K_MATH::CVector;

static constexpr int32_t kAxisCount = 3;

CVector GetAxis(const CMatrix& Matrix, int32_t Axis) noexcept
{
    const CVector Column = Matrix.GetColumn(Axis != 0 ? std::abs(Axis) - 1 : 0);

    return Axis < 0 ? K_MATH::Negate(Column) : Column;
}

/** @brief The turn about an axis, as 0x1400FA930 and 0x140841900 make it (read). */
static CMatrix MakeTurn(const CVector& Axis, float Angle) noexcept
{
    const float Sine = sinf(Angle * 0.5f);
    const float W = cosf(Angle * 0.5f);
    const CVector V = Axis * Sine;
    const CVector Twice = V + V;
    const float XX = Twice.m_X * V.m_X;
    const float YY = Twice.m_Y * V.m_Y;
    const float ZZ = Twice.m_Z * V.m_Z;
    const CVector Mixed = { V.m_Z * Twice.m_X, V.m_X * Twice.m_Y, V.m_Y * Twice.m_Z }; // zx, xy, yz
    const CVector WithW = { W * Twice.m_Y, W * Twice.m_Z, W * Twice.m_X };

    CMatrix Turn;
    Turn.SetColumn(0, { 1.0f - YY - ZZ, Mixed.m_Y + WithW.m_Y, Mixed.m_X - WithW.m_X });
    Turn.SetColumn(1, { Mixed.m_Y - WithW.m_Y, 1.0f - ZZ - XX, Mixed.m_Z + WithW.m_Z });
    Turn.SetColumn(2, { Mixed.m_X + WithW.m_X, Mixed.m_Z - WithW.m_Z, 1.0f - XX - YY });

    return Turn;
}

/** @brief Turns the axes and leaves the place as it is. */
static void TurnAxes(CMatrix& Matrix, const CMatrix& Turn) noexcept
{
    const CVector Place = Matrix.GetColumn(K_MATH::kTranslationColumn);

    Matrix = Turn * Matrix;
    Matrix.SetColumn(K_MATH::kTranslationColumn, Place);
}

void AimAxisAt(CMatrix& Matrix, const CVector& Target, int32_t Axis) noexcept
{
    static constexpr float kPi = std::numbers::pi_v<float>;

    const CVector Way = Target - Matrix.GetColumn(K_MATH::kTranslationColumn);

    if (!K_MATH::HasLength(Way))
    {
        return;
    }

    const CVector Goal = K_MATH::Normalize(K_MATH::Normalize(Way)); // twice, as retail does it
    const CVector Current = K_MATH::Normalize(GetAxis(Matrix, std::abs(Axis)));
    const CVector From = Axis < 0 ? K_MATH::Negate(Current) : Current;
    const float Cosine = K_MATH::Dot(From, Goal);

    if (Cosine >= 1.0f)
    {
        return;
    }

    if (Cosine <= -1.0f)
    {
        TurnAxes(Matrix, MakeTurn(K_MATH::Normalize(Matrix.GetColumn(1)), kPi));
        return;
    }

    const CVector Side = K_MATH::Cross(From, Goal);

    if (K_MATH::HasLength(Side))
    {
        TurnAxes(Matrix, MakeTurn(K_MATH::Normalize(Side), acosf(Cosine)));
    }
}

void AimAxisAtWithUp(CMatrix& Matrix, const CVector& Target, const CVector& Up, float UpShare, int32_t Axis) noexcept
{
    static constexpr float kWholeWay = 0.99999f;

    const CVector Way = Target - Matrix.GetColumn(K_MATH::kTranslationColumn);

    if (!K_MATH::HasLength(Way))
    {
        return;
    }

    const int32_t Sign = Axis < 0 ? -1 : 1;
    const int32_t First = Axis != 0 ? std::abs(Axis) - 1 : 0;
    const int32_t Second = (First + 1) % kAxisCount;
    const int32_t Third = (First + 2) % kAxisCount;
    const CVector Current = GetAxis(Matrix, Sign * (Third + 1));
    const CVector WantedUp = UpShare < kWholeWay ? (Up - Current) * UpShare + Current : Up;

    if (!K_MATH::HasLength(WantedUp))
    {
        return;
    }

    const CVector Goal = K_MATH::Normalize(K_MATH::Normalize(Way));
    const CVector Side = K_MATH::Cross(K_MATH::Normalize(WantedUp), Goal);

    if (!K_MATH::HasLength(Side))
    {
        return;
    }

    const CVector SideAxis = K_MATH::Normalize(Side);
    const CVector UpAxis = K_MATH::Cross(Goal, SideAxis);
    const CVector Scale = K_MATH::GetScale(Matrix);
    const float Scales[kAxisCount] = { Scale.m_X, Scale.m_Y, Scale.m_Z };

    // A deliberate difference: the original (0x140841F70) does this right for the axis 1 alone, and mirrors the matrix for all others. No
    // bone in the files has another one than 1.
    Matrix.SetColumn(First, (Sign < 0 ? K_MATH::Negate(Goal) : Goal) * Scales[First]);
    Matrix.SetColumn(Second, SideAxis * Scales[Second]);
    Matrix.SetColumn(Third, (Sign < 0 ? K_MATH::Negate(UpAxis) : UpAxis) * Scales[Third]);
}

CMatrix BlendMatrices(const CMatrix& From, const CMatrix& To, float Passed) noexcept
{
    const K_MATH::CQuaternion Rotation = K_MATH::Slerp(K_MATH::GetRotation(From), K_MATH::GetRotation(To), Passed);
    const CVector Place = K_MATH::Lerp(From.GetColumn(K_MATH::kTranslationColumn), To.GetColumn(K_MATH::kTranslationColumn), Passed);

    return K_MATH::MakeTransform(Place, Rotation, 1.0f);
}

} // namespace tp::mot

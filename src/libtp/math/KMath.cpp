#include "libtp/math/KMath.h"

#include <cmath>

namespace tp::K_MATH
{

static constexpr float kSmallestDeterminant = 0.0000001f; // 0x140341E60
static constexpr int kAxes = 3;
static constexpr int kRows = 4;

CVector operator+(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_X + Right.m_X, Left.m_Y + Right.m_Y, Left.m_Z + Right.m_Z };
}

CVector operator-(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_X - Right.m_X, Left.m_Y - Right.m_Y, Left.m_Z - Right.m_Z };
}

CVector operator*(const CVector& Left, float Factor) noexcept
{
    return { Left.m_X * Factor, Left.m_Y * Factor, Left.m_Z * Factor };
}

static float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

static CVector Cross(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

CMatrix operator*(const CMatrix& Left, const CMatrix& Right) noexcept
{
    CMatrix Result;

    for (int Row = 0; Row < kRows; ++Row)
    {
        for (int Column = 0; Column < kRows; ++Column)
        {
            float Sum = 0.0f;

            for (int Index = 0; Index < kRows; ++Index)
            {
                Sum += Left.m_Rows[Row][Index] * Right.m_Rows[Index][Column];
            }

            Result.m_Rows[Row][Column] = Sum;
        }
    }

    return Result;
}

CVector Rotate(const CQuaternion& Rotation, const CVector& Vector) noexcept
{
    const CVector Axis = { Rotation.m_X, Rotation.m_Y, Rotation.m_Z };
    const CVector Twice = Cross(Axis, Vector) * 2.0f;

    return Vector + Twice * Rotation.m_W + Cross(Axis, Twice);
}

CMatrix MakeTransform(const CVector& Position, const CQuaternion& Rotation, float Scale) noexcept
{
    CMatrix Result;
    Result.SetColumn(0, Rotate(Rotation, { Scale, 0.0f, 0.0f }));
    Result.SetColumn(1, Rotate(Rotation, { 0.0f, Scale, 0.0f }));
    Result.SetColumn(2, Rotate(Rotation, { 0.0f, 0.0f, Scale }));
    Result.SetColumn(kTranslationColumn, Position);

    return Result;
}

CMatrix MakeRotationX(float Angle) noexcept
{
    const float Sine = sinf(Angle);
    const float Cosine = cosf(Angle);

    CMatrix Result;
    Result.SetColumn(1, { 0.0f, Cosine, Sine });
    Result.SetColumn(2, { 0.0f, -Sine, Cosine });

    return Result;
}

CMatrix MakeRotationY(float Angle) noexcept
{
    const float Sine = sinf(Angle);
    const float Cosine = cosf(Angle);

    CMatrix Result;
    Result.SetColumn(0, { Cosine, 0.0f, -Sine });
    Result.SetColumn(2, { Sine, 0.0f, Cosine });

    return Result;
}

CMatrix MakeRotationZ(float Angle) noexcept
{
    const float Sine = sinf(Angle);
    const float Cosine = cosf(Angle);

    CMatrix Result;
    Result.SetColumn(0, { Cosine, Sine, 0.0f });
    Result.SetColumn(1, { -Sine, Cosine, 0.0f });

    return Result;
}

CMatrix Inverse(const CMatrix& Matrix) noexcept
{
    const CVector X = Matrix.GetColumn(0);
    const CVector Y = Matrix.GetColumn(1);
    const CVector Z = Matrix.GetColumn(2);
    const CVector Position = Matrix.GetColumn(kTranslationColumn);
    const float Determinant = Dot(X, Cross(Y, Z));

    if (fabsf(Determinant) < kSmallestDeterminant)
    {
        return CMatrix();
    }

    const CVector Rows[kAxes] = { Cross(Y, Z), Cross(Z, X), Cross(X, Y) };
    CMatrix Result;

    for (int Row = 0; Row < kAxes; ++Row)
    {
        const CVector Scaled = Rows[Row] * (1.0f / Determinant);
        Result.m_Rows[Row][0] = Scaled.m_X;
        Result.m_Rows[Row][1] = Scaled.m_Y;
        Result.m_Rows[Row][2] = Scaled.m_Z;
        Result.m_Rows[Row][kTranslationColumn] = -Dot(Scaled, Position);
    }

    return Result;
}

CMatrix MakeProjection(float VerticalFieldOfView, float Aspect, float Near, float Far) noexcept
{
    const float Cotangent = 1.0f / tanf(VerticalFieldOfView * 0.5f);
    const float DepthScale = Far / (Near - Far);

    CMatrix Result;
    Result.m_Rows[0][0] = Cotangent / Aspect;
    Result.m_Rows[1][1] = Cotangent;
    Result.m_Rows[2][2] = DepthScale;
    Result.m_Rows[2][3] = DepthScale * Near;
    Result.m_Rows[3][2] = -1.0f;
    Result.m_Rows[3][3] = 0.0f;

    return Result;
}

} // namespace tp::K_MATH

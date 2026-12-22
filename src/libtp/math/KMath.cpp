#include "libtp/math/KMath.h"

#include <cmath>

namespace tp::K_MATH
{

static constexpr float kSmallestDeterminant = 0.0000001f; // 0x140341E60
static constexpr float kNearlyEqualCosine = 0.99999f;       // 0x14010ABD0: above it a straight line is good enough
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

float DotProduct(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

float GetLength(const CVector& Vector) noexcept
{
    return std::sqrt(DotProduct(Vector, Vector));
}

CVector GetDirection(const CVector& Vector) noexcept
{
    const float Length = GetLength(Vector);

    return Length > 0.0f ? Vector * (1.0f / Length) : Vector;
}

static CVector Cross(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

CMatrix operator*(const CMatrix& Left, const CMatrix& Right) noexcept
{
    const float(&L)[kRows][kRows] = Left.m_Rows;
    const float(&R)[kRows][kRows] = Right.m_Rows;
    CMatrix Result;

    // Added up in retail's order. What swings is worked out from its own last step, so the last bits do not stay the last ones.
    for (int Row = 0; Row < kRows; ++Row)
    {
        for (int Column = 0; Column < kRows; ++Column)
        {
            Result.m_Rows[Row][Column] = (L[Row][0] * R[0][Column] + L[Row][2] * R[2][Column]) +
                                         (L[Row][1] * R[1][Column] + L[Row][3] * R[3][Column]);
        }
    }

    return Result;
}

CQuaternion operator*(const CQuaternion& Left, const CQuaternion& Right) noexcept
{
    return { Left.m_W * Right.m_X + Left.m_X * Right.m_W + Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y,
             Left.m_W * Right.m_Y - Left.m_X * Right.m_Z + Left.m_Y * Right.m_W + Left.m_Z * Right.m_X,
             Left.m_W * Right.m_Z + Left.m_X * Right.m_Y - Left.m_Y * Right.m_X + Left.m_Z * Right.m_W,
             Left.m_W * Right.m_W - Left.m_X * Right.m_X - Left.m_Y * Right.m_Y - Left.m_Z * Right.m_Z };
}

CVector Lerp(const CVector& From, const CVector& To, float Passed) noexcept
{
    return From + (To - From) * Passed;
}

CVector Rotate(const CQuaternion& Rotation, const CVector& Vector) noexcept
{
    const CVector Axis = { Rotation.m_X, Rotation.m_Y, Rotation.m_Z };
    const CVector Twice = Cross(Axis, Vector) * 2.0f;

    return Vector + Twice * Rotation.m_W + Cross(Axis, Twice);
}

CVector Transform(const CMatrix& Matrix, const CVector& Point) noexcept
{
    return Matrix.GetColumn(0) * Point.m_X + Matrix.GetColumn(1) * Point.m_Y + Matrix.GetColumn(2) * Point.m_Z +
           Matrix.GetColumn(kTranslationColumn);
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

CMatrix MakeTransform(const CVector& Position, const CQuaternion& Rotation, const CVector& Scale) noexcept
{
    return ScaleAxes(MakeTransform(Position, Rotation, 1.0f), Scale);
}

CMatrix ScaleAxes(const CMatrix& Matrix, const CVector& Scale) noexcept
{
    CMatrix Result = Matrix;
    Result.SetColumn(0, Matrix.GetColumn(0) * Scale.m_X);
    Result.SetColumn(1, Matrix.GetColumn(1) * Scale.m_Y);
    Result.SetColumn(2, Matrix.GetColumn(2) * Scale.m_Z);

    return Result;
}

CVector GetScale(const CMatrix& Matrix) noexcept
{
    return { GetLength(Matrix.GetColumn(0)), GetLength(Matrix.GetColumn(1)), GetLength(Matrix.GetColumn(2)) };
}

CMatrix RemoveScale(const CMatrix& Matrix) noexcept
{
    CMatrix Result;
    Result.SetColumn(kTranslationColumn, Matrix.GetColumn(kTranslationColumn));

    const CVector Scale = GetScale(Matrix);

    if (Scale.m_X == 0.0f || Scale.m_Y == 0.0f || Scale.m_Z == 0.0f)
    {
        return Result;
    }

    const CVector Z = Matrix.GetColumn(2) * (1.0f / Scale.m_Z);
    const CVector Side = Cross(Matrix.GetColumn(1), Matrix.GetColumn(2));
    const CVector X = Side * (1.0f / GetLength(Side));

    Result.SetColumn(0, X);
    Result.SetColumn(1, Cross(Z, X));
    Result.SetColumn(2, Z);

    return Result;
}

CQuaternion GetRotation(const CMatrix& Matrix) noexcept
{
    const float(&M)[kRows][kRows] = Matrix.m_Rows;
    const float Trace = M[0][0] + M[1][1] + M[2][2];

    if (Trace >= 0.0f)
    {
        const float Factor = 0.5f / sqrtf(1.0f + Trace);

        return { (M[2][1] - M[1][2]) * Factor, (M[0][2] - M[2][0]) * Factor, (M[1][0] - M[0][1]) * Factor, (1.0f + Trace) * Factor };
    }

    // The largest part is worked out from the diagonal, so that nothing is divided by a small number.
    int Largest = M[1][1] > M[0][0] ? 1 : 0;
    Largest = M[2][2] > M[Largest][Largest] ? 2 : Largest;

    const int Second = (Largest + 1) % kAxes;
    const int Third = (Largest + 2) % kAxes;
    const float Sum = 1.0f + M[Largest][Largest] - M[Second][Second] - M[Third][Third];
    const float Factor = 0.5f / sqrtf(Sum);

    float Parts[kAxes];
    Parts[Largest] = Sum * Factor;
    Parts[Second] = (M[Second][Largest] + M[Largest][Second]) * Factor;
    Parts[Third] = (M[Third][Largest] + M[Largest][Third]) * Factor;

    return { Parts[0], Parts[1], Parts[2], (M[Third][Second] - M[Second][Third]) * Factor };
}

CQuaternion MakeRotation(const CVector& Angles) noexcept
{
    const float SineX = sinf(Angles.m_X / 2.0f);
    const float SineY = sinf(Angles.m_Y / 2.0f);
    const float SineZ = sinf(Angles.m_Z / 2.0f);
    const float CosineX = cosf(Angles.m_X / 2.0f);
    const float CosineY = cosf(Angles.m_Y / 2.0f);
    const float CosineZ = cosf(Angles.m_Z / 2.0f);

    return { SineX * CosineY * CosineZ - CosineX * SineY * SineZ, CosineX * SineY * CosineZ + SineX * CosineY * SineZ,
             CosineX * CosineY * SineZ - SineX * SineY * CosineZ, CosineX * CosineY * CosineZ + SineX * SineY * SineZ };
}

CQuaternion MakeRotationYxz(const CVector& Angles) noexcept
{
    const CQuaternion AboutX = { sinf(Angles.m_X / 2.0f), 0.0f, 0.0f, cosf(Angles.m_X / 2.0f) };
    const CQuaternion AboutY = { 0.0f, sinf(Angles.m_Y / 2.0f), 0.0f, cosf(Angles.m_Y / 2.0f) };
    const CQuaternion AboutZ = { 0.0f, 0.0f, sinf(Angles.m_Z / 2.0f), cosf(Angles.m_Z / 2.0f) };

    return AboutZ * AboutX * AboutY;
}

float Dot(const CQuaternion& Left, const CQuaternion& Right) noexcept
{
    // Added up in retail's order (0x140401E10). For two rotations just half a turn apart the last bit says which way round is the shorter.
    return (Left.m_X * Right.m_X + Left.m_Z * Right.m_Z) + (Left.m_Y * Right.m_Y + Left.m_W * Right.m_W);
}

static CQuaternion Normalize(const CQuaternion& Rotation) noexcept
{
    const float Factor = 1.0f / sqrtf(Dot(Rotation, Rotation));

    return { Rotation.m_X * Factor, Rotation.m_Y * Factor, Rotation.m_Z * Factor, Rotation.m_W * Factor };
}

CQuaternion Slerp(const CQuaternion& From, const CQuaternion& To, float Passed) noexcept
{
    const float Product = Dot(From, To);
    const float Cosine = fabsf(Product);
    float FromShare = 1.0f - Passed;
    float ToShare = Passed;

    if (Cosine <= kNearlyEqualCosine)
    {
        const float Angle = acosf(Cosine);
        const float InverseSine = 1.0f / sqrtf(1.0f - Cosine * Cosine);
        FromShare = sinf(FromShare * Angle) * InverseSine;
        ToShare = sinf(ToShare * Angle) * InverseSine;
    }

    FromShare = Product < 0.0f ? -FromShare : FromShare;

    return Normalize({ From.m_X * FromShare + To.m_X * ToShare, From.m_Y * FromShare + To.m_Y * ToShare,
                       From.m_Z * FromShare + To.m_Z * ToShare, From.m_W * FromShare + To.m_W * ToShare });
}

CQuaternion Nlerp(const CQuaternion& From, const CQuaternion& To, float Passed) noexcept
{
    const float Sign = Dot(From, To) < 0.0f ? -1.0f : 1.0f;

    return Normalize({ From.m_X + (To.m_X * Sign - From.m_X) * Passed, From.m_Y + (To.m_Y * Sign - From.m_Y) * Passed,
                       From.m_Z + (To.m_Z * Sign - From.m_Z) * Passed, From.m_W + (To.m_W * Sign - From.m_W) * Passed });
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
    const float Determinant = DotProduct(X, Cross(Y, Z));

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
        Result.m_Rows[Row][kTranslationColumn] = -DotProduct(Scaled, Position);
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

CMatrix InverseProjection(const CMatrix& Projection) noexcept
{
    CMatrix Result;
    Result.m_Rows[0][0] = 1.0f / Projection.m_Rows[0][0];
    Result.m_Rows[1][1] = 1.0f / Projection.m_Rows[1][1];
    Result.m_Rows[2][2] = 0.0f;
    Result.m_Rows[2][3] = -1.0f;
    Result.m_Rows[3][2] = 1.0f / Projection.m_Rows[2][3];
    Result.m_Rows[3][3] = Projection.m_Rows[2][2] / Projection.m_Rows[2][3];

    return Result;
}

} // namespace tp::K_MATH

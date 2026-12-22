#include "libtp/effect_lib/EffectMath.h"

#include <cmath>
#include <numbers>

namespace tp::effect_lib
{

static constexpr int kAxes = 3;
static constexpr int kRows = 4;
static constexpr int kTranslation = K_MATH::kTranslationColumn;
static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kTwoPi = 2.0f * kPi;
static constexpr float kTurnsPerRadian = 0.15915494f; // 0x140D4F054, 1 / (2 pi)

bool IsNotZero(const Vector4& Value) noexcept
{
    return Value.m_X * Value.m_X > 0.0f || Value.m_Y * Value.m_Y > 0.0f || Value.m_Z * Value.m_Z > 0.0f;
}

float GetLength(const Vector4& Value) noexcept
{
    return sqrtf((Value.m_X * Value.m_X + Value.m_Y * Value.m_Y) + Value.m_Z * Value.m_Z);
}

Vector4 Normalize(const Vector4& Value) noexcept
{
    if (!IsNotZero(Value))
    {
        return Value;
    }

    const float Factor = 1.0f / GetLength(Value);

    return { Value.m_X * Factor, Value.m_Y * Factor, Value.m_Z * Factor, 0.0f };
}

float WrapAngle(float Angle) noexcept
{
    const float Rest = fmodf(Angle, kTwoPi);

    if (Rest > kPi)
    {
        return Rest - kTwoPi;
    }

    return -kPi > Rest ? Rest + kTwoPi : Rest;
}

CMatrix Multiply(const CMatrix& Left, const CMatrix& Right) noexcept
{
    CMatrix Result;

    for (int Row = 0; Row < kRows; ++Row)
    {
        const float* const Factors = Left.m_Rows[Row];

        for (int Column = 0; Column < kRows; ++Column)
        {
            Result.m_Rows[Row][Column] = (Factors[2] * Right.m_Rows[2][Column] + Factors[0] * Right.m_Rows[0][Column]) +
                                         (Factors[3] * Right.m_Rows[3][Column] + Factors[1] * Right.m_Rows[1][Column]);
        }
    }

    return Result;
}

/** @brief The whole turns are taken off, by a product and not by fmodf. */
static float TakeOffTurns(float Angle) noexcept
{
    const float Turns = static_cast<float>(static_cast<int>((copysignf(kPi, Angle) + Angle) * kTurnsPerRadian));

    return Angle - Turns * kTwoPi;
}

CMatrix MakeTurnX(float Angle) noexcept
{
    const float Rest = TakeOffTurns(Angle);
    const float Cosine = cosf(Rest);
    const float Sine = sinf(Rest);

    CMatrix Result;
    Result.SetColumn(1, { 0.0f, Cosine, Sine });
    Result.SetColumn(2, { 0.0f, -Sine, Cosine });

    return Result;
}

CMatrix MakeTurnY(float Angle) noexcept
{
    const float Rest = TakeOffTurns(Angle);
    const float Cosine = cosf(Rest);
    const float Sine = sinf(Rest);

    CMatrix Result;
    Result.SetColumn(0, { Cosine, 0.0f, -Sine });
    Result.SetColumn(2, { Sine, 0.0f, Cosine });

    return Result;
}

CMatrix MakeTurnZ(float Angle) noexcept
{
    const float Rest = TakeOffTurns(Angle);
    const float Cosine = cosf(Rest);
    const float Sine = sinf(Rest);

    CMatrix Result;
    Result.SetColumn(0, { Cosine, Sine, 0.0f });
    Result.SetColumn(1, { -Sine, Cosine, 0.0f });

    return Result;
}

CMatrix MakeTurnXY(float AngleX, float AngleY) noexcept
{
    const float SineX = sinf(AngleX);
    const float CosineX = cosf(AngleX);
    const float SineY = sinf(AngleY);
    const float CosineY = cosf(AngleY);

    CMatrix Result;
    Result.SetColumn(0, { CosineY, 0.0f, -SineY });
    Result.SetColumn(1, { SineY * SineX, CosineX, CosineY * SineX });
    Result.SetColumn(2, { SineY * CosineX, -SineX, CosineY * CosineX });

    return Result;
}

CMatrix MakeTurnZXY(const Vector4& Angles) noexcept
{
    const float SineX = Angles.m_X == 0.0f ? 0.0f : sinf(Angles.m_X);
    const float CosineX = Angles.m_X == 0.0f ? 1.0f : cosf(Angles.m_X);
    const float SineY = Angles.m_Y == 0.0f ? 0.0f : sinf(Angles.m_Y);
    const float CosineY = Angles.m_Y == 0.0f ? 1.0f : cosf(Angles.m_Y);
    const float SineZ = Angles.m_Z == 0.0f ? 0.0f : sinf(Angles.m_Z);
    const float CosineZ = Angles.m_Z == 0.0f ? 1.0f : cosf(Angles.m_Z);

    CMatrix Result;
    Result.SetColumn(0, { SineX * SineZ * SineY + CosineY * CosineZ, CosineX * SineZ, SineX * SineZ * CosineY - SineY * CosineZ });
    Result.SetColumn(1, { SineY * SineX * CosineZ - CosineY * SineZ, CosineX * CosineZ, SineX * CosineZ * CosineY + SineY * SineZ });
    Result.SetColumn(2, { SineY * CosineX, -SineX, CosineY * CosineX });

    return Result;
}

CMatrix MakeTurnZXYByProduct(const Vector4& Angles) noexcept
{
    return Multiply(MakeTurnY(Angles.m_Y), Multiply(MakeTurnX(Angles.m_X), MakeTurnZ(Angles.m_Z)));
}

Vector4 TransformPoint(const CMatrix& Matrix, const Vector4& Point) noexcept
{
    const auto GetRow = [&Matrix, &Point](int Row) -> float
    {
        const float* const Factors = Matrix.m_Rows[Row];

        return ((Factors[0] * Point.m_X + Factors[1] * Point.m_Y) + Factors[2] * Point.m_Z) + Factors[kTranslation];
    };

    return { GetRow(0), GetRow(1), GetRow(2), 0.0f };
}

Vector4 TransformDirection(const CMatrix& Matrix, const Vector4& Direction) noexcept
{
    const auto GetRow = [&Matrix, &Direction](int Row) -> float
    {
        const float* const Factors = Matrix.m_Rows[Row];

        return (Factors[0] * Direction.m_X + Factors[1] * Direction.m_Y) + Factors[2] * Direction.m_Z;
    };

    return { GetRow(0), GetRow(1), GetRow(2), 0.0f };
}

Vector4 GetTranslation(const CMatrix& Matrix) noexcept
{
    const float(&Rows)[4][4] = Matrix.m_Rows;

    return { Rows[0][kTranslation], Rows[1][kTranslation], Rows[2][kTranslation], Rows[3][kTranslation] };
}

void SetTranslation(CMatrix& Matrix, const Vector4& Place) noexcept
{
    Matrix.m_Rows[0][kTranslation] = Place.m_X;
    Matrix.m_Rows[1][kTranslation] = Place.m_Y;
    Matrix.m_Rows[2][kTranslation] = Place.m_Z;
    Matrix.m_Rows[3][kTranslation] = 1.0f;
}

static void SetColumn(CMatrix& Matrix, int Column, const Vector4& Value) noexcept
{
    Matrix.SetColumn(Column, { Value.m_X, Value.m_Y, Value.m_Z });
}

Vector4 Cross(const Vector4& Left, const Vector4& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X, 0.0f };
}

CMatrix LookAlong(const Vector4& Direction, const Vector4& Up) noexcept
{
    const Vector4 Z = Normalize(Direction);
    const Vector4 Side = Cross(Normalize(Up), Z);
    const Vector4 X = IsNotZero(Side) ? Normalize(Side) : Vector4{ 1.0f, 0.0f, 0.0f, 0.0f };

    CMatrix Result;
    SetColumn(Result, 0, X);
    SetColumn(Result, 1, Cross(Z, X));
    SetColumn(Result, 2, Z);

    return Result;
}

CMatrix LookAlong(const Vector4& Direction) noexcept
{
    const bool bUpright = Direction.m_X == 0.0f && Direction.m_Z == 0.0f;

    CMatrix Result;
    SetColumn(Result, 1, bUpright ? Vector4{ 1.0f, 0.0f, 0.0f, 0.0f } : Vector4{ 0.0f, 1.0f, 0.0f, 0.0f });
    SetColumn(Result, 2, Direction);

    return RemoveScale(Result);
}

CMatrix MakeScale(const Vector4& Scale) noexcept
{
    CMatrix Result;
    Result.m_Rows[0][0] = Scale.m_X;
    Result.m_Rows[1][1] = Scale.m_Y;
    Result.m_Rows[2][2] = Scale.m_Z;

    return Result;
}

CMatrix TransposeRotation(const CMatrix& Matrix) noexcept
{
    CMatrix Result;

    for (int Row = 0; Row < kAxes; ++Row)
    {
        for (int Column = 0; Column < kAxes; ++Column)
        {
            Result.m_Rows[Row][Column] = Matrix.m_Rows[Column][Row];
        }
    }

    return Result;
}

} // namespace tp::effect_lib

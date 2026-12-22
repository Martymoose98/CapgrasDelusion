#pragma once

#include "libtp/eft/EfdRecords.h"
#include "libtp/math/KMath.h"

/**
 * @brief What the effects calculate with. K_MATH::CVector has four numbers in retail, and the effects use the fourth here and there, so
 * they have a type of their own until ours grows. Each function adds and multiplies in the order of the retail function that it names:
 * a particle's way is a long sum, and the check against retail (docs/formats/effects.md) compares the last bits.
 */
namespace tp::effect_lib
{

using K_MATH::CMatrix;
using K_MATH::RemoveScale;

struct Vector4
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
    float m_Z = 0.0f;
    float m_W = 0.0f;
};

inline Vector4 ToVector(const eft::Float4& Value) noexcept
{
    return { Value.m_X, Value.m_Y, Value.m_Z, Value.m_W };
}

inline Vector4 operator+(const Vector4& Left, const Vector4& Right) noexcept
{
    return { Left.m_X + Right.m_X, Left.m_Y + Right.m_Y, Left.m_Z + Right.m_Z, Left.m_W + Right.m_W };
}

inline Vector4 operator-(const Vector4& Left, const Vector4& Right) noexcept
{
    return { Left.m_X - Right.m_X, Left.m_Y - Right.m_Y, Left.m_Z - Right.m_Z, Left.m_W - Right.m_W };
}

inline Vector4 operator*(const Vector4& Left, const Vector4& Right) noexcept
{
    return { Left.m_X * Right.m_X, Left.m_Y * Right.m_Y, Left.m_Z * Right.m_Z, Left.m_W * Right.m_W };
}

inline Vector4 operator*(const Vector4& Left, float Factor) noexcept
{
    return { Left.m_X * Factor, Left.m_Y * Factor, Left.m_Z * Factor, Left.m_W * Factor };
}

/** @brief Whether the square of x, y or z is more than nothing. Inlined everywhere (read). */
bool IsNotZero(const Vector4& Value) noexcept;

/** @brief Of x, y and z, with the root that the vector unit takes. */
float GetLength(const Vector4& Value) noexcept;

/** @brief Left cross Right. */
Vector4 Cross(const Vector4& Left, const Vector4& Right) noexcept;

/** @brief Length 1, or the same if it has none. 0x140044740 (read). */
Vector4 Normalize(const Vector4& Value) noexcept;

/** @brief Brought into -pi to pi. Inlined in 0x1408D48E0 (read). */
float WrapAngle(float Angle) noexcept;

/** @brief Left * Right, for column vectors. 0x1400E5B70 (read). */
CMatrix Multiply(const CMatrix& Left, const CMatrix& Right) noexcept;

/** @brief The angle is brought near 0 first. 0x1400E6B30, 0x1400E6C00 and 0x1403494B0 (read). */
CMatrix MakeTurnX(float Angle) noexcept;
CMatrix MakeTurnY(float Angle) noexcept;
CMatrix MakeTurnZ(float Angle) noexcept;

/** @brief About x, then about y. 0x140800DF0 (read). */
CMatrix MakeTurnXY(float AngleX, float AngleY) noexcept;

/** @brief About z, then x, then y. 0x140801030 (read), which writes the product out. */
CMatrix MakeTurnZXY(const Vector4& Angles) noexcept;

/** @brief The same, by three matrices. 0x14040F5C0 (read). */
CMatrix MakeTurnZXYByProduct(const Vector4& Angles) noexcept;

/** @brief 0x14010AB40 (read). The fourth number of the answer is 0. */
Vector4 TransformPoint(const CMatrix& Matrix, const Vector4& Point) noexcept;

/** @brief Without the translation. 0x140119C00 (read). */
Vector4 TransformDirection(const CMatrix& Matrix, const Vector4& Direction) noexcept;

Vector4 GetTranslation(const CMatrix& Matrix) noexcept;

/** @brief The rest stays. 0x140104590 (read). */
void SetTranslation(CMatrix& Matrix, const Vector4& Place) noexcept;

/** @brief z along Direction, y near Up. 0x1400DFFC0 (read). */
CMatrix LookAlong(const Vector4& Direction, const Vector4& Up) noexcept;

/** @brief z along Direction, y near the world's, or near its x if that is the direction. Inlined three times in 0x1408D27D0 (read). */
CMatrix LookAlong(const Vector4& Direction) noexcept;

/** @brief Diagonal, the fourth 1. Inlined in 0x1408193A0 (read). */
CMatrix MakeScale(const Vector4& Scale) noexcept;

/**
 * @brief The inverse of the matrix's rotation, for directions: the rows become columns, then RemoveScale. Inlined in 0x1408193A0 and
 * 0x1408D1FC0 (read), of which only the first removes the scale.
 */
CMatrix TransposeRotation(const CMatrix& Matrix) noexcept;

} // namespace tp::effect_lib

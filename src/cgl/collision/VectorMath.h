#pragma once

#include <cfloat>
#include <cmath>

#include "libtp/math/KMath.h"

/**
 * @brief The sums that the collision is made of. A hit can hang on the last bit of a float, so everything here adds up in the order of the
 * game's own code; tp::K_MATH has some of the same functions in an order of its own. The names are ours: retail has all of it inlined.
 */
namespace cgl::collision
{

using tp::K_MATH::CMatrix;
using tp::K_MATH::CQuaternion;
using tp::K_MATH::CVector;

static constexpr CVector kAxisX = { 1.0f, 0.0f, 0.0f }; // 0x14130D938
static constexpr CVector kAxisY = { 0.0f, 1.0f, 0.0f }; // 0x14130D948
static constexpr CVector kAxisZ = { 0.0f, 0.0f, 1.0f }; // 0x14130D958

inline float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

inline CVector Cross(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

inline float LengthSquared(const CVector& Vector) noexcept { return Dot(Vector, Vector); }

/** @brief The larger one, found by a subtraction as on the consoles. */
inline float Larger(float Left, float Right) noexcept { return Left - Right >= 0.0f ? Left : Right; }

/** @brief The smaller one, found by a subtraction. */
inline float Smaller(float Left, float Right) noexcept { return Left - Right >= 0.0f ? Right : Left; }

inline float Clamp(float Value, float Low, float High) noexcept { return Smaller(Larger(Value, Low), High); }

inline CVector Larger(const CVector& Left, const CVector& Right) noexcept
{
    return { Larger(Left.m_X, Right.m_X), Larger(Left.m_Y, Right.m_Y), Larger(Left.m_Z, Right.m_Z) };
}

inline CVector Smaller(const CVector& Left, const CVector& Right) noexcept
{
    return { Smaller(Left.m_X, Right.m_X), Smaller(Left.m_Y, Right.m_Y), Smaller(Left.m_Z, Right.m_Z) };
}

inline CVector Absolute(const CVector& Vector) noexcept { return { fabsf(Vector.m_X), fabsf(Vector.m_Y), fabsf(Vector.m_Z) }; }

/** @brief A direction and what its length was. One without a length becomes the x axis and keeps the length 0. */
struct Direction
{
    CVector m_Unit;
    float m_Length;
};

inline Direction MakeDirection(const CVector& Vector) noexcept
{
    const float Squared = LengthSquared(Vector);

    if (0.0f >= Squared)
    {
        return { kAxisX, 0.0f };
    }

    const float Factor = 1.0f / sqrtf(Squared);

    return { Vector * Factor, Factor * Squared };
}

/** @brief Vector turned by Rotation. 0x14003FDF0 (read). */
inline CVector Turn(const CQuaternion& Rotation, const CVector& Vector) noexcept
{
    const float X = Vector.m_X * Rotation.m_W - Vector.m_Y * Rotation.m_Z + Vector.m_Z * Rotation.m_Y;
    const float Y = Vector.m_Y * Rotation.m_W + Vector.m_X * Rotation.m_Z - Vector.m_Z * Rotation.m_X;
    const float Z = Vector.m_Y * Rotation.m_X - Vector.m_X * Rotation.m_Y + Vector.m_Z * Rotation.m_W;
    const float W = Vector.m_Y * Rotation.m_Y + Vector.m_X * Rotation.m_X + Vector.m_Z * Rotation.m_Z;

    return { X * Rotation.m_W - Y * Rotation.m_Z + Z * Rotation.m_Y + W * Rotation.m_X,
             Y * Rotation.m_W + X * Rotation.m_Z - Z * Rotation.m_X + W * Rotation.m_Y,
             Y * Rotation.m_X - X * Rotation.m_Y + Z * Rotation.m_W + W * Rotation.m_Z };
}

/** @brief The turn back. Inlined in 0x1400ABF50 (read); a rotation of nothing gives none. */
CQuaternion Invert(const CQuaternion& Rotation) noexcept;

/** @brief The turn of Right, then that of Left. 0x14003FF70 (read). */
CQuaternion Multiply(const CQuaternion& Left, const CQuaternion& Right) noexcept;

/** @brief A matrix of 3 x 3, row after row. */
struct Matrix3
{
    float m_Rows[3][3];
};

/** @brief The rotation of a matrix without scaling. 0x1400431B0 (read). */
CQuaternion MakeQuaternion(const Matrix3& Matrix) noexcept;

/** @brief 0x140043330 (read). */
Matrix3 MakeMatrix(const CQuaternion& Rotation) noexcept;

inline CVector TransformPoint(const CMatrix& Matrix, const CVector& Point) noexcept
{
    const auto& Rows = Matrix.m_Rows;

    return { Rows[0][0] * Point.m_X + Rows[0][1] * Point.m_Y + Rows[0][2] * Point.m_Z + Rows[0][3],
             Rows[1][0] * Point.m_X + Rows[1][1] * Point.m_Y + Rows[1][2] * Point.m_Z + Rows[1][3],
             Rows[2][0] * Point.m_X + Rows[2][1] * Point.m_Y + Rows[2][2] * Point.m_Z + Rows[2][3] };
}

inline CVector TransformDirection(const CMatrix& Matrix, const CVector& Vector) noexcept
{
    const auto& Rows = Matrix.m_Rows;

    return { Rows[0][0] * Vector.m_X + Rows[0][1] * Vector.m_Y + Rows[0][2] * Vector.m_Z,
             Rows[1][0] * Vector.m_X + Rows[1][1] * Vector.m_Y + Rows[1][2] * Vector.m_Z,
             Rows[2][0] * Vector.m_X + Rows[2][1] * Vector.m_Y + Rows[2][2] * Vector.m_Z };
}

/** @brief The inverse of any matrix that has one. 0x140094850 (read); it does not look whether there is one. */
CMatrix Invert(const CMatrix& Matrix) noexcept;

} // namespace cgl::collision

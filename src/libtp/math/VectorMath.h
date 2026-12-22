#pragma once

#include <cmath>

#include "libtp/math/KMath.h"

/**
 * @brief Small sums over vectors, for code where the last bit of a float decides what a thing does next: everything is added up in the
 * order of the game's own code. A header of its own, since cgl/collision/VectorMath.h has functions of the same names. The names are ours.
 */
namespace tp::K_MATH
{

inline float Dot(const CVector& Left, const CVector& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

inline CVector Cross(const CVector& Left, const CVector& Right) noexcept
{
    return { Left.m_Y * Right.m_Z - Left.m_Z * Right.m_Y, Left.m_Z * Right.m_X - Left.m_X * Right.m_Z,
             Left.m_X * Right.m_Y - Left.m_Y * Right.m_X };
}

inline float GetLength(const CVector& Vector) noexcept { return sqrtf(Dot(Vector, Vector)); }

inline CVector Negate(const CVector& Vector) noexcept { return { 0.0f - Vector.m_X, 0.0f - Vector.m_Y, 0.0f - Vector.m_Z }; }

/** @brief Whether it points anywhere: one whose squares are all 0 does not. Inlined all over the game (read). */
inline bool HasLength(const CVector& Vector) noexcept
{
    return Vector.m_X * Vector.m_X > 0.0f || Vector.m_Y * Vector.m_Y > 0.0f || Vector.m_Z * Vector.m_Z > 0.0f;
}

/** @brief Brought to length 1; one without a length stays as it is. 0x140044740 (read). */
inline CVector Normalize(const CVector& Vector) noexcept { return HasLength(Vector) ? Vector * (1.0f / GetLength(Vector)) : Vector; }

/** @brief Whether every number in it is one. */
inline bool IsFinite(const CVector& Vector) noexcept { return isfinite(Vector.m_X) && isfinite(Vector.m_Y) && isfinite(Vector.m_Z); }

} // namespace tp::K_MATH

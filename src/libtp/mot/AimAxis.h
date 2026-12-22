#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"

namespace tp::mot
{

/** @brief One of a matrix's axes by its number: 1 to 3, or -1 to -3 for the opposite direction; 0 stands for 1. */
K_MATH::CVector GetAxis(const K_MATH::CMatrix& Matrix, int32_t Axis) noexcept;

/** @brief Turns a matrix on the shortest way so that one of its axes points at a place. 0x1408416B0 with 0x140841900 (read). */
void AimAxisAt(K_MATH::CMatrix& Matrix, const K_MATH::CVector& Target, int32_t Axis) noexcept;

/**
 * @brief The same, and the axis after the next one is brought to Up, but for a share of the way that it already points elsewhere.
 * 0x1408417C0 with 0x140841DA0 (read).
 */
void AimAxisAtWithUp(K_MATH::CMatrix& Matrix, const K_MATH::CVector& Target, const K_MATH::CVector& Up, float UpShare,
                     int32_t Axis) noexcept;

/** @brief Between two matrices without sizes: the turn at an even speed, the place on a straight line. 0x140102F30 (read). */
K_MATH::CMatrix BlendMatrices(const K_MATH::CMatrix& From, const K_MATH::CMatrix& To, float Passed) noexcept;

} // namespace tp::mot

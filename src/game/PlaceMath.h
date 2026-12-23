#pragma once

#include "libtp/math/KMath.h"

/** @brief A matrix that looks along a direction from a place. 0x1400DFFC0 (read). */
tp::K_MATH::CMatrix LookAlong(const tp::K_MATH::CVector& Direction, const tp::K_MATH::CVector& Up,
                              const tp::K_MATH::CVector& Place) noexcept;

/** @brief Stands on a wall or a floor, y along its normal. 0x140127000 (read), and inlined in 0x1406B7820 and 0x1401920A0. */
tp::K_MATH::CMatrix StandAt(const tp::K_MATH::CVector& Normal, const tp::K_MATH::CVector& Place) noexcept;

/**
 * @brief The angles of a matrix that turns about y first, then about x, then about z, in radians: how far down, how far to the left, and
 * how far it leans. 0x1400E67E0 (read).
 */
tp::K_MATH::CVector GetAnglesYxz(const tp::K_MATH::CMatrix& Matrix) noexcept;

/** @brief And the matrix that has them, at a place. 0x1400E5720 (read). */
tp::K_MATH::CMatrix MakePlaceYxz(const tp::K_MATH::CVector& Position, const tp::K_MATH::CVector& Angles) noexcept;

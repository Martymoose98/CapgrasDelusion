#pragma once

#include "libtp/math/KMath.h"

/** @brief A matrix that looks along a direction from a place. 0x1400DFFC0 (read). */
tp::K_MATH::CMatrix LookAlong(const tp::K_MATH::CVector& Direction, const tp::K_MATH::CVector& Up,
                              const tp::K_MATH::CVector& Place) noexcept;

/** @brief Stands on a wall or a floor, y along its normal. 0x140127000 (read), and inlined in 0x1406B7820 and 0x1401920A0. */
tp::K_MATH::CMatrix StandAt(const tp::K_MATH::CVector& Normal, const tp::K_MATH::CVector& Place) noexcept;

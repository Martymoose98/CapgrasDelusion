#pragma once

#include "game/PlayerSpec.h"
#include "libtp/math/KMath.h"

namespace snow
{

/** @brief A turn about x first, then about y, then about z. 0x1400E1F30 (read). */
tp::K_MATH::CMatrix MakeTurnXyz(const tp::K_MATH::CVector& Angles) noexcept;

/** @brief Where a part of the player is, from the place of its bone. The end of 0x1406BB070 (read). */
tp::K_MATH::CMatrix GetPlaceOfPart(const tp::K_MATH::CMatrix& Bone, const PlayerPart& Part) noexcept;

/** @brief From one place to another: each angle the shorter way round, and in a straight line. The end of 0x1406BBF20 (read). */
tp::K_MATH::CMatrix BlendPlaces(const tp::K_MATH::CMatrix& From, const tp::K_MATH::CMatrix& To, float Share) noexcept;

} // namespace snow

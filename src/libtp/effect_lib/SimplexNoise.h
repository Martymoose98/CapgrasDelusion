#pragma once

#include "libtp/effect_lib/EffectMath.h"

namespace tp::effect_lib
{

/** @brief Simplex noise in four dimensions, about -1 to 1. 0x140908C30 (read): Ken Perlin's method as Stefan Gustavson wrote it down. */
float GetSimplexNoise(float X, float Y, float Z, float W) noexcept;

/** @brief Three of them, a little apart in time: the push of the turbulence. 0x140908AF0 (read). */
Vector4 GetTurbulence(const Vector4& Place, float Time, float Scale) noexcept;

} // namespace tp::effect_lib

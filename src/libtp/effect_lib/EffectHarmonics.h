#pragma once

#include <array>

#include "libtp/effect_lib/EffectMath.h"

namespace tp::effect_lib
{

/**
 * @brief Light from all sides as the first nine functions on a sphere, a colour for each: what lit particles are shown in. Retail keeps
 * three of these together (the light, what else is added, and the sum), 144 bytes each.
 */
struct EffectHarmonics
{
    static constexpr size_t kCount = 9;

    std::array<Vector4, kCount> m_Terms;

    /** @brief A light from one side, spread by the cosine. 0x14084C520 (read). @param ToLight the way to it, of length 1. */
    static EffectHarmonics MakeDirectional(const Vector4& ToLight, const Vector4& Color) noexcept;

    /** @brief The same colour from everywhere. 0x14084C4A0 (read). */
    static EffectHarmonics MakeConstant(const Vector4& Color) noexcept;

    /** @brief 0x14084C010. */
    void Add(const EffectHarmonics& Other) noexcept;
};

/** @brief How the shaders take it: cbChangesEveryEffect and cbShadowShLightHandle, by the names in the shaders (read). */
struct EffectHarmonicConstants
{
    float m_A[3][4]; // cAr, cAg, cAb: the first four functions of red, green and blue
    float m_B[3][4]; // cBr, cBg, cBb: the next four
    float m_C[4];    // the last of all three
    float m_Unread[2][4];

    /** @brief 0x14084C260 in 0x1408336F0 (read). @param Exposure what the light is multiplied by for the picture. */
    static EffectHarmonicConstants Make(const EffectHarmonics& Light, float Exposure) noexcept;
};

static_assert(sizeof(EffectHarmonicConstants) == 144);

/** @brief The light of the scene for all lit particles; only the sun throws a shadow on them. 0x1403F70E0 (read). */
struct EffectLighting
{
    Vector4 m_SunWay = { 0.0f, -1.0f, 0.0f, 0.0f }; // the way its light goes
    Vector4 m_SunColor;
    EffectHarmonics m_Ambient;
};

} // namespace tp::effect_lib

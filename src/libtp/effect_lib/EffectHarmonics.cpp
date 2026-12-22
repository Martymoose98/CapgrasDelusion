#include "libtp/effect_lib/EffectHarmonics.h"

#include <algorithm>
#include <iterator>
#include <numbers>

namespace tp::effect_lib
{

// The functions' own factors, as 0x14084C520 has them.
static constexpr float kY0 = 0.28209478f;  // half the root of 1 / pi
static constexpr float kY1 = 0.48860252f;  // half the root of 3 / pi
static constexpr float kY2 = 1.0925485f;   // half the root of 15 / pi
static constexpr float kY20 = 0.31539157f; // a quarter of the root of 5 / pi
static constexpr float kY22 = 0.54627424f; // a quarter of the root of 15 / pi

static Vector4 Splat(float Value) noexcept
{
    return { Value, Value, Value, Value };
}

EffectHarmonics EffectHarmonics::MakeDirectional(const Vector4& ToLight, const Vector4& Color) noexcept
{
    static constexpr float kSpread = 16.0f * std::numbers::pi_v<float> / 17.0f; // 0x140CE9580: 1 for what faces the light

    const float X = -ToLight.m_X;
    const float Y = -ToLight.m_Y;
    const float Z = -ToLight.m_Z;

    EffectHarmonics Result;
    Result.m_Terms = { Splat(kY0),
                       Splat(Y * -kY1),
                       Splat(Z * kY1),
                       Splat(X * -kY1),
                       Splat(Y * X * kY2),
                       Splat(Z * Y * -kY2),
                       Splat((Z * 3.0f * Z - 1.0f) * kY20),
                       Splat(Z * X * -kY2),
                       Splat((X * X - Y * Y) * kY22) };

    for (Vector4& Term : Result.m_Terms)
    {
        Term = Term * kSpread * Color;
    }

    return Result;
}

EffectHarmonics EffectHarmonics::MakeConstant(const Vector4& Color) noexcept
{
    static constexpr float kSpread = 3.5449077f; // 0x140CE9590, twice the root of pi

    EffectHarmonics Result;
    Result.m_Terms[0] = Color * kSpread;

    return Result;
}

void EffectHarmonics::Add(const EffectHarmonics& Other) noexcept
{
    std::transform(m_Terms.begin(), m_Terms.end(), Other.m_Terms.begin(), m_Terms.begin(),
                   [](const Vector4& Left, const Vector4& Right) { return Left + Right; });
}

EffectHarmonicConstants EffectHarmonicConstants::Make(const EffectHarmonics& Light, float Exposure) noexcept
{
    // Each function's factor, times what the cosine leaves of it: 1, 2/3 and 1/4.
    static constexpr float kA1 = 0.32573497f;
    static constexpr float kB = 0.27313709f;
    static constexpr float kA20 = 0.078847893f;
    static constexpr float kB20 = 0.23654369f;
    static constexpr float kC = 0.13656855f;

    const auto GetTerms = [&Light, Exposure](float Vector4::*Channel)
    {
        std::array<float, EffectHarmonics::kCount> Terms;
        std::transform(Light.m_Terms.begin(), Light.m_Terms.end(), Terms.begin(),
                       [Channel, Exposure](const Vector4& Term) { return Term.*Channel * Exposure; });

        return Terms;
    };

    static constexpr float Vector4::*kChannels[] = { &Vector4::m_X, &Vector4::m_Y, &Vector4::m_Z };
    EffectHarmonicConstants Result = {};

    for (size_t Channel = 0; Channel < std::size(kChannels); ++Channel)
    {
        const auto Terms = GetTerms(kChannels[Channel]);

        const float A[] = { Terms[3] * -kA1, Terms[1] * -kA1, Terms[2] * kA1, Terms[0] * kY0 - Terms[6] * kA20 };
        const float B[] = { Terms[4] * kB, Terms[5] * -kB, Terms[6] * kB20, Terms[7] * -kB };
        std::copy(std::begin(A), std::end(A), Result.m_A[Channel]);
        std::copy(std::begin(B), std::end(B), Result.m_B[Channel]);
        Result.m_C[Channel] = Terms[8] * kC;
    }

    Result.m_C[3] = 1.0f;

    return Result;
}

} // namespace tp::effect_lib

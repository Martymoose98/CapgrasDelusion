#pragma once

#include <bit>
#include <cstdint>

/**
 * @file
 * Wwise's quick powers and logarithms, which its effects use for every sample. The bits of a float, taken as a whole number, are nearly a
 * logarithm of it; a short polynomial puts right what lies between two powers of two. Powers are up to 0.23 % off, decibels up to 0.016
 * (measured). As they shape the sound, ours are the same as retail's and not the exact functions. Retail has them inlined everywhere; read
 * in 0x140A6FA90 and 0x140A739B0.
 */

static constexpr uint32_t kAkFloatMantissaBits = 23;
static constexpr uint32_t kAkFloatMantissaMask = (1u << kAkFloatMantissaBits) - 1;
static constexpr uint32_t kAkFloatExponentMask = 0xFF;
static constexpr float kAkFloatExponentBias = 127.0f;
static constexpr uint32_t kAkFloatOneBits = std::bit_cast<uint32_t>(1.0f);

static constexpr float kAkFloatStepsPerOctave = static_cast<float>(1u << kAkFloatMantissaBits);

/**
 * @brief Start times two to the power of Exponent * StepsPerUnit / kAkFloatStepsPerOctave; 0 for an Exponent below -37.
 * @param Start a power of two
 */
inline float AkFastPower(float Exponent, float StepsPerUnit, float Start = 1.0f) noexcept
{
    static constexpr float kLowestExponent = -37.0f;
    static constexpr float kSquare = 0.32518977f;
    static constexpr float kLinear = 0.020805772f;
    static constexpr float kConstant = 0.65304345f;

    if (!(Exponent >= kLowestExponent))
    {
        return 0.0f;
    }

    // Through 64 bits, as in retail: a number too large for 32 loses its upper half.
    const auto StartBits = static_cast<float>(std::bit_cast<uint32_t>(Start));
    const auto Bits = static_cast<uint32_t>(static_cast<int64_t>(Exponent * StepsPerUnit + StartBits));
    const float Mantissa = std::bit_cast<float>((Bits & kAkFloatMantissaMask) + kAkFloatOneBits);
    const float PowerOfTwo = std::bit_cast<float>(Bits & ~kAkFloatMantissaMask);

    return ((Mantissa * kSquare + kLinear) * Mantissa + kConstant) * PowerOfTwo;
}

inline float AkFastExp(float Exponent) noexcept
{
    static constexpr float kStepsPerUnit = 12102203.0f; // 2^23 / ln 2

    return AkFastPower(Exponent, kStepsPerUnit);
}

inline float AkFastPow10(float Exponent) noexcept
{
    static constexpr float kStepsPerUnit = 27866352.0f; // 2^23 / log10 2

    return AkFastPower(Exponent, kStepsPerUnit);
}

/** @brief The parts of a logarithm: what lies above the power of two, as a fraction of two polynomials, and the power itself. */
struct AkFastLogarithm
{
    explicit AkFastLogarithm(float Value) noexcept
    {
        const auto Bits = std::bit_cast<uint32_t>(Value);
        const float Mantissa = std::bit_cast<float>((Bits & kAkFloatMantissaMask) + kAkFloatOneBits);
        const float Sum = Mantissa + 1.0f;

        m_Numerator = Mantissa * Mantissa * Mantissa - 1.0f;
        m_Denominator = Sum * Sum * Sum;
        m_Exponent = static_cast<float>(Bits >> kAkFloatMantissaBits & kAkFloatExponentMask) - kAkFloatExponentBias;
    }

    float m_Numerator;
    float m_Denominator;
    float m_Exponent;
};

/** @brief 20 log10; -764.6 for nothing at all. */
inline float AkFastGainToDecibels(float Gain) noexcept
{
    static constexpr float kMantissaScale = 23.162373f;
    static constexpr float kDecibelsPerOctave = 6.0205998f;

    const AkFastLogarithm Log(Gain);

    return kMantissaScale / Log.m_Denominator * Log.m_Numerator + Log.m_Exponent * kDecibelsPerOctave;
}

/** @brief 10 log10; -382.3 for nothing at all. */
inline float AkFastPowerToDecibels(float Power) noexcept
{
    static constexpr float kMantissaScale = 11.581186f;
    static constexpr float kDecibelsPerOctave = 3.0102999f;

    const AkFastLogarithm Log(Power);

    return kMantissaScale / Log.m_Denominator * Log.m_Numerator + Log.m_Exponent * kDecibelsPerOctave;
}

/** @brief The same in another order, which can change the last digit: 0x140A6FA90 and 0x140A44A90 have it like this. */
inline float AkFastSinglePowerToDecibels(float Power) noexcept
{
    static constexpr float kMantissaScale = 1.1581186f;
    static constexpr float kDecibelsPerBel = 10.0f;
    static constexpr float kDecibelsPerOctave = 3.0102999f;

    const AkFastLogarithm Log(Power);

    return Log.m_Numerator * kMantissaScale / Log.m_Denominator * kDecibelsPerBel + Log.m_Exponent * kDecibelsPerOctave;
}

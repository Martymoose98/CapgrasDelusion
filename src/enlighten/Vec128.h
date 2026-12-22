#pragma once

#include <emmintrin.h>

#include <cstdint>

/**
 * @brief Four floats at once, for the solver. Ours. Every function is a fixed run of SSE instructions in the order the game's program has
 * them: its results are compared with ours bit by bit, so the order of the additions counts, and so does which operand of a minimum or
 * maximum comes first (the second one is the answer when either is no number).
 */
namespace Enlighten
{

struct Float4
{
    __m128 m_Value;

    Float4(void) = default;
    Float4(__m128 Value) noexcept : m_Value(Value) {}
    Float4(float X, float Y, float Z, float W) noexcept : m_Value(_mm_setr_ps(X, Y, Z, W)) {}

    operator __m128(void) const noexcept { return m_Value; }

    static Float4 Zero(void) noexcept { return _mm_setzero_ps(); }
    static Float4 Splat(float Value) noexcept { return _mm_set1_ps(Value); }
    static Float4 SplatBits(uint32_t Bits) noexcept { return _mm_castsi128_ps(_mm_set1_epi32(static_cast<int32_t>(Bits))); }

    /** @brief From an address that is a multiple of 16. */
    static Float4 Load(const void* Address) noexcept { return _mm_load_ps(static_cast<const float*>(Address)); }

    /** @brief One lane in all four. */
    template <int Lane>
    Float4 Splat(void) const noexcept
    {
        return _mm_shuffle_ps(m_Value, m_Value, _MM_SHUFFLE(Lane, Lane, Lane, Lane));
    }

    float GetX(void) const noexcept { return _mm_cvtss_f32(m_Value); }
};

inline Float4 operator+(Float4 Left, Float4 Right) noexcept { return _mm_add_ps(Left, Right); }
inline Float4 operator-(Float4 Left, Float4 Right) noexcept { return _mm_sub_ps(Left, Right); }
inline Float4 operator*(Float4 Left, Float4 Right) noexcept { return _mm_mul_ps(Left, Right); }
inline Float4 operator/(Float4 Left, Float4 Right) noexcept { return _mm_div_ps(Left, Right); }
inline Float4 operator&(Float4 Left, Float4 Right) noexcept { return _mm_and_ps(Left, Right); }
inline Float4 operator|(Float4 Left, Float4 Right) noexcept { return _mm_or_ps(Left, Right); }
inline Float4 operator^(Float4 Left, Float4 Right) noexcept { return _mm_xor_ps(Left, Right); }

/** @brief All bits of a lane where it holds, none where it does not. */
inline Float4 IsLess(Float4 Left, Float4 Right) noexcept { return _mm_cmplt_ps(Left, Right); }

inline Float4 Min(Float4 Left, Float4 Right) noexcept { return _mm_min_ps(Left, Right); }
inline Float4 Max(Float4 Left, Float4 Right) noexcept { return _mm_max_ps(Left, Right); }

inline bool AreAll(Float4 Mask) noexcept
{
    static constexpr int kAllLanes = 0xF;

    return _mm_movemask_ps(Mask) == kAllLanes;
}

inline bool IsAny(Float4 Mask) noexcept { return _mm_movemask_ps(Mask) != 0; }

inline Float4 LaneMask(bool X, bool Y, bool Z, bool W) noexcept
{
    return _mm_castsi128_ps(_mm_setr_epi32(X ? -1 : 0, Y ? -1 : 0, Z ? -1 : 0, W ? -1 : 0));
}

inline Float4 MaskXyz(void) noexcept { return LaneMask(true, true, true, false); }
inline Float4 KeepXyz(Float4 Value) noexcept { return Value & MaskXyz(); }

/** @brief Chosen where the mask is set, Other where it is not. */
inline Float4 Select(Float4 Mask, Float4 Chosen, Float4 Other) noexcept
{
    return _mm_or_ps(_mm_andnot_ps(Mask, Other), _mm_and_ps(Chosen, Mask));
}

inline Float4 Absolute(Float4 Value) noexcept
{
    static constexpr uint32_t kAllButSign = 0x7FFFFFFF;

    return Value & Float4::SplatBits(kAllButSign);
}

/** @brief Turns the sign around, that of 0 as well. */
inline Float4 Negate(Float4 Value) noexcept
{
    static constexpr uint32_t kSign = 0x80000000;

    return Value ^ Float4::SplatBits(kSign);
}

/** @brief The sum of the lanes, in all four of them. */
inline Float4 SumLanes(Float4 Value) noexcept
{
    const Float4 Pairs = Value + _mm_shuffle_ps(Value, Value, _MM_SHUFFLE(1, 0, 3, 2));

    return _mm_shuffle_ps(Pairs, Pairs, _MM_SHUFFLE(2, 3, 0, 1)) + Pairs;
}

inline Float4 Dot4(Float4 Left, Float4 Right) noexcept { return SumLanes(Left * Right); }

/** @brief The square of the length of the first three lanes. */
inline Float4 LengthSquared3(Float4 Value) noexcept { return SumLanes(KeepXyz(Value) * Value); }

/** @brief 1 / sqrt(Value): the processor's estimate and one step of Newton's method. */
inline Float4 InverseSquareRoot(Float4 Value) noexcept
{
    const Float4 Estimate = _mm_rsqrt_ps(Value);

    return (Float4::Splat(3.0f) - Estimate * Estimate * Value) * (Estimate * Float4::Splat(0.5f));
}

/** @brief 1 / Value: the processor's estimate and one step of Newton's method. */
inline Float4 Reciprocal(Float4 Value) noexcept
{
    const Float4 Estimate = _mm_rcp_ps(Value);

    return Estimate + Estimate - Value * Estimate * Estimate;
}

/** @brief 1 / Value to about 12 bits: the processor's estimate alone. */
inline Float4 ReciprocalEstimate(Float4 Value) noexcept { return _mm_rcp_ps(Value); }

inline Float4 SquareRoot(Float4 Value) noexcept { return _mm_sqrt_ps(Value); }

/** @brief (x, y, z, w) to (y, z, x, w). */
inline Float4 RotateXyz(Float4 Value) noexcept { return _mm_shuffle_ps(Value, Value, _MM_SHUFFLE(3, 0, 2, 1)); }

inline Float4 Cross(Float4 Left, Float4 Right) noexcept { return RotateXyz(RotateXyz(Right) * Left - RotateXyz(Left) * Right); }

/** @brief Four points or directions, one coordinate to a register. */
struct Points4
{
    Float4 m_X;
    Float4 m_Y;
    Float4 m_Z;

    /** @brief The same one four times. */
    static Points4 Splat(Float4 Point) noexcept { return { Point.Splat<0>(), Point.Splat<1>(), Point.Splat<2>() }; }

    /** @brief Four different ones, a register each. */
    static Points4 Transpose(Float4 First, Float4 Second, Float4 Third, Float4 Fourth) noexcept
    {
        _MM_TRANSPOSE4_PS(First.m_Value, Second.m_Value, Third.m_Value, Fourth.m_Value);

        return { First, Second, Third };
    }
};

inline Points4 operator-(const Points4& Left, const Points4& Right) noexcept
{
    return { Left.m_X - Right.m_X, Left.m_Y - Right.m_Y, Left.m_Z - Right.m_Z };
}

inline Points4 operator*(const Points4& Left, Float4 Factor) noexcept
{
    return { Left.m_X * Factor, Left.m_Y * Factor, Left.m_Z * Factor };
}

inline Float4 Dot(const Points4& Left, const Points4& Right) noexcept
{
    return Left.m_X * Right.m_X + Left.m_Y * Right.m_Y + Left.m_Z * Right.m_Z;
}

/**
 * @brief Four floats as half floats, in the low 64 bits: rounded to the nearest, and infinite when they are too large or no number.
 * Inline in 0x140735470 and 0x14076BE80 (read).
 */
inline __m128i PackHalf4(Float4 Value) noexcept
{
    static constexpr int32_t kSign = static_cast<int32_t>(0x80000000);
    static constexpr int32_t kRounding = 0x1000;               // half of the last bit that stays
    static constexpr int32_t kExponentChange = 0x38000000;     // (127 - 15) << 23
    static constexpr int32_t kFirstNormal = 0x00800000;        // the exponent of a half is 1 from here on
    static constexpr int32_t kFirstTooLarge = 0x0F800000;      // and 31 from here on
    static constexpr int32_t kInfinity = 0x7C000000;           // a half's, in the high 16 bits
    static constexpr int32_t kSmallRounding = 0x8000;
    static constexpr float kSmallScale = 1099511627776.0f;     // 2^40: a small half counts in 2^-24, and lies 16 bits up
    static constexpr int kExponentShift = 3;
    static constexpr int kHalfBits = 16;

    const __m128i Bits = _mm_castps_si128(Value);
    const __m128i Sign = _mm_set1_epi32(kSign);
    const __m128i Rounded = _mm_add_epi32(_mm_andnot_si128(Sign, Bits), _mm_set1_epi32(kRounding));
    const __m128i Moved = _mm_sub_epi32(Rounded, _mm_set1_epi32(kExponentChange));

    const __m128i IsInRange = _mm_cmpgt_epi32(_mm_set1_epi32(kFirstTooLarge), Moved);
    const __m128i IsSmall = _mm_cmpgt_epi32(_mm_set1_epi32(kFirstNormal), Moved);
    const __m128i Small = _mm_add_epi32(_mm_cvttps_epi32(Absolute(Value) * Float4::Splat(kSmallScale)), _mm_set1_epi32(kSmallRounding));
    const __m128i Large = _mm_or_si128(_mm_and_si128(_mm_slli_epi32(Moved, kExponentShift), IsInRange),
                                       _mm_andnot_si128(IsInRange, _mm_set1_epi32(kInfinity)));
    const __m128i Halves =
        _mm_or_si128(_mm_or_si128(_mm_and_si128(Small, IsSmall), _mm_andnot_si128(IsSmall, Large)), _mm_and_si128(Bits, Sign));

    return _mm_packs_epi32(_mm_srai_epi32(Halves, kHalfBits), _mm_setzero_si128());
}

/** @brief The other way: from the low 64 bits. Inline in 0x14076F0F0 and 0x140736CC0 (read). */
inline Float4 UnpackHalf4(__m128i Halves) noexcept
{
    static constexpr int32_t kAllButSign = 0x7FFF;
    static constexpr int32_t kFirstNormal = 0x0400;
    static constexpr int32_t kInfinity = 0x7C00;
    static constexpr int32_t kExponentChange = 0x38000000;  // (127 - 15) << 23
    static constexpr int32_t kSmallestNormal = 0x38800000;  // 2^-14: added to the bits of a small one, then taken off as a float
    static constexpr int kMantissaShift = 13;
    static constexpr int kSignShift = 16;

    const __m128i Wide = _mm_unpacklo_epi16(Halves, _mm_setzero_si128());
    const __m128i Bits = _mm_and_si128(Wide, _mm_set1_epi32(kAllButSign));
    const __m128i Moved = _mm_slli_epi32(Bits, kMantissaShift);
    const __m128i Change = _mm_set1_epi32(kExponentChange);
    const Float4 Magic = Float4::SplatBits(static_cast<uint32_t>(kSmallestNormal));

    const Float4 IsSmall = _mm_castsi128_ps(_mm_cmpgt_epi32(_mm_set1_epi32(kFirstNormal), Bits));
    const __m128i IsFinite = _mm_cmpgt_epi32(_mm_set1_epi32(kInfinity), Bits);
    const Float4 Small = Float4(_mm_castsi128_ps(_mm_add_epi32(Moved, _mm_castps_si128(Magic)))) - Magic;
    const Float4 Large = _mm_castsi128_ps(_mm_add_epi32(_mm_andnot_si128(IsFinite, Change), _mm_add_epi32(Moved, Change)));

    return Select(IsSmall, Small, Large) | _mm_castsi128_ps(_mm_slli_epi32(_mm_xor_si128(Bits, Wide), kSignShift));
}

} // namespace Enlighten

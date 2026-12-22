#include "enlighten/LightEvaluation.h"

#include <cmath>
#include <numbers>

namespace Enlighten
{

static constexpr float kQuarter = 0.25f; // the mean of four

/** @brief All bits for the lanes whose bit is set in the half byte that belongs to the four samples. */
static Float4 GetLitMask(const uint8_t* Data, uint32_t IndexMask, uint32_t Four) noexcept
{
    static constexpr uint32_t kBitsPerFour = 4;
    const uint32_t Bits = Data[(Four >> 1) & (IndexMask >> 1)] >> (kBitsPerFour * (Four & 1));
    const __m128i Lanes = _mm_and_si128(_mm_set1_epi32(static_cast<int32_t>(Bits)), _mm_setr_epi32(1, 2, 4, 8));

    return _mm_castsi128_ps(_mm_cmpgt_epi32(Lanes, _mm_setzero_si128()));
}

/** @brief The mean of the four, times the colour, on top of the sum. */
static Float4 AddMean(Float4 Factors, Float4 Colour, Float4 Sum) noexcept
{
    return SumLanes(Factors * Float4::Splat(kQuarter)) * Colour + Sum;
}

/** @brief From a light to four samples. */
struct LightRays
{
    Points4 m_Offsets;
    Float4 m_LengthSquared;
    Float4 m_InverseLength;

    LightRays(Float4 Position, const SampleFour& Samples) noexcept
        : m_Offsets(Samples.m_Positions - Points4::Splat(Position)), m_LengthSquared(Dot(m_Offsets, m_Offsets)),
          m_InverseLength(InverseSquareRoot(m_LengthSquared))
    {
    }

    /** @brief The cosine between the ray and the normal; not below 0. The normals point into the surface. */
    Float4 GetFacing(const SampleFour& Samples) const noexcept
    {
        return Max(Dot(Samples.m_Normals, m_Offsets) * m_InverseLength, Float4::Zero());
    }

    /** @brief 1 up to where the light starts to fade, then falling to 0 at its range. */
    Float4 GetFade(Float4 FadeStart, Float4 FadeScale, Float4 Falloff) const noexcept
    {
        const Float4 One = Float4::Splat(1.0f);
        const Float4 Way = Min(One, Max(Float4::Zero(), m_InverseLength * m_LengthSquared - FadeStart) * FadeScale);
        const Float4 Squared = Way * Way;

        return ReciprocalEstimate(Falloff * Squared + One) * (One - Squared);
    }
};

/** @brief Where in a cone's table four cosines lie. */
static __m128i GetTableIndices(Float4 ScaledCosines, Float4 Offset) noexcept
{
    static constexpr float kLast = static_cast<float>(ConeTable::kSteps);

    // DELIBERATE DEVIATION from 0x140788D20 and 0x140788800: there the operands of the maximum stand the other way around, so that a
    // sample exactly where the light is, whose cosine is no number, reads far outside of the table. Here it reads the first entry.
    return _mm_cvttps_epi32(Min(Float4::Splat(kLast), Max(ScaledCosines + Offset, Float4::Zero())));
}

/** @brief One lane of four entries of the table. */
template <int Lane>
static Float4 ReadTable(const ConeTable& Table, __m128i Indices) noexcept
{
    static constexpr size_t kLanes = 4;
    alignas(16) int32_t Places[kLanes];
    _mm_store_si128(reinterpret_cast<__m128i*>(Places), Indices);

    const Points4 Turned = Points4::Transpose(Table.m_Values[Places[0]], Table.m_Values[Places[1]], Table.m_Values[Places[2]],
                                              Table.m_Values[Places[3]]);

    return Lane == 0 ? Turned.m_X : Turned.m_Y;
}

// ---- the kinds of light --------------------------------------------------------------------------------------------

Float4 AddPointLights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept
{
    for (const PreparedPointLight* Light : Lights.m_PointLights.Get())
    {
        const LightRays Rays(Light->m_Position, Samples);
        const Float4 Factors = Rays.GetFacing(Samples) * Rays.GetFade(Light->m_FadeStart, Light->m_FadeScale, Light->m_Falloff);
        const Float4 Lit = GetLitMask(Light->m_Visibility.m_Data, Light->m_Visibility.m_IndexMask, Samples.m_Index);

        Sum = AddMean(Factors & Lit, Light->m_Colour, Sum);
    }

    return Sum;
}

Float4 AddSpotlights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept
{
    for (const PreparedSpotlight* Light : Lights.m_Spotlights.Get())
    {
        const LightRays Rays(Light->m_Position, Samples);
        const Points4 Axis = Points4::Splat(Light->m_TableScale * Light->m_Direction);
        const __m128i Places = GetTableIndices(Dot(Axis, Rays.m_Offsets) * Rays.m_InverseLength, Light->m_TableOffset);
        const Float4 Factors = Rays.GetFacing(Samples) * ReadTable<0>(Light->m_Cone, Places) *
                               Rays.GetFade(Light->m_FadeStart, Light->m_FadeScale, Light->m_Falloff);
        const Float4 Lit = GetLitMask(Light->m_Visibility.m_Data, Light->m_Visibility.m_IndexMask, Samples.m_Index);

        Sum = AddMean(Factors & Lit, Light->m_Colour, Sum);
    }

    return Sum;
}

/** @brief The place in the table by the angle that the rays have to the middle, seen along one axis of the pyramid. */
static __m128i GetPyramidIndices(const LightRays& Rays, Float4 FlatAxis, Float4 Forward, Float4 Scale, Float4 Offset) noexcept
{
    const Points4 Axis = Points4::Splat(FlatAxis);
    const Points4 Flat = Rays.m_Offsets - Axis * Dot(Axis, Rays.m_Offsets);
    const Float4 InverseLength = InverseSquareRoot(Dot(Flat, Flat));

    return GetTableIndices(Dot(Points4::Splat(Scale * Forward), Flat) * InverseLength, Offset);
}

Float4 AddBoxSpotlights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept
{
    for (const PreparedBoxSpotlight* Light : Lights.m_BoxSpotlights.Get())
    {
        const LightRays Rays(Light->m_Position, Samples);
        const __m128i FirstPlaces =
            GetPyramidIndices(Rays, Light->m_Right, Light->m_Forward, Light->m_TableScale.Splat<0>(), Light->m_TableOffset.Splat<0>());
        const __m128i SecondPlaces =
            GetPyramidIndices(Rays, Light->m_Up, Light->m_Forward, Light->m_TableScale.Splat<1>(), Light->m_TableOffset.Splat<1>());
        const Float4 Factors = Rays.GetFacing(Samples) * ReadTable<0>(Light->m_Cone, FirstPlaces) *
                               Rays.GetFade(Light->m_FadeStart, Light->m_FadeScale, Light->m_Falloff) *
                               ReadTable<1>(Light->m_Cone, SecondPlaces);
        const Float4 Lit = GetLitMask(Light->m_Visibility.m_Data, Light->m_Visibility.m_IndexMask, Samples.m_Index);

        Sum = AddMean(Factors & Lit, Light->m_Colour, Sum);
    }

    return Sum;
}

Float4 AddDirectionalLights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept
{
    static constexpr float kByteScale = 1.0f / 255.0f;
    const Float4 AllBits = Float4::SplatBits(UINT32_MAX);

    for (const PreparedDirectionalLight* Light : Lights.m_DirectionalLights.Get())
    {
        // The shadow is either kind, by the masks: the other one is then 1 everywhere.
        const uint32_t SampleMask = Light->m_VisibilityIndexMask & ~Light->m_ClusterVisibilityMask;
        const uint32_t ClusterMask = Light->m_VisibilityIndexMask & Light->m_ClusterVisibilityMask;
        const Float4 Lit =
            (Float4::SplatBits(SampleMask) ^ AllBits) | GetLitMask(Light->m_VisibilityData, SampleMask, Samples.m_Index);
        const Float4 LitPart = Float4::Splat(static_cast<float>(Light->m_VisibilityData[ClusterMask & Samples.m_Cluster])) *
                               Float4::Splat(kByteScale);
        const Float4 UsesCluster = Float4::SplatBits(ClusterMask);

        const Float4 Facing = Max(Dot(Points4::Splat(Light->m_Direction), Samples.m_Normals) & Lit, Float4::Zero());
        const Float4 Shadow = (LitPart & UsesCluster) + ((UsesCluster ^ AllBits) & Float4::Splat(1.0f));

        Sum = AddMean(Facing * Shadow, Light->m_Colour, Sum);
    }

    return Sum;
}

// ---- the flat light ------------------------------------------------------------------------------------------------

/** @brief The first three lanes to length 1. */
static Float4 Normalize(Float4 Value) noexcept
{
    return Select(MaskXyz(), InverseSquareRoot(LengthSquared3(Value)) * Value, Value);
}

/** @brief What one edge of a polygon adds to the light that the whole of it gives a surface: the angle it spans, times its tilt. */
static float GetEdgeLight(Float4 From, Float4 To, Float4 Normal) noexcept
{
    const Float4 First = Normalize(From);
    const Float4 Second = Normalize(To);
    const Float4 Turn = Cross(First, Second);
    const Float4 Sine = SquareRoot(LengthSquared3(Turn));
    const Float4 Tilt = SumLanes(KeepXyz(Turn / Sine) * Normal);
    const float Light = atan2f(Sine.GetX(), SumLanes(KeepXyz(First) * Second).GetX()) * Tilt.GetX();

    return std::isfinite(Light) ? Light : 0.0f;
}

/**
 * @brief The light of a rectangle on a surface, by Lambert's formula for polygons: the edges are cut where they go below the horizon,
 * and each adds its part. Four times inside 0x140785D60 (read).
 * @param Normal out of the surface.
 */
static float GetRectangleLight(const PreparedRectangleLight& Light, Float4 Position, Float4 Normal) noexcept
{
    static constexpr size_t kCornerCount = 4;
    static constexpr float kInverseTwoPi = 0.5f * std::numbers::inv_pi_v<float>;

    if (AreAll(_mm_cmple_ps(Float4::Zero(), SumLanes(KeepXyz(Light.m_Position - Position) * Light.m_Forward))))
    {
        return 0.0f; // it shines the other way
    }

    const Float4 ToRight = Float4::Splat(Light.m_Width * 0.5f) * Light.m_Right;
    const Float4 ToUp = Float4::Splat(Light.m_Height * 0.5f) * Light.m_Up;
    const Float4 Corners[kCornerCount] = { Light.m_Position - ToRight - ToUp, ToRight + Light.m_Position - ToUp,
                                           ToRight + Light.m_Position + ToUp, Light.m_Position - ToRight + ToUp };
    bool bIsAbove[kCornerCount];
    size_t First = kCornerCount;

    for (size_t Index = kCornerCount; Index-- > 0;)
    {
        bIsAbove[Index] = AreAll(IsLess(Float4::Zero(), SumLanes(KeepXyz(Corners[Index] - Position) * Normal)));
        First = bIsAbove[Index] ? Index : First;
    }

    if (First == kCornerCount)
    {
        return 0.0f; // all of it is below the horizon
    }

    Float4 Last = Corners[First];
    bool bWasAbove = true;
    float Sum = 0.0f;

    for (size_t Step = 0; Step < kCornerCount; ++Step)
    {
        const size_t Start = (First + Step) % kCornerCount;
        const size_t End = (Start + 1) % kCornerCount;
        const Float4 Next = Corners[End];

        if (bIsAbove[Start] == bIsAbove[End])
        {
            if (bWasAbove)
            {
                Sum += GetEdgeLight(Last - Position, Next - Position, Normal);
                Last = Next;
            }

            continue;
        }

        // Where the edge goes through the horizon.
        const Float4 Edge = Next - Corners[Start];
        const float Part = SumLanes((Position - Corners[Start]) * KeepXyz(Normal)).GetX() / SumLanes(KeepXyz(Normal) * Edge).GetX();
        const Float4 Crossing = std::isfinite(Part) ? Float4::Splat(Part) * Edge + Corners[Start] : Next;

        Sum += GetEdgeLight(Last - Position, Crossing - Position, Normal);

        if (!bWasAbove)
        {
            Sum += GetEdgeLight(Crossing - Position, Next - Position, Normal); // along the horizon first, then up
        }

        Last = bWasAbove ? Crossing : Next;
        bWasAbove = !bWasAbove;
    }

    return (Sum > 0.0f ? Sum : 0.0f) * kInverseTwoPi;
}

Float4 AddRectangleLights(const LightList& Lights, const SampleFour& Samples, Float4 Sum) noexcept
{
    static constexpr size_t kLanes = 4;

    if (Lights.m_RectangleLights.m_Count == 0)
    {
        return Sum;
    }

    // Each sample by itself.
    const Points4& P = Samples.m_Positions;
    const Points4& N = Samples.m_Normals;
    Float4 Positions[kLanes] = { P.m_X, P.m_Y, P.m_Z, Float4::Splat(1.0f) };
    Float4 Normals[kLanes] = { N.m_X, N.m_Y, N.m_Z, Float4::Splat(1.0f) };
    _MM_TRANSPOSE4_PS(Positions[0].m_Value, Positions[1].m_Value, Positions[2].m_Value, Positions[3].m_Value);
    _MM_TRANSPOSE4_PS(Normals[0].m_Value, Normals[1].m_Value, Normals[2].m_Value, Normals[3].m_Value);

    for (const PreparedRectangleLight* Light : Lights.m_RectangleLights.Get())
    {
        const Float4 Lit = GetLitMask(Light->m_Visibility.m_Data, Light->m_Visibility.m_IndexMask, Samples.m_Index);
        const int LitLanes = _mm_movemask_ps(Lit);
        float Factors[kLanes] = {};

        for (size_t Lane = 0; Lane < kLanes; ++Lane)
        {
            if ((LitLanes >> Lane & 1) != 0)
            {
                Factors[Lane] = GetRectangleLight(*Light, Positions[Lane], Negate(Normals[Lane]));
            }
        }

        Sum = AddMean(Float4(Factors[0], Factors[1], Factors[2], Factors[3]), Light->m_Colour, Sum);
    }

    return Sum;
}

} // namespace Enlighten

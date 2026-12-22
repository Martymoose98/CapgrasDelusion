#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/InputLight.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/**
 * @brief The lights once more, with everything worked out that is the same for all samples. The layouts are retail's (read in the
 * functions below), because the hash that tells whether a light has changed runs over them; the names are ours.
 */
struct alignas(16) PreparedLight
{
    InputLightType m_Type;
    uint8_t m_bAlwaysSolve;
    uint8_t m_Unknown05[3];
    uint64_t m_Unknown08; // 0

    PreparedLight(void) = default;
    explicit PreparedLight(const InputLightBase& Light) noexcept;
};

static_assert(sizeof(PreparedLight) == 16);

/**
 * @brief The shadow of a light on a system. Two kinds: a bit for each sample, or a byte for each cluster with how much of it is lit.
 * Without one, the mask is 0 and only the first byte is read, of a value that is all ones.
 */
struct LightVisibility
{
    const uint8_t* m_Data;
    uint32_t m_IndexMask;
    uint32_t m_Unknown0C; // 0

    /** @param Data null for a light without shadows. */
    explicit LightVisibility(const uint8_t* Data) noexcept;
};

/** @brief How bright a cone is, by the cosine of the angle to its middle: from 0 at the outer edge to 1 at the inner one. */
struct ConeTable
{
    static constexpr size_t kSteps = 32;

    Float4 m_Values[kSteps + 1]; // the first is for everything outside

    /** @brief Each lane is a cone of its own. */
    void Fill(Float4 OuterCosine, Float4 InnerCosine) noexcept;

    static Float4 GetStep(Float4 OuterCosine) noexcept;
};

static_assert(sizeof(ConeTable) == 528);

static_assert(sizeof(LightVisibility) == 16);

/** @brief 0x140772460 makes it (read). */
struct PreparedSpotlight : PreparedLight
{
    using Input = InputSpotlight;

    Float4 m_Position;
    Float4 m_Direction;
    Float4 m_TableScale; // cosine * scale + offset: the place in the table
    Float4 m_FadeStart;
    Float4 m_OuterCosine;
    Float4 m_MinusOuterSine;
    Float4 m_TableOffset;
    Float4 m_RangeSquared;
    Float4 m_Colour;
    Float4 m_BoxMin;
    Float4 m_BoxMax;
    ConeTable m_Cone;
    Float4 m_FadeScale; // 1 / (range - fade start)
    Float4 m_Falloff;   // (range / fade start) squared
    LightVisibility m_Visibility;

    PreparedSpotlight(const InputSpotlight& Light, const uint8_t* Visibility) noexcept;
};

static_assert(offsetof(PreparedSpotlight, m_Cone) == 0xC0);
static_assert(offsetof(PreparedSpotlight, m_FadeScale) == 0x2D0);
static_assert(sizeof(PreparedSpotlight) == 768);

/** @brief 0x140774C70 makes it (read). */
struct PreparedPointLight : PreparedLight
{
    using Input = InputPointLight;

    Float4 m_Position;
    Float4 m_Colour;
    Float4 m_RangeSquared;
    Float4 m_FadeStart;
    Float4 m_BoxMin;
    Float4 m_BoxMax;
    Float4 m_FadeScale;
    Float4 m_Falloff;
    LightVisibility m_Visibility;

    PreparedPointLight(const InputPointLight& Light, const uint8_t* Visibility) noexcept;
};

static_assert(sizeof(PreparedPointLight) == 160);

/** @brief Inside 0x140772180 (read). */
struct PreparedDirectionalLight : PreparedLight
{
    using Input = InputDirectionalLight;

    Float4 m_Direction;
    Float4 m_Colour;
    const uint8_t* m_VisibilityData;
    uint32_t m_ClusterVisibilityMask;
    uint32_t m_Unknown3C;
    uint32_t m_VisibilityIndexMask;
    uint32_t m_Unknown44[3];

    PreparedDirectionalLight(const InputDirectionalLight& Light, const uint8_t* Visibility) noexcept;
};

static_assert(offsetof(PreparedDirectionalLight, m_VisibilityIndexMask) == 0x40);
static_assert(sizeof(PreparedDirectionalLight) == 80);

/** @brief Inside 0x140772250 (read). */
struct PreparedRectangleLight : PreparedLight
{
    using Input = InputRectangleLight;

    Float4 m_Position;
    Float4 m_Colour;
    Float4 m_Forward;
    Float4 m_Up;
    Float4 m_Right;
    float m_Width;
    float m_Height;
    LightVisibility m_Visibility;
    uint64_t m_Unknown78; // 0

    PreparedRectangleLight(const InputRectangleLight& Light, const uint8_t* Visibility) noexcept;
};

static_assert(offsetof(PreparedRectangleLight, m_Visibility) == 0x68);
static_assert(sizeof(PreparedRectangleLight) == 128);

/** @brief 0x1407744A0 makes it (read). */
struct PreparedBoxSpotlight : PreparedLight
{
    using Input = InputBoxSpotlight;

    static constexpr size_t kPlaneCount = 4;

    Float4 m_Colour;
    Float4 m_Position;
    Float4 m_Forward;
    Float4 m_TableScale; // x for the right, y for up; so are the next ones
    Float4 m_Right;
    Float4 m_Up;
    Float4 m_FadeStart;
    Float4 m_RangeSquared;
    Float4 m_OuterCosines;
    Float4 m_TableOffset;
    Float4 m_MinusOuterSines; // w: the pyramid's edges, where it is widest
    std::array<Float4, kPlaneCount> m_Planes; // the sides of the pyramid
    Float4 m_BoxMin;
    Float4 m_BoxMax;
    ConeTable m_Cone;
    Float4 m_FadeScale;
    Float4 m_Falloff;
    LightVisibility m_Visibility;

    PreparedBoxSpotlight(const InputBoxSpotlight& Light, const uint8_t* Visibility) noexcept;
};

static_assert(offsetof(PreparedBoxSpotlight, m_Planes) == 0xC0);
static_assert(offsetof(PreparedBoxSpotlight, m_Cone) == 0x120);
static_assert(offsetof(PreparedBoxSpotlight, m_FadeScale) == 0x330);
static_assert(sizeof(PreparedBoxSpotlight) == 864);

} // namespace Enlighten

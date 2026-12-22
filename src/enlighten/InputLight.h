#pragma once

#include <cstddef>
#include <cstdint>

namespace Enlighten
{

/** @brief The kinds of light the solver knows. The numbers are retail's (0x14078D180, read). */
enum class InputLightType : uint32_t
{
    Spotlight = 0,
    Point = 1,
    Directional = 2,
    Rectangle = 3,
    Frustum = 4, // the game never makes one: no command of its asks for it (read), so nothing here handles it
    BoxSpotlight = 5,

    Count = 6,
};

/**
 * @brief A light as the game hands it over. The class name is retail's (an allocation's text); those of the kinds and all members are
 * ours, from what the solver does with them. Colours are linear and hold the strength of the light.
 */
struct alignas(16) InputLightBase
{
    InputLightType m_Type;
    uint8_t m_bAlwaysSolve; // the light of a system is worked out anew although no light on it has changed; 0x14076BE80 (read)
    uint8_t m_Unknown05[11];
};

static_assert(sizeof(InputLightBase) == 16);

/** @brief 96 bytes. */
struct InputSpotlight : InputLightBase
{
    static constexpr InputLightType kType = InputLightType::Spotlight;

    float m_Position[4];
    float m_Direction[4];
    float m_Colour[4];
    float m_FadeStart; // the distance up to which it keeps its strength
    float m_Range;     // and where it ends
    float m_OuterAngle; // of the whole cone, in radians
    float m_InnerAngle;
    float m_Unknown50[4];
};

static_assert(offsetof(InputSpotlight, m_FadeStart) == 0x40);
static_assert(sizeof(InputSpotlight) == 96);

/** @brief 64 bytes. */
struct InputPointLight : InputLightBase
{
    static constexpr InputLightType kType = InputLightType::Point;

    float m_Position[4];
    float m_Colour[4];
    float m_FadeStart;
    float m_Range;
    float m_Unknown38[2];
};

static_assert(sizeof(InputPointLight) == 64);

/** @brief 64 bytes. The sun. */
struct InputDirectionalLight : InputLightBase
{
    static constexpr InputLightType kType = InputLightType::Directional;

    float m_Direction[4];
    float m_Colour[4];
    uint32_t m_ClusterVisibilityMask; // all ones: its shadow is a byte for each cluster; 0: a bit for each sample
    uint32_t m_Unknown34[3];
};

static_assert(sizeof(InputDirectionalLight) == 64);

/**
 * @brief 112 bytes. A flat light that shines to one side. Its axes are left-handed: right x up points against forward. With the other hand
 * the light is black (measured, and in 0x140785D60, read: the sum over its edges comes out below 0).
 */
struct InputRectangleLight : InputLightBase
{
    static constexpr InputLightType kType = InputLightType::Rectangle;

    float m_Position[4]; // of its middle
    float m_Colour[4];
    float m_Right[4];
    float m_Up[4];
    float m_Forward[4];
    float m_Width;
    float m_Height;
    float m_Unknown68[2];
};

static_assert(offsetof(InputRectangleLight, m_Width) == 0x60);
static_assert(sizeof(InputRectangleLight) == 112);

/** @brief 144 bytes. A spotlight whose cone is a pyramid. */
struct InputBoxSpotlight : InputLightBase
{
    static constexpr InputLightType kType = InputLightType::BoxSpotlight;

    float m_Position[4];
    float m_Colour[4];
    float m_Right[4];
    float m_Up[4];
    float m_Forward[4];
    float m_OuterAngles[2]; // to the right and up, in radians, each for the whole pyramid
    float m_InnerAngles[2];
    float m_FadeStart;
    float m_Range;
    float m_NearPlane; // of the pyramid as a camera; inferred
    float m_Unknown7C; // handed on with the near plane, and not used (0x14077AB20, read)
    float m_Unknown80[4];
};

static_assert(offsetof(InputBoxSpotlight, m_FadeStart) == 0x70);
static_assert(sizeof(InputBoxSpotlight) == 144);

} // namespace Enlighten

#pragma once

#include <array>
#include <cstdint>

#include "libtp/math/BoundingBox.h"
#include "libtp/math/KMath.h"

namespace tp::rs
{

static constexpr uint32_t kMaxCascades = 4;

/** @brief How the sun's shadows are made: the part of PassShadow's parameters (+0xAC, 0x3E0 bytes) that a stage sets. */
struct SunShadowSettings
{
    enum class SplitMode : uint8_t
    {
        OneMap = 0,
        Given = 1,     // m_Splits
        WorkedOut = 2, // between even steps and even ratios
    };

    // The values of the constructor, 0x1408B38B0, and of PassShadow::Initialize for the splits (read).
    uint32_t m_CascadeCount = 1;                                            // +0x00
    SplitMode m_SplitMode = SplitMode::OneMap;                              // +0x04
    float m_SplitRatio = 0.25f;                                             // +0x08: 1 for even ratios, 0 for even steps
    std::array<float, kMaxCascades> m_ConstantBias = {};                    // +0x98
    std::array<float, kMaxCascades> m_CameraBias = {};                      // +0xA8
    float m_SlopeScaleBias = 0.0f;                                          // +0xB8
    float m_NormalOffsetScale = 0.0f;                                       // +0xBC
    float m_BlendBand = 0.0f;                                               // +0xC0: the part of a cascade that mixes with the next
    std::array<float, 3> m_Color = { 0.1f, 0.1f, 0.1f };                    // +0xC4, as a picture stores it
    float m_FadeStart = 180.0f;                                             // +0xD4: metres from the camera
    float m_FadeEnd = 200.0f;                                               // +0xD8
    std::array<float, kMaxCascades> m_Splits = { 15.0f, 40.0f, 80.0f, 100.0f }; // +0x17C
};

/** @brief How PassShadowBlur smooths the mask: its +0x5B4 and +0x5B8. The values are its constructor's (read). */
struct ShadowBlurSettings
{
    bool m_bIsSmooth = false;
    float m_Sharpness = 1.0f; // how quickly a difference in depth ends the smoothing
};

/** @brief The camera as the cascades need it. */
struct ShadowCamera
{
    K_MATH::CMatrix m_View;
    float m_HalfWidth = 1.0f; // of what it sees, a metre before it
    float m_HalfHeight = 1.0f;
    float m_Near = 1.0f; // +0x90 and +0x94 of the parameters
    float m_Far = 1000.0f;
};

/** @brief Where the shadow maps of a frame lie. */
struct SunCascades
{
    uint32_t m_Count = 0;
    std::array<bool, kMaxCascades> m_bIsUsed = {};              // false when nothing of the scene is in its part of the picture
    std::array<K_MATH::CMatrix, kMaxCascades> m_WorldToMap = {}; // x and y from -1 to 1, depth 1 next to the sun and 0 behind everything
    std::array<float, kMaxCascades> m_Splits = {};              // metres before the camera at which each ends
    std::array<float, kMaxCascades> m_BlendBands = {};          // metres before that in which it mixes with the next
};

/**
 * @brief Cuts what the camera sees into parts and lays a map over each, as small as the part and the scene allow. 0x1408B48E0, 0x140897480,
 * 0x140898730, 0x140898390 and 0x140897B50 (read).
 * @param Direction the way the light goes, of length 1.
 * @param MapSize pixels along a side.
 */
SunCascades MakeSunCascades(const SunShadowSettings& Settings, const ShadowCamera& Camera, const K_MATH::CVector& Direction,
                            const K_MATH::BoundingBox& Scene, uint32_t MapSize) noexcept;

} // namespace tp::rs

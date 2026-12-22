#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"
#include "libtp/rhi/Resources.h"

namespace tp::gx
{

/**
 * @brief The lights of a scene that reach everything: retail's nodes of the same names (RTTI), but only the values that the renderer reads
 * from them. Where a node keeps a value is noted, for its half that belongs to the renderer.
 */

/** @brief The sun. tp::gx::SceneDirectionalLight (RTTI, vtable 0x140ABF5E0). */
struct SceneDirectionalLight
{
    float m_Color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };       // +0xB0, as a picture stores it
    float m_Illuminance = 0.0f;                          // +0xC0, lux
    K_MATH::CVector m_Direction = { 0.0f, -1.0f, 0.0f }; // +0xC4, the way the light goes

    /**
     * @brief The way the light goes, from two angles in degrees: how far the sun stands from straight above, and where round the horizon.
     * 0x140072670 (read).
     */
    static K_MATH::CVector MakeDirection(float FromZenith, float Azimuth) noexcept;
};

/** @brief The light of a sky, taken from a picture of it. tp::gx::SceneSkyLight (RTTI). */
struct SceneSkyLight
{
    static constexpr uint32_t kHarmonicCount = 9;

    float m_DiffuseIntensity = 1.0f;                       // +0xD8
    float m_SpecularIntensity = 1.0f;                      // +0xDC
    float m_DiffuseColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };  // +0xE0
    float m_SpecularColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; // +0xF0
    bool m_bHasReferenceEv = false;                        // +0x100
    float m_ReferenceEv = 0.0f;                            // +0x104, see SkyAdaptation
    K_MATH::CQuaternion m_Rotation;                        // +0x108, of the sky
    float m_TextureEv = 0.0f;                              // +0x11C, for gSkyLightSpecularIntensity.w (what it is for is inferred)
    rhi::RefPtr<rhi::TextureView> m_Diffuse;               // +0x128, may be missing
    rhi::RefPtr<rhi::TextureView> m_Specular;              // +0x130
    K_MATH::CVector m_Harmonics[kHarmonicCount];           // +0x138, red, green and blue of the soft light
};

/** @brief What is reflected inside a room or a yard, instead of the sky. tp::gx::SceneLocalSkyLight (RTTI). */
struct SceneLocalSkyLight
{
    float m_Intensity = 1.0f;                 // +0xE0
    float m_Color[3] = { 1.0f, 1.0f, 1.0f };  // +0xE4
    bool m_bCorrectsParallax = false;         // +0xF4
    K_MATH::CVector m_BoxPosition;            // +0xFC
    K_MATH::CQuaternion m_BoxRotation;        // +0x108
    K_MATH::CVector m_BoxHalfSize;            // +0x118
    K_MATH::CVector m_CaptureOffset;          // +0x124, from the box's middle to where the picture was taken
    rhi::RefPtr<rhi::TextureView> m_Specular; // +0x138
};

} // namespace tp::gx

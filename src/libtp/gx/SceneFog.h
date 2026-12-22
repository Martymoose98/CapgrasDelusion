#pragma once

#include <cstdint>

#include "libtp/math/KMath.h"
#include "libtp/rhi/Resources.h"

namespace tp::gx
{

/**
 * @brief The fogs of a scene: retail's nodes of the same names (RTTI), but only the values that the renderer reads from them. A fog that is
 * not visible is not in the scene. The initial values are those that AppSceneEnvironmentManager::CreateNodes gives them, 0x140072E40 (read).
 */

/** @brief How a fog gets denser with the distance. The numbers are those of the game's files. */
enum class FogMode : uint8_t
{
    Linear = 0,
    Exponential = 1,
    ExponentialSquared = 2,
};

/** @brief A colour that everything takes on with the distance. tp::gx::SceneFog (RTTI). */
struct SceneFog
{
    bool m_bIsVisible = false;
    FogMode m_Mode = FogMode::Linear;              // +0xD8
    float m_Color[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; // +0xDC: as light, already exposed
    float m_StartDistance = 0.0f;                  // +0xEC, metres along the view; may lie behind the camera
    float m_EndDistance = 1.0f;                    // +0xF0
    float m_ClipDistance = 0.0f;                   // +0xF4: behind it there is no fog
    float m_Density = 0.0f;                        // +0xF8, over the way from the start to the end; not for a linear one
};

/** @brief Fog that lies on the ground, and a second one that hangs from the sky ("_d"). tp::gx::SceneHeightFog (RTTI). */
struct SceneHeightFog
{
    static constexpr uint32_t kLayerCount = 2;

    struct Layer
    {
        bool m_bIsVisible = false;                     // +0x128
        float m_Color[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; // +0xD8, as a picture stores it
        float m_Density = 0.02f;                       // +0xF8, for a kilometre at the layer's height
        float m_Height = 0.0f;                         // +0x100, metres
        float m_HeightFalloff = 1.0f;                  // +0x108: halves in so many thousandths of a metre
        float m_StartDistance = 0.0f;                  // +0x110
        float m_CutoffDistance = 100000.0f;            // +0x118: behind it there is no fog
        float m_MaxOpacity = 1.0f;                     // +0x120
    };

    bool m_bIsVisible = false;
    Layer m_Layers[kLayerCount];
    bool m_bMixesAlgorithms = false; // +0x164: the density goes on growing below the height; nothing in retail sets it
};

/** @brief Everything takes on the blurred picture of the sky behind it. tp::gx::SceneSkyTextureFog (RTTI). */
struct SceneSkyTextureFog
{
    bool m_bIsVisible = false;
    FogMode m_Mode = FogMode::Linear;
    float m_StartDistance = 0.0f; // +0xDC
    float m_EndDistance = 1.0f;   // +0xE0
    float m_ClipDistance = 0.0f;  // +0xE4
    float m_Density = 0.0f;       // +0xE8
};

/** @brief The same with a cube map. tp::gx::SceneCubemapFog (RTTI). */
struct SceneCubemapFog
{
    bool m_bIsVisible = false;
    FogMode m_Mode = FogMode::Linear;
    float m_StartDistance = 0.0f;            // +0xDC
    float m_EndDistance = 1.0f;              // +0xE0
    float m_Density = 0.0f;                  // +0xE4
    float m_LightFalloff = 0.0f;             // +0xE8: how much thinner it is away from the light
    K_MATH::CVector m_LightDirection;        // +0x100, the way the light goes; the game leaves it at 0: straight down
    K_MATH::CQuaternion m_Rotation;          // +0x11C
    rhi::RefPtr<rhi::TextureView> m_Texture; // +0xF8; without it nothing is drawn
};

/** @brief One of each: System only looks at the first (0x1407EA6BF, read). */
struct SceneFogs
{
    SceneFog m_Fog;
    SceneHeightFog m_HeightFog;
    SceneSkyTextureFog m_SkyTextureFog;
    SceneCubemapFog m_CubemapFog;
};

} // namespace tp::gx

#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/gx/SceneFog.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief Which fogs a material has to apply. The names of these five are the shaders' (their reflection); retail fills them in 0x1407EA669. */
struct SystemCbFogsBranch
{
    int32_t m_FogEnabled = 0;
    int32_t m_FogMode = 0;
    int32_t m_HeightFogEnabled = 0;
    int32_t m_SkyTextureFogEnabled = 0;
    int32_t m_SkyTextureFogMode = 0;
    float m_SkyTextureDownScale = 0.0f; // 4 with a fog of the sky's picture
    int32_t m_CubemapFogEnabled = 0;
    int32_t m_CubemapFogMode = 0;
};

static_assert(sizeof(SystemCbFogsBranch) == 32);

struct SystemCbFog
{
    float m_Color[4] = {};
    float m_StartDistance = 0.0f;
    float m_EndDistance = 0.0f;
    float m_ClipDistance = 0.0f;
    float m_Density = 0.0f;
};

static_assert(sizeof(SystemCbFog) == 32);

/**
 * @brief Two layers. What is unused is 0 in retail, too (0x1407DECE0, read), and the light from a direction is as here: the game sets no
 * other.
 */
struct SystemCbHeightFog
{
    static constexpr uint32_t kLayerCount = gx::SceneHeightFog::kLayerCount;

    struct Color
    {
        float m_Color[3] = {};
        float m_LeastTransmittance = 1.0f;
    };

    struct Distances
    {
        float m_Unused0 = 0.0f;
        float m_HeightFalloff = 0.0f;
        float m_Unused8 = 0.0f;
        float m_StartDistance = 0.0f;
    };

    struct Density
    {
        float m_Density = 0.0f;
        float m_Height = 0.0f;
        float m_Unused8 = 0.0f;
        float m_CutoffDistance = 0.0f;
    };

    Color m_InscatteringColors[kLayerCount];
    Distances m_Params0[kLayerCount];
    Density m_Params1[kLayerCount];
    float m_LightDirections[kLayerCount][4] = { { 0.0f, -1.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f, 0.0f } };
    float m_DirectionalColors[kLayerCount][4] = { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 0.0f, 1.0f } };
    float m_DirectionalDistances[kLayerCount] = {};
    uint32_t m_Calculable[kLayerCount] = {};
    uint32_t m_AlgorithmMix = 0;
    float m_PaddingB4[3] = {};
};

static_assert(offsetof(SystemCbHeightFog, m_Calculable) == 168);
static_assert(sizeof(SystemCbHeightFog) == 192);

struct SystemCbSkyTextureFog
{
    float m_StartDistance = 0.0f;
    float m_EndDistance = 0.0f;
    float m_ClipDistance = 0.0f;
    float m_Density = 0.0f;
    float m_Resolution[4] = { 1.0f, 1.0f, 1.0f, 1.0f }; // retail's
};

static_assert(sizeof(SystemCbSkyTextureFog) == 32);

struct SystemCbCubemapFog
{
    float m_LightDirection[3] = { 0.0f, -1.0f, 0.0f };
    float m_LightFalloff = 0.0f;
    Matrix3x4 m_Rotation; // back from the world into the cube
    float m_StartDistance = 0.0f;
    float m_EndDistance = 0.0f;
    float m_Density = 0.0f;
    float m_Padding4C = 0.0f;
};

static_assert(sizeof(SystemCbCubemapFog) == 80);

/**
 * @brief What System hands to every pass and material with fog in its shader: its slot 20, 0x1407E5B60 (read), returns these seven, in this
 * order. None of them is ever missing: for a fog that is not there the numbers are 0.
 */
struct FogConstants
{
    using View = rhi::RefPtr<rhi::ConstantBufferView>;

    View m_Branch;        // SystemCbFogsBranch
    View m_NoFogsBranch;  // the same with every fog off: for rs_fresnel_distortion, which shows a picture that has its fog already
    View m_Fog;           // SystemCbFog
    View m_HeightFog;     // SystemCbHeightFog
    View m_SkyTextureFog; // SystemCbSkyTextureFog
    View m_CubemapFog;    // SystemCbCubemapFog
    rhi::RefPtr<rhi::TextureView> m_Cubemap; // texCubemap
};

/** @brief The buffers behind FogConstants, filled once a frame. In retail the fogs' nodes and System share them. */
class FogBuffers
{
public:
    bool Initialize(rhi::Device& Device);

    /** @param FarClip of the camera: a fog without a distance of its own at which it ends ends there. */
    void Update(const gx::SceneFogs& Fogs, float FarClip, uint32_t FrameSlot);

    /** @brief Those of the last Update. */
    const FogConstants& GetConstants(void) const noexcept { return m_Constants; }

    static SystemCbFogsBranch MakeBranch(const gx::SceneFogs& Fogs) noexcept;
    static SystemCbFog MakeFog(const gx::SceneFog& Fog, float FarClip) noexcept;                // 0x1407DE970, 0x140073C3C (read)
    static SystemCbHeightFog MakeHeightFog(const gx::SceneHeightFog& Fog) noexcept;             // 0x1407DECE0 (read)
    static SystemCbSkyTextureFog MakeSkyTextureFog(const gx::SceneSkyTextureFog& Fog) noexcept; // 0x1407DF470 (read)
    static SystemCbCubemapFog MakeCubemapFog(const gx::SceneCubemapFog& Fog) noexcept;          // 0x1407DF810 (read)

private:
    gx::PassConstants<SystemCbFogsBranch> m_Branch;
    gx::PassConstants<SystemCbFogsBranch> m_NoFogsBranch;
    gx::PassConstants<SystemCbFog> m_Fog;
    gx::PassConstants<SystemCbHeightFog> m_HeightFog;
    gx::PassConstants<SystemCbSkyTextureFog> m_SkyTextureFog;
    gx::PassConstants<SystemCbCubemapFog> m_CubemapFog;
    rhi::RefPtr<rhi::TextureView> m_NoCubemap; // "dummy_cubemap", System +0x56C8
    FogConstants m_Constants;
};

} // namespace tp::rs

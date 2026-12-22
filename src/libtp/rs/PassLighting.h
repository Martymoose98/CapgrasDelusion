#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>

#include "libtp/gx/ConeShape.h"
#include "libtp/gx/SceneSpotLight.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::rs
{

/**
 * @brief The light that reaches the whole picture: the sun and the sky, added to what the lamps gave. Class name from RTTI (vtable
 * 0x140CFF2F8). Then the lamps that are drawn one by one, because they have shadows: the spot lights. Not built: those that shine to
 * all sides ("Draw PointLight"), which no level has.
 */
class PassLighting
{
public:
    /** @brief The bits of a shader's number, rs_df_lighting_p.0 to .127: which bit is added when, in 0x1408BA550 (read). */
    enum VariantFlag : uint32_t
    {
        Variant_AddsToTarget = 1 << 0,  // blended onto the light, instead of reading the light of the G-buffer
        Variant_LightProbes = 1 << 1,   // the sky's light goes through the probes of the map
        Variant_DiffuseCube = 1 << 2,   // the sky's soft light from texDiffuseLD instead of nine numbers; nothing in retail sets it
        Variant_GroupTexture = 1 << 3,  // the lamps' light from texGroupLight; off, since they are in the target already (0x1407EB1C0)
        Variant_SunShadow = 1 << 4,
        Variant_Sky = 1 << 5,
        Variant_Sun = 1 << 6,
        Variant_Count = 1 << 7,
    };

    /** @brief What it reads, all by the shader's names. What a frame does not have stays empty. */
    struct Inputs
    {
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution;
        rhi::RefPtr<rhi::ConstantBufferView> m_Light; // SystemCbLight
        std::array<rhi::RefPtr<rhi::TextureView>, 5> m_GBuffer;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        rhi::RefPtr<rhi::TextureView> m_SkinTable; // preintegrated_skin_lut

        rhi::RefPtr<rhi::ConstantBufferView> m_Shadow; // CbShadow
        rhi::RefPtr<rhi::TextureView> m_ShadowMask;

        rhi::RefPtr<rhi::TextureView> m_EnvironmentBrdf; // env_brdf
        rhi::RefPtr<rhi::TextureView> m_SkyReflection;   // texSpecularLD
        rhi::RefPtr<rhi::TextureView> m_SecondSkyReflection; // of the second sky: only for water, which is drawn later
        rhi::RefPtr<rhi::ConstantBufferView> m_LocalReflection;
        rhi::RefPtr<rhi::TextureView> m_LocalReflectionCube;

        rhi::RefPtr<rhi::ConstantBufferView> m_LightProbe;
        rhi::RefPtr<rhi::TextureView> m_ProbeIndirection;
        std::array<rhi::RefPtr<rhi::TextureView>, 3> m_ProbeCoefficients;

        std::span<const std::unique_ptr<gx::SceneSpotLight>> m_SpotLights;

        bool m_bHasSun = false;
        bool m_bHasSky = false;
        bool m_bHasProbes = false;
    };

    /** @brief The shaders come from the PACK when a frame first needs them. Retail makes all 128 in 0x1408BAE20 (read). */
    bool Initialize(rhi::Device& Device, fnd::SharedHandle<res::ResourcePack> Shaders);

    /** @brief The number of the shader for a frame. In 0x1408BA550 (read). */
    static uint32_t ChooseVariant(const Inputs& Sources) noexcept;

    /** @brief Adds to the target, wherever the depth is nearer than the far plane. 0x1408BB880 and 0x1408BA550 (read). */
    void Record(rhi::CommandList& Commands, const rhi::DrawLump& Target, const Inputs& Sources);

private:
    const ScreenProgram* GetProgram(uint32_t Variant);

    /** @brief For the shape of a lamp's light: added wherever something lies in front of its far side. */
    bool InitializeSpotLights(void);

    /** @brief The sun and the sky, over the whole picture. */
    void DrawScreen(rhi::CommandList& Commands, const Inputs& Sources);

    /** @brief 0x1408BAB40 (read). */
    void DrawSpotLight(rhi::CommandList& Commands, const Inputs& Sources, const gx::SceneSpotLight& Light);

    rhi::Device* m_pDevice = nullptr;
    fnd::SharedHandle<res::ResourcePack> m_Shaders;
    ScreenTriangle m_Triangle;
    std::array<ScreenProgram, Variant_Count> m_Programs;
    gx::ConeShape m_Cone;
    rhi::RefPtr<rhi::PipelineState> m_SpotState;
    rhi::RefPtr<rhi::DescriptorSetLayout> m_SpotLayout;
};

} // namespace tp::rs

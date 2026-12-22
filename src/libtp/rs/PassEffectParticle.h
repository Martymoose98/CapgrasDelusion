#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <tuple>

#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/effect_lib/EffectShaders.h"
#include "libtp/effect_lib/EffectTextures.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/math/KMath.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/PassShadow.h"
#include "libtp/rs/SunShadowViews.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/**
 * @brief The particles, blended onto the lit picture. Class name from RTTI (vtable 0x140CF8A18). It also does the sprites of
 * PassEffectDistortion (0x1408C1960), which comes right behind it: they only read another picture. Not built: the meshes among the
 * particles, which retail draws first.
 */
class PassEffectParticle
{
public:
    /** @brief What a frame gives to the pass. */
    struct Inputs
    {
        const effect_lib::EffectDrawList* m_pSprites = nullptr;
        const effect_lib::EffectTextures* m_pTextures = nullptr;
        const rhi::DrawLump* m_pTarget = nullptr;   // the lit picture and the depth
        rhi::RefPtr<rhi::TextureView> m_LinearDepth; // as a part of the camera's far distance
        rhi::RefPtr<rhi::TextureView> m_Picture;     // a copy of the lit picture, for sprites that bend it

        // For lit sprites.
        effect_lib::EffectLighting m_Lighting;
        float m_Exposure = 1.0f;
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        SunShadowViews m_Shadow;
        rhi::RefPtr<rhi::TextureView> m_ShadowVolume;
        rhi::RefPtr<rhi::ConstantBufferView> m_ShadowVolumeConstants;

        K_MATH::CMatrix m_ViewProjection;
        float m_Far = 1.0f;
        float m_FadeStart = 0.0f; // from the camera; from here to there every sprite is seen less and less
        float m_FadeEnd = 1.0f;
        CbDynamicResolution m_Resolution; // the part of the targets that the picture fills
        D3D11_VIEWPORT m_Viewport = {};
        D3D11_RECT m_Scissor = {};
    };

    /** @brief 0x1408A6230 (read) makes the pass, 0x14081D480 (read) all that belongs to the sprites. */
    bool Initialize(rhi::Device& Device);

    /** @brief 0x1408A67F0, and 0x14081F5D0 for the sprites (read). Does nothing without one. */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, uint32_t FrameSlot);

private:
    static constexpr uint32_t kFramesInFlight = 3;
    static constexpr uint32_t kMaxQuads = 8704; // as many runs as retail's buffers have; how many corners they have was not found

    /** @brief Shader, blend and test of the depth. */
    using PipelineKey = std::tuple<uint32_t, int32_t, int32_t>;

    struct Pipeline
    {
        rhi::RefPtr<rhi::PipelineState> m_State; // null for a kind that cannot be built
        rhi::RefPtr<rhi::DescriptorSetLayout> m_Layout;
    };

    /** @brief A pipeline is made when it is needed first; retail makes all 420 at the start. */
    const Pipeline& FindPipeline(const effect_lib::EffectRunKind& Kind);

    /** @brief 0x14082A940 (read). */
    void UpdateConstants(const Inputs& Sources, uint32_t FrameSlot);

    /** @brief What the lit shaders read on top of the others. The start of 0x14081F5D0 (read). */
    void SetLight(rhi::DescriptorSet& Set, const Inputs& Sources, uint32_t FrameSlot) const;

    rhi::Device* m_pDevice = nullptr;
    std::map<PipelineKey, Pipeline> m_Pipelines;
    rhi::RefPtr<rhi::Buffer> m_Vertices;
    rhi::RefPtr<rhi::Buffer> m_Constants;
    std::array<rhi::RefPtr<rhi::VertexBufferView>, kFramesInFlight> m_VertexViews;
    std::array<rhi::RefPtr<rhi::ConstantBufferView>, kFramesInFlight> m_ConstantViews;
    gx::PassConstants<effect_lib::EffectHarmonicConstants> m_SunLight;
    gx::PassConstants<effect_lib::EffectHarmonicConstants> m_OtherLight;
    gx::PassConstants<CbShadow> m_NoShadow;
};

} // namespace tp::rs

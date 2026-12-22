#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <tuple>

#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/effect_lib/EffectShaders.h"
#include "libtp/effect_lib/EffectTextures.h"
#include "libtp/math/KMath.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/**
 * @brief Draws lists of sprites for the passes that have some. In retail CEffectMan does that itself: 0x14081D480 makes what belongs to it,
 * 0x140821510 and 0x14081F5D0 draw one of its five lists (read). The name is ours.
 */
class EffectSpriteDrawer
{
public:
    /** @brief What a frame gives to all sprites. */
    struct Frame
    {
        const effect_lib::EffectTextures* m_pTextures = nullptr;
        K_MATH::CMatrix m_ViewProjection;
        float m_Far = 1.0f;
        float m_FadeStart = 0.0f; // from the camera; from here to there every sprite is seen less and less
        float m_FadeEnd = 1.0f;
        CbDynamicResolution m_Resolution; // the part of the targets that the picture fills
        D3D11_VIEWPORT m_Viewport = {};
        D3D11_RECT m_Scissor = {};
    };

    /** @brief What the pass itself gives to the sprites of a kind: the depth, light, a copy of the picture. */
    using Binder = std::function<void(rhi::DescriptorSet& Set, const effect_lib::EffectRunKind& Kind)>;

    /** @brief @param TargetCount how many pictures the pass writes. */
    bool Initialize(rhi::Device& Device, uint32_t TargetCount);

    /** @brief How the sprites of a kind are drawn: all of it but the shaders and the corners. A part of 0x14081D480 (read). */
    static rhi::PipelineDesc MakeState(const effect_lib::EffectRunKind& Kind, uint32_t TargetCount);

    /** @brief Draws the lists one after the other into Target. Once a frame. */
    void Record(rhi::CommandList& Commands, std::span<const effect_lib::EffectDrawList* const> Lists, const rhi::DrawLump& Target,
                const Frame& Sources, const Binder& Bind, uint32_t FrameSlot);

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
    void UpdateConstants(const Frame& Sources, uint32_t FrameSlot);

    /** @brief @param FirstQuad where the list begins among the corners of this frame. */
    void DrawList(rhi::CommandList& Commands, const effect_lib::EffectDrawList& List, uint32_t FirstQuad, const Frame& Sources,
                  const Binder& Bind, uint32_t FrameSlot);

    rhi::Device* m_pDevice = nullptr;
    uint32_t m_TargetCount = 1;
    std::map<PipelineKey, Pipeline> m_Pipelines;
    std::array<rhi::RefPtr<rhi::Sampler>, 2> m_Samplers; // "effect_sampler_l", which repeats a texture, and one that mirrors it
    rhi::RefPtr<rhi::Buffer> m_Vertices;
    rhi::RefPtr<rhi::Buffer> m_Constants;
    std::array<rhi::RefPtr<rhi::VertexBufferView>, kFramesInFlight> m_VertexViews;
    std::array<rhi::RefPtr<rhi::ConstantBufferView>, kFramesInFlight> m_ConstantViews;
};

} // namespace tp::rs

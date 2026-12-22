#pragma once

#include <cstdint>

#include "libtp/gx/PassConstants.h"
#include "libtp/rs/ComputePass.h"
#include "libtp/rs/PassShadow.h"
#include "libtp/rs/SunShadowViews.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief Where the cells of the shadow volume lie, by the shaders' reflection. */
struct CbShadowVolumeTexture
{
    uint32_t m_Resolution[3] = {};
    float m_TemporalRate = 0.0f; // how much of the last frame stays
    float m_InverseResolution[3] = {};
    float m_FarValue = 0.0f; // from here on what is not named in the comments is read by no shader of the PACKs that were looked at
    float m_FrustumCorner[3] = {};
    float m_FarDistance = 0.0f;
    float m_PreviousFrustumCorner[3] = {};
    float m_PreviousNearDistance = 0.0f;
    float m_NearDistance = 0.0f;
    float m_PreviousFarDistance = 0.0f;
    float m_FarFadeStartDistance = 0.0f;
    float m_Padding4C = 0.0f;
};

static_assert(sizeof(CbShadowVolumeTexture) == 80);

/**
 * @brief How much of the sun reaches each cell of a grid in front of the camera: 80 x 45 cells over the picture, 32 in depth. Class name from
 * RTTI (vtable 0x140D05558). Retail hands it to its effects (0x1407E7BA9, read), which are not built, so nothing reads it yet.
 */
class PassShadowVolumeTexture
{
public:
    // What System::CreatePasses asks for, 0x1407EB674 (read).
    static constexpr uint32_t kWidth = 80;
    static constexpr uint32_t kHeight = 45;
    static constexpr uint32_t kDepth = 32;

    static constexpr float kNearDistance = 0.1f;
    static constexpr float kFarDistance = 32.0f + kNearDistance; // 0x14151E2AC (read)

    /** @brief 0x1408C9BD0 (read). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& ResidentShaders);

    /**
     * @brief 0x1408C9DC0 (read). It runs before anything of the frame has been drawn.
     * @param Shadow so these are the last frame's; without constants everything is lit.
     */
    void Record(rhi::CommandList& Commands, const rhi::RefPtr<rhi::ConstantBufferView>& SceneView, const SystemCbScene& Scene,
                const SunShadowViews& Shadow, uint32_t FrameSlot);

    /**
     * @brief One channel, 125/126 in full sun: the blur divides by one more than it adds up, in retail too. And where its cells are.
     * 0x1408C9BC0 and 0x1408C9BB0 (read).
     */
    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_Kept.m_View; }
    const rhi::RefPtr<rhi::ConstantBufferView>& GetConstants(void) const noexcept { return m_ConstantView; }

private:
    struct Volume
    {
        rhi::RefPtr<rhi::UnorderedAccessView> m_Output;
        rhi::RefPtr<rhi::TextureView> m_View;

        bool Initialize(rhi::Device& Device);
    };

    static void Dispatch(rhi::CommandList& Commands, const ComputeProgram& Program, const rhi::DescriptorSet& Set);

    ComputeProgram m_Generate;
    ComputeProgram m_Blur;
    Volume m_Generated;
    Volume m_Kept; // from one frame to the next
    gx::PassConstants<CbShadowVolumeTexture> m_Constants;
    gx::PassConstants<CbShadow> m_NoShadow;
    rhi::RefPtr<rhi::ConstantBufferView> m_ConstantView;
    bool m_bHasHistory = false; // +0x17C
};

} // namespace tp::rs

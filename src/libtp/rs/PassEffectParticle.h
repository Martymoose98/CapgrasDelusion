#pragma once

#include <cstdint>
#include <span>

#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/effect_lib/EffectShaders.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/EffectSpriteDrawer.h"
#include "libtp/rs/PassShadow.h"
#include "libtp/rs/SunShadowViews.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/**
 * @brief The particles, drawn onto the lit picture: first those that hide what is behind them, then the blended ones. Class name from RTTI
 * (vtable 0x140CF8A18). It also does the sprites of PassEffectDistortion (0x1408C1960), which comes right behind it: they only read another
 * picture. Not built: the meshes among the particles, which retail draws first.
 */
class PassEffectParticle
{
public:
    static constexpr size_t kListCount = 3;

    /** @brief What a frame gives to the pass. */
    struct Inputs
    {
        std::span<const effect_lib::EffectDrawList* const> m_Lists; // up to kListCount, in the order in which they are drawn
        EffectSpriteDrawer::Frame m_Frame;
        const rhi::DrawLump* m_pTarget = nullptr;    // the lit picture and the depth
        rhi::RefPtr<rhi::TextureView> m_LinearDepth; // as a part of the camera's far distance
        rhi::RefPtr<rhi::TextureView> m_Picture;     // a copy of the lit picture, for sprites that bend it

        // For lit sprites.
        effect_lib::EffectLighting m_Lighting;
        float m_Exposure = 1.0f;
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        SunShadowViews m_Shadow;
        rhi::RefPtr<rhi::TextureView> m_ShadowVolume;
        rhi::RefPtr<rhi::ConstantBufferView> m_ShadowVolumeConstants;
    };

    /** @brief 0x1408A6230 (read). */
    bool Initialize(rhi::Device& Device);

    /** @brief 0x1408A67F0 with 0x140835290 (read), which asks for the lists 0, 2 and 3. */
    void Record(rhi::CommandList& Commands, const Inputs& Sources, uint32_t FrameSlot);

private:
    /** @brief What the lit shaders read on top of the others. The start of 0x14081F5D0 (read). */
    void SetLight(rhi::DescriptorSet& Set, const Inputs& Sources, uint32_t FrameSlot) const;

    EffectSpriteDrawer m_Drawer;
    gx::PassConstants<effect_lib::EffectHarmonicConstants> m_SunLight;
    gx::PassConstants<effect_lib::EffectHarmonicConstants> m_OtherLight;
    gx::PassConstants<CbShadow> m_NoShadow;
};

} // namespace tp::rs

#pragma once

#include <cstdint>

#include "libtp/effect_lib/EffectDrawList.h"
#include "libtp/gx/MeshLightmap.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Device.h"
#include "libtp/rs/EffectSpriteDrawer.h"

namespace tp::rs
{

/**
 * @brief Sprites that are surfaces: they go into the G-buffer like meshes and are lit with them, stones that fly for example. Class name
 * from RTTI (vtable 0x140CF7CC8).
 */
class PassEffectGBuffer
{
public:
    struct Inputs
    {
        const effect_lib::EffectDrawList* m_pSprites = nullptr;
        EffectSpriteDrawer::Frame m_Frame;
        const rhi::DrawLump* m_pTarget = nullptr;    // the G-buffer and the depth
        rhi::RefPtr<rhi::TextureView> m_LinearDepth; // of the meshes, before these sprites
        rhi::RefPtr<rhi::ConstantBufferView> m_Scene;
        rhi::RefPtr<rhi::ConstantBufferView> m_LightProbe;
        const gx::IndirectLight* m_pIndirectLight = nullptr;
    };

    /** @brief 0x1408A4900 (read). @param TargetCount the pictures of the G-buffer. */
    bool Initialize(rhi::Device& Device, uint32_t TargetCount) { return m_Drawer.Initialize(Device, TargetCount); }

    /** @brief 0x1408A4F90 with 0x140835010 (read). Does nothing without a sprite. @return whether something was drawn. */
    bool Record(rhi::CommandList& Commands, const Inputs& Sources, uint32_t FrameSlot);

private:
    /** @brief The light of the probes, or black if the map has none. 0x1408A4D40 (read). */
    static void SetProbes(rhi::DescriptorSet& Set, const Inputs& Sources);

    EffectSpriteDrawer m_Drawer;
};

} // namespace tp::rs

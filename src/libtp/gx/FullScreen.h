#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief The PACKs that the renderer's own shaders are in. They have to outlive whoever keeps the list. */
using ShaderPacks = std::span<const res::ResourcePack* const>;

/** @brief The shader called FileName ("pfx_vv.shbin") of the first PACK that has it; null, with a line in the log, when none does. */
rhi::RefPtr<rhi::Shader> FindShader(ShaderPacks Packs, const char* FileName);

/**
 * @brief What all passes over the whole picture share: one triangle that covers it, and four samplers. PfxSystem has it at +0x1188, filled
 * by 0x1408F0920 (read). The name is ours.
 */
class FullScreen
{
public:
    /** @brief In retail's order, +0x60 to +0x78: "PfxLinearSmp", "PfxPointSmp", "PfxLinearClamp" and "PfxPointClamp". */
    enum class SamplerKind : uint32_t
    {
        LinearWrap,
        PointWrap,
        LinearClamp,
        PointClamp,
        Count,
    };

    bool Initialize(rhi::Device& Device);

    /** @brief Fills the viewport. 0x1408F04E0 (read). */
    void Draw(rhi::CommandList& Commands) const;

    const rhi::RefPtr<rhi::Sampler>& GetSampler(SamplerKind Wanted) const noexcept { return m_Samplers[static_cast<size_t>(Wanted)]; }

private:
    rhi::RefPtr<rhi::VertexBufferView> m_Triangle;
    std::array<rhi::RefPtr<rhi::Sampler>, static_cast<size_t>(SamplerKind::Count)> m_Samplers;
};

/** @brief A pixel shader behind pfx_vv, with its registers by name. Retail's, 24 bytes, is made by 0x14090C090 (read); the name is ours. */
struct FullScreenProgram
{
    rhi::RefPtr<rhi::PipelineState> m_State;
    rhi::RefPtr<rhi::DescriptorSetLayout> m_Layout;

    bool Initialize(rhi::Device& Device, ShaderPacks Packs, const char* PixelShaderName, rhi::BlendMode Blend = rhi::BlendMode::Opaque);

    /** @brief A set in which nothing is bound yet. */
    rhi::RefPtr<rhi::DescriptorSet> CreateSet(void) const;

    /** @brief Inside of a render pass. What the set has bound is free again afterwards. 0x14090C150 with 0x1408F04E0 (read). */
    void Draw(rhi::CommandList& Commands, const FullScreen& Screen, const rhi::DescriptorSet& Set) const;
};

/** @brief A picture that one pass draws and the next one reads. Either side may be missing, for one that comes from or goes elsewhere. */
struct PictureTarget
{
    rhi::RefPtr<rhi::TextureView> m_View;
    rhi::RefPtr<rhi::DrawLump> m_Lump;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;

    bool Initialize(rhi::Device& Device, const char* Name, rhi::Format Format, uint32_t Width, uint32_t Height);

    /** @brief Opens a render pass over all of it. 0x1408F0EE0 (read), which sets the same rectangle for the scissors. */
    void Begin(rhi::CommandList& Commands) const;
};

/** @brief A viewport with the full range of depths. */
void SetViewport(rhi::CommandList& Commands, float X, float Y, float Width, float Height);

} // namespace tp::gx

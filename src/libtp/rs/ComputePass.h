#pragma once

#include <cstdint>

#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/DescriptorSet.h"
#include "libtp/rhi/Device.h"

namespace tp::rs
{

/** @brief One of the renderer's own compute shaders with its registers by name. Ours; retail's passes each keep the same three objects. */
struct ComputeProgram
{
    rhi::RefPtr<rhi::PipelineState> m_State;
    rhi::RefPtr<rhi::DescriptorSetLayout> m_Layout;

    /** @brief False when the PACK does not have the shader ("linear_depth_c.shbin"). */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, const char* FileName);

    /** @brief A set in which nothing is bound yet. */
    rhi::RefPtr<rhi::DescriptorSet> CreateSet(void) const;

    /** @brief As many groups of GroupSize x GroupSize as cover the picture. */
    void Dispatch(rhi::CommandList& Commands, const rhi::DescriptorSet& Set, uint32_t Width, uint32_t Height) const;

    static constexpr uint32_t kGroupSize = 16;
};

/** @brief A picture that a compute shader writes, and others read or draw into. */
struct ComputeTarget
{
    rhi::RefPtr<rhi::UnorderedAccessView> m_Output;
    rhi::RefPtr<rhi::RenderTargetView> m_Target;
    rhi::RefPtr<rhi::TextureView> m_View;

    bool Initialize(rhi::Device& Device, const char* Name, rhi::Format Format, uint32_t Width, uint32_t Height);
};

} // namespace tp::rs

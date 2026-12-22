#pragma once

#include <cstdint>

#include "libtp/rs/ComputePass.h"

namespace tp::rs
{

/**
 * @brief The depth as a distance: 1 at the far plane, in a straight line. Class name from RTTI (vtable 0x140CF8F18). Retail has two of them:
 * one behind the G-buffer, and one behind the decals that also makes a picture of half the size, the farthest of every four pixels.
 */
class PassLinearDepthCompute
{
public:
    static constexpr uint32_t kFramesInFlight = 2;

    /** @brief 0x1408A7670. */
    bool Initialize(rhi::Device& Device, const res::ResourcePack& Shaders, bool MakesHalf = false);
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /** @brief 0x1408A77C0; what it writes is read in the shaders. */
    void Record(rhi::CommandList& Commands, rhi::Device& Device, const rhi::RefPtr<rhi::TextureView>& Depth, float Near, float Far,
                uint32_t FrameSlot);

    const rhi::RefPtr<rhi::TextureView>& GetResult(void) const noexcept { return m_Target.m_View; }
    const rhi::RefPtr<rhi::TextureView>& GetHalf(void) const noexcept { return m_Half.m_View; } // null without MakesHalf

private:
    ComputeProgram m_Program;
    bool m_bMakesHalf = false;
    ComputeTarget m_Target;
    ComputeTarget m_Half;
    rhi::RefPtr<rhi::Buffer> m_Constants; // CbLinearDepthCompute
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
};

} // namespace tp::rs

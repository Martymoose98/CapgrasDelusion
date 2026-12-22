#pragma once

#include <cstdint>

#include "libtp/gx/PfxSystem.h"

namespace tp::rs
{

/** @brief The post effects at their place in the frame, in front of the UI. Class name from RTTI (vtable 0x140CFC990). */
class PassPostProcess
{
public:
    struct Inputs
    {
        rhi::RefPtr<rhi::TextureView> m_Light; // the lit scene: linear, exposed
        rhi::RefPtr<rhi::TextureView> m_Depth;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
    };

    /** @brief The finished picture, 10 bits a colour, linear. Target 10 of the frame, 0x1407EC6D0 (read). */
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /** @brief 0x1408B1F00 (read). Retail also hands over a half-size picture (target 23). */
    void Record(rhi::CommandList& Commands, gx::PfxSystem& Effects, const Inputs& Sources, uint32_t FrameSlot);

    /** @brief The UI is drawn into it as well; then PassOETF brings it to the window. */
    const gx::PictureTarget& GetResult(void) const noexcept { return m_Target; }

private:
    gx::PictureTarget m_Target;
};

} // namespace tp::rs

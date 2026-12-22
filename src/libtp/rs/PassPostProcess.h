#pragma once

#include <cstdint>

#include "libtp/gx/PfxSystem.h"
#include "libtp/rs/SystemBuffers.h"

namespace tp::rs
{

/** @brief The post effects at their place in the frame, in front of the UI. Class name from RTTI (vtable 0x140CFC990). */
class PassPostProcess
{
public:
    struct Inputs
    {
        const SystemCbScene* m_pScene = nullptr;
        rhi::RefPtr<rhi::TextureView> m_Light; // the lit scene: linear, exposed
        rhi::RefPtr<rhi::TextureView> m_Depth;
        rhi::RefPtr<rhi::TextureView> m_LinearDepth;
        gx::PictureTarget m_MeasuredLight;                 // target 23, PassPseudoLightAccumBuffer's
        rhi::RefPtr<rhi::ConstantBufferView> m_Resolution; // CbDynamicResolution
        float m_ResolutionScale = 1.0f;
    };

    /** @brief The finished picture, 10 bits a colour, linear. Target 10 of the frame, 0x1407EC6D0 (read). */
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /** @brief 0x1408B1F00 (read). */
    void Record(rhi::CommandList& Commands, gx::PfxSystem& Effects, const Inputs& Sources, uint32_t FrameSlot);

    /** @brief The UI is drawn into it as well; then PassOETF brings it to the window. */
    const gx::PictureTarget& GetResult(void) const noexcept { return m_Target; }

private:
    gx::PictureTarget m_Target;
};

} // namespace tp::rs

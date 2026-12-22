#pragma once

#include <cstdint>

#include "libtp/gx/PfxSystem.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::rs
{

/**
 * @brief Darkens the lit scene where little of the sky is to be seen: all of its light, that of lamps as well. Class name from RTTI (vtable
 * 0x140CF9348). Retail leaves the drawing to PfxSystem (its slot 9, 0x140895960, and 0x140903A30, read); here it is all in one place.
 */
class PassSSAOComposite
{
public:
    /** @brief 0x1408A7D60; the shader is one of tp::gx::SsaoPass's. */
    bool Initialize(rhi::Device& Device, const gx::PfxSystem& Effects);

    /**
     * @brief 0x1408A7DC0 (read).
     * @param Mask PassSsaoCompute's result.
     * @param Light the target of the lit scene without a depth.
     */
    void Record(rhi::CommandList& Commands, const rhi::RefPtr<rhi::TextureView>& Mask,
                const rhi::RefPtr<rhi::ConstantBufferView>& Resolution, const rhi::DrawLump& Light, uint32_t Width, uint32_t Height) const;

private:
    ScreenProgram m_Program;
    ScreenTriangle m_Triangle;
};

} // namespace tp::rs

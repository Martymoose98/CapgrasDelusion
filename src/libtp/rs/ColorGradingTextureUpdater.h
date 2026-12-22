#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/PfxSettings.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/rhi/Device.h"

namespace tp::rs
{

/**
 * @brief The curves of a ColorGradingSetting as a table that a shader can look colours up in. Class name from RTTI (vtable 0x140CE3BB0), a
 * node of retail's scene; here tp::rs::System holds it.
 */
class ColorGradingTextureUpdater
{
public:
    /**
     * @brief Brings the table up to date. No pass may be open. Null when the setting is off or there is no memory. 0x1407E0A30 (read),
     * which fills it in every frame; this one does when the curves have changed.
     */
    const rhi::RefPtr<rhi::TextureView>& Record(rhi::Device& Device, rhi::CommandList& Commands, const gx::ColorGradingSetting& Setting,
                                                uint32_t FrameSlot);

private:
    static constexpr uint32_t kFramesInFlight = 2;

    bool Initialize(rhi::Device& Device);
    void Fill(rhi::Texture& Copy, const gx::ColorGradingSetting& Setting) const;

    rhi::RefPtr<rhi::Texture> m_Texture; // "color_grading_lut"
    rhi::RefPtr<rhi::TextureView> m_View;
    std::array<rhi::RefPtr<rhi::Texture>, kFramesInFlight> m_Copies; // in memory that the CPU writes
    gx::ColorGradingSetting m_Filled;                                // what the table holds; off as long as it holds nothing
};

} // namespace tp::rs

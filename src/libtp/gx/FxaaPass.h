#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of the pfx_fxaa shaders, by their reflection. Only the one of quality 0 reads the last two. */
struct CbFxaaParam
{
    float m_Screen[4] = {};        // the size and one through it
    float m_FrameOptions[4] = {};  // half a pixel to the four corners
    float m_FrameOptions2[4] = {}; // a whole one
};

/** @brief Smooths the edges that it finds in the finished picture. Class name from RTTI. */
class FxaaPass final : public PfxPassBase<1, 1>
{
public:
    FxaaPass(void) noexcept : PfxPassBase({ PfxSlot::Color }, { PfxSlot::Color }) {} // 0x1408F4880 (read)

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408F4A90 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408F4C00 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408F4A30 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408F4A10 (read)

private:
    static constexpr uint32_t kQualityCount = 4;

    std::array<rs::ScreenProgram, kQualityCount> m_Programs;
    PassConstants<CbFxaaParam> m_Constants;
};

} // namespace tp::gx

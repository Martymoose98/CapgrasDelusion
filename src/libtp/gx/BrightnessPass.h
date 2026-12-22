#pragma once

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of pfx_bloom_brightness_p, by its reflection. */
struct CbBloomBrightness
{
    float m_Threshold = 0.0f;
    float m_UpperLimit = 0.0f;
    float m_Intensity = 0.0f; // the shader does not read it
    float m_PaddingC = 0.0f;
};

/**
 * @brief What a bloom, the light streaks and the light shafts start from: the light above a threshold, at half the size. A pixel's own
 * light and that of its four neighbours count without the brightest and the darkest of them, so that a single pixel does not flicker. Class
 * name from RTTI (vtable 0x140D0AF70).
 */
class BrightnessPass final : public PfxPassBase<1, 1>
{
public:
    static constexpr float kScale = 0.5f; // 0x1409010B0 (read)

    BrightnessPass(void) noexcept : PfxPassBase({ PfxSlot::ColorBeforeBloom }, { PfxSlot::Brightness }) {} // 0x140900F30 (read)

    bool Initialize(PfxSystem& Owner) override;                          // 0x140901150 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x140901250 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1409010B0 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x140901070 (read): for the light streaks and shafts, too

private:
    rs::ScreenProgram m_Program;
    PassConstants<CbBloomBrightness> m_Constants;
};

} // namespace tp::gx

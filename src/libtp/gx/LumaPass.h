#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of pfx_luma_measure_p, by its reflection. */
struct CbLumaMeasure
{
    float m_Center[2] = {};
    float m_Area = 0.0f;
    float m_CenterWeight = 0.0f;
};

/**
 * @brief Measures how bright the picture is, for the exposure of the frames to come: the mean of 64 x 64 places, each of them of 16 samples,
 * which the CPU gets to see. The picture is not the chain's own but one of half the size, made right behind the lighting
 * (PassPseudoLightAccumBuffer). Class name from RTTI.
 *
 * Not built: the mean of the logarithms (pfx_luma_log_measure_p). Retail has a switch for it, 0x1451A7588, that nothing sets (inferred).
 */
class LumaPass final : public PfxPassBase<1, 1>
{
public:
    LumaPass(void) noexcept : PfxPassBase({ PfxSlot::Color }, { PfxSlot::Luminance }) {} // 0x1408F1B60 (read)

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408F20A0 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408F2A10 (read)
    void Finalize(void) override;

    /**
     * @brief +0x2A4: the mean of the picture two frames before the last Execute, exposed as that one was; 0 while nothing is to be measured
     * (read). Empty until the first one is there; that is ours, retail has a 0 then.
     */
    std::optional<float> GetLuminance(void) const noexcept { return m_Luminance; }

    /** @brief In 0x1408F2CE7 (read): within the limits that the shader can work with. */
    static CbLumaMeasure MakeConstants(const LuminanceMeasure& Measure) noexcept;

private:
    static constexpr uint32_t kFramesInFlight = PassConstants<CbLumaMeasure>::kFramesInFlight;
    static constexpr uint32_t kAverageCount = 3; // 64 to 16, to 4, to 1

    /** @brief One step: Source into Target. */
    void Reduce(PfxSystem& Owner, rhi::CommandList& Commands, const rs::ScreenProgram& Program, const char* TextureName,
                const rhi::RefPtr<rhi::TextureView>& Source, const PictureTarget& Target,
                const rhi::RefPtr<rhi::ConstantBufferView>& Constants = {});

    rs::ScreenProgram m_Copy;
    rs::ScreenProgram m_Measure;
    rs::ScreenProgram m_Average;
    PassConstants<CbLumaMeasure> m_Constants;
    PictureTarget m_Small;
    PictureTarget m_Places;
    std::array<PictureTarget, kAverageCount> m_Means;
    std::array<rhi::RefPtr<rhi::Texture>, kFramesInFlight> m_Readback; // "luma_readback_tex_%d"
    uint32_t m_MeasuredFrames = 0;                                     // since it was switched on
    std::optional<float> m_Luminance;
};

} // namespace tp::gx

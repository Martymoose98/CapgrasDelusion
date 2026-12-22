#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief CbBlur of the pfx_gauss shaders: up to 16 samples; two of the offsets share a register. */
struct CbBlur
{
    static constexpr uint32_t kMaxSamples = 16;

    float m_Weights[kMaxSamples] = {};
    float m_Offsets[kMaxSamples][2] = {};
};

/** @brief The numbers of pfx_bloom_weighted_composite_p, by its reflection. */
struct CbBloomWeightedComposite
{
    float m_SourceSize[2] = {};
    float m_SourcePixel[2] = {};
    float m_Weight = 1.0f;
    float m_Padding14[3] = {};
};

/** @brief The numbers of pfx_kawase_bloom_composite_p, by its reflection. */
struct CbBloomComposite
{
    float m_Threshold = 0.0f; // the shader does not read the first two
    float m_ExposureScale = 1.0f;
    float m_Intensity = 0.0f;
    float m_BlurRate = 0.0f;
    float m_BaseRate = 1.0f;
    float m_Padding14[3] = {};
};

/**
 * @brief The light round what is bright: the bright parts of the picture, blurred at four sizes, the smaller ones added to the larger, and
 * the sum mixed with the picture. Class name from RTTI (vtable 0x140D0AB28).
 */
class KawaseBloomPass final : public PfxPassBase<2, 1>
{
public:
    static constexpr uint32_t kLevelCount = 4;
    static constexpr auto kBlurFormat = static_cast<rhi::Format>(43); // R11G11B10_FLOAT, 0x1408FF187 (read)

    KawaseBloomPass(void) noexcept : PfxPassBase({ PfxSlot::Color, PfxSlot::Brightness }, { PfxSlot::Color }) {} // 0x1408FE7B0 (read)

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408FEBD0 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408FEF50 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408FEB40 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408FEB20 (read)

    /**
     * @brief The weights of a Gauss curve, which add up to 1, and where its samples lie: in the middle, and half a pixel, one and a half and
     * so on to both sides, so that one sample reads two pixels. 0x1408FF870 (read).
     * @param SampleCount 5, 7 or 15.
     * @param Deviation of the curve, in pixels of a picture of this size.
     */
    static CbBlur MakeGauss(uint32_t SampleCount, uint32_t Width, uint32_t Height, bool IsDown, float Deviation) noexcept;

    /** @brief What the four sizes count together when all are added up: 1 + w + w^2 + w^3. In 0x1408FF547 (read). */
    static float GetWeightSum(float LevelWeight) noexcept;

private:
    static constexpr uint32_t kGaussCount = 3;

    std::array<rs::ScreenProgram, kGaussCount> m_Gauss;
    rs::ScreenProgram m_Upscale;
    rs::ScreenProgram m_Composite;
    std::array<PassConstants<CbBlur>, 2 * kLevelCount> m_BlurConstants;                  // +0x80
    std::array<PassConstants<CbBloomWeightedComposite>, kLevelCount> m_UpscaleConstants; // +0x1A0; the first is not used
    PassConstants<CbBloomComposite> m_CompositeConstants;                                // +0x180
};

} // namespace tp::gx

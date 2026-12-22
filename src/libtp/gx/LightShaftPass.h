#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/math/KMath.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of pfx_light_shaft_mask_p, by its reflection. */
struct CbLightShaftMask
{
    float m_DepthThreshold = 0.0f;
    float m_NearClip = 0.0f; // the shader does not read these two
    float m_FarClip = 0.0f;
    float m_NoiseFrequency = 0.0f;
    float m_Center[2] = {};
    float m_Padding18[2] = {};
};

/** @brief The numbers of pfx_light_shaft_blur_p, by its reflection. */
struct CbLightShaftBlur
{
    static constexpr uint32_t kSampleCount = 8;

    float m_Strength = 0.0f;
    float m_Padding4[3] = {};
    float m_Center[2] = {};
    float m_Aspect = 1.0f;
    float m_SquaredRadius = 0.0f;
    float m_Samples[kSampleCount]
                   [4] = {}; // how much of the way to the centre, twice; the weight; the intensity, only that of the first counts
};

/**
 * @brief Shafts of light: what is bright in the sky, blurred four times towards the place on the screen where the light comes from, and
 * added to the picture. Class name from RTTI (vtable 0x140D0A7B8).
 */
class LightShaftPass final : public PfxPassBase<3, 1>
{
public:
    static constexpr uint32_t kBlurCount = 4;

    /** @brief Where the light is on the screen, from 0 to 1, and how much of it counts. */
    struct Place
    {
        float m_Center[2] = {};
        float m_Strength = 0.0f; // 0: nothing is drawn
    };

    LightShaftPass(void) noexcept : PfxPassBase({ PfxSlot::Color, PfxSlot::Depth, PfxSlot::Brightness }, { PfxSlot::Color }) {}

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408FD4D0 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408FD860 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408FAA40 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408FD4B0 (read)

    /** @brief In 0x1408FD860 (read). */
    static Place Locate(const LightShaftSetting& Setting, const K_MATH::CMatrix& View, const K_MATH::CMatrix& Projection) noexcept;

    /** @brief One of the four blurs, over a picture of this size. In 0x1408FD860 (read). */
    static CbLightShaftBlur MakeBlur(uint32_t Index, const LightShaftSetting& Setting, const Place& Light, uint32_t Width,
                                     uint32_t Height) noexcept;

private:
    rs::ScreenProgram m_Mask;                                                // +0x88
    rs::ScreenProgram m_Add;                                                 // +0xA0
    rs::ScreenProgram m_Blur;                                                // +0xB8
    rs::ScreenProgram m_Copy;                                                // +0xD0
    rs::ScreenProgram m_Enlarge;                                             // +0xE8
    PassConstants<CbLightShaftMask> m_MaskConstants;                         // +0x120
    std::array<PassConstants<CbLightShaftBlur>, kBlurCount> m_BlurConstants; // +0x140
};

} // namespace tp::gx

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The brightest and the darkest that the screen can show, in nits, as the player has set them up. */
struct DisplayRange
{
    float m_Brightest = 600.0f; // the initial values of CalibrationPass, 0x1409045D0 (read)
    float m_Darkest = 0.0f;
};

/** @brief The curves' numbers. The names and the layout are the shader's own, by its reflection. */
struct CbTonemap
{
    float m_MaxLuminance = 1.0f;  // the brightest that the screen shows; 1 but for HDR
    float m_BaseLuminance = 1.0f; // all light is multiplied by it
    float m_Exposure = 1.0f;
    float m_Contrast = 0.0f;
    float m_MidStart = 0.0f;
    float m_MidLength = 0.0f;
    float m_Toe = 0.0f;
    float m_ToeOffset = 0.0f;
    float m_Mask[2] = {}; // the part of the screen, from the upper left corner, that the base luminance leaves alone: only for calibrating
    float m_InuiBranch = 0.0f;
    float m_InuiSlope = 0.0f;
    float m_InuiA = 0.0f;
    float m_InuiM = 0.0f;
    float m_InuiS = 0.0f;
    float m_MinLuminance = 0.0f;
    float m_UserGamma = 1.0f;
    float m_Padding44[3] = {};
};

static_assert(offsetof(CbTonemap, m_UserGamma) == 64);

/** @brief Two hyperbolas, y = OffsetY - 1 / ((x + OffsetX) * Mul), with a straight line between them and one behind them. */
struct CbFourPointToneCurve
{
    float m_ToeOffsetX = 0.0f;
    float m_ToeOffsetY = 0.0f;
    float m_ToeMul = 0.0f;
    float m_MidStartX = 0.0f;
    float m_MidStartY = 0.0f;
    float m_MidEndX = 0.0f;
    float m_MidEndY = 0.0f;
    float m_MidGrad = 0.0f;
    float m_ShoulderOffsetX = 0.0f;
    float m_ShoulderOffsetY = 0.0f;
    float m_ShoulderMul = 0.0f;
    float m_TopStartX = 0.0f;
    float m_TopStartY = 0.0f;
    float m_TopGrad = 0.0f;
    uint32_t m_bApplyRgbIndependent = 0;
    float m_Padding3C = 0.0f;
};

static_assert(sizeof(CbFourPointToneCurve) == 64);

/** @brief The colour that grows across the screen, by the shader's reflection. */
struct CbTonemapPostProcess
{
    float m_Direction[2] = { 0.0f, 1.0f };
    float m_Offset = 0.0f;
    float m_InverseBandRange = 1.0f;
    float m_Color[3] = {};
    float m_Exponent = 1.0f;
    uint32_t m_bShines = 0;
    float m_Padding24[3] = {};
};

static_assert(sizeof(CbTonemapPostProcess) == 48);

/**
 * @brief The last pass of the chain: from light without limits to what the screen can show, with one of three curves or none. Its result is
 * still linear. Class name from RTTI (vtable 0x140D0AD20).
 */
class DisplayMapPass final : public PfxPassBase<2, 1>
{
public:
    /** @brief pfx_displaymap_p.0 to .95: four choices in one number. */
    static constexpr uint32_t kPermutationCount = 96;

    /** @brief 0x1408FFCB0 (read). It is given the luminance, too, but only lets go of it. */
    DisplayMapPass(void) noexcept : PfxPassBase({ PfxSlot::Color, PfxSlot::Luminance }, { PfxSlot::Color }) {}

    /** @brief 0x1408FFED0 (read), which loads all 96 shaders; ours loads one when it is first needed. */
    bool Initialize(PfxSystem& Owner) override;

    /** @brief 0x140900090 (read). Into the chain's own target, not into one that is borrowed. */
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override;

    void Finalize(void) override; // 0x140900000 (read)

    /** @brief Which shader the settings ask for. In 0x140900090 (read). */
    static uint32_t GetPermutation(const PfxSettings& Settings) noexcept;

    /** @brief In 0x140900090 (read). */
    static CbTonemap MakeTonemap(const PfxSettings& Settings, const DisplayRange& Range) noexcept;
    static CbTonemapPostProcess MakeGradient(const ScreenGradientSetting& Setting) noexcept;

    /** @brief 0x1408781D0 (read): the hyperbolas go through the points and take on the slope of the line between the first two. */
    static CbFourPointToneCurve MakeFourPointCurve(const DisplayMapSetting& Setting) noexcept;

private:
    std::array<rs::ScreenProgram, kPermutationCount> m_Programs;
    rhi::RefPtr<rhi::Buffer> m_Tonemap;
    rhi::RefPtr<rhi::Buffer> m_FourPointCurve;
    rhi::RefPtr<rhi::Buffer> m_Gradient;
};

} // namespace tp::gx

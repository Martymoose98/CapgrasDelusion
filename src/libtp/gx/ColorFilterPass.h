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

/** @brief The numbers of pfx_color_filter_p for its table of colours, by its reflection. */
struct CbColorGrading
{
    float m_TableSize[3] = {};
    float m_MaxRange = 0.0f;
};

/** @brief Those for the row of colours. */
struct CbGradationMap
{
    float m_GreatestLuma = 0.0f;
    float m_LeastLuma = 0.0f;
    float m_BlendFactor = 0.0f;
    float m_Gamma = 0.0f;
};

/** @brief Those for the blur that runs away from a place. */
struct CbRadialBlur
{
    float m_Center[2] = {};
    float m_Unused08 = 0.0f;
    float m_Length = 0.0f;
    float m_UvOffset[2] = {}; // where the picture lies in its texture
    float m_UvScale[2] = { 1.0f, 1.0f };
    float m_AspectRatio = 1.0f; // the shader does not read it
    float m_IsRadial = 1.0f;    // 0: the place is a direction
    float m_DistancePower = 1.0f;
    float m_BlendFactor = 0.0f;
};

static_assert(sizeof(CbRadialBlur) == 48);

/**
 * @brief What changes the colours of the picture, in one draw: a matrix, then a row of colours by the brightness, then a table of curves.
 * Class name from RTTI (vtable 0x140D0A478).
 *
 * The shader comes in 32 kinds, one for every choice of five things. A blur that runs away from a place on the screen is one of them: code
 * of the game asks for it. One is not built: colours that drift apart towards the edges (+284 to +295), which nothing in the game does.
 * Nobody writes that setting (measured).
 */
class ColorFilterPass final : public PfxPassBase<1, 1>
{
public:
    ColorFilterPass(void) noexcept : PfxPassBase({ PfxSlot::Color }, { PfxSlot::Color }) {}

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408FC7B0 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408FC990 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408F8F40 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408FBE70 (read)

    /** @brief The matrix that a colour with a 1 behind it is multiplied by. 0x1408FBEE0 (read), with two mistakes of retail's: see there. */
    static K_MATH::CMatrix MakeMatrix(const ColorFilterSetting& Setting) noexcept;

private:
    static constexpr uint32_t kProgramCount = 32;

    std::array<rs::ScreenProgram, kProgramCount> m_Programs; // +0x70: only those that are built
    PassConstants<K_MATH::CMatrix> m_Matrix;                 // +0x370
    PassConstants<CbRadialBlur> m_RadialBlur;                // +0x3B0
    PassConstants<CbGradationMap> m_Gradation;               // +0x3D0
    PassConstants<CbColorGrading> m_Grading;                 // +0x3F0
};

} // namespace tp::gx

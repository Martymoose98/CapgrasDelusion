#pragma once

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The numbers of pfx_heat_shimmer_p, by its reflection. */
struct CbHeatShimmer
{
    float m_Scale0[2] = {};
    float m_Offset0[2] = {};
    float m_Scale1[2] = {};
    float m_Offset1[2] = {};
    float m_Strength[2] = {};
    float m_ClipNearFar[2] = {};
    float m_ResolutionScale = 1.0f;
    float m_StartDistance = 0.0f;
    float m_InterpolateDistance = 0.0f;
    float m_Padding3C = 0.0f;
};

static_assert(sizeof(CbHeatShimmer) == 64);

/**
 * @brief What is far away trembles in hot air: every pixel shows a place a little beside it, unless something close would show there. Class
 * name from RTTI (vtable 0x140D0BF30).
 */
class HeatShimmerPass final : public PfxPassBase<2, 1>
{
public:
    HeatShimmerPass(void) noexcept : PfxPassBase({ PfxSlot::Color, PfxSlot::LinearDepth }, { PfxSlot::Color }) {} // 0x140906540 (read)

    bool Initialize(PfxSystem& Owner) override;                          // 0x1409066C0 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1409067C0 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1409066A0 (read)

private:
    rs::ScreenProgram m_Program;
    PassConstants<CbHeatShimmer> m_Constants;
    float m_Offsets[2] = {}; // +0xB8: how far each of the two has run
};

} // namespace tp::gx

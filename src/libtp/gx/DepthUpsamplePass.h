#pragma once

#include "libtp/gx/IPfxPass.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/**
 * @brief While the scene is drawn smaller, it lies in the upper left corner of its targets. This spreads the depth over the whole picture
 * for the passes behind it; TaaPass does that for the colours. Class name from RTTI.
 */
class DepthUpsamplePass final : public PfxPassBase<1, 1>
{
public:
    DepthUpsamplePass(void) noexcept : PfxPassBase({ PfxSlot::Depth }, { PfxSlot::Depth }) {}

    bool Initialize(PfxSystem& Owner) override;
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x140901DA0 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x140901CE0 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x140901C80 (read)

private:
    rs::ScreenProgram m_Program;
};

} // namespace tp::gx

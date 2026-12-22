#pragma once

#include "libtp/gx/IPfxPass.h"
#include "libtp/gx/PassConstants.h"
#include "libtp/gx/PfxSettings.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/**
 * @brief How far every pixel has moved since the last picture, in parts of the picture, because the camera moves: from the depth alone, so
 * that what moves by itself counts as standing still. Class name from RTTI. With the settings that the game has nobody reads it: only
 * TaaPass from quality 1 on and MotionBlurPass do.
 */
class VelocityPass final : public PfxPassBase<1, 1>
{
public:
    VelocityPass(void) noexcept : PfxPassBase({ PfxSlot::Depth }, { PfxSlot::Velocity }) {} // 0x1408F3360 (read)

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408F35C0 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408F36E0 (read)
    void Finalize(void) override;
    bool AllocateOutputs(PfxSystem& Owner) override;       // 0x1408F3560 (read)
    bool IsEnabled(const PfxSystem& Owner) const override; // 0x1408F3520 (read)

private:
    rs::ScreenProgram m_Program;
    PassConstants<PfxCamera> m_Constants; // CbVelocity
};

} // namespace tp::gx

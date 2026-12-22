#pragma once

#include "libtp/gx/IPfxPass.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::gx
{

/** @brief The picture as it is, for when the post effects are off. Class name from RTTI (vtable 0x140D08D48). */
class CopyPass final : public PfxPassBase<1, 1>
{
public:
    CopyPass(void) noexcept : PfxPassBase({ PfxSlot::Color }, { PfxSlot::Color }) {}

    bool Initialize(PfxSystem& Owner) override;                          // 0x1408F4730 (read)
    void Execute(PfxSystem& Owner, rhi::CommandList& Commands) override; // 0x1408F4780 (read)
    void Finalize(void) override { m_Program = {}; }

private:
    rs::ScreenProgram m_Program;
};

} // namespace tp::gx

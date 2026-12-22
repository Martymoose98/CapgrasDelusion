#pragma once

#include <cstdint>

#include "libtp/gx/PfxSystem.h"

namespace tp::rs
{

/**
 * @brief Blurs what is out of focus, before the transparent things are drawn. Class name from RTTI (vtable 0x140CFC550); the work is that of
 * tp::gx::DofPass. In retail as here it stands behind PassVolumeFog.
 */
class PassDOF
{
public:
    /** @brief Does nothing unless the setting for it is on. 0x1408B1B40 (read). */
    static void Record(rhi::CommandList& Commands, gx::PfxSystem& Effects, const gx::DofPass::Inputs& Sources, uint32_t FrameSlot);
};

} // namespace tp::rs

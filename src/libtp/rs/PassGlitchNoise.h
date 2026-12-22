#pragma once

#include <cstdint>

#include "libtp/gx/GlitchPass.h"
#include "libtp/gx/PfxSystem.h"
#include "libtp/gx/PictureTarget.h"
#include "libtp/rs/ScreenPass.h"

namespace tp::rs
{

/**
 * @brief Disturbs the finished picture: the last pass before the window's. Class name from RTTI (vtable 0x140D006E8). Retail runs it behind
 * PassTanda, so the menus and films are disturbed as well.
 */
class PassGlitchNoise
{
public:
    /** @brief 0x1408BE080 (read). */
    bool Initialize(gx::PfxSystem& Effects);
    bool CreateTargets(rhi::Device& Device, uint32_t Width, uint32_t Height);

    /**
     * @brief Does nothing unless the setting for it is on. 0x1408BE350 and 0x1408BE050 (read).
     * @param Picture is read and written.
     */
    void Record(rhi::CommandList& Commands, const gx::PfxSystem& Effects, const gx::PictureTarget& Picture, float Seconds,
                float DeltaSeconds, uint32_t FrameSlot);

private:
    ScreenProgram m_Copy;
    gx::PictureTarget m_CopyTarget; // "CopyForGlitch"
    gx::GlitchPass m_Glitch;
};

} // namespace tp::rs

#pragma once

#include <array>
#include <cstdint>

#include "libtp/gx/FullScreen.h"
#include "libtp/gx/PfxSettings.h"

namespace tp::rs
{

/**
 * @brief The last pass: from the finished picture, which is linear, to the numbers that the screen wants, into the window. The picture is
 * always 16 to 9; black bars fill the rest. Class name from RTTI (vtable 0x140CFDBC8); an OETF is the transfer function of a screen.
 */
class PassOETF
{
public:
    static constexpr uint32_t kFramesInFlight = 2;

    /** @brief A part of the window, in pixels. */
    struct Rectangle
    {
        float m_X;
        float m_Y;
        float m_Width;
        float m_Height;
    };

    /** @brief 0x1408B2C20 (read). */
    bool Initialize(rhi::Device& Device, gx::ShaderPacks Packs);

    /** @brief 0x1408B2F50 (read). Closes its render pass. */
    void Record(rhi::CommandList& Commands, rhi::Device& Device, const gx::FullScreen& Screen, const gx::PfxSettings& Settings,
                const gx::PictureTarget& Picture, const rhi::DrawLump& Window, uint32_t WindowWidth, uint32_t WindowHeight,
                uint32_t FrameSlot);

    /**
     * @brief The largest 16 to 9 part of the window, placed as if the picture were shown in the middle in its own size. In 0x1408B2F50
     * (read); the two are the same as long as the picture has been made for the window.
     */
    static Rectangle FitPicture(uint32_t WindowWidth, uint32_t WindowHeight, uint32_t PictureWidth, uint32_t PictureHeight) noexcept;

private:
    static constexpr uint32_t kProgramCount = 6; // for each kind of screen without and with the change to the colours of Rec. 2020

    std::array<gx::FullScreenProgram, kProgramCount> m_Programs; // pfx_manual_apply_oetf_p.0 to .5
    gx::FullScreenProgram m_Copy;                                // for the calibration screens, which are encoded already
    gx::FullScreenProgram m_Bars;
    rhi::RefPtr<rhi::Buffer> m_Constants; // CbOETF
    rhi::RefPtr<rhi::Buffer> m_BarColor;  // CbDrawConstantColor
};

} // namespace tp::rs

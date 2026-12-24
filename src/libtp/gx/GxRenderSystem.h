#pragma once

#include <memory>

#include "libtp/rhi/Device.h"

namespace tp::gx
{

/** @brief What the render system starts with. Ours: retail's description is over 0x200 bytes and mostly not understood. */
struct GxRenderSystemDesc
{
    rhi::SwapchainDesc m_Swapchain;
    bool m_bDebugLayer = false;
};

/**
 * @brief The device, the window's swap chain and the four steps the frame takes with them. Class name from RTTI, a singleton
 * there too (0x14003EDB0, read). The step names are retail's own markers.
 */
class GxRenderSystem
{
public:
    static GxRenderSystem& GetInstance(void);

    /** @brief 0x1407D3A10 (read). */
    bool Initialize(const GxRenderSystemDesc& Desc);

    /** @brief 0x1407D35C0 (read): the swap chain, then the device. */
    void Finalize(void);

    /** @brief "GxExecuteCommand": starts the replay of what was recorded since the last call. 0x1407D3530 (read). */
    void ExecuteCommand(void) { m_Device->KickQueue(); }

    /** @brief 0x1407D43C0 (read). */
    void WaitIdle(void) { m_Device->WaitIdle(); }

    /** @brief "GxPresent". 0x1407D4000 (read). */
    bool Present(void) { return m_Swapchain->Present(); }

    /** @brief "GxReadyToNextFrame": retail collects dead objects here and resizes when asked. 0x1407D40F0 (read). */
    void ReadyToNextFrame(void);

    /** @brief Another size for the picture, from the next frame on. On the game's thread. 0x1407D42E0 (read). */
    void RequestSize(uint32_t Width, uint32_t Height) noexcept
    {
        m_WantedWidth = Width;
        m_WantedHeight = Height;
    }

    /** @brief False in a program that draws nothing, like the tests. Ours. */
    bool HasDevice(void) const noexcept { return m_Device != nullptr; }

    rhi::Device& GetDevice(void) const noexcept { return *m_Device; }
    rhi::Swapchain& GetSwapchain(void) const noexcept { return *m_Swapchain; }
    const rhi::DrawLump& GetBackBufferTargets(void) const noexcept { return *m_BackBufferTargets; }

    /**
     * @brief The back buffer again, but it takes linear colours and mixes them as such. Ours, for the UI: retail draws it into a
     * linear picture that PassOETF encodes at the end.
     */
    const rhi::DrawLump& GetLinearBackBufferTargets(void) const noexcept { return *m_LinearBackBufferTargets; }

private:
    void Resize(void);

    std::unique_ptr<rhi::Device> m_Device;
    rhi::RefPtr<rhi::Swapchain> m_Swapchain;
    rhi::RefPtr<rhi::DrawLump> m_BackBufferTargets;
    rhi::RefPtr<rhi::DrawLump> m_LinearBackBufferTargets;
    uint32_t m_WantedWidth = 0; // +0x154; 0 when nobody has asked for another size
    uint32_t m_WantedHeight = 0;
};

} // namespace tp::gx

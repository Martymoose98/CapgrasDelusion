#pragma once

#include <cstdint>

#include <dxgi1_4.h>
#include <wrl/client.h>

#include "libtp/rhi/Resources.h"

namespace tp::rhi
{

/** @brief The part of retail's description (at Swapchain +0x90) that is understood. The names are ours. */
struct SwapchainDesc
{
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    Format m_Format = Format::Unknown;
    uint32_t m_SampleCount = 1;
    uint32_t m_BufferCount = 3;
    HWND m_hWindow = nullptr;
    bool m_bWindowed = true;
};

/** @brief The window's back buffers. Class name from RTTI. Retail also resizes, goes full screen and sets HDR colour spaces. */
class Swapchain final : public ReferenceObject
{
public:
    /** @brief 0x1407A1140 with 0x1407A0F60 (read): the flip model, or the old one where that fails. */
    bool Initialize(Device& Owner, const ObjectName& Name, const SwapchainDesc& Desc);

    /**
     * @brief Tests, then shows the frame at the next vertical blank. Called when the queue is idle. 0x1407A15F0 (read).
     * @return false when the window cannot show anything.
     */
    bool Present(void);

    const SwapchainDesc& GetDesc(void) const noexcept { return m_Desc; }
    IDXGISwapChain1& GetDxgi(void) const noexcept { return *m_Swapchain.Get(); }
    Texture& GetBackBuffer(void) const noexcept { return *m_BackBuffer; }
    const RefPtr<RenderTargetView>& GetRenderTarget(void) const noexcept { return m_RenderTarget; }

private:
    SwapchainDesc m_Desc;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> m_Swapchain;
    RefPtr<Texture> m_BackBuffer;
    RefPtr<RenderTargetView> m_RenderTarget;
};

} // namespace tp::rhi

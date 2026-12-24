#include "libtp/rhi/Swapchain.h"

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

namespace tp::rhi
{

/** @brief The refresh rate of the monitor the window is on, 0 when Windows does not say. 0x1407A1080 (read). */
static uint32_t GetRefreshRate(HWND hWindow)
{
    MONITORINFOEXW Monitor = {};
    Monitor.cbSize = sizeof(Monitor);

    if (!GetMonitorInfoW(MonitorFromWindow(hWindow, MONITOR_DEFAULTTONEAREST), &Monitor))
    {
        return 0;
    }

    DEVMODEW Mode = {};
    Mode.dmSize = sizeof(Mode);

    // 0 and 1 stand for "the default of the hardware".
    if (!EnumDisplaySettingsW(Monitor.szDevice, ENUM_CURRENT_SETTINGS, &Mode) || Mode.dmDisplayFrequency < 2)
    {
        return 0;
    }

    return Mode.dmDisplayFrequency;
}

bool Swapchain::Initialize(Device& Owner, const ObjectName& Name, const SwapchainDesc& Desc)
{
    m_Desc = Desc;

    Microsoft::WRL::ComPtr<IDXGIFactory2> Factory;

    if (FAILED(Owner.GetFactory().QueryInterface(IID_PPV_ARGS(&Factory))))
    {
        capgras::Log("%s: Windows has no IDXGIFactory2", Name.Get());
        return false;
    }

    DXGI_SWAP_CHAIN_DESC1 Buffers = {};
    Buffers.Width = Desc.m_Width;
    Buffers.Height = Desc.m_Height;
    Buffers.Format = GetDxgiFormat(Desc.m_Format);
    Buffers.SampleDesc.Count = Desc.m_SampleCount;
    Buffers.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    Buffers.BufferCount = Desc.m_BufferCount;
    Buffers.Scaling = DXGI_SCALING_STRETCH;
    Buffers.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    Buffers.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    Buffers.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

    DXGI_SWAP_CHAIN_FULLSCREEN_DESC FullScreen = {};
    FullScreen.RefreshRate.Numerator = GetRefreshRate(Desc.m_hWindow);
    FullScreen.RefreshRate.Denominator = 1;
    FullScreen.Windowed = Desc.m_bWindowed;

    ID3D11Device& Direct3D = Owner.GetDirect3D();
    HRESULT Result = Factory->CreateSwapChainForHwnd(&Direct3D, Desc.m_hWindow, &Buffers, &FullScreen, nullptr, &m_Swapchain);

    if (FAILED(Result))
    {
        Buffers.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        Result = Factory->CreateSwapChainForHwnd(&Direct3D, Desc.m_hWindow, &Buffers, &FullScreen, nullptr, &m_Swapchain);
    }

    if (FAILED(Result))
    {
        capgras::Log("%s: no swap chain: 0x%08lX", Name.Get(), Result);
        return false;
    }

    Factory->MakeWindowAssociation(Desc.m_hWindow, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER);

    m_BackBuffer = RefPtr<Texture>::Adopt(new Texture());

    if (!m_BackBuffer->InitializeBackBuffer(Owner, ObjectName("BackBuffer_0"), *this))
    {
        return false;
    }

    m_RenderTarget = Owner.CreateRenderTargetView(*m_BackBuffer);

    return static_cast<bool>(m_RenderTarget);
}

bool Swapchain::Resize(Device& Owner, uint32_t Width, uint32_t Height, std::span<const RefPtr<RenderTargetView>> Others)
{
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> Context;
    Owner.GetDirect3D().GetImmediateContext(&Context);
    Context->OMSetRenderTargets(0, nullptr, nullptr);

    for (const RefPtr<RenderTargetView>& View : Others)
    {
        View->ReleaseView();
    }

    m_RenderTarget->ReleaseView();
    m_BackBuffer->ReleaseBackBuffer();
    Context->Flush(); // it frees what nobody holds any more

    const HRESULT Result =
        m_Swapchain->ResizeBuffers(m_Desc.m_BufferCount, Width, Height, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH);

    if (SUCCEEDED(Result))
    {
        m_Desc.m_Width = Width;
        m_Desc.m_Height = Height;
    }
    else
    {
        capgras::Log("the back buffers keep their size: 0x%08lX", Result);
    }

    return m_BackBuffer->InitializeBackBuffer(Owner, ObjectName("BackBuffer_0"), *this) &&
           m_RenderTarget->Initialize(Owner, *m_BackBuffer) && SUCCEEDED(Result);
}

bool Swapchain::Present(void)
{
    return SUCCEEDED(m_Swapchain->Present(0, DXGI_PRESENT_TEST)) && SUCCEEDED(m_Swapchain->Present(1, 0));
}

} // namespace tp::rhi

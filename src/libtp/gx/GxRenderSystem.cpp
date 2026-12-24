#include "libtp/gx/GxRenderSystem.h"

#include <utility>

#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"

namespace tp::gx
{

GxRenderSystem& GxRenderSystem::GetInstance(void)
{
    static GxRenderSystem s_Instance;

    return s_Instance;
}

bool GxRenderSystem::Initialize(const GxRenderSystemDesc& Desc)
{
    m_Device = std::make_unique<rhi::Device>();

    if (!m_Device->Initialize(Desc.m_bDebugLayer))
    {
        Finalize();
        return false;
    }

    // Retail first looks for a size the monitor has, out of a list of allowed ones; that is for full screen.
    m_Swapchain = m_Device->CreateSwapchain("main_swapchain", Desc.m_Swapchain);

    if (!m_Swapchain)
    {
        Finalize();
        return false;
    }

    m_BackBufferTargets = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &m_Swapchain->GetRenderTarget(), 1 }));

    const rhi::Format LinearFormat = rhi::GetSrgbFormat(Desc.m_Swapchain.m_Format);
    const rhi::RefPtr<rhi::RenderTargetView> LinearView = m_Device->CreateRenderTargetView(m_Swapchain->GetBackBuffer(), LinearFormat);

    if (!LinearView)
    {
        Finalize();
        return false;
    }

    m_LinearBackBufferTargets = rhi::RefPtr<rhi::DrawLump>::Adopt(new rhi::DrawLump({ &LinearView, 1 }));

    // Retail makes a pool for its targets here (0x1408911D0, read). Ours are made by rs::System, for each size of the picture.
    return true;
}

void GxRenderSystem::Finalize(void)
{
    m_LinearBackBufferTargets.Reset();
    m_BackBufferTargets.Reset();
    m_Swapchain.Reset();
    m_Device.reset();
}

void GxRenderSystem::Resize(void)
{
    const uint32_t Width = std::exchange(m_WantedWidth, 0);
    const uint32_t Height = std::exchange(m_WantedHeight, 0);
    const rhi::SwapchainDesc& Now = m_Swapchain->GetDesc();

    if (Width == 0 || Height == 0 || (Width == Now.m_Width && Height == Now.m_Height))
    {
        return;
    }

    // What this frame has recorded still draws into the old ones: it is replayed first, and nobody sees it.
    m_Device->KickQueue();
    m_Device->WaitIdle();

    const rhi::RefPtr<rhi::RenderTargetView>& LinearView = m_LinearBackBufferTargets->GetTargets().front();
    const bool IsDone = m_Swapchain->Resize(*m_Device, Width, Height, { &LinearView, 1 });
    LinearView->Initialize(*m_Device, m_Swapchain->GetBackBuffer(), rhi::GetSrgbFormat(Now.m_Format));

    if (IsDone)
    {
        capgras::Log("the picture has %u x %u now", Width, Height);
    }
}

void GxRenderSystem::ReadyToNextFrame(void)
{
    Resize();
    GxCentral::GetInstance().ReadyToNextFrame();
    m_Device->ReportDebugMessages();
}

} // namespace tp::gx

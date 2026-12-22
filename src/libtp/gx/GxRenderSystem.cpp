#include "libtp/gx/GxRenderSystem.h"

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

void GxRenderSystem::ReadyToNextFrame(void)
{
    GxCentral::GetInstance().ReadyToNextFrame();
    m_Device->ReportDebugMessages();
}

} // namespace tp::gx

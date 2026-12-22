#include "game/LoadingScreen.h"

#include "capgras/Log.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::gx::GxRenderSystem;

LoadingScreen& LoadingScreen::GetInstance(void)
{
    static LoadingScreen s_Instance;

    return s_Instance;
}

void LoadingScreen::Show(void) noexcept
{
    m_bIsShowAsked = true;
    m_bIsHideAsked = false;
}

void LoadingScreen::Hide(void) noexcept
{
    m_bIsShowAsked = false;
    m_bIsHideAsked = true;
}

void LoadingScreen::OnUpdate(const tp::fwk::FrameInfo&)
{
    if (m_bIsShowAsked)
    {
        capgras::NotBuilt(0x1400C5480, "the pictures of the loading screen and its pages of the diary");
        m_bIsVisible = true;
        m_bIsShowAsked = false;
    }

    if (m_bIsHideAsked)
    {
        m_bIsVisible = false;
        m_bIsHideAsked = false;
    }
}

void LoadingScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    static constexpr uint32_t kListMemorySize = 0x100000; // the frame's first list also gets what the renderer has to set up
    static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    if (!m_bIsVisible)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    tp::rhi::RefPtr<tp::rhi::CommandList>& List = m_Lists[Frame.m_Index % kFramesInFlight];

    if (!List)
    {
        List = Graphics.GetDevice().CreateCommandList(kListMemorySize);
    }

    List->Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(*List);
    List->ClearTarget(Graphics.GetBackBufferTargets(), kBlack);
    Graphics.GetDevice().ExecuteCommandList(*List);
    ++m_DrawnFrames;
}

/** @brief The render system is idle by now, so nothing recorded is still in use. */
bool LoadingScreen::OnFinalize(void)
{
    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    return true;
}

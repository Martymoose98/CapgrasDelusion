#include "game/GameApplication.h"

#include "capgras/Log.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::GameLoopTaskManager;
using tp::fwk::Win32::LaunchParams;
using tp::gx::GxRenderSystem;

static constexpr int64_t kFinalizeTimeoutMs = 60000; // 0x140068DC0
static constexpr uint32_t kBackBufferFormat = 28;    // tp::rhi's number for R8G8B8A8_UNORM; which one retail asks for is not read

bool GameApplication::OnInitialize(LaunchParams& Params)
{
    capgras::NotBuilt(0x140075060, "Steam: SteamAPI_RestartAppIfNecessary and SteamAPI_Init");
    capgras::NotBuilt(0x14003D8C0, "tp::fwk::ResourceManager's data folders, data/ and ../build_assets/rom/pc/");

    Params.m_Monitor = -1;
    Params.m_WindowWidth = kDefaultWidth;
    Params.m_WindowHeight = kDefaultHeight;
    Params.m_RenderWidth_maybe = kDefaultWidth;
    Params.m_RenderHeight_maybe = kDefaultHeight;
    Params.m_Title = L"NieR Replicant ver.1.22474487139...";

    return true;
}

bool GameApplication::OnWindowCreated(const LaunchParams& Params)
{
    if (!InitializeSystems(Params))
    {
        return false;
    }

    capgras::NotBuilt(0x140069BA0, "the window message hooks of Dear ImGui and the system IME (0x140069E20)");
    capgras::NotBuilt(0x14007C710, "the first tasks: TaskSound (priority 120), one of 119, MainSceneController (116) with SceneBoot");

    // SceneBoot loads three PACKs and then calls slot 3. Without it there is nothing to wait for.
    SetBootFinished();

    GameLoopTaskManager& Tasks = GameLoopTaskManager::GetInstance();

    while (!m_bBootFinished)
    {
        Tasks.SystemUpdate();
        Tasks.RunOnBeginFrame(m_Frame);
        Tasks.RunOnPreUpdate(m_Frame);
        Tasks.RunOnUpdate(m_Frame);
        Tasks.RunOnPostUpdate(m_Frame);
        Tasks.RunOnDrawUpdate(m_Frame);
        Tasks.RunOnEndFrame(m_Frame);
    }

    return true;
}

/**
 * @brief The graphics part of 0x140068030. The decompiler fails on that function, so only its calls are read.
 */
bool GameApplication::InitializeSystems(const LaunchParams& Params)
{
    capgras::NotBuilt(0x140068030, "memory, jobs, input, users, sound, fonts and the Cavia layer (0x140406150)");

    tp::gx::GxRenderSystemDesc Desc;
    Desc.m_Swapchain.m_Width = static_cast<uint32_t>(m_ClientWidth);
    Desc.m_Swapchain.m_Height = static_cast<uint32_t>(m_ClientHeight);
    Desc.m_Swapchain.m_Format = static_cast<tp::rhi::Format>(kBackBufferFormat);
    Desc.m_Swapchain.m_BufferCount = static_cast<uint32_t>(Params.m_BackBufferCount_maybe);
    Desc.m_Swapchain.m_hWindow = GetWindow();
    Desc.m_bDebugLayer = m_bDebugLayer;

    return GxRenderSystem::GetInstance().Initialize(Desc);
}

void GameApplication::GameMain(void)
{
    while (IsRunning())
    {
        RunFrame();
    }

    capgras::NotBuilt(0x140405E60, "the end of the Cavia layer");

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    Graphics.ExecuteCommand();
    Graphics.WaitIdle();
}

/**
 * @brief 0x140069200 (read). The GPU works on the last frame's lists while the tasks make the next ones.
 */
void GameApplication::RunFrame(void)
{
    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    Graphics.ExecuteCommand();

    // Ours: retail's frame clock is not read yet. Present waits for the vertical blank and so sets the pace.
    LARGE_INTEGER Now;
    LARGE_INTEGER Frequency;
    QueryPerformanceCounter(&Now);
    QueryPerformanceFrequency(&Frequency);

    const int64_t Elapsed = m_LastTime != 0 ? Now.QuadPart - m_LastTime : 0;
    m_Frame.m_DeltaSeconds = static_cast<float>(Elapsed) / static_cast<float>(Frequency.QuadPart);
    m_LastTime = Now.QuadPart;

    GameLoopTaskManager& Tasks = GameLoopTaskManager::GetInstance();
    Tasks.SystemUpdate();
    Tasks.RunOnBeginFrame(m_Frame);
    Tasks.RunOnPreUpdate(m_Frame);
    capgras::NotBuilt(0x140406210, "RunFrame_LegacyPreUpdate: the Cavia clock, pads and sound");
    Tasks.RunOnUpdate(m_Frame);
    Tasks.RunOnPostUpdate(m_Frame);
    Tasks.RunOnDrawUpdate(m_Frame);
    capgras::NotBuilt(0x140405A80, "RunFrame_LegacyPostDraw");
    Tasks.RunOnEndFrame(m_Frame);

    Graphics.WaitIdle();
    OnFrameRendered();

    // Retail sleeps here for what is left of the frame, at most 16 ms.
    if (!Graphics.Present())
    {
        capgras::NotBuilt(0x1407D4380, "leaving full screen when the window cannot show a picture");
        ShowWindow(GetWindow(), SW_FORCEMINIMIZE);
    }

    Graphics.ReadyToNextFrame();
    ++m_Frame.m_Index;
}

void GameApplication::OnFinalize(void)
{
    if (!GameLoopTaskManager::GetInstance().Finalize(kFinalizeTimeoutMs))
    {
        capgras::Log("a task did not end in time");
    }

    GxRenderSystem::GetInstance().Finalize();
}

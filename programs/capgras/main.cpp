/**
 * @brief capgras: the reconstruction of the game's own program. It starts and boots as retail does (WinMain, 0x1400B1310, read)
 * and, until there is a renderer to show the game, shows textures.
 */
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include <Windows.h>
#include <timeapi.h>

#include "Capture.h"
#include "TextureViewTask.h"
#include "capgras/Log.h"
#include "game/GameApplication.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxRenderSystem.h"

static constexpr int32_t kExitFailure = 1;
static constexpr int32_t kExitUsage = 2;
static constexpr UINT kTimerPeriodMs = 1;
static constexpr int32_t kViewWidth = 1280;
static constexpr int32_t kViewHeight = 720;
static constexpr int32_t kViewPriority = 122;       // that of TaskAppRender, whose place it takes
static constexpr uint64_t kFramesBeforeCapture = 3; // a frame is shown one frame after it was recorded
static constexpr const char* kDlcFolder = "dlc/dlc01/";

/** @brief The command line. Ours: retail takes none. */
struct Options
{
    std::string m_GameFolder; // empty, or ending in a slash; empty is retail's way, the working folder
    std::string m_PackName;
    std::string m_TextureName;
    std::string m_CapturePath;
    uint64_t m_FrameCount = 0; // 0: until the window is closed
    bool m_bDebugLayer = false;
    bool m_bTakeFocus = true;
};

static bool ParseOptions(int32_t Count, char** Arguments, Options& Result)
{
    for (int32_t Index = 1; Index < Count; ++Index)
    {
        const std::string Name = Arguments[Index];

        if (Name == "--d3d-debug")
        {
            Result.m_bDebugLayer = true;
            continue;
        }

        if (Name == "--no-focus")
        {
            Result.m_bTakeFocus = false;
            continue;
        }

        if (Index + 1 >= Count)
        {
            return false;
        }

        const char* Value = Arguments[++Index];

        if (Name == "--game")
        {
            Result.m_GameFolder = std::string(Value) + "/";
        }
        else if (Name == "--texture")
        {
            Result.m_PackName = Value;
        }
        else if (Name == "--first")
        {
            Result.m_TextureName = Value;
        }
        else if (Name == "--frames")
        {
            Result.m_FrameCount = strtoull(Value, nullptr, 10);
        }
        else if (Name == "--capture")
        {
            Result.m_CapturePath = Value;
        }
        else
        {
            return false;
        }
    }

    return true;
}

/**
 * @brief The game's application with the texture view in the place of the renderer. Ours.
 */
class ViewerApplication final : public GameApplication
{
public:
    explicit ViewerApplication(const Options& Chosen)
        : m_Options(Chosen), m_View(Chosen.m_PackName, Chosen.m_TextureName, *this)
    {
        SetGameFolder(Chosen.m_GameFolder);
        SetDebugLayer(Chosen.m_bDebugLayer);
    }

    bool HasFailed(void) const noexcept { return m_bCaptureFailed || m_View.HasFailed(); }

protected:
    bool OnInitialize(tp::fwk::Win32::LaunchParams& Params) override
    {
        if (!GameApplication::OnInitialize(Params))
        {
            return false;
        }

        Params.m_WindowWidth = kViewWidth;
        Params.m_WindowHeight = kViewHeight;
        AddMessageHook(&m_View);

        return true;
    }

    bool OnWindowCreated(const tp::fwk::Win32::LaunchParams& Params) override
    {
        if (!GameApplication::OnWindowCreated(Params))
        {
            return false;
        }

        // Retail leaves this to tp::dlc::GameContentManager, once Steam says that the DLC is installed.
        const std::string DlcRoot = m_Options.m_GameFolder + kDlcFolder;
        std::string Error;

        if (!tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives().AddArchive(DlcRoot.c_str(), Error))
        {
            capgras::Log("no DLC: %s", Error.c_str());
        }

        return true;
    }

    void AddRenderTask(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Resident) override
    {
        m_View.SetResidentPack(Resident);
        tp::fwk::GameLoopTaskManager::GetInstance().Add(m_View, kViewPriority, true, tp::fwk::GameLoopTask::Group::Game);
    }

    void OnFrameRendered(void) override
    {
        const uint64_t DrawnFrames = m_View.GetDrawnFrames();

        if (!m_Options.m_CapturePath.empty() && DrawnFrames == kFramesBeforeCapture)
        {
            tp::gx::GxRenderSystem& Graphics = tp::gx::GxRenderSystem::GetInstance();
            m_bCaptureFailed = !CaptureBackBuffer(Graphics.GetDevice(), Graphics.GetSwapchain(), m_Options.m_CapturePath.c_str());
        }

        if (m_Options.m_FrameCount != 0 && DrawnFrames >= m_Options.m_FrameCount)
        {
            RequestClose();
        }
    }

private:
    Options m_Options;
    TextureViewTask m_View;
    bool m_bCaptureFailed = false;
};

/** @brief Lets a program without a console write to the one it was started from. */
static void AttachToConsole(void)
{
    if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN && AttachConsole(ATTACH_PARENT_PROCESS))
    {
        FILE* Stream = nullptr;
        freopen_s(&Stream, "CONOUT$", "w", stdout);
        freopen_s(&Stream, "CONOUT$", "w", stderr);
    }
}

int WINAPI WinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int ShowCommand)
{
    // Rounds towards minus infinity on this thread only, which will do nothing but pump messages: see docs/startup_and_entities.md.
    unsigned int ControlWord = 0;
    _controlfp_s(&ControlWord, _RC_DOWN, _MCW_RC);

    AttachToConsole();
    Options Chosen;

    if (!ParseOptions(__argc, __argv, Chosen))
    {
        capgras::Log("capgras [--game <game folder>] [--texture <PACK>] [--first <texture>] [--no-focus]\n"
                     "        [--frames <count>] [--capture <out.bmp>] [--d3d-debug]\n"
                     "Without --texture it shows the textures the game's own boot loads.\n"
                     "Arrows choose a texture, Enter shows it alone or all of them, Escape closes the window.");
        return kExitUsage;
    }

    tp::fwk::Win32::LaunchParams Params;
    Params.m_hInstance = hInstance;
    Params.m_ShowCommand = Chosen.m_bTakeFocus ? ShowCommand : SW_SHOWNOACTIVATE;

    const auto Application = std::make_unique<ViewerApplication>(Chosen);

    timeBeginPeriod(kTimerPeriodMs);
    const int32_t Result = Application->Run(Params);
    timeEndPeriod(kTimerPeriodMs);

    return Result == 0 && Application->HasFailed() ? kExitFailure : Result;
}

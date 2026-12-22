/**
 * @brief capgras: the reconstruction of the game's own program. It starts and boots as retail does (WinMain, 0x1400B1310, read) and
 * comes to the title screen. On request it shows textures instead.
 */
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include <Windows.h>
#include <timeapi.h>

#include "Capture.h"
#include "Options.h"
#include "TextureViewTask.h"
#include "capgras/Log.h"
#include "game/GameApplication.h"
#include "game/InputManager.h"
#include "game/TitleScreen.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxRenderSystem.h"

static constexpr int32_t kExitFailure = 1;
static constexpr int32_t kExitUsage = 2;
static constexpr UINT kTimerPeriodMs = 1;
static constexpr uint32_t kIconNumber = 101;          // retail's; there only when the build was given the game's program
static constexpr int32_t kViewPriority = 122;       // that of TaskAppRender, whose place it takes
static constexpr uint64_t kKeyFrames = 8;           // how long a scripted key is held
static constexpr const char* kDlcFolder = "dlc/dlc01/";

/** @brief Retail's own size, 1920 x 1080, or the largest one below it that leaves the window's frame on the screen. Ours. */
static void ChooseWindowSize(tp::fwk::Win32::LaunchParams& Params)
{
    static constexpr SIZE kSmallerSizes[] = { { 1600, 900 }, { 1280, 720 } };

    RECT WorkArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &WorkArea, 0);

    const auto Fits = [&WorkArea](int32_t Width, int32_t Height)
    { return Width < WorkArea.right - WorkArea.left && Height + GetSystemMetrics(SM_CYCAPTION) < WorkArea.bottom - WorkArea.top; };

    for (const SIZE& Size : kSmallerSizes)
    {
        if (!Fits(Params.m_WindowWidth, Params.m_WindowHeight))
        {
            Params.m_WindowWidth = Size.cx;
            Params.m_WindowHeight = Size.cy;
        }
    }
}

/**
 * @brief The game's application with the title screen, or the texture view, in the place of the scenes that follow the boot. Ours.
 */
class CapgrasApplication final : public GameApplication
{
public:
    explicit CapgrasApplication(const Options& Chosen)
        : m_Options(Chosen), m_View(Chosen.m_PackName, Chosen.m_TextureName, *this),
          m_Title(InputManager::GetInstance(), Chosen.m_StartMode, Chosen.m_Language, Chosen.m_Endings)
    {
        SetGameFolder(Chosen.m_GameFolder);
        SetDebugLayer(Chosen.m_bDebugLayer);
        SetSound(Chosen.m_bHasSound);
    }

    bool HasFailed(void) const noexcept { return m_bCaptureFailed || m_View.HasFailed() || m_Title.HasFailed(); }

protected:
    bool OnInitialize(tp::fwk::Win32::LaunchParams& Params) override
    {
        if (!GameApplication::OnInitialize(Params))
        {
            return false;
        }

        ChooseWindowSize(Params);

        if (m_Options.m_bShowsTextures)
        {
            AddMessageHook(&m_View);
        }
        else
        {
            AddMessageHook(&InputManager::GetInstance());
        }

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
        tp::fwk::GameLoopTask& Shown = m_Options.m_bShowsTextures ? static_cast<tp::fwk::GameLoopTask&>(m_View) : m_Title;
        tp::fwk::GameLoopTaskManager::GetInstance().Add(Shown, kViewPriority, true, tp::fwk::GameLoopTask::Group::Game);
    }

    /** @brief The keys of the command line, if there are any: they count without the focus, so that tests need not take it. */
    void UpdateInput(float DeltaSeconds) override
    {
        if (m_Options.m_Keys.empty())
        {
            GameApplication::UpdateInput(DeltaSeconds);
            return;
        }

        const uint64_t Frame = m_Title.GetDrawnFrames();
        tp::hid::Keyboard::KeySet Keys;

        for (const KeyPress& Press : m_Options.m_Keys)
        {
            const bool IsDown = Frame >= Press.m_Frame && Frame < Press.m_Frame + kKeyFrames;
            Keys.set(static_cast<size_t>(Press.m_Key), Keys.test(static_cast<size_t>(Press.m_Key)) || IsDown);
        }

        InputManager::GetInstance().Update(Keys, tp::hid::MouseRawState(), {}, true);
    }

    void OnFrameRendered(void) override
    {
        const uint64_t DrawnFrames = m_View.GetDrawnFrames() + m_Title.GetDrawnFrames();
        const TitleMenuRootSequence* Menu = m_Title.GetMenu();

        if (m_Title.HasFailed() || (Menu != nullptr && (Menu->IsQuitRequested() || Menu->IsDone())))
        {
            capgras::Log(m_Title.HasFailed() ? "there is no title screen" : "the title is over; the game behind it is not built yet");
            RequestClose();
        }

        if (!m_Options.m_CapturePath.empty() && DrawnFrames == m_Options.m_CaptureFrame)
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
    TitleScreen m_Title;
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

    if (!Chosen.Parse(__argc, __argv))
    {
        capgras::Log("%s", Options::GetUsage());
        return kExitUsage;
    }

    tp::fwk::Win32::LaunchParams Params;
    Params.m_hInstance = hInstance;
    Params.m_hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(kIconNumber));
    Params.m_ShowCommand = Chosen.m_bTakeFocus ? ShowCommand : SW_SHOWNOACTIVATE;

    const auto Application = std::make_unique<CapgrasApplication>(Chosen);

    timeBeginPeriod(kTimerPeriodMs);
    const int32_t Result = Application->Run(Params);
    timeEndPeriod(kTimerPeriodMs);

    return Result == 0 && Application->HasFailed() ? kExitFailure : Result;
}

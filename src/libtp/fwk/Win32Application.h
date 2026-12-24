#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

#include <Windows.h>

#include "libtp/thread/Thread.h"

namespace tp::fwk::Win32
{

/**
 * @brief Sees the window's messages before the default handler. The name is retail's (RTTI), which has two: Dear ImGui's and the
 * system IME's (0x140069BA0, 0x140069E20, not built yet).
 */
class IWindowMessageHook
{
public:
    /** @return false when the message is dealt with and must go no further. */
    virtual bool OnMessage(HWND hWindow, UINT Message, WPARAM wParam, LPARAM lParam) = 0;

protected:
    ~IWindowMessageHook(void) = default;
};

/**
 * @brief What the application starts with: 88 bytes that Run copies to +0x08. The names are ours. The defaults are the
 * constructor's (0x1407BDB70, read).
 */
struct LaunchParams
{
    int32_t m_Monitor = -1; // -1: the primary one
    int32_t m_WindowWidth = 1280;
    int32_t m_WindowHeight = 720;
    int32_t m_RenderWidth_maybe = 1280;
    int32_t m_RenderHeight_maybe = 720;
    int32_t m_BackBufferCount_maybe = 3;
    int32_t m_FrameRate_maybe = 60;
    const wchar_t* m_Title = nullptr;
    HINSTANCE m_hInstance = nullptr;
    HICON m_hIcon = nullptr;
    void* m_Unknown38 = nullptr;
    int32_t m_ShowCommand = SW_SHOWDEFAULT;
    void* m_Unknown48 = nullptr;
    int32_t m_Unknown50 = 0;
    bool m_bFixedSize_maybe = true;
    bool m_bBorderless = false; // with the flag before it: no frame, the largest 16:9 area of the monitor
};

static_assert(sizeof(LaunchParams) == 88);
static_assert(offsetof(LaunchParams, m_Title) == 0x20 && offsetof(LaunchParams, m_ShowCommand) == 0x40);
static_assert(offsetof(LaunchParams, m_bBorderless) == 0x55);

/** @brief How the window is to be from now on. */
struct WindowRequest
{
    enum class Kind : uint32_t
    {
        WholeScreen, // without a frame, over the largest 16:9 area of the monitor, whatever size the picture has
        Frameless,   // without a frame, as large as the picture
        Framed,
    };

    Kind m_Kind = Kind::Framed;
    int32_t m_Width = 0; // of the picture
    int32_t m_Height = 0;
};

/**
 * @brief The Windows side of a libtp program: one window, whose messages the process's main thread pumps while the game runs on a
 * thread of its own. Class name and virtual functions are retail's (RTTI, vtable 0x140CDF498); slots 5, 6, 9 and 10 are not
 * understood yet and left out.
 */
class Application
{
public:
    Application(void) = default;
    virtual ~Application(void) = default;

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    /** @brief The whole life of the program; returns its exit code. 0x1407BE330 (read). */
    int32_t Run(const LaunchParams& Params);

    /** @brief 0x1407BE250 (read). */
    bool IsRunning(void) const noexcept { return m_bRunning; }

    /** @brief Asks the message pump to destroy the window, from any thread. 0x1407BDC70 (read). */
    void RequestClose(void) noexcept { m_bCloseRequested = true; }

    /** @brief Puts a hook at the end of the list. 0x1407BDC50 (read). Add them before the window can receive input. */
    void AddMessageHook(IWindowMessageHook* Hook) { m_Hooks.push_back(Hook); }

    HWND GetWindow(void) const noexcept { return m_hWindow; }

    /** @brief The one that runs; null in a program without a window. Ours: retail asks the window for it. */
    static Application* GetRunning(void) noexcept { return s_pRunning; }

    /** @brief Another size or kind of window, from any thread; the message pump carries it out. 0x1407BE2C0 (read). */
    void RequestWindow(const WindowRequest& Request);

protected:
    /** @brief Slot 0: before the window exists; may change the parameters. */
    virtual bool OnInitialize(LaunchParams&) { return true; }

    /** @brief Slot 1: the window exists, the game thread does not. */
    virtual bool OnWindowCreated(const LaunchParams&) { return true; }

    /** @brief Slot 2: the body of the thread "AppGameMain". 0x1407BDC80 (read) only waits for the end, spinning; ours sleeps. */
    virtual void GameMain(void);

    /** @brief Slot 4: the game thread has ended. */
    virtual void OnFinalize(void) {}

    /** @brief Slots 7 and 8, from WM_ACTIVATE. */
    virtual void OnActivate(void) {}
    virtual void OnDeactivate(void) {}

    LaunchParams m_Params;
    int32_t m_ClientWidth = 0;
    int32_t m_ClientHeight = 0;

private:
    bool CreateMainWindow(void);
    void ChangeWindow(void);
    static LRESULT CALLBACK WindowProcedure(HWND hWindow, UINT Message, WPARAM wParam, LPARAM lParam);
    static void GameMainThreadEntry(void* Argument);

    static inline std::atomic<Application*> s_pRunning = nullptr;

    std::mutex m_RequestLock;
    std::optional<WindowRequest> m_WindowRequest;
    std::atomic<bool> m_bCloseRequested = false;
    bool m_bCloseDone = false;
    std::atomic<bool> m_bRunning = false;
    thread::Thread m_GameThread;
    HWND m_hWindow = nullptr;
    std::vector<IWindowMessageHook*> m_Hooks;
};

} // namespace tp::fwk::Win32

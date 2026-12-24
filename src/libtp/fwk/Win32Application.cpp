#include "libtp/fwk/Win32Application.h"

#include <algorithm>
#include <utility>

#include "capgras/Log.h"
#include "libtp/hid/Keyboard.h"
#include "libtp/hid/Mouse.h"

namespace tp::fwk::Win32
{

static constexpr const wchar_t* kWindowClassName = L"WindowClass1";
static constexpr DWORD kWindowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
static constexpr int32_t kMaxMonitors = 6;
static constexpr int32_t kAspectWidth = 16;
static constexpr int32_t kAspectHeight = 9;

/** @brief The monitors' rectangles, as 0x145146E10 keeps them. */
struct MonitorList
{
    int32_t m_Count = 0;
    RECT m_Areas[kMaxMonitors] = {};
};

/** @brief 0x1407BE260 (read). */
static BOOL CALLBACK AddMonitor(HMONITOR, HDC, LPRECT Area, LPARAM Argument)
{
    MonitorList& List = *reinterpret_cast<MonitorList*>(Argument);

    if (List.m_Count >= kMaxMonitors)
    {
        return FALSE;
    }

    List.m_Areas[List.m_Count] = *Area;
    ++List.m_Count;

    return TRUE;
}

int32_t Application::Run(const LaunchParams& Params)
{
    m_Params = Params;

    if (!OnInitialize(m_Params) || !CreateMainWindow())
    {
        return -1;
    }

    m_GameThread.Start(&GameMainThreadEntry, this, "AppGameMain");

    while (m_bRunning)
    {
        if (m_bCloseRequested && !m_bCloseDone)
        {
            DestroyWindow(m_hWindow);
            m_bCloseDone = true;
        }

        ChangeWindow();

        MSG Message = {};

        while (PeekMessageW(&Message, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&Message);
            DispatchMessageW(&Message);

            if (Message.message == WM_QUIT)
            {
                m_bRunning = false;
            }

            hid::ApplyMouse();
            capgras::NotBuilt(0x1407C1310, "input: the second call after every window message");
        }

        Sleep(0);
    }

    m_GameThread.Join();
    s_pRunning = nullptr;
    OnFinalize();

    return 0;
}

/**
 * @brief 0x1407BDF80 (read): a window in the middle of the chosen monitor, then slot 1, then the running flag.
 */
bool Application::CreateMainWindow(void)
{
    WNDCLASSEXW WindowClass = {};
    WindowClass.cbSize = sizeof(WindowClass);
    WindowClass.style = CS_HREDRAW | CS_VREDRAW;
    WindowClass.lpfnWndProc = &WindowProcedure;
    WindowClass.hInstance = m_Params.m_hInstance;
    WindowClass.hIcon = m_Params.m_hIcon;
    WindowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    WindowClass.lpszClassName = kWindowClassName;
    RegisterClassExW(&WindowClass);

    MonitorList Monitors;
    EnumDisplayMonitors(nullptr, nullptr, &AddMonitor, reinterpret_cast<LPARAM>(&Monitors));

    RECT Area = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };

    if (m_Params.m_Monitor >= 0 && m_Params.m_Monitor < Monitors.m_Count)
    {
        Area = Monitors.m_Areas[m_Params.m_Monitor];
    }

    const int32_t AreaWidth = Area.right - Area.left;
    const int32_t AreaHeight = Area.bottom - Area.top;
    DWORD Style = kWindowStyle;
    m_ClientWidth = m_Params.m_WindowWidth;
    m_ClientHeight = m_Params.m_WindowHeight;

    if (m_Params.m_bFixedSize_maybe && m_Params.m_bBorderless)
    {
        const int32_t Units = std::min(AreaWidth / kAspectWidth, AreaHeight / kAspectHeight);
        Style = WS_POPUP;
        m_ClientWidth = Units * kAspectWidth;
        m_ClientHeight = Units * kAspectHeight;
    }

    RECT Frame;
    Frame.left = Area.left + (AreaWidth - m_ClientWidth) / 2;
    Frame.top = Area.top + (AreaHeight - m_ClientHeight) / 2;
    Frame.right = Frame.left + m_ClientWidth;
    Frame.bottom = Frame.top + m_ClientHeight;
    AdjustWindowRect(&Frame, Style, FALSE);

    // A title bar above the screen could not be reached. Retail tests the same, so on a monitor above the primary one it moves down.
    const LONG Down = std::max(-Frame.top, 0L);

    m_hWindow = CreateWindowExW(0, kWindowClassName, m_Params.m_Title, Style, Frame.left, Frame.top + Down, Frame.right - Frame.left,
                                Frame.bottom - Frame.top, nullptr, nullptr, m_Params.m_hInstance, nullptr);

    // Ours: retail goes on without a window.
    if (m_hWindow == nullptr)
    {
        capgras::Log("no window: error %lu", GetLastError());
        return false;
    }

    s_pRunning = this;
    SetWindowLongPtrW(m_hWindow, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    ShowWindow(m_hWindow, m_Params.m_ShowCommand);

    if (!OnWindowCreated(m_Params))
    {
        return false;
    }

    m_bRunning = true;

    return true;
}

void Application::RequestWindow(const WindowRequest& Request)
{
    const std::lock_guard<std::mutex> Guard(m_RequestLock);
    m_WindowRequest = Request;
}

/**
 * @brief The window stays on its monitor, in the middle; it never comes to the front by this, and a hidden one stays hidden.
 *
 * DELIBERATE DEVIATION: for the whole screen retail changes the mode of the monitor through DXGI (0x1407D40F0, read). Ours only lays a
 * window without a frame over it, and Windows makes the picture as large as that, so a monitor can never be left in a mode it cannot show.
 */
void Application::ChangeWindow(void)
{
    std::optional<WindowRequest> Request;

    {
        const std::lock_guard<std::mutex> Guard(m_RequestLock);
        Request = std::exchange(m_WindowRequest, std::nullopt);
    }

    if (!Request || m_bCloseDone)
    {
        return;
    }

    MONITORINFO Monitor = {};
    Monitor.cbSize = sizeof(Monitor);

    if (!GetMonitorInfoW(MonitorFromWindow(m_hWindow, MONITOR_DEFAULTTONEAREST), &Monitor))
    {
        return;
    }

    const bool IsFramed = Request->m_Kind == WindowRequest::Kind::Framed;
    const RECT& Area = IsFramed ? Monitor.rcWork : Monitor.rcMonitor;
    const int32_t AreaWidth = Area.right - Area.left;
    const int32_t AreaHeight = Area.bottom - Area.top;
    const LONG_PTR Shown = GetWindowLongPtrW(m_hWindow, GWL_STYLE) & WS_VISIBLE;
    const DWORD Style = IsFramed ? kWindowStyle : WS_POPUP;
    m_ClientWidth = Request->m_Width;
    m_ClientHeight = Request->m_Height;

    if (Request->m_Kind == WindowRequest::Kind::WholeScreen)
    {
        const int32_t Units = std::min(AreaWidth / kAspectWidth, AreaHeight / kAspectHeight);
        m_ClientWidth = Units * kAspectWidth;
        m_ClientHeight = Units * kAspectHeight;
    }

    RECT Frame = { 0, 0, m_ClientWidth, m_ClientHeight };
    AdjustWindowRect(&Frame, Style, FALSE);

    const int32_t Width = Frame.right - Frame.left;
    const int32_t Height = Frame.bottom - Frame.top;
    const int32_t Left = Area.left + (AreaWidth - Width) / 2;
    const int32_t Top = std::max(Area.top + (AreaHeight - Height) / 2, Area.top); // the title bar has to be within reach

    SetWindowLongPtrW(m_hWindow, GWL_STYLE, static_cast<LONG_PTR>(Style) | Shown);
    SetWindowPos(m_hWindow, nullptr, Left, Top, Width, Height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    capgras::Log("the window has %d x %d now, %s", m_ClientWidth, m_ClientHeight, IsFramed ? "with a frame" : "without a frame");
}

/**
 * @brief 0x1407BE4B0 (read).
 */
LRESULT CALLBACK Application::WindowProcedure(HWND hWindow, UINT Message, WPARAM wParam, LPARAM lParam)
{
    Application* Self = reinterpret_cast<Application*>(GetWindowLongPtrW(hWindow, GWLP_USERDATA));

    if (Message == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }

    // Messages of the window's creation come before the pointer is set. Retail tests it for the hooks but not for WM_ACTIVATE.
    if (Self == nullptr)
    {
        return DefWindowProcW(hWindow, Message, wParam, lParam);
    }

    if (Message == WM_ACTIVATE)
    {
        const bool IsMinimized = HIWORD(wParam) != 0;

        if (LOWORD(wParam) == WA_INACTIVE)
        {
            Self->OnDeactivate();
            hid::SetMouseWindowActive(false);
            hid::SetKeyboardWindowActive(false);
        }
        else if (!IsMinimized)
        {
            Self->OnActivate();
            hid::SetMouseWindowActive(true);
        }

        return 0;
    }

    // Alt and a letter without a menu would beep; closing the menu that is not there keeps it quiet.
    const LRESULT Handled = Message == WM_MENUCHAR ? MAKELRESULT(0, MNC_CLOSE) : 0;

    for (IWindowMessageHook* Hook : Self->m_Hooks)
    {
        if (!Hook->OnMessage(hWindow, Message, wParam, lParam))
        {
            return Handled;
        }
    }

    return Message == WM_MENUCHAR ? Handled : DefWindowProcW(hWindow, Message, wParam, lParam);
}

/** @brief 0x1407BDB30 with 0x1407BE600 (read). */
void Application::GameMainThreadEntry(void* Argument)
{
    static_cast<Application*>(Argument)->GameMain();
}

void Application::GameMain(void)
{
    while (m_bRunning)
    {
        Sleep(1);
    }
}

} // namespace tp::fwk::Win32

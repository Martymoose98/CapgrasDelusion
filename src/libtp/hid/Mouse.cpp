#include "libtp/hid/Mouse.h"

#include <atomic>
#include <memory>
#include <mutex>

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <wrl/client.h>

#include "capgras/Log.h"

namespace tp::hid
{

using Microsoft::WRL::ComPtr;

static constexpr BYTE kButtonIsDown = 0x80;
static constexpr uint32_t kButtonCount = 5;

void Mouse::Update(const MouseRawState& State)
{
    if (!State.m_bIsValid)
    {
        *this = Mouse();
        return;
    }

    m_Pressed = static_cast<uint8_t>(State.m_Held & ~m_State.m_Held);
    m_Released = static_cast<uint8_t>(m_State.m_Held & ~State.m_Held);
    m_WheelTurn = State.m_Wheel - m_State.m_Wheel;
    m_State = State;
}

/** @brief Class name from RTTI (vtable 0x140CE0638, in an unnamed namespace there). */
class MouseRawDeviceWin32 final : public Mouse::RawDevice
{
public:
    explicit MouseRawDeviceWin32(HWND hWindow) : m_hWindow(hWindow) {}

    /** @brief The part of 0x1407C43C0 that makes the device: not exclusive, and also while the window is in the background. */
    bool Initialize(void)
    {
        const HINSTANCE hInstance = GetModuleHandleW(nullptr);
        void** Out = reinterpret_cast<void**>(m_DirectInput.GetAddressOf());

        return SUCCEEDED(DirectInput8Create(hInstance, DIRECTINPUT_VERSION, IID_IDirectInput8W, Out, nullptr)) &&
               SUCCEEDED(m_DirectInput->CreateDevice(GUID_SysMouse, &m_Device, nullptr)) &&
               SUCCEEDED(m_Device->SetDataFormat(&c_dfDIMouse2)) &&
               SUCCEEDED(m_Device->SetCooperativeLevel(m_hWindow, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND));
    }

    /** @brief 0x1407C45C0 with 0x1407C4280 (read). A button only goes down inside the window, but stays down outside it. */
    void Update(void) override
    {
        DIMOUSESTATE2 Report = {};
        POINT OnScreen = {};
        RECT Area = {};
        const bool HasPointer = Read(Report) && GetCursorPos(&OnScreen) != FALSE;
        POINT Pointer = OnScreen;

        if (!HasPointer || !ScreenToClient(m_hWindow, &Pointer) || !GetClientRect(m_hWindow, &Area))
        {
            m_State = MouseRawState();
            return;
        }

        const bool IsInside = PtInRect(&Area, Pointer) != FALSE;
        const bool IsHeld = m_bIsHeldInMiddle && !m_bIsReleased && (!m_bWaitsForPointer || IsInside);
        m_State.m_MovedX = m_State.m_bIsValid ? Pointer.x - m_State.m_X : 0;
        m_State.m_MovedY = m_State.m_bIsValid ? Pointer.y - m_State.m_Y : 0;
        m_State.m_X = Pointer.x;
        m_State.m_Y = Pointer.y;

        if (IsHeld)
        {
            PutInMiddle(Area, OnScreen);
            m_bWaitsForPointer = false;
        }

        m_bWasHeld = IsHeld;

        if (IsInside && !m_bIsReleased)
        {
            SetFrame(Area);
        }

        m_State.m_Wheel += IsInside ? Report.lZ : 0;
        m_State.m_bIsValid = true;

        for (uint32_t Button = 0; Button < kButtonCount; ++Button)
        {
            const uint8_t Bit = static_cast<uint8_t>(1 << Button);
            const bool CanBeDown = IsInside || (m_State.m_Held & Bit) != 0;
            const bool IsDown = CanBeDown && (Report.rgbButtons[Button] & kButtonIsDown) != 0;
            m_State.m_Held = static_cast<uint8_t>(IsDown ? m_State.m_Held | Bit : m_State.m_Held & ~Bit);
        }
    }

    const MouseRawState& GetState(void) const override { return m_State; }

    void SetPointerShown(bool Value) override { m_bWantsShown = Value; }
    void SetHeldInMiddle(bool Value) override { m_bIsHeldInMiddle = Value; }
    void SetKeptInside(bool Value) override { m_bWantsInside = Value; }
    void SetWindowActive(bool Value) override { m_bIsWindowActive = Value; }

    void Apply(void) override
    {
        if (m_bIsWindowActive)
        {
            m_bIsReleased = false;
        }
        else if (!m_bIsReleased)
        {
            const std::lock_guard<std::mutex> Guard(m_FrameLock);
            ClipCursor(nullptr);
            m_Frame = {};
            m_bWaitsForPointer = true;
            m_bIsReleased = true;
        }

        if (const bool WantsShown = m_bWantsShown; WantsShown != m_bIsShown)
        {
            m_bIsShown = WantsShown;
            ::ShowCursor(WantsShown);
        }

        const bool HasNewFrame = m_bHasNewFrame.exchange(false);

        if (m_bWantsInside && (!m_bIsKeptInside || HasNewFrame))
        {
            const std::lock_guard<std::mutex> Guard(m_FrameLock);

            // Ours: retail also takes the empty frame, of before the pointer was inside for the first time.
            m_bIsKeptInside = !IsRectEmpty(&m_Frame) && ClipCursor(&m_Frame) != FALSE;
        }
        else if (!m_bWantsInside && m_bIsKeptInside)
        {
            ClipCursor(nullptr);
            m_bIsKeptInside = false;
        }
    }

private:
    /** @brief Part of 0x1407C45C0 (read). */
    void PutInMiddle(const RECT& Area, const POINT& OnScreen)
    {
        const POINT Middle = { Area.right / 2, Area.bottom / 2 };
        POINT MiddleOnScreen = Middle;

        if (!ClientToScreen(m_hWindow, &MiddleOnScreen))
        {
            return;
        }

        SetCursorPos(MiddleOnScreen.x, MiddleOnScreen.y);

        // Ours: the way to the middle, when it is taken there for the first time, is none that the mouse has gone.
        m_State.m_MovedX = m_bWasHeld ? OnScreen.x - MiddleOnScreen.x : 0;
        m_State.m_MovedY = m_bWasHeld ? OnScreen.y - MiddleOnScreen.y : 0;
        m_State.m_X = Middle.x;
        m_State.m_Y = Middle.y;
    }

    /** @brief Where the window's inside is on the screen. Part of 0x1407C45C0 (read). */
    void SetFrame(const RECT& Area)
    {
        POINT Corner = {};

        if (!ClientToScreen(m_hWindow, &Corner))
        {
            return;
        }

        const RECT Frame = { Corner.x, Corner.y, Corner.x + Area.right, Corner.y + Area.bottom };
        const std::lock_guard<std::mutex> Guard(m_FrameLock);

        if (!EqualRect(&m_Frame, &Frame))
        {
            m_Frame = Frame;
            m_bHasNewFrame = true;
        }
    }

    bool Read(DIMOUSESTATE2& Report)
    {
        if (!m_bIsAcquired)
        {
            m_bIsAcquired = SUCCEEDED(m_Device->Acquire());
        }

        const HRESULT Result = m_Device->GetDeviceState(sizeof(Report), &Report);

        if (FAILED(Result))
        {
            m_bIsAcquired = false;
        }

        return SUCCEEDED(Result);
    }

    HWND m_hWindow;
    ComPtr<IDirectInput8W> m_DirectInput;
    ComPtr<IDirectInputDevice8W> m_Device;
    MouseRawState m_State;
    bool m_bIsAcquired = false;
    bool m_bWasHeld = false; // in the frame before; ours

    // Set by the game's thread, but for m_bIsWindowActive, and carried out by the window's.
    std::atomic<bool> m_bWantsShown = true;      // +0x48
    std::atomic<bool> m_bWantsInside = false;    // +0x49
    std::atomic<bool> m_bIsHeldInMiddle = false; // +0x4A
    std::atomic<bool> m_bIsWindowActive = true;  // +0x4B, the other way round

    bool m_bIsShown = true;                       // +0x45
    bool m_bIsKeptInside = false;                 // +0x46
    std::atomic<bool> m_bIsReleased = false;      // +0x47
    std::atomic<bool> m_bWaitsForPointer = false; // +0x78: until it is over the window again

    std::mutex m_FrameLock; // +0x64
    RECT m_Frame = {};      // +0x68
    std::atomic<bool> m_bHasNewFrame = false; // +0x60
};

static std::unique_ptr<MouseRawDeviceWin32> s_Mouse; // 0x145146EB8

Mouse::RawDevice* InitializeMouse(HWND hWindow)
{
    if (s_Mouse == nullptr)
    {
        s_Mouse = std::make_unique<MouseRawDeviceWin32>(hWindow);

        if (!s_Mouse->Initialize())
        {
            capgras::Log("no mouse: DirectInput does not start");
            s_Mouse.reset();
        }
    }

    return s_Mouse.get();
}

void SetMouseWindowActive(bool Value)
{
    if (s_Mouse != nullptr)
    {
        s_Mouse->SetWindowActive(Value);
    }
}

void ApplyMouse(void)
{
    if (s_Mouse != nullptr)
    {
        s_Mouse->Apply();
    }
}

} // namespace tp::hid

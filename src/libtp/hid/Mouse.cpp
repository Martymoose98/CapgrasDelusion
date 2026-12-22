#include "libtp/hid/Mouse.h"

#include <memory>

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

/**
 * @brief Class name from RTTI (vtable 0x140CE0638, in an unnamed namespace there). Retail's also hides the pointer and keeps it inside
 * the window (0x1407C48A0); ours leaves it alone.
 */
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
        POINT Pointer = {};
        RECT Area = {};

        if (!Read(Report) || !GetCursorPos(&Pointer) || !ScreenToClient(m_hWindow, &Pointer) || !GetClientRect(m_hWindow, &Area))
        {
            m_State = MouseRawState();
            return;
        }

        const bool IsInside = PtInRect(&Area, Pointer) != FALSE;
        m_State.m_MovedX = m_State.m_bIsValid ? Pointer.x - m_State.m_X : 0;
        m_State.m_MovedY = m_State.m_bIsValid ? Pointer.y - m_State.m_Y : 0;
        m_State.m_X = Pointer.x;
        m_State.m_Y = Pointer.y;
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

private:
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

} // namespace tp::hid

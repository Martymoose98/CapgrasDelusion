#include "game/InputManager.h"

#include <cmath>

using tp::hid::Keyboard;
using tp::hid::KeyCode;
using tp::hid::kPadCount;
using tp::hid::MouseRawState;
using tp::hid::Pad;
using tp::hid::PadRawState;

static constexpr float kStickThreshold = 0.2f; // 0x1400772C0

/** @brief Which way the left stick points. The bits are retail's (0x1400772C0, read). */
enum StickDirections : uint8_t
{
    STICK_LEFT = 1 << 0,
    STICK_RIGHT = 1 << 1,
    STICK_UP = 1 << 2,
    STICK_DOWN = 1 << 3,
};

/** @brief The three bits of one button of the record. */
static uint8_t GetButtonBits(bool IsPressed, bool IsHeld, bool IsReleased) noexcept
{
    return static_cast<uint8_t>((IsPressed ? BUTTON_PRESSED : 0) | (IsHeld ? BUTTON_HELD : 0) | (IsReleased ? BUTTON_RELEASED : 0));
}

static uint8_t GetPadBits(const Pad& Source, uint32_t Button) noexcept
{
    return GetButtonBits((Source.GetPressed() & Button) != 0, (Source.GetHeld() & Button) != 0, (Source.GetReleased() & Button) != 0);
}

static uint8_t GetMouseBits(const tp::hid::Mouse& Source, uint8_t Button) noexcept
{
    return GetButtonBits((Source.GetPressed() & Button) != 0, (Source.GetHeld() & Button) != 0, (Source.GetReleased() & Button) != 0);
}

/** @brief 0x140077210 (read). */
static uint8_t GetKeyBits(const Keyboard& Source, KeyCode Key)
{
    return GetButtonBits(Source.IsPressed(Key), Source.IsHeld(Key), Source.IsReleased(Key));
}

static uint8_t GetStickBits(uint8_t Before, uint8_t Now, uint8_t Direction) noexcept
{
    const bool WasHeld = (Before & Direction) != 0;
    const bool IsHeld = (Now & Direction) != 0;

    return GetButtonBits(IsHeld && !WasHeld, IsHeld, WasHeld && !IsHeld);
}

/** @brief The start of 0x1400772C0 (read): only the axis that is further out counts, the vertical one when both are equal. */
static uint8_t GetStickDirections(const Pad& Source) noexcept
{
    const float X = Source.GetLeftStickX();
    const float Y = Source.GetLeftStickY();

    if (std::fabs(X) <= std::fabs(Y))
    {
        return Y > kStickThreshold ? STICK_UP : Y < -kStickThreshold ? STICK_DOWN : 0;
    }

    return X > kStickThreshold ? STICK_RIGHT : X < -kStickThreshold ? STICK_LEFT : 0;
}

InputManager& InputManager::GetInstance(void)
{
    static InputManager s_Instance;

    return s_Instance;
}

bool InputManager::OnMessage(HWND hWindow, UINT, WPARAM, LPARAM)
{
    if (m_hWindow.load(std::memory_order_relaxed) == nullptr)
    {
        m_KeyboardDevice = tp::hid::InitializeKeyboard();
        m_MouseDevice = tp::hid::InitializeMouse(hWindow);
        m_hWindow.store(hWindow, std::memory_order_release);
    }

    return true;
}

UnitPoint InputManager::ToUnitPoint(int32_t X, int32_t Y) const
{
    RECT Area = {};
    const HWND hWindow = m_hWindow.load(std::memory_order_acquire);

    if (hWindow == nullptr || !GetClientRect(hWindow, &Area) || Area.right == 0 || Area.bottom == 0)
    {
        return {};
    }

    return { static_cast<float>(X) / static_cast<float>(Area.right), static_cast<float>(Y) / static_cast<float>(Area.bottom) };
}

void InputManager::Update(float DeltaSeconds)
{
    const HWND hWindow = m_hWindow.load(std::memory_order_acquire);

    if (hWindow == nullptr)
    {
        return;
    }

    if (m_MouseDevice != nullptr)
    {
        m_MouseDevice->Update();
    }

    Pad::RawDevice& PadDevice = tp::hid::GetPadDevice();
    PadDevice.Update(DeltaSeconds);

    std::array<PadRawState, kPadCount> Pads;

    for (uint32_t Index = 0; Index < kPadCount; ++Index)
    {
        Pads[Index] = PadDevice.GetState(Index);
    }

    // Retail keeps a flag that WM_ACTIVATE sets and clears (0x14443E48E).
    const bool IsActive = GetForegroundWindow() == hWindow;
    const Keyboard::KeySet Keys = m_KeyboardDevice != nullptr ? m_KeyboardDevice->GetState() : Keyboard::KeySet();
    Update(Keys, m_MouseDevice != nullptr ? m_MouseDevice->GetState() : MouseRawState(), Pads, IsActive);
}

void InputManager::Update(const Keyboard::KeySet& Keys, const MouseRawState& Mouse, const std::array<PadRawState, kPadCount>& Pads,
                          bool IsActive)
{
    // The devices are followed all the time, so that a button held while the window becomes active is not a new one.
    m_Keyboard.Update(Keys);
    m_Mouse.Update(Mouse);

    for (uint32_t Index = 0; Index < kPadCount; ++Index)
    {
        m_Pads[Index].Update(Pads[Index]);
    }

    // The first frame after the window became active does not count yet either.
    const bool IsCounting = IsActive && !m_bWasInactive;
    m_bWasInactive = !IsActive;
    m_MenuInput = MenuInput();

    if (!IsCounting)
    {
        m_StickDirections = {};
        return;
    }

    for (uint32_t Index = 0; Index < kPadCount; ++Index)
    {
        if ((m_Pads[Index].GetPressed() & tp::hid::PAD_ANY) != 0)
        {
            m_MenuInput.m_bHasAnyPadButton = true;
            m_PlayerPad = Index; // ours: retail only changes it at "press any button"
        }
    }

    const Pad& PlayerPad = m_Pads[m_PlayerPad];
    const uint8_t Before = m_StickDirections[m_PlayerPad];
    const uint8_t Now = GetStickDirections(PlayerPad);
    m_StickDirections[m_PlayerPad] = Now;

    const UnitPoint Pointer = ToUnitPoint(m_Mouse.GetState().m_X, m_Mouse.GetState().m_Y);
    const bool HasMoved = m_Mouse.GetState().m_MovedX != 0 || m_Mouse.GetState().m_MovedY != 0 || m_Mouse.GetWheelTurn() != 0;
    const uint8_t AnyMouseBits = m_Mouse.GetPressed() | m_Mouse.GetHeld() | m_Mouse.GetReleased();

    m_MenuInput.m_bIsActive = true;
    m_MenuInput.m_MouseX = Pointer.m_X;
    m_MenuInput.m_MouseY = Pointer.m_Y;
    m_MenuInput.m_bHasMouseMoved = HasMoved || AnyMouseBits != 0;
    m_MenuInput.m_MouseLeft = GetMouseBits(m_Mouse, tp::hid::MOUSE_LEFT);
    m_MenuInput.m_MouseRight = GetMouseBits(m_Mouse, tp::hid::MOUSE_RIGHT);

    // A decides and B cancels: what a new system save has at 0x1411FE00E (0x1403B3840, read). The other way round is a setting.
    m_MenuInput.m_PadUp = GetPadBits(PlayerPad, tp::hid::PAD_UP);
    m_MenuInput.m_PadDown = GetPadBits(PlayerPad, tp::hid::PAD_DOWN);
    m_MenuInput.m_PadLeft = GetPadBits(PlayerPad, tp::hid::PAD_LEFT);
    m_MenuInput.m_PadRight = GetPadBits(PlayerPad, tp::hid::PAD_RIGHT);
    m_MenuInput.m_PadStart = GetPadBits(PlayerPad, tp::hid::PAD_START);
    m_MenuInput.m_PadDecide = GetPadBits(PlayerPad, tp::hid::PAD_A);
    m_MenuInput.m_PadCancel = GetPadBits(PlayerPad, tp::hid::PAD_B);
    m_MenuInput.m_StickUp = GetStickBits(Before, Now, STICK_UP);
    m_MenuInput.m_StickDown = GetStickBits(Before, Now, STICK_DOWN);
    m_MenuInput.m_StickLeft = GetStickBits(Before, Now, STICK_LEFT);
    m_MenuInput.m_StickRight = GetStickBits(Before, Now, STICK_RIGHT);

    // W, A, S and D are the keys for walking in a new save; the player can change them (0x1403B3240, read).
    m_MenuInput.m_KeyDecide = GetKeyBits(m_Keyboard, KeyCode::Enter);
    m_MenuInput.m_KeyCancel = GetKeyBits(m_Keyboard, KeyCode::Escape);
    m_MenuInput.m_KeyUp = GetKeyBits(m_Keyboard, KeyCode::Up);
    m_MenuInput.m_KeyDown = GetKeyBits(m_Keyboard, KeyCode::Down);
    m_MenuInput.m_KeyLeft = GetKeyBits(m_Keyboard, KeyCode::Left);
    m_MenuInput.m_KeyRight = GetKeyBits(m_Keyboard, KeyCode::Right);
    m_MenuInput.m_KeyForward = GetKeyBits(m_Keyboard, KeyCode::W);
    m_MenuInput.m_KeyBack = GetKeyBits(m_Keyboard, KeyCode::S);
    m_MenuInput.m_KeyWalkLeft = GetKeyBits(m_Keyboard, KeyCode::A);
    m_MenuInput.m_KeyWalkRight = GetKeyBits(m_Keyboard, KeyCode::D);

    m_MenuInput.m_bHasAnyButton = m_MenuInput.m_bHasAnyPadButton || m_Mouse.GetPressed() != 0 || m_Keyboard.IsAnyPressed();
}

#include "game/InputManager.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "game/CGameTask.h"
#include "game/CTalkWindow.h"
#include "game/MapInfoWindow.h"
#include "game/PlayableManager.h"
#include "game/UIManager.h"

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
    if (Key == KeyCode::None)
    {
        return 0;
    }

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
    UpdatePointer();
}

bool InputManager::ChooseHoldsPointer(bool IsPlayed) const
{
    if (!IsPlayed || !IsWindowActive() || !m_Mouse.GetState().m_bIsValid || m_bIsPadInUse || m_bHasOnlyMoved)
    {
        return false;
    }

    if (m_bHoldsPointer)
    {
        return true;
    }

    const UnitPoint Pointer = ToUnitPoint(m_Mouse.GetState().m_X, m_Mouse.GetState().m_Y);

    return Pointer.m_X >= 0.0f && Pointer.m_X <= 1.0f && Pointer.m_Y >= 0.0f && Pointer.m_Y <= 1.0f;
}

void InputManager::UpdatePointer(void)
{
    // Retail asks a flag at 0x14130B72C for the first (what sets it was not found), and 0x140086B60 for the menus and windows. A talk frees
    // the pointer only while it offers a choice there; ours does for every talk.
    const bool IsPlayed = CGameTask::GetInstance().IsMapRunning() && snow::PlayableManager::GetInstance().GetPlayer() != nullptr;
    const bool HasMenu = UIManager::GetInstance().IsAnyOpen() || CTalkWindow::GetInstance().IsOpen() ||
                         MapInfoWindow::GetInstance().IsOpen();
    const bool IsWanted = m_PointerUse == PointerUse::Game ? IsPlayed && !HasMenu : m_PointerUse == PointerUse::Held;
    const bool Holds = ChooseHoldsPointer(IsWanted);

    if (std::exchange(m_bHoldsPointer, Holds) == Holds || m_MouseDevice == nullptr)
    {
        return;
    }

    // The mouse of a test is none of the system's: nobody's pointer is to be taken for it.
    if (Holds && !m_MouseDevice->GetState().m_bIsValid)
    {
        return;
    }

    m_MouseDevice->SetPointerShown(!Holds);
    m_MouseDevice->SetHeldInMiddle(Holds);
    m_MouseDevice->SetKeptInside(Holds);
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
    m_PlayerInput = PlayerInput();
    m_SkipInput = SkipInput();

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
    m_MenuInput.m_Wheel = m_Mouse.GetWheelTurn();
    m_MenuInput.m_MouseLeft = GetMouseBits(m_Mouse, tp::hid::MOUSE_LEFT);
    m_MenuInput.m_MouseRight = GetMouseBits(m_Mouse, tp::hid::MOUSE_RIGHT);

    m_MenuInput.m_PadUp = GetPadBits(PlayerPad, tp::hid::PAD_UP);
    m_MenuInput.m_PadDown = GetPadBits(PlayerPad, tp::hid::PAD_DOWN);
    m_MenuInput.m_PadLeft = GetPadBits(PlayerPad, tp::hid::PAD_LEFT);
    m_MenuInput.m_PadRight = GetPadBits(PlayerPad, tp::hid::PAD_RIGHT);
    m_MenuInput.m_PadRightShoulder = GetPadBits(PlayerPad, tp::hid::PAD_RIGHT_SHOULDER);
    m_MenuInput.m_PadLeftShoulder = GetPadBits(PlayerPad, tp::hid::PAD_LEFT_SHOULDER);
    m_MenuInput.m_PadLeftTrigger = GetPadBits(PlayerPad, tp::hid::PAD_LEFT_TRIGGER);
    m_MenuInput.m_PadRightTrigger = GetPadBits(PlayerPad, tp::hid::PAD_RIGHT_TRIGGER);
    m_MenuInput.m_PadStart = GetPadBits(PlayerPad, tp::hid::PAD_START);
    m_MenuInput.m_Menu = GetActionBits(InputAction::Menu);
    m_MenuInput.m_Map = GetActionBits(InputAction::Map);
    m_MenuInput.m_PadDecide = GetPadBits(PlayerPad, m_bDecidesWithA ? tp::hid::PAD_A : tp::hid::PAD_B);
    m_MenuInput.m_PadCancel = GetPadBits(PlayerPad, m_bDecidesWithA ? tp::hid::PAD_B : tp::hid::PAD_A);
    m_MenuInput.m_StickUp = GetStickBits(Before, Now, STICK_UP);
    m_MenuInput.m_StickDown = GetStickBits(Before, Now, STICK_DOWN);
    m_MenuInput.m_StickLeft = GetStickBits(Before, Now, STICK_LEFT);
    m_MenuInput.m_StickRight = GetStickBits(Before, Now, STICK_RIGHT);

    m_MenuInput.m_KeyDecide = GetKeyBits(m_Keyboard, KeyCode::Enter);
    m_MenuInput.m_KeyCancel = GetKeyBits(m_Keyboard, KeyCode::Escape);
    m_MenuInput.m_KeyUp = GetKeyBits(m_Keyboard, KeyCode::Up);
    m_MenuInput.m_KeyDown = GetKeyBits(m_Keyboard, KeyCode::Down);
    m_MenuInput.m_KeyLeft = GetKeyBits(m_Keyboard, KeyCode::Left);
    m_MenuInput.m_KeyRight = GetKeyBits(m_Keyboard, KeyCode::Right);
    m_MenuInput.m_KeyForward = GetKeyBits(m_Keyboard, m_Bindings.GetKey(InputKey::Forward));
    m_MenuInput.m_KeyBack = GetKeyBits(m_Keyboard, m_Bindings.GetKey(InputKey::Back));
    m_MenuInput.m_KeyWalkLeft = GetKeyBits(m_Keyboard, m_Bindings.GetKey(InputKey::Left));
    m_MenuInput.m_KeyWalkRight = GetKeyBits(m_Keyboard, m_Bindings.GetKey(InputKey::Right));

    const bool HasDeskButton = m_Mouse.GetPressed() != 0 || m_Keyboard.IsAnyPressed();
    m_MenuInput.m_bHasAnyButton = m_MenuInput.m_bHasAnyPadButton || HasDeskButton;

    if (m_MenuInput.m_bHasAnyPadButton || Now != 0)
    {
        m_bIsPadInUse = true;
    }
    else if (HasDeskButton || HasMoved)
    {
        m_bIsPadInUse = false;
    }

    if (AnyMouseBits != 0 || m_Keyboard.IsAnyHeld())
    {
        m_bHasOnlyMoved = false;
    }
    else if (HasMoved && !m_bHoldsPointer)
    {
        m_bHasOnlyMoved = true;
    }

    // Of the pad all but the triggers and pressing the sticks. A key or a button of the mouse counts for as long as it is held.
    static constexpr uint32_t kAnyButtonOfScenes = 0xFFFF;
    const uint32_t PadPressed = PlayerPad.GetPressed();
    m_SkipInput.m_bHasAny = (PadPressed & kAnyButtonOfScenes) != 0 || m_Mouse.GetHeld() != 0 || m_Keyboard.IsAnyHeld();
    m_SkipInput.m_bSkips = (PadPressed & tp::hid::PAD_START) != 0 || m_Keyboard.IsPressed(KeyCode::Escape);

    UpdatePlayerInput();

    static constexpr InputAction kMagics[] = { InputAction::Magic1, InputAction::Magic2, InputAction::Magic3, InputAction::Magic4 };
    static constexpr InputAction kQuickLists[] = { InputAction::Things, InputAction::Swords, InputAction::LargeSwords,
                                                   InputAction::Spears };
    const auto GetBits = [this](InputAction Which) { return GetActionBits(Which); };

    std::ranges::transform(kMagics, m_MenuInput.m_Magic.begin(), GetBits);
    std::ranges::transform(kQuickLists, m_MenuInput.m_QuickLists.begin(), GetBits);
}

/** @brief The button of the pad and the key for it together. 0x1403D44B0, 0x1403D3DB0 and 0x1403D41C0 (read). */
uint8_t InputManager::GetActionBits(InputAction Which) const
{
    const uint32_t Button = m_Bindings.GetPadButton(Which);

    const uint8_t PadBits = Button != 0 ? GetPadBits(m_Pads[m_PlayerPad], Button) : uint8_t(0);

    return static_cast<uint8_t>(PadBits | GetKeyBits(m_Keyboard, m_Bindings.GetKey(Which)));
}

/** @brief Two keys that stand for a stick: 1, -1, or 0 for none and both. 0x1403D1F30 (read). */
static float GetKeyAxis(const Keyboard& Keys, KeyCode Positive, KeyCode Negative) noexcept
{
    return (Keys.IsHeld(Positive) ? 1.0f : 0.0f) - (Keys.IsHeld(Negative) ? 1.0f : 0.0f);
}

/** @brief The stick is all the way out before it touches its rim, and in the corners it is not out any further. In 0x1406BCB40. */
static StickInput MakeStick(float X, float Y) noexcept
{
    static constexpr float kFullyOut = 0.9f;

    StickInput Stick = { std::clamp(X / kFullyOut, -1.0f, 1.0f), std::clamp(Y / kFullyOut, -1.0f, 1.0f) };
    const float Length = std::sqrt(Stick.m_X * Stick.m_X + Stick.m_Y * Stick.m_Y);

    if (Length > 1.0f)
    {
        Stick.m_X /= Length;
        Stick.m_Y /= Length;
    }

    return Stick;
}

/**
 * @brief That the mouse strikes is inferred: retail has the two blows on keys that nobody would look for, and five places for the mouse
 * (0x1403D2EA0). Ours: the middle button of the mouse locks on as well, since the End key is far from the hand that walks.
 */
uint8_t InputManager::GetFightButtons(void) const
{
    static constexpr struct
    {
        InputAction m_Action;
        uint8_t m_Mouse;
    } kButtons[static_cast<size_t>(FightButton::Count)] = {
        { InputAction::Light, tp::hid::MOUSE_LEFT }, { InputAction::Heavy, tp::hid::MOUSE_RIGHT }, { InputAction::Magic1, 0 },
        { InputAction::Magic2, 0 },                  { InputAction::Magic3, 0 },                   { InputAction::Magic4, 0 },
        { InputAction::LockOn, tp::hid::MOUSE_MIDDLE },
    };

    uint8_t Held = 0;

    for (size_t Index = 0; Index < std::size(kButtons); ++Index)
    {
        const auto& Button = kButtons[Index];

        if ((GetActionBits(Button.m_Action) & BUTTON_HELD) != 0 || (m_Mouse.GetHeld() & Button.m_Mouse) != 0)
        {
            Held |= static_cast<uint8_t>(1u << Index);
        }
    }

    return Held;
}

void InputManager::UpdatePlayerInput(void) noexcept
{
    // Retail works the walking key's part of the way out from the two stages of RunnerSpec (0x1403D1C50, read), which gives this for all
    // three rows.
    static constexpr float kSlowWay = 0.2375f;

    const auto GetAxis = [this](InputKey Positive, InputKey Negative)
    { return GetKeyAxis(m_Keyboard, m_Bindings.GetKey(Positive), m_Bindings.GetKey(Negative)); };

    const Pad& PlayerPad = m_Pads[m_PlayerPad];
    const float KeyWay = (GetKeyBits(m_Keyboard, m_Bindings.GetKey(InputKey::Slow)) & BUTTON_HELD) != 0 ? kSlowWay : 1.0f;
    const MouseRawState& Mouse = m_Mouse.GetState();

    // 0x1403D36F0 and its like (read): each asks the other stick.
    StickInput Walk = { PlayerPad.GetLeftStickX(), PlayerPad.GetLeftStickY() };
    StickInput Look = { PlayerPad.GetRightStickX(), PlayerPad.GetRightStickY() };

    if (m_bExchangesSticks)
    {
        std::swap(Walk, Look);
    }

    m_PlayerInput.m_Move = MakeStick(Walk.m_X + GetAxis(InputKey::Right, InputKey::Left) * KeyWay,
                                     Walk.m_Y + GetAxis(InputKey::Forward, InputKey::Back) * KeyWay);
    m_PlayerInput.m_Look = { std::clamp(Look.m_X + GetAxis(InputKey::LookRight, InputKey::LookLeft), -1.0f, 1.0f),
                             std::clamp(Look.m_Y + GetAxis(InputKey::LookUp, InputKey::LookDown), -1.0f, 1.0f) };

    // A free pointer turns nothing. 0x1403D36F0 (read).
    m_PlayerInput.m_LookMouse = { m_bHoldsPointer ? static_cast<float>(Mouse.m_MovedX) : 0.0f,
                                  m_bHoldsPointer ? static_cast<float>(Mouse.m_MovedY) : 0.0f };
    const uint8_t Jump = GetActionBits(InputAction::Jump);
    m_PlayerInput.m_bJumpPressed = (Jump & BUTTON_PRESSED) != 0;
    m_PlayerInput.m_bJumpHeld = (Jump & BUTTON_HELD) != 0;

    const uint8_t Use = GetActionBits(InputAction::Use);
    m_PlayerInput.m_bUsePressed = (Use & BUTTON_PRESSED) != 0;
    m_PlayerInput.m_bUseHeld = (Use & BUTTON_HELD) != 0;

    m_PlayerInput.m_bResetsView = (PlayerPad.GetPressed() & m_Bindings.GetPadButton(InputAction::LockOn)) != 0;
    m_PlayerInput.m_FightHeld = GetFightButtons();
    m_PlayerInput.m_bSwitchPressed = (GetKeyBits(m_Keyboard, m_Bindings.GetSwitchKey()) & BUTTON_PRESSED) != 0 ||
                                     (PlayerPad.GetPressed() & m_Bindings.GetSwitchButton()) != 0;
}

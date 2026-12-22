#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "game/MenuInput.h"
#include "game/PlayerInput.h"
#include "libtp/fwk/Win32Application.h"
#include "libtp/hid/Keyboard.h"
#include "libtp/hid/Mouse.h"
#include "libtp/hid/Pad.h"

/** @brief A place in the window, 0 to 1 from the left and from the top. */
struct UnitPoint
{
    float m_X = 0.0f;
    float m_Y = 0.0f;
};

/**
 * @brief The player's input: reads the devices once a frame and makes the menus' record of it. Class name from RTTI (vtable 0x140AC00D0).
 * Add it to the application's message hooks: the first message tells it the window and lets it start the devices on the window's thread.
 * Being a message hook is ours; retail starts the devices with its other systems.
 */
class InputManager final : public tp::fwk::Win32::IWindowMessageHook
{
public:
    static InputManager& GetInstance(void);

    /** @brief Never keeps a message for itself. */
    bool OnMessage(HWND hWindow, UINT Message, WPARAM wParam, LPARAM lParam) override;

    /** @brief Once a frame, on the game's thread, before the menus. 0x140076500 with 0x1400772C0 (read). */
    void Update(float DeltaSeconds);

    /** @brief The same with given states of the devices. For the tests; ours. */
    void Update(const tp::hid::Keyboard::KeySet& Keys, const tp::hid::MouseRawState& Mouse,
                const std::array<tp::hid::PadRawState, tp::hid::kPadCount>& Pads, bool IsActive);

    /** @brief The player's keys for walking, which move a selection too: W, S, A and D in a new system save (0x1403B3240, read). */
    struct WalkKeys
    {
        tp::hid::KeyCode m_Forward = tp::hid::KeyCode::W;
        tp::hid::KeyCode m_Back = tp::hid::KeyCode::S;
        tp::hid::KeyCode m_Left = tp::hid::KeyCode::A;
        tp::hid::KeyCode m_Right = tp::hid::KeyCode::D;
    };

    void SetWalkKeys(const WalkKeys& Value) noexcept { m_WalkKeys = Value; }

    /** @brief The keys for the actions 0x2000012 and 0x2000013; these are the ones of a new system save (0x1403D1E10, read; measured). */
    struct MenuKeys
    {
        tp::hid::KeyCode m_Menu = tp::hid::KeyCode::P;
        tp::hid::KeyCode m_Map = tp::hid::KeyCode::M;
    };

    void SetMenuKeys(const MenuKeys& Value) noexcept { m_MenuKeys = Value; }

    /** @brief The setting that exchanges A and B, 0x1411FE00E: true in a new system save. */
    void SetDecidesWithA(bool Value) noexcept { m_bDecidesWithA = Value; }
    bool DecidesWithA(void) const noexcept { return m_bDecidesWithA; }

    /** @brief 0x140075F30 (read). */
    const MenuInput& GetMenuInput(void) const noexcept { return m_MenuInput; }

    /** @brief Whether the player is with this window and not with another one. */
    bool IsWindowActive(void) const noexcept { return !m_bWasInactive; }

    /** @brief The sticks and buttons of the game itself. Nothing while the window is not the active one. Part of 0x1406BCB40 (read). */
    const PlayerInput& GetPlayerInput(void) const noexcept { return m_PlayerInput; }

    /** @brief Nothing while the window is not the active one, as above. */
    const SkipInput& GetSkipInput(void) const noexcept { return m_SkipInput; }

    /** @brief The devices as this frame sees them; of the pads the player's. Ours, for the camera that looks at a map. */
    const tp::hid::Keyboard& GetKeyboard(void) const noexcept { return m_Keyboard; }
    const tp::hid::Mouse& GetMouse(void) const noexcept { return m_Mouse; }
    const tp::hid::Pad& GetPad(void) const noexcept { return m_Pads[m_PlayerPad]; }
    const tp::hid::PadRawState& GetPadState(void) const noexcept { return m_Pads[m_PlayerPad].GetState(); }

    /** @brief Whether the pointer is held for the game, as in retail, or whatever that does, for a program that has a use for it. Ours. */
    enum class PointerUse : uint8_t
    {
        Game,
        Free,
        Held,
    };

    void SetPointerUse(PointerUse Value) noexcept { m_PointerUse = Value; }

    /**
     * @brief Whether the player last used a pad, for texts that name buttons. 0x14443E48C (read where it is used: the signs of 0x14008EC00
     * and the shaking of 0x1400760B0); what sets it was not found, so when it changes is ours.
     */
    bool IsPadInUse(void) const noexcept { return m_bIsPadInUse; }

    /**
     * @brief Whether the pointer is to be hidden and held in the middle, so that the mouse turns the camera: while the game is played with
     * the mouse and no menu is there. A mouse that is moved alone does not begin it, a key or a button does; and it begins only over the
     * window. 0x1403D3F20 with 0x1403D3410 (read).
     */
    bool ChooseHoldsPointer(bool IsPlayed) const;
    bool HoldsPointer(void) const noexcept { return m_bHoldsPointer; }

    /** @brief From pixels of the client area; outside of it the values are below 0 or above 1. */
    UnitPoint ToUnitPoint(int32_t X, int32_t Y) const;

    /** @brief The end of 0x1403D4740 (read): tells the mouse what has changed. Update does it by itself unless it is given the states. */
    void UpdatePointer(void);

private:
    void UpdatePlayerInput(void) noexcept;

    /** @brief PlayerInput::m_FightHeld. */
    uint8_t GetFightButtons(const tp::hid::Pad& PlayerPad) const noexcept;

    std::atomic<HWND> m_hWindow = nullptr; // set last, when the devices are there
    tp::hid::Keyboard::RawDevice* m_KeyboardDevice = nullptr;
    tp::hid::Mouse::RawDevice* m_MouseDevice = nullptr;

    tp::hid::Keyboard m_Keyboard;                                // +0x40 of tp::hid::Input
    tp::hid::Mouse m_Mouse;                                      // +0x08
    std::array<tp::hid::Pad, tp::hid::kPadCount> m_Pads;         // +0xA8
    std::array<uint8_t, tp::hid::kPadCount> m_StickDirections = {};
    uint32_t m_PlayerPad = 0;                                    // 0x14443E488
    bool m_bWasInactive = true;                                  // +0x674
    bool m_bIsPadInUse = false;                                  // 0x14443E48C
    bool m_bHasOnlyMoved = false;                                // 0x14443E48D: the mouse, since a key or a button was used
    bool m_bHoldsPointer = false;                                // 0x14443E48F
    PointerUse m_PointerUse = PointerUse::Game;                  // ours
    bool m_bDecidesWithA = true;
    WalkKeys m_WalkKeys;
    MenuKeys m_MenuKeys;
    MenuInput m_MenuInput;                                       // +0x13F8
    PlayerInput m_PlayerInput;
    SkipInput m_SkipInput;
};

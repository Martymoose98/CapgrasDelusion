#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "libtp/hid/Keyboard.h"

/**
 * @brief What the player can do with a button of the pad and with a key, in the order of the settings. 0x1403D1E10 (read), which has the
 * numbers of the logical buttons in retail. The names are ours.
 */
enum class InputAction : size_t
{
    Jump = 0,         // 0x2000009
    Use = 1,          // 0x200000C and 0x2000011
    Heavy = 2,        // 0x200000B
    Light = 3,        // 0x200000A
    Magic1 = 4,       // 0x200000D
    Magic2 = 5,       // 0x200000E
    Magic3 = 6,       // 0x200000F
    Magic4 = 7,       // 0x2000010
    Menu = 8,         // 0x2000012
    Map = 9,          // 0x2000013
    Things = 10,      // 0x2000014: the four quick lists
    LargeSwords = 11, // 0x2000015
    Spears = 12,      // 0x2000016
    Swords = 13,      // 0x2000017
    LockOn = 14,      // 0x2000018
    Count = 15,
};

/**
 * @brief The keys that the pad has sticks for, or nothing. In the order of the settings, named after the list of the keys in the options.
 */
enum class InputKey : size_t
{
    Forward = 0,
    Back = 1,
    Left = 2,
    Right = 3,
    LookUp = 4,
    LookDown = 5,
    LookLeft = 6,
    LookRight = 7,
    Slow = 8,
    LastTarget = 9, // of who is looked at: to the one on the left
    NextTarget = 10,
    Count = 11,
};

/** @brief Which button and which key does what. Without settings it is as in a new system save (keyconf_param.bxon, measured). */
class InputBindings
{
public:
    static constexpr size_t kActions = static_cast<size_t>(InputAction::Count);
    static constexpr size_t kKeys = static_cast<size_t>(InputKey::Count);
    static constexpr uint8_t kNothing = 0xFF; // for an action without a button

    InputBindings(void) noexcept;

    /** @brief By the numbers of the settings; those that mean nothing leave the action without one. */
    InputBindings(const std::array<uint8_t, kActions>& PadButtons, const std::array<uint8_t, kActions>& ActionKeys,
                  const std::array<uint8_t, kKeys>& Keys) noexcept;

    /** @brief A bit of PadButtons, 0 for none. */
    uint32_t GetPadButton(InputAction Which) const noexcept { return m_PadButtons[static_cast<size_t>(Which)]; }
    tp::hid::KeyCode GetKey(InputAction Which) const noexcept { return m_ActionKeys[static_cast<size_t>(Which)]; }
    tp::hid::KeyCode GetKey(InputKey Which) const noexcept { return m_Keys[static_cast<size_t>(Which)]; }

    void SetKey(InputKey Which, tp::hid::KeyCode Key) noexcept { m_Keys[static_cast<size_t>(Which)] = Key; }

    /**
     * @brief Ours: the button and the key that change over to the one who goes along (PartnerSwitch). The game's settings have no place
     * for a sixteenth action, so it has two bytes of its own, SystemSaveData::m_SwitchButton and m_SwitchKey: 0 for the usual one, as in
     * every file that the game has written. The numbers are those of the other actions: 0 to 15 for a button, a KeyCode for a key, or
     * kNothing.
     */
    static uint8_t ReadSwitchButton(uint8_t Stored) noexcept;
    static uint8_t StoreSwitchButton(uint8_t Button) noexcept;
    static uint8_t ReadSwitchKey(uint8_t Stored) noexcept;
    static uint8_t StoreSwitchKey(uint8_t Key) noexcept;

    /** @brief As the settings have them. The usual ones give way to an action that has the same button or key. */
    void SetSwitch(uint8_t StoredButton, uint8_t StoredKey) noexcept;
    uint32_t GetSwitchButton(void) const noexcept { return m_SwitchButton; }
    tp::hid::KeyCode GetSwitchKey(void) const noexcept { return m_SwitchKey; }

private:
    std::array<uint32_t, kActions> m_PadButtons = {};
    std::array<tp::hid::KeyCode, kActions> m_ActionKeys = {};
    std::array<tp::hid::KeyCode, kKeys> m_Keys = {};
    uint32_t m_SwitchButton = 0;
    tp::hid::KeyCode m_SwitchKey = {};
};

#pragma once

#include <array>
#include <cstdint>

/** @brief What a button did in this frame. The bits are retail's (0x1400772C0), the names ours. */
enum ButtonBits : uint8_t
{
    BUTTON_PRESSED = 1 << 0,  // went down in this frame
    BUTTON_HELD = 1 << 1,
    BUTTON_RELEASED = 1 << 2, // went up in this frame
};

/**
 * @brief One player's input for the menus. Retail's record has 68 bytes and more buttons; these are the ones the title reads, with
 * their offsets in it. Filled in by InputManager (0x1400772C0).
 */
struct MenuInput
{
    float m_MouseX = 0.0f;             // +0x10, 0 to 1 over the picture
    float m_MouseY = 0.0f;             // +0x14
    int32_t m_Wheel = 0;               // +0x18, how far it was turned, up is positive
    uint8_t m_PadUp = 0;               // +0x1C, D-pad
    uint8_t m_PadDown = 0;             // +0x1D
    uint8_t m_PadLeft = 0;             // +0x1E
    uint8_t m_PadRight = 0;            // +0x1F
    uint8_t m_StickUp = 0;             // +0x20, left stick
    uint8_t m_StickDown = 0;           // +0x21
    uint8_t m_StickLeft = 0;           // +0x22
    uint8_t m_StickRight = 0;          // +0x23
    uint8_t m_PadDecide = 0;           // +0x24
    uint8_t m_PadCancel = 0;           // +0x25
    uint8_t m_PadRightShoulder = 0;    // +0x26
    uint8_t m_PadLeftShoulder = 0;     // +0x27
    uint8_t m_PadStart = 0;            // +0x2A
    uint8_t m_PadLeftTrigger = 0;      // +0x2C
    uint8_t m_PadRightTrigger = 0;     // +0x2D
    uint8_t m_Menu = 0;                // the actions 0x2000012 and 0x2000013, which retail asks its table of keys for (0x1403D44B0)
    uint8_t m_Map = 0;                 //
    uint8_t m_MouseLeft = 0;           // +0x30
    uint8_t m_MouseRight = 0;          // +0x32
    uint8_t m_KeyDecide = 0;           // +0x33, Enter
    uint8_t m_KeyCancel = 0;           // +0x34, Escape
    uint8_t m_KeyLeft = 0;             // +0x35, the arrow key
    uint8_t m_KeyRight = 0;            // +0x36
    uint8_t m_KeyUp = 0;               // +0x37
    uint8_t m_KeyDown = 0;             // +0x38
    uint8_t m_KeyWalkLeft = 0;         // +0x39, the player's key for walking to the left
    uint8_t m_KeyWalkRight = 0;        // +0x3A
    uint8_t m_KeyForward = 0;          // +0x3B
    uint8_t m_KeyBack = 0;             // +0x3C
    std::array<uint8_t, 4> m_Magic = {};      // the actions 0x200000D to 0x2000010, on which magic lies
    std::array<uint8_t, 4> m_QuickLists = {}; // 0x2000014 and 0x2000017, 0x2000015, 0x2000016: things and three kinds of weapons
    bool m_bIsActive = false;          // +0x3E, nothing counts without it
    bool m_bHasMouseMoved = false;     // +0x40, moved or clicked
    bool m_bHasAnyButton = false;      // ours: the answer of 0x1404EEDE0, which reads the devices itself
    bool m_bHasAnyPadButton = false;   // ours: the pads' part of it

    /** @brief The four directions with all that stands for them. 0x1400782F0, 0x140077F50, 0x140078090 and 0x140078270 (read). */
    uint8_t GetUp(void) const noexcept { return m_PadUp | m_StickUp | m_KeyUp | m_KeyForward; }
    uint8_t GetDown(void) const noexcept { return m_PadDown | m_StickDown | m_KeyDown | m_KeyBack; }
    uint8_t GetLeft(void) const noexcept { return m_PadLeft | m_StickLeft | m_KeyLeft | m_KeyWalkLeft; }
    uint8_t GetRight(void) const noexcept { return m_PadRight | m_StickRight | m_KeyRight | m_KeyWalkRight; }

    /** @brief 0x1400891A0 without the mouse (read). */
    bool IsDecidePressed(void) const noexcept { return m_bIsActive && ((m_PadDecide | m_KeyDecide) & BUTTON_PRESSED) != 0; }

    /** @brief 0x1400782D0 (read): the windows with a choice take it for "decide" as well. */
    bool IsStartPressed(void) const noexcept { return m_bIsActive && (m_PadStart & BUTTON_PRESSED) != 0; }

    /** @brief Ours: Escape alone, for what opens a menu; the pad's button for it is Start. */
    bool IsKeyCancelPressed(void) const noexcept { return m_bIsActive && (m_KeyCancel & BUTTON_PRESSED) != 0; }

    /** @brief The home menu is asked for, or the large map. Both keys can be chosen by the player. */
    bool IsMenuPressed(void) const noexcept { return m_bIsActive && (m_Menu & BUTTON_PRESSED) != 0; }
    bool IsMapPressed(void) const noexcept { return m_bIsActive && (m_Map & BUTTON_PRESSED) != 0; }

    /** @brief 0x140078090 and 0x140078270 (read). */
    bool IsLeftPressed(void) const noexcept
    {
        return m_bIsActive && ((m_PadLeft | m_StickLeft | m_KeyLeft | m_KeyWalkLeft) & BUTTON_PRESSED) != 0;
    }

    bool IsRightPressed(void) const noexcept
    {
        return m_bIsActive && ((m_PadRight | m_StickRight | m_KeyRight | m_KeyWalkRight) & BUTTON_PRESSED) != 0;
    }

    /** @brief 0x140078070 (read). */
    bool IsClicked(void) const noexcept { return m_bIsActive && (m_MouseLeft & BUTTON_PRESSED) != 0; }

    /** @brief 0x140077F30 (read). */
    bool IsCancelPressed(void) const noexcept
    {
        return m_bIsActive && ((m_PadCancel | m_MouseRight | m_KeyCancel) & BUTTON_PRESSED) != 0;
    }
};

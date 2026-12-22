#pragma once

#include <bitset>
#include <cstdint>

namespace tp::hid
{

/**
 * @brief The engine's own key numbers. The numbers are retail's (its table from Windows' virtual keys, 0x140CE0700, read); the names are
 * ours. The keys between two named ones follow in the usual order.
 */
enum class KeyCode : uint8_t
{
    None = 0,
    A = 1,
    D = 4,
    E = 5,
    F = 6,
    M = 13,
    P = 16,
    Q = 17,
    S = 19,
    W = 23,
    Digit0 = 27,
    F1 = 37,
    Numpad0 = 49,
    NumpadAdd = 59,
    NumpadSubtract = 60,
    NumpadMultiply = 61,
    NumpadDivide = 62,
    NumpadDecimal = 63,
    NumLock = 64,
    Oem1 = 65,
    OemPlus = 66,
    OemComma = 67,
    OemPeriod = 68,
    OemMinus = 69,
    Oem2 = 70,
    Oem7 = 71,
    Oem3 = 72,
    Oem4 = 73,
    Oem6 = 74,
    Oem102 = 75,
    Oem5 = 76,
    Oem8 = 77,
    Unknown0xFF = 78, // virtual key 0xFF
    Left = 79,
    Right = 80,
    Up = 81,
    Down = 82,
    Delete = 83,
    Backspace = 84,
    Insert = 85,
    Home = 86,
    End = 87,
    PageUp = 88,
    PageDown = 89,
    ScrollLock = 90,
    Pause = 91,
    Enter = 92,
    Space = 93,
    Shift = 94,
    LeftShift = 95,
    RightShift = 96,
    Alt = 97,
    LeftAlt = 98,
    RightAlt = 99,
    Control = 100,
    LeftControl = 101,
    RightControl = 102,
    Tab = 103,
    Escape = 104,
    CapsLock = 105,
    Kana = 106,
    Kanji = 107,
    Convert = 108,
    NonConvert = 109,
};

/** @brief The key of a letter from a to z, for those that have no name above. Ours. */
constexpr KeyCode GetLetterKey(char Letter) noexcept
{
    return static_cast<KeyCode>(static_cast<uint8_t>(KeyCode::A) + (Letter - 'a'));
}

static constexpr uint32_t kLastKeyCode = 109;
static constexpr uint32_t kKeyCount = 256;

/** @brief The engine's number of a Windows virtual key, None for one it does not know. Written after the table at 0x140CE0700. */
KeyCode GetKeyCode(uint32_t VirtualKey) noexcept;

/**
 * @brief The keyboard as one frame sees it. Class name from RTTI (its nested RawDevice). Retail packs the three bits of each key into one
 * field of 768 bits.
 */
class Keyboard
{
public:
    using KeySet = std::bitset<kKeyCount>;

    /** @brief The keys as the system reports them. Class name from RTTI (vtable 0x140CE06D0). */
    class RawDevice
    {
    public:
        virtual ~RawDevice(void) = default;

        /** @brief Which keys are down. */
        virtual KeySet GetState(void) const = 0;
    };

    /** @brief 0x1407C3E50 (read): once a frame. */
    void Update(const KeySet& Down);

    bool IsPressed(KeyCode Key) const { return m_Pressed.test(static_cast<size_t>(Key)); }
    bool IsHeld(KeyCode Key) const { return m_Held.test(static_cast<size_t>(Key)); }
    bool IsReleased(KeyCode Key) const { return m_Released.test(static_cast<size_t>(Key)); }

    /** @brief Whether any key the engine knows went down in this frame. 0x1403D24F0 (read). */
    bool IsAnyPressed(void) const;

    /** @brief Whether any of them is down. 0x1403D2740 (read). */
    bool IsAnyHeld(void) const;

private:
    KeySet m_Pressed;
    KeySet m_Held;
    KeySet m_Released;
};

/**
 * @brief The Windows keyboard: a hook on the thread that calls this, which has to be the one that owns the window and pumps its messages.
 * 0x1407C4B90 (read). Null when the hook cannot be set.
 */
Keyboard::RawDevice* InitializeKeyboard(void);

/**
 * @brief When the window is no longer the active one, no key is down. Ours: the hook does not hear of a key that goes up in another
 * window, so in retail Alt stays down after Alt+Tab (inferred), and Alt is the key that makes the player walk slowly.
 */
void SetKeyboardWindowActive(bool IsActive) noexcept;

} // namespace tp::hid

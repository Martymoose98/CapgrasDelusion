#include "libtp/hid/Keyboard.h"

#include <atomic>
#include <memory>

#include <Windows.h>

#include "capgras/Log.h"

namespace tp::hid
{

static constexpr uint32_t kDigitCount = 10;
static constexpr uint32_t kFunctionKeyCount = 12;

/** @brief A virtual key and the engine's number of it. */
struct KeyPair
{
    uint8_t m_VirtualKey;
    KeyCode m_Key;
};

static constexpr KeyPair kSingleKeys[] = {
    { VK_ADD, KeyCode::NumpadAdd },
    { VK_SUBTRACT, KeyCode::NumpadSubtract },
    { VK_MULTIPLY, KeyCode::NumpadMultiply },
    { VK_DIVIDE, KeyCode::NumpadDivide },
    { VK_DECIMAL, KeyCode::NumpadDecimal },
    { VK_NUMLOCK, KeyCode::NumLock },
    { VK_OEM_1, KeyCode::Oem1 },
    { VK_OEM_PLUS, KeyCode::OemPlus },
    { VK_OEM_COMMA, KeyCode::OemComma },
    { VK_OEM_PERIOD, KeyCode::OemPeriod },
    { VK_OEM_MINUS, KeyCode::OemMinus },
    { VK_OEM_2, KeyCode::Oem2 },
    { VK_OEM_7, KeyCode::Oem7 },
    { VK_OEM_3, KeyCode::Oem3 },
    { VK_OEM_4, KeyCode::Oem4 },
    { VK_OEM_6, KeyCode::Oem6 },
    { VK_OEM_102, KeyCode::Oem102 },
    { VK_OEM_5, KeyCode::Oem5 },
    { VK_OEM_8, KeyCode::Oem8 },
    { 0xFF, KeyCode::Unknown0xFF },
    { VK_LEFT, KeyCode::Left },
    { VK_RIGHT, KeyCode::Right },
    { VK_UP, KeyCode::Up },
    { VK_DOWN, KeyCode::Down },
    { VK_DELETE, KeyCode::Delete },
    { VK_BACK, KeyCode::Backspace },
    { VK_INSERT, KeyCode::Insert },
    { VK_HOME, KeyCode::Home },
    { VK_END, KeyCode::End },
    { VK_PRIOR, KeyCode::PageUp },
    { VK_NEXT, KeyCode::PageDown },
    { VK_SCROLL, KeyCode::ScrollLock },
    { VK_PAUSE, KeyCode::Pause },
    { VK_RETURN, KeyCode::Enter },
    { VK_SPACE, KeyCode::Space },
    { VK_SHIFT, KeyCode::Shift },
    { VK_LSHIFT, KeyCode::LeftShift },
    { VK_RSHIFT, KeyCode::RightShift },
    { VK_MENU, KeyCode::Alt },
    { VK_LMENU, KeyCode::LeftAlt },
    { VK_RMENU, KeyCode::RightAlt },
    { VK_CONTROL, KeyCode::Control },
    { VK_LCONTROL, KeyCode::LeftControl },
    { VK_RCONTROL, KeyCode::RightControl },
    { VK_TAB, KeyCode::Tab },
    { VK_ESCAPE, KeyCode::Escape },
    { VK_CAPITAL, KeyCode::CapsLock },
    { VK_KANA, KeyCode::Kana },
    { VK_KANJI, KeyCode::Kanji },
    { VK_CONVERT, KeyCode::Convert },
    { VK_NONCONVERT, KeyCode::NonConvert },
};

static constexpr KeyCode OffsetKey(KeyCode First, uint32_t Offset) noexcept
{
    return static_cast<KeyCode>(static_cast<uint32_t>(First) + Offset);
}

KeyCode GetKeyCode(uint32_t VirtualKey) noexcept
{
    if (VirtualKey >= 'A' && VirtualKey <= 'Z')
    {
        return OffsetKey(KeyCode::A, VirtualKey - 'A');
    }

    if (VirtualKey >= '0' && VirtualKey < '0' + kDigitCount)
    {
        return OffsetKey(KeyCode::Digit0, VirtualKey - '0');
    }

    if (VirtualKey >= VK_F1 && VirtualKey < VK_F1 + kFunctionKeyCount)
    {
        return OffsetKey(KeyCode::F1, VirtualKey - VK_F1);
    }

    if (VirtualKey >= VK_NUMPAD0 && VirtualKey < VK_NUMPAD0 + kDigitCount)
    {
        return OffsetKey(KeyCode::Numpad0, VirtualKey - VK_NUMPAD0);
    }

    for (const KeyPair& Pair : kSingleKeys)
    {
        if (Pair.m_VirtualKey == VirtualKey)
        {
            return Pair.m_Key;
        }
    }

    return KeyCode::None;
}

void Keyboard::Update(const KeySet& Down)
{
    m_Pressed = Down & ~m_Held;
    m_Released = m_Held & ~Down;
    m_Held = Down;
}

/** @brief Of those that the engine knows. */
static bool HasKnownKey(const Keyboard::KeySet& Keys)
{
    for (size_t Key = 1; Key <= kLastKeyCode; ++Key)
    {
        if (Keys.test(Key))
        {
            return true;
        }
    }

    return false;
}

bool Keyboard::IsAnyPressed(void) const
{
    return HasKnownKey(m_Pressed);
}

bool Keyboard::IsAnyHeld(void) const
{
    return HasKnownKey(m_Held);
}

/**
 * @brief Class name from RTTI (vtable 0x140CE0B08, in an unnamed namespace there). The hook writes on the window's thread and the game
 * reads on its own. Retail's words are plain ones; ours are atomic.
 */
class KeyboardRawDeviceWin32 final : public Keyboard::RawDevice
{
public:
    KeyboardRawDeviceWin32(void) { m_hHook = SetWindowsHookExW(WH_KEYBOARD, &OnKey, nullptr, GetCurrentThreadId()); }

    ~KeyboardRawDeviceWin32(void) override
    {
        if (m_hHook != nullptr)
        {
            UnhookWindowsHookEx(m_hHook);
        }
    }

    bool IsHooked(void) const noexcept { return m_hHook != nullptr; }

    Keyboard::KeySet GetState(void) const override
    {
        Keyboard::KeySet State;

        for (size_t Word = 0; Word < kWordCount; ++Word)
        {
            const uint64_t Bits = m_Words[Word].load(std::memory_order_relaxed);
            State |= Keyboard::KeySet(Bits) << (Word * kWordBits);
        }

        return State;
    }

    void ReleaseAll(void) noexcept
    {
        for (std::atomic<uint64_t>& Word : m_Words)
        {
            Word.store(0, std::memory_order_relaxed);
        }
    }

private:
    static constexpr size_t kWordBits = 64;
    static constexpr size_t kWordCount = kKeyCount / kWordBits;

    void SetKey(KeyCode Key, bool IsDown) noexcept
    {
        const size_t Index = static_cast<size_t>(Key);
        const uint64_t Bit = 1ull << (Index % kWordBits);
        std::atomic<uint64_t>& Word = m_Words[Index / kWordBits];

        if (IsDown)
        {
            Word.fetch_or(Bit, std::memory_order_relaxed);
        }
        else
        {
            Word.fetch_and(~Bit, std::memory_order_relaxed);
        }
    }

    static LRESULT CALLBACK OnKey(int Code, WPARAM wParam, LPARAM lParam);

    HHOOK m_hHook = nullptr;
    std::atomic<uint64_t> m_Words[kWordCount] = {};
};

static std::unique_ptr<KeyboardRawDeviceWin32> s_Keyboard; // 0x145146EC0

/** @brief 0x1407C4B00 (read): the highest bit of lParam is set when the key goes up. */
LRESULT CALLBACK KeyboardRawDeviceWin32::OnKey(int Code, WPARAM wParam, LPARAM lParam)
{
    if (s_Keyboard != nullptr && Code == HC_ACTION && wParam < kKeyCount)
    {
        const bool IsDown = (HIWORD(lParam) & KF_UP) == 0;
        s_Keyboard->SetKey(GetKeyCode(static_cast<uint32_t>(wParam)), IsDown);
    }

    return CallNextHookEx(nullptr, Code, wParam, lParam);
}

Keyboard::RawDevice* InitializeKeyboard(void)
{
    if (s_Keyboard == nullptr)
    {
        s_Keyboard = std::make_unique<KeyboardRawDeviceWin32>();

        if (!s_Keyboard->IsHooked())
        {
            capgras::Log("no keyboard hook: error %lu", GetLastError());
            s_Keyboard.reset();
        }
    }

    return s_Keyboard.get();
}

void SetKeyboardWindowActive(bool IsActive) noexcept
{
    if (!IsActive && s_Keyboard != nullptr)
    {
        s_Keyboard->ReleaseAll();
    }
}

} // namespace tp::hid

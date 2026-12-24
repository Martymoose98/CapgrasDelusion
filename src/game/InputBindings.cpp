#include "game/InputBindings.h"

#include <algorithm>
#include <iterator>

#include "libtp/hid/Pad.h"

using tp::hid::KeyCode;

/** @brief The buttons by the numbers that the settings have for them. After the signs of 0x14008ED34 (read). */
static constexpr uint32_t kPadButtons[] = {
    tp::hid::PAD_UP,
    tp::hid::PAD_DOWN,
    tp::hid::PAD_LEFT,
    tp::hid::PAD_RIGHT,
    tp::hid::PAD_Y,
    tp::hid::PAD_A,
    tp::hid::PAD_X,
    tp::hid::PAD_B,
    tp::hid::PAD_START,
    tp::hid::PAD_BACK,
    tp::hid::PAD_LEFT_SHOULDER,
    tp::hid::PAD_RIGHT_SHOULDER,
    tp::hid::PAD_LEFT_TRIGGER,
    tp::hid::PAD_RIGHT_TRIGGER,
    tp::hid::PAD_LEFT_THUMB,
    tp::hid::PAD_RIGHT_THUMB,
};

static constexpr std::array<uint8_t, InputBindings::kActions> kUsualButtons = { 5, 7, 4, 6, 10, 11, 12, 13, 8, 9, 0, 2, 3, 1, 15 };

static constexpr KeyCode GetDigit(uint8_t Digit) noexcept { return static_cast<KeyCode>(static_cast<uint8_t>(KeyCode::Digit0) + Digit); }

InputBindings::InputBindings(void) noexcept
{
    static constexpr KeyCode kC = static_cast<KeyCode>(static_cast<uint8_t>(KeyCode::A) + 2);
    static constexpr KeyCode kZ = static_cast<KeyCode>(static_cast<uint8_t>(KeyCode::W) + 3);

    std::ranges::transform(kUsualButtons, m_PadButtons.begin(), [](uint8_t Button) { return kPadButtons[Button]; });

    m_ActionKeys = { KeyCode::Space, KeyCode::F, KeyCode::Oem6, KeyCode::Oem2, KeyCode::Q,  KeyCode::E,  KeyCode::Control, KeyCode::Shift,
                     KeyCode::P,     KeyCode::M, KeyCode::Tab,  GetDigit(1),   GetDigit(3), GetDigit(2), KeyCode::End };
    m_Keys = { KeyCode::W,    KeyCode::S,     KeyCode::A,   KeyCode::D, KeyCode::Up, KeyCode::Down,
               KeyCode::Left, KeyCode::Right, KeyCode::Alt, kZ,         kC };
    SetSwitch(0, 0);
}

InputBindings::InputBindings(const std::array<uint8_t, kActions>& PadButtons, const std::array<uint8_t, kActions>& ActionKeys,
                             const std::array<uint8_t, kKeys>& Keys) noexcept
{
    const auto ToKey = [](uint8_t Key) { return Key <= tp::hid::kLastKeyCode ? static_cast<KeyCode>(Key) : KeyCode::None; };

    std::ranges::transform(PadButtons, m_PadButtons.begin(),
                           [](uint8_t Button) { return Button < std::size(kPadButtons) ? kPadButtons[Button] : 0u; });
    std::ranges::transform(ActionKeys, m_ActionKeys.begin(), ToKey);
    std::ranges::transform(Keys, m_Keys.begin(), ToKey);
    SetSwitch(0, 0);
}

static constexpr uint8_t kUsualSwitchButton = 14; // the left stick, pressed: the game has nothing on it
static constexpr uint8_t kUsualSwitchKey = static_cast<uint8_t>(KeyCode::A) + ('G' - 'A');

uint8_t InputBindings::ReadSwitchButton(uint8_t Stored) noexcept
{
    const uint8_t Button = Stored == 0 ? kUsualSwitchButton : static_cast<uint8_t>(Stored - 1);

    return Button < std::size(kPadButtons) ? Button : kNothing;
}

uint8_t InputBindings::StoreSwitchButton(uint8_t Button) noexcept
{
    return Button < std::size(kPadButtons) ? static_cast<uint8_t>(Button + 1) : kNothing;
}

uint8_t InputBindings::ReadSwitchKey(uint8_t Stored) noexcept
{
    const uint8_t Key = Stored == 0 ? kUsualSwitchKey : Stored;

    return Key <= tp::hid::kLastKeyCode ? Key : kNothing;
}

uint8_t InputBindings::StoreSwitchKey(uint8_t Key) noexcept
{
    return Key != 0 && Key <= tp::hid::kLastKeyCode ? Key : kNothing;
}

void InputBindings::SetSwitch(uint8_t StoredButton, uint8_t StoredKey) noexcept
{
    const uint8_t Button = ReadSwitchButton(StoredButton);
    const uint8_t Key = ReadSwitchKey(StoredKey);
    m_SwitchButton = Button != kNothing ? kPadButtons[Button] : 0u;
    m_SwitchKey = Key != kNothing ? static_cast<KeyCode>(Key) : KeyCode::None;

    if (StoredButton == 0 && std::ranges::find(m_PadButtons, m_SwitchButton) != m_PadButtons.end())
    {
        m_SwitchButton = 0;
    }

    const bool IsKeyTaken = std::ranges::find(m_ActionKeys, m_SwitchKey) != m_ActionKeys.end() ||
                            std::ranges::find(m_Keys, m_SwitchKey) != m_Keys.end();

    if (StoredKey == 0 && IsKeyTaken)
    {
        m_SwitchKey = KeyCode::None;
    }
}

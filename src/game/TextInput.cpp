#include "game/TextInput.h"

#include <utility>

TextInput& TextInput::GetInstance(void)
{
    static TextInput s_Instance;

    return s_Instance;
}

void TextInput::Start(void)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);
    m_Letters.clear();
    m_bIsOn = true;
}

void TextInput::Stop(void)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);
    m_Letters.clear();
    m_bIsOn = false;
}

std::u16string TextInput::Take(void)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);

    return std::exchange(m_Letters, {});
}

void TextInput::Add(std::u16string_view Letters)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);

    if (m_bIsOn)
    {
        m_Letters += Letters;
    }
}

bool TextInput::OnMessage(HWND, UINT Message, WPARAM wParam, LPARAM)
{
    if (Message == WM_CHAR)
    {
        const auto Letter = static_cast<char16_t>(wParam);
        Add({ &Letter, 1 });
    }

    return true;
}

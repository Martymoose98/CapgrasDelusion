#pragma once

#include <mutex>
#include <string>

#include "libtp/fwk/Win32Application.h"

/**
 * @brief What is typed as text: letters as Windows makes them of the keys, or of what an input method has composed. Ours, for retail's
 * snow::VirtualKeyboard (Steam's keyboard for pads) and Hw::Ime (its own window for input methods), which are not built.
 */
class TextInput final : public tp::fwk::Win32::IWindowMessageHook
{
public:
    static TextInput& GetInstance(void);

    /** @brief From now on letters are kept, those from before are not. */
    void Start(void);
    void Stop(void);

    /** @brief What has come since the last call, in UTF-16. */
    std::u16string Take(void);

    /** @brief As if it had been typed. For tests. */
    void Add(std::u16string_view Letters);

    /** @brief On the thread of the window. */
    bool OnMessage(HWND hWindow, UINT Message, WPARAM wParam, LPARAM lParam) override;

private:
    std::mutex m_Lock;
    std::u16string m_Letters;
    bool m_bIsOn = false;
};

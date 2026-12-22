#pragma once

#include <memory>
#include <string>
#include <vector>

#include "game/UiFont.h"

/**
 * @brief The picture of the radio: a strip at the top left with one line and the speaker's name below it. Class name from RTTI (vtable
 * 0x140BE74A0 for the usual one; the one of the digital world, WindowRadioWidgetDigital, is not built).
 */
class WindowRadioWidget
{
public:
    static constexpr const char* kPackName = "ui/tanda/window/radio";

    void SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font) noexcept;

    /** @brief Null while nothing of it is to be seen. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_bIsShown && IsOpen() ? m_Root.get() : nullptr; }

    void Update(float DeltaSeconds);
    void Open(void);
    void Close(bool IsAtOnce);

    /** @brief Until its picture of closing is over. 0x1404A94B0 (read). */
    bool IsOpen(void) const noexcept;

    /** @brief Its picture of opening is over, and the one of closing has not begun. 0x1404A9360 (read). */
    bool IsReady(void) const noexcept;

    void SetTexts(const std::string& Talker, const std::string& Message);

    /** @brief How much of the message's letters is there; the name is always there. */
    void SetMessageOpacity(float Opacity) const noexcept;
    void SetShown(bool IsShown) noexcept { m_bIsShown = IsShown; }
    std::vector<std::string> BreakText(const std::string& Text) const;

private:
    UiFont m_Font;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    bool m_bIsShown = true;
};

#pragma once

#include <memory>
#include <string>

#include "game/UiFont.h"

/**
 * @brief Black belts above and below the picture, and one text on the lower one: for scenes, and for what is said while the player only
 * watches. Class name from RTTI (vtable 0x140BC4EE0). The belts are open or not, whatever is written; without them nothing can be read.
 */
class EventCaptionBoardWidget
{
public:
    static constexpr const char* kPackName = "ui/tanda/event/event_tile";

    /** @brief The PACK must stay until the widget is replaced. 0x140450B50 (read): the wholly black belts and the dark note are hidden. */
    void SetFiles(const tp::res::ResourcePack& Pack, const UiFont& Font);

    /** @brief 0x1404510F0 and 0x140451930 (read). AtOnce: without the picture of it. */
    void Open(bool AtOnce);
    void Close(bool AtOnce);
    bool IsOpen(void) const noexcept;

    /** @brief The belts without the text: _SetCaptionBoardVisible. 0x140451B40 (read). */
    void SetBeltsShown(bool IsShown) noexcept;

    /** @brief Wholly black ones instead of those through which the picture can be seen. 0x140451F00 (read). */
    void SetBlack(bool IsBlack) noexcept;

    /** @brief What stands on the lower belt; empty takes it away. 0x140451E80 and 0x1404513F0 (read). */
    void SetText(const std::string& Text);

    /** @brief What the note at the top says. 0x140451DD0 (read). */
    void SetSkipText(const std::string& Text);

    /** @brief The note at the top that says how to skip a scene. "show", "show02" for a moment, "show03" to stay. */
    void PlaySkipNote(const char* Marker);

    /** @brief That note in black letters, or in white ones. 0x140451CD0 and 0x140451D50 (read at their callers). */
    void SetSkipTextBlack(bool IsBlack) noexcept;

    /** @brief 0x1404519D0 (read). */
    void HideSkipNote(void) { PlaySkipNote("none"); }

    /** @brief Null while nothing of it is to be seen. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return IsOpen() ? m_Root.get() : nullptr; }

    void Update(float DeltaSeconds);

private:
    void SetLayerShown(const char* Name, bool IsShown) noexcept;

    UiFont m_Font;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
};

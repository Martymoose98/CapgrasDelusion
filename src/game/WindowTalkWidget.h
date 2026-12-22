#pragma once

#include <memory>
#include <string>
#include <vector>

#include "game/TalkPlayer.h"
#include "game/UiFont.h"

/**
 * @brief The pictures of a talk. RTTI has a class for every size, WindowTalkSWidget and so on; they differ in their composition, so one
 * stands for them here. Their files name the compositions, 0x1404EAEA0 and 0x1404E6240 the parts (read). Not here: the windows of the
 * digital world, and the picture behind the last of the full ones.
 */
class WindowTalkWidget
{
public:
    static constexpr const char* kPackName = "ui/tanda/window/talk";
    static constexpr const char* kSelectPackName = "ui/tanda/window/select";
    static constexpr const char* kLinePackName = "ui/tanda/common/decision_line";
    static constexpr const char* kArrowPackName = "ui/tanda/common/arrow";

    /** @brief Where its pictures come from. All of it must outlive the widget. */
    struct Files
    {
        const tp::res::ResourcePack* m_pWindow = nullptr;
        const tp::res::ResourcePack* m_pSelect = nullptr; // the buttons of choices
        const tp::res::ResourcePack* m_pLine = nullptr;   // below the marked one
        const tp::res::ResourcePack* m_pArrow = nullptr;  // beside all of them
    };

    void SetFiles(const Files& Value, const UiFont& Font) noexcept;

    /** @brief Null while nothing of it is to be seen. */
    tp::tanda::CompositionNode* GetRoot(void) const noexcept { return m_Root.get(); }

    void Update(float DeltaSeconds);
    void Open(TalkWindowKind Kind, bool HasQuestion);
    void Close(bool IsAtOnce);
    bool IsReady(void) const noexcept;
    bool IsOpen(void) const noexcept { return m_Root != nullptr; }

    /** @brief An empty name takes its plate away. */
    void SetTalker(const std::string& Name) const;
    void SetText(const std::string& Text) const;
    std::vector<std::string> BreakText(TalkWindowKind Kind, const std::string& Text) const;
    void SetWaitIcon(bool IsShown);
    void SetChoices(const std::vector<TalkChoice>& Choices);
    void SetMarked(int32_t Choice) noexcept;
    int32_t FindChoiceAt(float X, float Y) const noexcept;

private:
    struct Button
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        tp::tanda::CompositionNode* m_pLine = nullptr;
    };

    void ShowArrows(void) const;

    static tp::tanda::CompositionNode* AttachTo(const tp::tanda::CompositionNode& Owner, const char* Layer,
                                                const tp::res::ResourcePack& Pack, const char* File, const char* Composition);

    Files m_Files;
    UiFont m_Font;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    const char* m_pTextLayer = nullptr;
    std::unique_ptr<tp::tanda::CompositionNode> m_TextStyles; // only to measure lines before a window is there
    std::vector<Button> m_Buttons;
    int32_t m_Marked = -1;
    bool m_bShowsWaitIcon = false;
};

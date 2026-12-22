#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game/ButtonHelp.h"
#include "game/InfoWindow.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/OptionMenu.h"
#include "game/TextDataMan.h"
#include "game/UiColors.h"
#include "game/UiFont.h"
#include "game/WindowInfoWidget.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The options' menu on the screen. From the title it is black on the pages of the book: BookOptionBaseWidget with the book and its
 * table behind it. From the home it is white, over the dark that the home leaves there: SystemOptionBaseWidget. 0x14048F6E0 and 0x140490140
 * (read). The class is ours.
 */
class OptionScreen final : public MenuScreen, public OptionView
{
public:
    using Result = OptionMenuRootSequence::Result;

    static constexpr const char* kPackName = "ui/tanda/menu/setting/setting"; // in the widgets' parameters
    static constexpr const char* kBackPackName = "ui/tanda/common/back";
    static constexpr const char* kBookPackName = "ui/tanda/menu/white_book/white_book";

    explicit OptionScreen(const InputManager& Input);

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Language = Language; }
    void SetFromHome(bool IsFromHome) noexcept { m_bIsFromHome = IsFromHome; }

    /** @brief What the player wants next. */
    Result GetResult(void) const noexcept { return m_Sequence != nullptr ? m_Sequence->GetResult() : Result::None; }

    /** @brief Whether a key would count now. For tests. */
    bool IsListening(void) const noexcept { return m_Sequence != nullptr && (m_Window.IsWaiting() || m_Sequence->IsListening()); }

    /** @brief How many pictures it has drawn; ours, for tests that count them. */
    uint64_t GetDrawnFrames(void) const noexcept { return m_DrawnFrames; }

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Sequence != nullptr; }
    bool IsDone(void) const noexcept override { return m_bHasFailed || (m_Sequence != nullptr && m_Sequence->IsDone()); }
    bool IsClosed(void) const noexcept override { return !m_Packs[Pack_Picture]; }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    static constexpr size_t kFramesInFlight = 2;
    static constexpr size_t kRows = OptionMenuRootSequence::kShownRows;

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Picture,
        Pack_Back,
        Pack_Book,
        Pack_Lists,
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_WindowTexts,
        Pack_Window,
        Pack_Select,
        Pack_Mark,
        Pack_Help,
        Pack_Colors,
        Pack_Line,
        Pack_Arrow,
        Pack_Check,
        Pack_Icon,
        Pack_TitleIcon,
        Pack_Count,
    };

    /** @brief One of the pages that lie in the file for the lists. */
    struct List
    {
        /** @brief A row and its parts, each null if it has none. */
        struct Row
        {
            tp::tanda::CompositionNode* m_pNode = nullptr;
            tp::tanda::CompositionNode* m_pLine = nullptr;         // behind the name of the chosen one
            tp::tanda::CompositionNode* m_pIndentedLine = nullptr; // the same for a name that begins further in
            tp::tanda::CompositionNode* m_pIcon = nullptr;
        };

        const tp::tanda::CompositionNode* m_pPage = nullptr;
        tp::tanda::CompositionNode* m_pList = nullptr;
        std::array<Row, kRows> m_Rows = {};
    };

    struct Look;

    static const Look& GetLook(bool IsFromHome) noexcept;

    /** @brief From the home all of the game stands still; UIManager counts who asks for it. */
    void HoldGame(bool IsHeld);
    bool CreatePicture(void);
    void SetWindowFiles(void);
    bool LoadTexts(void);
    bool UpdateLanguage(void);
    bool FindList(size_t Number);
    void Turn(size_t Number);
    void ShowScrollBar(const List& Shown, size_t First, size_t Count) const;
    void ShowRow(const List::Row& Place, const OptionRow* pRow, bool IsChosen) const;
    void ShowValue(const tp::tanda::CompositionNode& Place, const OptionRow& Row) const;
    void SetRowText(const tp::tanda::CompositionNode& Place, const char* Layer, const std::string& Text, bool IsUsable) const;
    std::string GetText(int32_t Number) const;
    std::string GetHelpText(const OptionRow& Row) const;

    std::span<const OptionSettingItemListParam::Item> GetList(const char* FileName) const override;
    void ShowPage(const Page& Shown) override;
    int32_t FindRowAt(float X, float Y) const override;
    OptionArrow FindArrowAt(float X, float Y) const override;
    void OpenWindow(uint32_t Number) override;
    bool IsWindowOpen(void) const override { return m_Window.IsOpen() || m_SavingSeconds > 0.0f || m_ReportToOpen != 0; }
    bool HasSaidYes(void) const override { return m_bHasSaidYes; }
    void PlaySe(OptionSound Sound) override;
    void Close(void) override;
    bool IsGone(void) const override;
    const SystemSaveData& GetSettings(void) const override;
    void PreviewVolumes(const SystemSaveData& Settings) override;
    void Store(const SystemSaveData& Settings) override;

    const InputManager& m_Input;
    TextLanguage m_Language = TextLanguage::English;
    bool m_bIsFromHome = false;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_NewFont;               // of another language, while it is loaded
    std::vector<tp::fnd::SharedHandle<tp::res::ResourcePack>> m_OldFonts; // texts that are not shown may still have their letters
    UiFont m_Font;
    CTextDataMan m_Texts;
    InfoWindowTexts m_WindowTexts;
    std::unique_ptr<tp::tanda::CompositionNode> m_Back; // only from the title, as the next one
    std::unique_ptr<tp::tanda::CompositionNode> m_Book;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    std::array<List, 3> m_Lists; // the title's own, the pages, the settings
    std::optional<size_t> m_ShownList;
    std::optional<ui_colors::TextColor> m_Grey;
    ButtonHelp m_Help;
    WindowInfoWidget m_WindowWidget;
    InfoWindow m_Window;
    bool m_bHasSaidYes = false;
    float m_SavingSeconds = 0.0f; // how long "saving" still stands there
    uint32_t m_ReportToOpen = 0;  // the window that says what came of it
    std::unique_ptr<OptionMenuRootSequence> m_Sequence;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_CommandLists[kFramesInFlight];
    uint64_t m_DrawnFrames = 0;
    bool m_bHoldsGame = false;
    bool m_bHasFailed = false;
};

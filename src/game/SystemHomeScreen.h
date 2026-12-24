#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "game/ButtonHelp.h"
#include "game/HomePages.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/SystemHome.h"
#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The home menu on the screen, over the map that stands still meanwhile. Ours; in retail its widgets (SystemHomeWidgetBase,
 * SystemHomeCentralWidget, SystemHomeStatusWidget and CommonBgSystemWidget) hang in the UI's task.
 */
class SystemHomeScreen final : public MenuScreen, public SystemHomeView
{
public:
    static constexpr const char* kPackName = "ui/tanda/system_menu/system_home"; // in the widgets' parameters
    static constexpr const char* kBackPackName = "ui/tanda/common/back";

    /** @brief The buttons that its pages know, too. 0x1400C0FC0 (read). */
    static constexpr ButtonHelp::Entry kHelp[] = {
        { ButtonHelp::Button::Stick, ButtonHelp::Words::Select },
        { ButtonHelp::Button::Decide, ButtonHelp::Words::Confirm },
        { ButtonHelp::Button::Back, ButtonHelp::Words::Back },
    };

    explicit SystemHomeScreen(const InputManager& Input) noexcept : m_Input(Input), m_Sequence(*this) {}

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Root != nullptr; }
    bool IsDone(void) const noexcept override { return m_bHasFailed || (m_Root != nullptr && m_Sequence.IsDone()); }
    bool IsClosed(void) const noexcept override { return !m_Packs[Pack_Picture]; }

    /** @brief What the player has chosen; it stays until the menu is opened again. */
    std::optional<HomeEntry> GetChoice(void) const noexcept { return m_Sequence.GetChoice(); }

    /** @brief See SystemHomeRootSequence. */
    bool IsBehind(void) const noexcept { return m_Root != nullptr && m_Sequence.IsBehind(); }
    void GoOn(void) { m_Sequence.GoOn(); }

    /** @brief What was before it is over, and the player chooses again. */
    void Return(void) { m_Sequence.Return(); }

    /** @brief Whether a key would count now. For tests. */
    bool IsListening(void) const noexcept { return m_Root != nullptr && m_Sequence.IsListening(); }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    static constexpr size_t kFramesInFlight = 2;
    static constexpr size_t kButtonCount = static_cast<size_t>(HomeButton::Count);

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Picture,
        Pack_Back,
        Pack_Circle,
        Pack_Arrow,
        Pack_Check,
        Pack_Help,
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_Count,
    };

    bool CreatePicture(void);
    void ShowButtons(const SystemHomeRootSequence::Offers& Offers);
    void ShowStatus(void);
    void ShowQuest(void);

    /** @brief From the first moment until the menu is gone. */
    void HoldGame(bool IsHeld);

    void Open(void) override;
    void HidePage(void) override;
    void ShowPage(void) override;
    void Close(void) override;
    bool IsOpened(void) const override;
    bool IsGone(void) const override;
    void SetButtonLook(HomeButton Button, HomeLook Look) override;
    std::optional<HomeButton> FindButtonAt(float X, float Y) const override;
    void PlaySe(HomeSound Sound) override;
    void OpenInner(HomeEntry Which) override;
    HomePageResult UpdateInner(const MenuInput& Input, float DeltaSeconds) override;

    const InputManager& m_Input;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    CTextDataMan m_Texts;
    ButtonHelp m_Help;
    std::unique_ptr<tp::tanda::CompositionNode> m_Back;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pAll = nullptr;                          // home_menu_all, of m_Root
    std::array<tp::tanda::CompositionNode*, kButtonCount> m_Buttons = {}; // menu_btn_01 to 04
    std::array<tp::tanda::CompositionNode*, kButtonCount> m_Circles = {}; // round the button that is chosen
    BookTools m_Tools; // the font, the texts and the parts that the two pages need
    HomeMagicPage m_Magic;
    HomeOrdersPage m_Orders;
    HomeEntry m_Inner = HomeEntry::Magic; // the page that is or was open
    SystemHomeRootSequence m_Sequence;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    bool m_bHasPage = false; // the buttons and the status; without them only the background is left
    bool m_bHoldsGame = false;
    bool m_bHasFailed = false;
};

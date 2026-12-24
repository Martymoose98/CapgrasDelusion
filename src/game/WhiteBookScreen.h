#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "game/BookTabs.h"
#include "game/ButtonHelp.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/UiFont.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"
#include "libtp/tanda/Node.h"

/**
 * @brief Menu number 3: the book with everything that the player has. WhiteBookRootSequence in retail (vtable 0x140C11350; 0x140504890,
 * 0x14050BD80 and 0x140505B90, read). Left and right turn to the next tab, and so do the pad's shoulder buttons and a click on a tag. Not
 * built: that the letters of a page go and come one by one, and that the tags change only when the turning page has gone over them.
 */
class WhiteBookScreen final : public MenuScreen
{
public:
    static constexpr const char* kPackName = "ui/tanda/menu/white_book/white_book"; // in the widgets' parameters
    static constexpr const char* kBackPackName = "ui/tanda/common/back";

    /** @brief The seven tabs, in the order of their tags. +0x45 of the menu; 0x1405336A0 has their names (read). */
    enum class Tab : int32_t
    {
        Maps = 0,
        Things = 1,
        Quests = 2,
        Weapons = 3,
        Words = 4,
        Notes = 5,
        Fragments = 6, // only when the player has one
        Count = 7,
    };

    /** @brief What it is opened for. The last two are parts of the story, in which the player only looks on: menus 4 and 5. */
    enum class Purpose : uint32_t
    {
        Reading,
        FadingOut, // LostWhiteBookSequence: a scene, in which the player only looks on
        FadingIn,  // ResurrectWhiteBookSequence: the same the other way round
    };

    explicit WhiteBookScreen(const InputManager& Input, Purpose Why = Purpose::Reading) noexcept : m_Input(Input), m_Purpose(Why) {}

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Root != nullptr; }
    bool IsDone(void) const noexcept override { return m_bHasFailed || (m_bCloses && m_Root != nullptr && m_pBase->IsAtMarker("hide")); }
    bool IsClosed(void) const noexcept override { return !m_Packs[Pack_Picture]; }

    /** @brief Whether the lower half of a page is seen: then nothing of the fight's display is. In 0x14050AC90 and its like (read). */
    bool IsDown(void) const noexcept { return m_Root != nullptr && !m_bCloses && GetTab().IsDown(); }

    /** @brief Whether a key would count now. */
    bool IsListening(void) const noexcept;

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

    /** @brief The tab that comes a step after another one; the last one is left out without a fragment. In 0x140505B90 (read). */
    static Tab FindNext(Tab From, int32_t Step, bool HasFragments) noexcept;

private:
    static constexpr size_t kFramesInFlight = 2;
    static constexpr size_t kTabs = static_cast<size_t>(Tab::Count);

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Picture,
        Pack_Back,
        Pack_Check,
        Pack_Arrow,
        Pack_Line,
        Pack_Mark,
        Pack_New,
        Pack_Icon,
        Pack_TitleIcon,
        Pack_Weapon,
        Pack_MapIcons,
        Pack_Colors,
        Pack_Help,
        Pack_Shaders,
        Pack_Font,
        Pack_Place, // only for who has the map of where they are
        Pack_Count,
    };

    bool CreatePicture(void);
    void HoldGame(bool IsHeld);
    BookTab& GetTab(void) const noexcept { return *m_Tabs[static_cast<size_t>(m_Tab)]; }

    /** @param Forwards how the page turns */
    void TurnTo(Tab Next, bool Forwards);

    /** @brief True when a page has begun to turn. */
    bool UpdateTurning(const MenuInput& Input);
    void Close(void);

    /** @brief What the pages of a scene do one after the other. */
    enum class Step : uint32_t
    {
        Wait,
        Tag,
        Words,
        Rest,
    };

    void BeginStory(void);
    void UpdateStory(float DeltaSeconds);
    tp::tanda::CompositionNode* FindWords(size_t Page) const;

    const InputManager& m_Input;
    const Purpose m_Purpose;
    Step m_Step = Step::Wait;
    float m_StepSeconds = 0.0f;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    BookTools m_Tools;
    int32_t m_PlaceNumber = -1;
    ButtonHelp m_Help;
    std::unique_ptr<tp::tanda::CompositionNode> m_Back; // CommonBgMenuWidget: the dark behind the book
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    tp::tanda::CompositionNode* m_pBase = nullptr;  // the book itself
    tp::tanda::CompositionNode* m_pTags = nullptr;  // on it, with the tabs' names
    tp::tanda::CompositionNode* m_pPaper = nullptr; // a page that turns
    std::array<tp::tanda::CompositionNode*, kTabs> m_Pages = {};
    std::array<std::unique_ptr<BookTab>, kTabs> m_Tabs;
    Tab m_Tab = Tab::Maps; // stays until the next time: +0x88 of retail's object for the menus
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    bool m_bCloses = false;
    bool m_bHoldsGame = false;
    bool m_bHasFailed = false;
};

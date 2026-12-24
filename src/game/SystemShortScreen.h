#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "game/ButtonHelp.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/SystemShort.h"
#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "game/WeaponPicture.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The list of things or weapons on the screen. Ours; in retail its widgets (SystemShortWidget, SystemShortBtnListWidget,
 * SystemShortItemWidget and SystemShortWeaponWidget) hang in the UI's task. The home menu stays behind it as the background. Not built: that
 * the rows glide when the list goes on, and what the player's figure does behind a list that a button of its own has opened (message 1004).
 */
class SystemShortScreen final : public MenuScreen, public SystemShortView
{
public:
    static constexpr const char* kPackName = "ui/tanda/system_menu/system_short"; // in the widgets' parameters

    static constexpr const char* kBackPackName = "ui/tanda/common/back";

    /** @brief What the list is of. The first four open by buttons of their own, the others from the home menu. */
    enum class Kind : int32_t
    {
        QuickItems = 0,
        Swords = 1,
        LargeSwords = 2,
        Spears = 3,
        Items = 4,
        Weapons = 5,
        KaineItems = 6, // from another button of the home menu
        Count = 7,
    };

    static constexpr bool HasWeapons(Kind What) noexcept
    {
        return What == Kind::Weapons || (What >= Kind::Swords && What <= Kind::Spears);
    }

    static constexpr bool IsFromHome(Kind What) noexcept { return What >= Kind::Items; }

    /** @brief Whether the list opens at all: without a weapon of the kind it does not. 0x1404CA690 (read). */
    static bool CanOpen(Kind What) { return !HasWeapons(What) || !FindRows(What).empty(); }

    explicit SystemShortScreen(const InputManager& Input) noexcept : m_Input(Input), m_Sequence(*this) {}

    /** @brief Both to be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }
    void SetKind(Kind What) noexcept { m_Kind = What; }

    bool IsReady(void) const noexcept override { return m_bHasFailed || m_Root != nullptr; }
    bool IsDone(void) const noexcept override { return m_bHasFailed || (m_Root != nullptr && m_Sequence.IsDone()); }
    bool IsClosed(void) const noexcept override { return !m_Packs[Pack_Picture]; }

    /** @brief Whether a key would count now. For tests. */
    bool IsListening(void) const noexcept { return m_Root != nullptr && m_Sequence.IsListening(); }

    bool OnInitialize(State Next) override;
    bool OnFinalize(void) override;
    void OnUpdate(const tp::fwk::FrameInfo& Frame) override;
    void OnDrawUpdate(const tp::fwk::FrameInfo& Frame) override;

private:
    static constexpr size_t kFramesInFlight = 2;

    /** @brief Which file is which. */
    enum Pack : size_t
    {
        Pack_Picture,
        Pack_Back,
        Pack_Colors,
        Pack_Circle,
        Pack_Check,
        Pack_Arrow,
        Pack_Weapon,
        Pack_Help,
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_Count,
    };

    bool CreatePicture(void);

    /** @brief What can be used and is there, or the weapons that the player has. 0x1403B5EC0 (read) for the first. */
    static std::vector<QuickRow> FindRows(Kind What);

    /** @brief How its pictures are called: a list comes from where its button is. In 0x1404CDAD0 (read). */
    const char* GetSide(void) const noexcept;
    std::string GetName(const QuickRow& Row) const;
    void ShowNothing(void);
    void ShowItem(int32_t Item);
    void ShowWeapon(int32_t Weapon);

    void Open(void) override;
    void Close(void) override;
    bool IsOpened(void) const override { return m_Root->IsAtMarker("show"); }
    bool IsGone(void) const override { return m_Root->IsAtMarker("hide"); }
    void ShowRows(std::span<const QuickRow> Rows, int32_t First) override;
    void ShowCursor(int32_t Place, const QuickRow& Row) override;
    int32_t FindPlaceAt(float X, float Y) const override;
    void PlaySe(QuickSound Sound) override;
    bool Take(const QuickRow& Row) override;

    const InputManager& m_Input;
    Kind m_Kind = Kind::Items;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    CTextDataMan m_Texts;
    ButtonHelp m_Help;
    std::unique_ptr<tp::tanda::CompositionNode> m_Back; // only when the home menu is not behind it
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;
    std::array<tp::tanda::CompositionNode*, kRows> m_Buttons = {}; // menu_btn_01 to 10
    std::array<tp::tanda::CompositionNode*, kRows> m_Circles = {}; // round the row of the cursor
    WeaponPicture m_WeaponPicture;
    int32_t m_ShownRows = 0;
    std::array<int32_t, static_cast<size_t>(Kind::Count)> m_Cursors = {}; // stay until the next time
    SystemShortRootSequence m_Sequence;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    bool m_bHoldsGame = false;
    bool m_bHasFailed = false;
};

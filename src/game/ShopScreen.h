#pragma once

#include <array>
#include <memory>
#include <string>

#include "game/ButtonHelp.h"
#include "game/InputManager.h"
#include "game/MenuScreen.h"
#include "game/ShopMenu.h"
#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/fwk/tanda/RenderProcessDefault.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/rhi/CommandList.h"

/**
 * @brief Menu number 9 on the screen: the shop's name, the buttons, the list with the explanation of the marked thing, the sum and the
 * money, and the question (ShopBaseWidget and its parts).
 */
class ShopScreen final : public MenuScreen, public ShopMenuView
{
public:
    static constexpr const char* kPackName = "ui/tanda/menu/shop/shop"; // in the widgets' parameters
    static constexpr const char* kMaterialsPackName = "ui/tanda/menu/shop/recipe";

    explicit ShopScreen(const InputManager& Input) noexcept : m_Input(Input), m_Sequence(*this) {}

    /** @brief To be set before it is shown. */
    void SetLanguage(TextLanguage Language) noexcept { m_Font.m_Language = Language; }
    void SetShop(const ShopRegister::Shop& Shop) { m_Shop = Shop; }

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
        Pack_Line,
        Pack_Mark,
        Pack_Arrow,
        Pack_Help,
        Pack_Shaders,
        Pack_Font,
        Pack_Texts,
        Pack_Colors,
        Pack_Icon,
        Pack_Materials, // only where weapons are made better
        Pack_Count,
    };

    /** @brief A button with a text, and what marks it. */
    struct Button
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        tp::tanda::CompositionNode* m_pMark = nullptr;
    };

    struct Row
    {
        tp::tanda::CompositionNode* m_pNode = nullptr;
        tp::tanda::CompositionNode* m_pLine = nullptr; // under the marked one
        tp::tanda::CompositionNode* m_pLess = nullptr; // the two arrows beside the count
        tp::tanda::CompositionNode* m_pMore = nullptr;
        tp::tanda::CompositionNode* m_pIcon = nullptr; // what kind of thing it is
    };

    bool CreatePicture(void);
    Button CreateButton(const tp::tanda::CompositionNode& Owner, const char* Layer, int32_t Text);
    void ShowRow(const Row& Shown, const ShopRow* pRow, bool IsMarked, ShopMode Mode);
    void ShowScrollBar(size_t First, size_t Count) const;

    /** @brief The three values of a weapon: beside those of the one in the hand, or of its own next level. In 0x1404C8953 (read). */
    void ShowWeapon(ShopMode Mode, const ShopRow* pRow);

    /** @brief What the smith needs for it. 0x1404C6180 (read). */
    void ShowMaterials(const ShopRow* pRow);
    void ShowHelp(void);
    void ShowMoney(const char* Layer, int32_t Title, int32_t Amount);

    /** @brief With what the language puts between thousands. 0x1404C6E60 (read). */
    std::string FormatAmount(int32_t Amount) const;
    static void MarkOne(std::span<const Button> Buttons, std::optional<int32_t> Marked);
    static int32_t FindAt(std::span<const Button> Buttons, float X, float Y);

    /** @brief From the first moment until the menu is gone. */
    void HoldGame(bool IsHeld);

    void Open(int32_t Title, bool MakesWeapons) override;
    void Close(void) override;
    bool IsOpened(void) const override;
    bool IsGone(void) const override;
    void ShowButtons(std::optional<int32_t> Marked) override;
    void OpenList(ShopMode Mode) override;
    void CloseList(void) override;
    void ShowRows(ShopMode Mode, std::span<const ShopRow> Rows, int32_t First, int32_t Marked, int32_t Sum) override;
    void ShowRefusal(void) override;
    void ShowQuestion(ShopMode Mode, std::optional<int32_t> Marked) override;
    int32_t FindButtonAt(float X, float Y) const override;
    int32_t FindPlaceAt(float X, float Y) const override;
    int32_t FindAnswerAt(float X, float Y) const override;
    int32_t FindCountArrowAt(float X, float Y) const override;
    bool IsConfirmAt(float X, float Y) const override;
    void PlaySe(ShopSound Sound) override;
    void ShowForged(int32_t Item, int32_t OldLevel) override;
    bool IsForgedShown(void) const override;

    const InputManager& m_Input;
    ShopRegister::Shop m_Shop;
    std::array<tp::fnd::SharedHandle<tp::res::ResourcePack>, Pack_Count> m_Packs;
    UiFont m_Font;
    CTextDataMan m_Texts;
    ButtonHelp m_Help;
    std::unique_ptr<tp::tanda::CompositionNode> m_Root;

    // Parts of m_Root.
    tp::tanda::CompositionNode* m_pName = nullptr;
    tp::tanda::CompositionNode* m_pChoice = nullptr;  // the three buttons
    tp::tanda::CompositionNode* m_pSelect = nullptr;  // the list with all that belongs to it
    tp::tanda::CompositionNode* m_pList = nullptr;    // of m_pSelect
    tp::tanda::CompositionNode* m_pConfirm = nullptr; // the button under the list
    tp::tanda::CompositionNode* m_pQuestion = nullptr;
    tp::tanda::CompositionNode* m_pMaterials = nullptr;
    std::array<Button, kButtons> m_Buttons;
    std::array<Button, kAnswers> m_Answers;
    std::array<Row, kRows> m_Rows;

    ShopMenuRootSequence m_Sequence;
    tp::fwk::tanda::RenderProcessDefault m_Renderer;
    tp::rhi::RefPtr<tp::rhi::CommandList> m_Lists[kFramesInFlight];
    ShopMode m_Mode = ShopMode::Buy;
    bool m_bIsListOpen = false;
    bool m_bHasChosen = false;
    bool m_bHoldsGame = false;
    bool m_bHasFailed = false;
};

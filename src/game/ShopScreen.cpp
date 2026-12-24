#include "game/ShopScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/BookTabs.h"
#include "game/CItemDatabase.h"
#include "game/GameProgress.h"
#include "game/MapInfoWindow.h"
#include "game/MenuParts.h"
#include "game/TaskSound.h"
#include "game/UIManager.h"
#include "game/UiColors.h"
#include "game/WeaponMan.h"
#include "game/WeaponTexts.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;
using tp::tanda::Vector2;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

/** @brief The texts, of those that all maps share. 0x1404C3780, 0x1404C71B0, 0x1404C6982, 0x1404C73ED, 0x1404C72C0, 0x1404C7330 (read). */
enum ShopText : int32_t
{
    ShopText_Forge = 1200000,
    ShopText_ForgeCost = 1200400,
    ShopText_NothingToForge = 1200600,
    ShopText_AskToForge = 1200700,
    ShopText_Material = 1201400,
    ShopText_Needed = 1201500,
    ShopText_Owned = 1201600,
    ShopText_CannotForge = 1201700,
    ShopText_FirstTitle = 1202000, // of shop title 0, and one more for every hundred
    ShopText_LastTitle = 1301700,  // of the one that is not in that row
    ShopText_Buy = 1300000,
    ShopText_Sell = 1300100,
    ShopText_Leave = 1300200,
    ShopText_Sum = 1300500,
    ShopText_Money = 1300600,
    ShopText_NothingToSell = 1300700,
    ShopText_NothingToBuy = 1300800,
    ShopText_AskToBuy = 1300900,
    ShopText_AskToSell = 1301000,
    ShopText_Yes = 1301100,
    ShopText_No = 1301200,
    ShopText_MoneyUnit = 1301300,
    ShopText_ConfirmToBuy = 1301800,
    ShopText_ConfirmToSell = 1301900,
    ShopText_BetweenThousands = 1500700,
    ShopText_Level = 1601100,
};

static constexpr int32_t kLastTitle = 10;
static constexpr int32_t kNextText = 100;

// The bar over the buttons and the question (0x1400D0030), and over the list (0x1400CFF20, read).
static constexpr ButtonHelp::Entry kChoiceHelp[] = {
    { ButtonHelp::Button::LeftRight, ButtonHelp::Words::Select },
    { ButtonHelp::Button::Decide, ButtonHelp::Words::Confirm },
    { ButtonHelp::Button::Back, ButtonHelp::Words::Back },
};

static constexpr ButtonHelp::Entry kCountHelp[] = {
    { ButtonHelp::Button::UpDown, ButtonHelp::Words::Select },
    { ButtonHelp::Button::LeftRight, ButtonHelp::Words::ChangeNumber },
    { ButtonHelp::Button::Back, ButtonHelp::Words::Back },
};

static constexpr ButtonHelp::Entry kChosenHelp[] = {
    { ButtonHelp::Button::UpDown, ButtonHelp::Words::Select },
    { ButtonHelp::Button::LeftRight, ButtonHelp::Words::ChangeNumber },
    { ButtonHelp::Button::Decide, ButtonHelp::Words::Confirm },
    { ButtonHelp::Button::Back, ButtonHelp::Words::Back },
};

static constexpr ButtonHelp::Entry kForgeHelp[] = {
    { ButtonHelp::Button::UpDown, ButtonHelp::Words::Select },
    { ButtonHelp::Button::Decide, ButtonHelp::Words::Confirm },
    { ButtonHelp::Button::Back, ButtonHelp::Words::Back },
};

// ---- Files -----------------------------------------------------------------------------------------------------------------------

/** @brief Called every frame until the files are there. */
bool ShopScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Materials] = { kPackName,
                                                menu_parts::kLinePackName,
                                                menu_parts::kMarkPackName,
                                                menu_parts::kArrowPackName,
                                                ButtonHelp::kPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language),
                                                CTextDataMan::kCommonPackName,
                                                ui_colors::kPackName,
                                                menu_parts::kIconPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });

        if (m_Shop.m_Kind == ShopRegister::Kind::Weapons)
        {
            m_Packs[Pack_Materials] = tp::fwk::ResourceManager::GetInstance().Load(kMaterialsPackName);
        }

        HoldGame(true);
    }

    if (std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack && Pack->IsLoading(); }))
    {
        return false;
    }

    m_bHasFailed = !CreatePicture();

    if (m_bHasFailed)
    {
        capgras::Log("the shop cannot be shown");
        HoldGame(false);

        return true;
    }

    m_Sequence.Start(m_Shop);

    return true;
}

ShopScreen::Button ShopScreen::CreateButton(const CompositionNode& Owner, const char* Layer, int32_t Text)
{
    Button New;
    New.m_pNode = Owner.FindComposition(Layer);

    if (New.m_pNode != nullptr)
    {
        New.m_pMark = menu_parts::Attach(*New.m_pNode, "decision_mark", *m_Packs[Pack_Mark], menu_parts::kMark);
        m_Font.SetText(*New.m_pNode, "txt", m_Texts.Get(Text));
    }

    return New;
}

bool ShopScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.begin() + Pack_Materials, [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) ||
        !m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Font.m_Language))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Help.Create(*m_Packs[Pack_Help], m_Font, m_Texts);
    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], "shop.tanda", "shop");

    if (!m_Root)
    {
        return false;
    }

    m_pName = m_Root->FindComposition("shop_name");
    m_pChoice = m_Root->FindComposition("buysell_select");
    m_pSelect = m_Root->FindComposition("item_select");
    m_pConfirm = m_Root->FindComposition("dialog_1line");
    m_pQuestion = m_Root->FindComposition("dialog_q");
    m_pList = m_pSelect != nullptr ? m_pSelect->FindComposition("list") : nullptr;
    const CompositionNode* const pRows = m_pList != nullptr ? m_pList->FindComposition("item_select_scroll_list") : nullptr;

    if (m_pName == nullptr || m_pChoice == nullptr || m_pConfirm == nullptr || m_pQuestion == nullptr || pRows == nullptr)
    {
        m_Root.reset();
        return false;
    }

    m_Buttons = { CreateButton(*m_pChoice, "select_txt_01", ShopText_Buy), CreateButton(*m_pChoice, "select_txt_02", ShopText_Sell),
                  CreateButton(*m_pChoice, "select_txt_03", ShopText_Leave) };
    m_Answers = { CreateButton(*m_pQuestion, "select_txt_01", ShopText_Yes), CreateButton(*m_pQuestion, "select_txt_02", ShopText_No) };

    for (size_t Index = 0; Index < m_Rows.size(); ++Index)
    {
        char Layer[32];
        snprintf(Layer, sizeof(Layer), "item_select_txt_%02zu", Index + 1);

        Row& New = m_Rows[Index];
        New.m_pNode = pRows->FindComposition(Layer);

        if (New.m_pNode == nullptr)
        {
            m_Root.reset();
            return false;
        }

        New.m_pLine = menu_parts::Attach(*New.m_pNode, "decision_line_l", *m_Packs[Pack_Line], menu_parts::kShopLine);
        New.m_pLess = menu_parts::Attach(*New.m_pNode, "arrow_black_left", *m_Packs[Pack_Arrow], menu_parts::kBlackArrowLeft);
        New.m_pMore = menu_parts::Attach(*New.m_pNode, "arrow_black_right", *m_Packs[Pack_Arrow], menu_parts::kBlackArrowRight);
        New.m_pIcon = menu_parts::Attach(*New.m_pNode, "menu_icon", *m_Packs[Pack_Icon], menu_parts::kIcon);

        if (New.m_pIcon != nullptr)
        {
            New.m_pIcon->PlayMarker("normal"); // without one its time runs on to where it is pale
        }
    }

    menu_parts::Attach(*m_pList, "arrow_black_up", *m_Packs[Pack_Arrow], menu_parts::kBlackArrowUp);
    menu_parts::Attach(*m_pList, "arrow_black_down", *m_Packs[Pack_Arrow], menu_parts::kBlackArrowDown);

    // The materials are a part of the book's file, and have a place of their own here.
    CompositionNode* const pMaterials = m_Root->FindComposition("recipe");
    CompositionNode* const pPlace = pMaterials != nullptr ? pMaterials->FindComposition("explanation_b") : nullptr;

    if (pPlace != nullptr && m_Packs[Pack_Materials] && m_Packs[Pack_Materials]->IsReady())
    {
        if (std::unique_ptr<CompositionNode> New = CompositionNode::Create(*m_Packs[Pack_Materials], "menu.tanda", "explanation_b"))
        {
            New->PlayMarker("arms_recipe"); // with a last line for the two levels
            pPlace->Attach(std::move(New));
            m_pMaterials = pMaterials;
        }
    }

    if (pMaterials != nullptr)
    {
        pMaterials->PlayMarker("hide");
    }

    ShowScrollBar(0, 0);

    for (CompositionNode* const pPart : { m_pName, m_pChoice, m_pSelect, m_pConfirm, m_pQuestion })
    {
        pPart->PlayMarker("hide");
    }

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

bool ShopScreen::OnFinalize(void)
{
    HoldGame(false);
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_pName = m_pChoice = m_pSelect = m_pList = m_pConfirm = m_pQuestion = m_pMaterials = nullptr;
    m_Buttons = {};
    m_Answers = {};
    m_Rows = {};
    m_Root.reset();
    m_Help.Clear();
    m_Renderer.Finalize();
    m_Packs = {};
    m_bIsListOpen = false;
    m_bHasFailed = false;

    return true;
}

void ShopScreen::HoldGame(bool IsHeld)
{
    if (std::exchange(m_bHoldsGame, IsHeld) != IsHeld)
    {
        UIManager::GetInstance().HoldGame(IsHeld);
    }
}

// ---- What the menu asks for ------------------------------------------------------------------------------------------------------

void ShopScreen::Open(int32_t Title, bool MakesWeapons)
{
    if (MakesWeapons && m_Buttons[1].m_pNode != nullptr && m_Buttons[0].m_pNode != nullptr)
    {
        m_Font.SetText(*m_Buttons[0].m_pNode, "txt", m_Texts.Get(ShopText_Forge));
        m_Buttons[1].m_pNode->SetVisible(false);
    }

    const int32_t Text = Title == kLastTitle ? ShopText_LastTitle : ShopText_FirstTitle + std::clamp(Title, 0, kLastTitle) * kNextText;
    m_Font.SetText(*m_pName, "txt", m_Texts.Get(Text));
    m_pName->PlayMarker("open");
}

void ShopScreen::Close(void) { m_pName->PlayMarker("close"); }
bool ShopScreen::IsOpened(void) const { return m_pName->IsAtMarker("show"); }
bool ShopScreen::IsGone(void) const { return m_pName->IsAtMarker("hide") && m_pChoice->IsAtMarker("hide"); }
void ShopScreen::PlaySe(ShopSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }

void ShopScreen::ShowForged(int32_t Item, int32_t OldLevel)
{
    static constexpr int32_t kForgedInfo = 2606;

    const int32_t Parameters[] = { Item, 1, OldLevel, OldLevel + 1 }; // the thing and how many, then the two levels
    MapInfoWindow::GetInstance().Open(kForgedInfo, Parameters);
}

bool ShopScreen::IsForgedShown(void) const { return MapInfoWindow::GetInstance().IsOpen(); }

/** @brief One of three texts, by what the player does. */
static ShopText Choose(ShopMode Mode, ShopText ToBuy, ShopText ToSell, ShopText ToForge) noexcept
{
    return Mode == ShopMode::Buy ? ToBuy : Mode == ShopMode::Sell ? ToSell : ToForge;
}

/** @brief Whether a part is there, or on its way. */
static bool IsThere(const CompositionNode& Part) noexcept { return !Part.IsAtMarker("hide") && !Part.IsAtMarker("close"); }

void ShopScreen::MarkOne(std::span<const Button> Buttons, std::optional<int32_t> Marked)
{
    for (size_t Index = 0; Index < Buttons.size(); ++Index)
    {
        if (CompositionNode* const pMark = Buttons[Index].m_pMark)
        {
            pMark->PlayMarker(Marked == static_cast<int32_t>(Index) ? "open" : "hide");
        }
    }
}

void ShopScreen::ShowButtons(std::optional<int32_t> Marked)
{
    if (Marked.has_value() != IsThere(*m_pChoice))
    {
        m_pChoice->PlayMarker(Marked ? "open" : "close");
    }

    MarkOne(m_Buttons, Marked);
}

void ShopScreen::OpenList(ShopMode Mode)
{
    const int32_t Text = Mode == ShopMode::Buy ? ShopText_ConfirmToBuy : ShopText_ConfirmToSell;
    m_Mode = Mode;
    m_bIsListOpen = true;
    m_pSelect->PlayMarker("open");

    if (m_pMaterials != nullptr)
    {
        m_pMaterials->PlayMarker("open");
    }

    if (const CompositionNode* const pButton = m_pConfirm->FindComposition("dialog"))
    {
        m_Font.SetText(*pButton, "txt", m_Texts.Get(Text));
    }
}

void ShopScreen::CloseList(void)
{
    m_bIsListOpen = false;
    m_pSelect->PlayMarker("close");

    if (m_pMaterials != nullptr)
    {
        m_pMaterials->PlayMarker("close");
    }
}

std::string ShopScreen::FormatAmount(int32_t Amount) const
{
    static constexpr size_t kDigitsTogether = 3;

    std::string Text = std::to_string(Amount);
    const std::string& Between = m_Texts.Get(ShopText_BetweenThousands);

    for (size_t Place = Text.size(); Place > kDigitsTogether;)
    {
        Place -= kDigitsTogether;
        Text.insert(Place, Between);
    }

    return Text;
}

/** @brief The picture in front of a thing: by its kind, and for a weapon by the weapon's. 0x1404C5850 (read). */
static const char* FindIcon(const ItemRecord& Thing, int32_t Item)
{
    struct KindIcon
    {
        uint32_t m_Flags;
        const char* m_Name;
    };

    static constexpr KindIcon kIcons[] = {
        { ItemRecord::Flag_Usable, "icon_set.item_01_drug" },
        { ItemRecord::Flag_Garden, "icon_set.item_04_farm" },
        { ItemRecord::Flag_Fishing, "icon_set.item_03_fish" },
        { ItemRecord::Flag_Material, "icon_set.item_02_material" },
        { ItemRecord::Flag_Key | ItemRecord::Flag_Map, "icon_set.item_05_special" },
    };

    if (const snow::WeaponSpec* const pWeapon = WeaponMan::GetInstance().FindSpec(WeaponMan::GetWeaponOfItem(Item)))
    {
        return BookWeaponPage::GetIcon(*pWeapon);
    }

    const auto Found = std::ranges::find_if(kIcons, [&Thing](const KindIcon& One) { return (Thing.m_Flags & One.m_Flags) != 0; });

    return Found != std::end(kIcons) ? Found->m_Name : nullptr;
}

void ShopScreen::ShowRow(const Row& Shown, const ShopRow* pRow, bool IsMarked, ShopMode Mode)
{
    const std::optional<ItemRecord> Record = pRow != nullptr ? WeaponMan::GetInstance().FindThing(pRow->m_Item) : std::nullopt;
    Shown.m_pNode->SetVisible(Record.has_value());

    const bool HasCount = Mode != ShopMode::Forge;

    for (CompositionNode* const pPart : { Shown.m_pLine, Shown.m_pLess, Shown.m_pMore })
    {
        if (pPart != nullptr)
        {
            pPart->SetVisible(IsMarked && Record.has_value() && (HasCount || pPart == Shown.m_pLine));
        }
    }

    if (!Record)
    {
        return;
    }

    m_Font.SetText(*Shown.m_pNode, "item_txt", m_Texts.Get(Record->m_NameText));
    m_Font.SetText(*Shown.m_pNode, "money_num", FormatAmount(pRow->m_Price));
    m_Font.SetText(*Shown.m_pNode, "unit_txt", m_Texts.Get(ShopText_MoneyUnit));
    m_Font.SetText(*Shown.m_pNode, "select_num", HasCount ? std::to_string(pRow->m_Count) : std::string());
    m_Font.SetText(*Shown.m_pNode, "have_num", HasCount ? std::to_string(pRow->m_Owned) : std::string());
    m_Font.SetText(*Shown.m_pNode, "kakko_l_txt", HasCount ? "(" : "");
    m_Font.SetText(*Shown.m_pNode, "kakko_r_txt", HasCount ? ")" : "");
    m_Font.SetText(*Shown.m_pNode, "level_num",
                   HasCount ? std::string() : m_Texts.Get(ShopText_Level) + " " + std::to_string(pRow->m_Owned + 1));

    // What cannot be made now is grey (DISACTIVE_TEXT_COLOR_GRAY in 0x1404C8290, read; the value is ours).
    static constexpr std::array<float, 3> kGrey = { 0.25f, 0.25f, 0.25f };
    const bool IsGrey = !HasCount && !ShopMenuRootSequence::CanForge(*pRow);

    for (const char* const Layer : { "item_txt", "money_num" })
    {
        if (auto* const pText = dynamic_cast<tp::tanda::TextNode*>(Shown.m_pNode->Find(Layer)))
        {
            pText->SetColor(IsGrey ? std::optional(kGrey) : std::nullopt);
        }
    }

    if (Shown.m_pLine != nullptr)
    {
        Shown.m_pLine->PlayMarker(IsMarked ? "open" : "hide");
    }

    BookTools::ShowIcon(Shown.m_pIcon, FindIcon(*Record, pRow->m_Item));

    if (Shown.m_pIcon != nullptr && Shown.m_pIcon->IsAtMarker("select_show") != IsMarked)
    {
        Shown.m_pIcon->PlayMarker(IsMarked ? "select_show" : "normal");
    }
}

/** @brief Only beside a list that has more rows than are seen. */
void ShopScreen::ShowScrollBar(size_t First, size_t Count) const
{
    const bool HasMore = Count > static_cast<size_t>(kRows);

    for (const char* const pLayer : { "scroll_bar", "scroll_top", "scroll_bottom" })
    {
        if (NodeBase* const pNode = m_pList->Find(pLayer))
        {
            pNode->SetVisible(HasMore);
        }
    }

    if (CompositionNode* const pBar = HasMore ? m_pList->FindComposition("scroll_bar") : nullptr)
    {
        menu_parts::MoveScrollBar(*pBar, First, static_cast<size_t>(kRows), Count);
    }
}

void ShopScreen::ShowMoney(const char* Layer, int32_t Title, int32_t Amount)
{
    const CompositionNode* const pBox = m_pSelect->FindComposition("money");

    if (const CompositionNode* const pLine = pBox != nullptr ? pBox->FindComposition(Layer) : nullptr)
    {
        m_Font.SetText(*pLine, "title_txt", m_Texts.Get(Title));
        m_Font.SetText(*pLine, "money_num", FormatAmount(Amount));
        m_Font.SetText(*pLine, "unit_txt", m_Texts.Get(ShopText_MoneyUnit));
    }
}

void ShopScreen::ShowWeapon(ShopMode Mode, const ShopRow* pRow)
{
    static constexpr const char* kLineLayers[weapon_texts::kLines] = { "status_txt_01", "status_txt_02", "status_txt_03" };
    static constexpr int32_t kWeaponsTitle = 0;

    CompositionNode* const pBox = m_pSelect->FindComposition("weapon_sta");
    const int32_t Weapon = pRow != nullptr ? WeaponMan::GetWeaponOfItem(pRow->m_Item) : -1;
    const bool IsShown = Weapon >= 0 && (Mode == ShopMode::Forge || (Mode == ShopMode::Buy && m_Shop.m_Title == kWeaponsTitle));

    if (pBox == nullptr)
    {
        return;
    }

    pBox->SetVisible(IsShown);
    pBox->PlayMarker("normal");

    if (!IsShown)
    {
        return;
    }

    // Which weapon stands on the left when one is bought is inferred: the one in the hand, as in the quick menu.
    const WeaponMan& Weapons = WeaponMan::GetInstance();
    const snow::WeaponSpec* const pNew = Weapons.FindSpec(Weapon);
    const snow::WeaponSpec* const pOld = Mode == ShopMode::Forge ? pNew : Weapons.FindSpec(WeaponMan::GetChosen());
    const auto& Levels = GameProgress::GetInstance().GetData().m_WeaponLevels;
    const int32_t OldLevel = pOld != nullptr ? std::max<int32_t>(Levels[pOld->m_Number], 0) : 0;
    const int32_t NewLevel = Mode == ShopMode::Forge ? pRow->m_Owned + 1 : WeaponMan::GetLevelOfItem(pRow->m_Item);
    const auto Before = weapon_texts::GetValues(pOld, OldLevel, m_Texts);
    const auto After = weapon_texts::GetValues(pNew, NewLevel, m_Texts);

    for (size_t Line = 0; Line < weapon_texts::kLines; ++Line)
    {
        if (const CompositionNode* const pLine = pBox->FindComposition(kLineLayers[Line]))
        {
            m_Font.SetText(*pLine, "title_txt", m_Texts.Get(weapon_texts::kTitles[Line]));
            m_Font.SetText(*pLine, "arrow_txt", m_Texts.Get(weapon_texts::kArrow));
            m_Font.SetText(*pLine, "before_txt", Before[Line].m_Text);
            m_Font.SetText(*pLine, "after_txt", After[Line].m_Text);

            // 0x1404C5BE0, 0x1404C5DF0 and 0x1404C6060 (read).
            const std::optional<ui_colors::TextColor> Lower = ui_colors::Find(*m_Packs[Pack_Colors], ui_colors::kLowerValue);
            ui_colors::Set(*pLine, "before_txt", Before[Line].m_Rank < After[Line].m_Rank ? Lower : std::nullopt);
            ui_colors::Set(*pLine, "after_txt", After[Line].m_Rank < Before[Line].m_Rank ? Lower : std::nullopt);
        }
    }
}

void ShopScreen::ShowMaterials(const ShopRow* pRow)
{
    const CompositionNode* const pPlace = m_pMaterials != nullptr ? m_pMaterials->FindComposition("explanation_b") : nullptr;
    const auto* const pPanel = pPlace != nullptr && !pPlace->GetChildren().empty()
                                   ? dynamic_cast<const CompositionNode*>(pPlace->GetChildren().front().get())
                                   : nullptr;

    if (pPanel == nullptr)
    {
        return;
    }

    const std::optional<ui_colors::TextColor> Grey = ui_colors::Find(*m_Packs[Pack_Colors], ui_colors::kGreyOnPaper);
    const auto Write = [this, pPanel, &Grey](const char* Layer, const std::string& Name, const std::string& Needed,
                                             const std::string& Owned, bool IsEnough = true)
    {
        if (const CompositionNode* const pLine = pPanel->FindComposition(Layer))
        {
            m_Font.SetText(*pLine, "item_txt", Name);
            m_Font.SetText(*pLine, "need_num_txt", Needed);
            m_Font.SetText(*pLine, "have_num_txt", Owned);
            ui_colors::Set(*pLine, "have_num_txt", IsEnough ? std::nullopt : Grey);
        }
    };

    static constexpr const char* kLineLayers[] = { "element_txt_01", "element_txt_02", "element_txt_03", "element_txt_04" };
    Write("title_txt", m_Texts.Get(ShopText_Material), m_Texts.Get(ShopText_Needed), m_Texts.Get(ShopText_Owned));

    const snow::WeaponSpec* const pSpec =
        pRow != nullptr ? WeaponMan::GetInstance().FindSpec(WeaponMan::GetWeaponOfItem(pRow->m_Item)) : nullptr;
    size_t Line = 0;

    if (pSpec != nullptr)
    {
        for (const snow::WeaponUpgrade::Need& Need : pSpec->m_Upgrades[pRow->m_Owned].m_Needs)
        {
            if (const ItemRecord* const pRecord = CItemDatabase::GetInstance().Find(Need.m_Item))
            {
                const int32_t Owned = GameProgress::GetInstance().GetItemCount(Need.m_Item);
                Write(kLineLayers[Line++], m_Texts.Get(pRecord->m_NameText), std::to_string(Need.m_Count), std::to_string(Owned),
                      Owned >= static_cast<int32_t>(Need.m_Count));
            }
        }
    }

    for (; Line < std::size(kLineLayers); ++Line)
    {
        Write(kLineLayers[Line], "", "", "");
    }

    // The last line names the level of now and the next one.
    static constexpr int32_t kLevelTexts[] = { 1201100, 1201200, 1201300, 1203000 };
    const bool HasNext = pRow != nullptr && static_cast<size_t>(pRow->m_Owned) + 1 < std::size(kLevelTexts);
    m_Font.SetText(*pPanel, "before_txt", HasNext ? m_Texts.Get(kLevelTexts[pRow->m_Owned]) : std::string());
    m_Font.SetText(*pPanel, "after_txt", HasNext ? m_Texts.Get(kLevelTexts[pRow->m_Owned + 1]) : std::string());
    m_Font.SetText(*pPanel, "arrow_txt", HasNext ? m_Texts.Get(weapon_texts::kArrow) : std::string());
}

void ShopScreen::ShowRows(ShopMode Mode, std::span<const ShopRow> Rows, int32_t First, int32_t Marked, int32_t Sum)
{
    const auto Count = static_cast<int32_t>(Rows.size());

    for (int32_t Place = 0; Place < kRows; ++Place)
    {
        const int32_t Index = First + Place;
        ShowRow(m_Rows[static_cast<size_t>(Place)], Index < Count ? &Rows[static_cast<size_t>(Index)] : nullptr, Index == Marked,
                Mode);
    }

    ShowScrollBar(static_cast<size_t>(First), Rows.size());

    // An empty list says so in its first row, which has nothing else then.
    if (Rows.empty())
    {
        BookTools::ShowIcon(m_Rows.front().m_pIcon, nullptr);

        static constexpr const char* kNumbers[] = { "money_num", "unit_txt", "select_num", "have_num", "kakko_l_txt", "kakko_r_txt",
                                                      "level_num" };

        CompositionNode& Only = *m_Rows.front().m_pNode;
        Only.SetVisible(true);
        m_Font.SetText(Only, "item_txt", m_Texts.Get(Choose(Mode, ShopText_NothingToBuy, ShopText_NothingToSell, ShopText_NothingToForge)));

        for (const char* const Layer : kNumbers)
        {
            m_Font.SetText(Only, Layer, "");
        }
    }

    for (const auto& [pLayer, IsShown] : { std::pair("arrow_black_up", First > 0), std::pair("arrow_black_down", First + kRows < Count) })
    {
        if (NodeBase* const pArrow = m_pList->Find(pLayer))
        {
            pArrow->SetVisible(IsShown);
        }
    }

    const int32_t MarkedItem = Marked < Count ? Rows[static_cast<size_t>(Marked)].m_Item : -1;
    const std::optional<ItemRecord> Record = WeaponMan::GetInstance().FindThing(MarkedItem);

    if (const CompositionNode* const pMemo = m_pSelect->FindComposition("memo"))
    {
        m_Font.SetText(*pMemo, "txt", Record ? m_Texts.Get(Record->m_DescriptionText) : std::string());
    }

    const ShopRow* const pMarked = Marked < Count ? &Rows[static_cast<size_t>(Marked)] : nullptr;
    ShowWeapon(Mode, pMarked);
    ShowMaterials(pMarked);

    // The layers' names are spelled so in the file.
    ShowMoney("momey_txt_01", Mode == ShopMode::Forge ? ShopText_ForgeCost : ShopText_Sum, Sum);
    ShowMoney("momey_txt_02", ShopText_Money, GameProgress::GetInstance().GetData().m_Money);

    // The button under the list can be used when something is chosen.
    m_bHasChosen = std::ranges::any_of(Rows, [](const ShopRow& One) { return One.m_Count > 0; });

    if (CompositionNode* const pButton = m_pConfirm->FindComposition("dialog"))
    {
        pButton->PlayMarker(m_bHasChosen ? "normal" : "disabled");
    }
}

void ShopScreen::ShowRefusal(void)
{
    if (const CompositionNode* const pMemo = m_pSelect->FindComposition("memo"))
    {
        m_Font.SetText(*pMemo, "txt", m_Texts.Get(ShopText_CannotForge));
    }
}

void ShopScreen::ShowQuestion(ShopMode Mode, std::optional<int32_t> Marked)
{
    if (Marked.has_value() != IsThere(*m_pQuestion))
    {
        m_pQuestion->PlayMarker(Marked ? "open" : "close");
    }

    m_Font.SetText(*m_pQuestion, "q_txt", m_Texts.Get(Choose(Mode, ShopText_AskToBuy, ShopText_AskToSell, ShopText_AskToForge)));
    MarkOne(m_Answers, Marked);
}

void ShopScreen::ShowHelp(void)
{
    if (IsThere(*m_pQuestion) || IsThere(*m_pChoice))
    {
        m_Help.Show(kChoiceHelp);
    }
    else if (!m_bIsListOpen)
    {
        m_Help.Hide();
    }
    else if (m_Mode == ShopMode::Forge)
    {
        m_Help.Show(kForgeHelp);
    }
    else
    {
        m_Help.Show(m_bHasChosen ? std::span<const ButtonHelp::Entry>(kChosenHelp) : kCountHelp);
    }
}

// ---- The pointer -----------------------------------------------------------------------------------------------------------------

int32_t ShopScreen::FindAt(std::span<const Button> Buttons, float X, float Y)
{
    const auto IsUnder = [X, Y](const Button& One)
    { return One.m_pNode != nullptr && One.m_pNode->Contains({ X * kCanvasSize.m_X, Y * kCanvasSize.m_Y }); };
    const auto Found = std::ranges::find_if(Buttons, IsUnder);

    return Found != Buttons.end() ? static_cast<int32_t>(Found - Buttons.begin()) : -1;
}

int32_t ShopScreen::FindButtonAt(float X, float Y) const { return FindAt(m_Buttons, X, Y); }
int32_t ShopScreen::FindAnswerAt(float X, float Y) const { return FindAt(m_Answers, X, Y); }

int32_t ShopScreen::FindPlaceAt(float X, float Y) const
{
    const auto IsUnder = [X, Y](const Row& One) { return One.m_pNode->Contains({ X * kCanvasSize.m_X, Y * kCanvasSize.m_Y }); };
    const auto Found = std::ranges::find_if(m_Rows, IsUnder);

    return Found != m_Rows.end() ? static_cast<int32_t>(Found - m_Rows.begin()) : -1;
}

int32_t ShopScreen::FindCountArrowAt(float X, float Y) const
{
    const Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };

    // The file has a larger area round each arrow for the pointer.
    for (const Row& One : m_Rows)
    {
        const auto IsUnder = [&One, &Point](const char* Layer, const CompositionNode* pArrow)
        {
            const CompositionNode* const pArea = One.m_pNode->FindComposition(Layer);

            return pArrow != nullptr && pArrow->IsVisible() && pArea != nullptr && pArea->Contains(Point);
        };

        if (One.m_pNode->IsVisible() && IsUnder("hit_arrow_left", One.m_pLess))
        {
            return -1;
        }

        if (One.m_pNode->IsVisible() && IsUnder("hit_arrow_right", One.m_pMore))
        {
            return 1;
        }
    }

    return 0;
}

bool ShopScreen::IsConfirmAt(float X, float Y) const
{
    return IsThere(*m_pConfirm) && m_pConfirm->Contains({ X * kCanvasSize.m_X, Y * kCanvasSize.m_Y });
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void ShopScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    m_Sequence.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    ShowHelp();

    // It is there for the mouse only (0x1404C12E0, read); that it gives its place to the question is inferred, for both lie there.
    const bool HasConfirm = m_bIsListOpen && m_Mode != ShopMode::Forge && !m_Input.IsPadInUse() && !IsThere(*m_pQuestion);

    if (HasConfirm != IsThere(*m_pConfirm))
    {
        m_pConfirm->PlayMarker(HasConfirm ? "open" : "close");
    }

    m_Root->UpdateTree(Frame.m_DeltaSeconds);
    m_Help.Update(Frame.m_DeltaSeconds);
}

void ShopScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);
    m_Renderer.Add(*m_Root);

    if (const CompositionNode* const pHelp = m_Help.GetRoot())
    {
        m_Renderer.Add(*pHelp);
    }

    // GameWindows leaves it to the menu that is open, which is drawn later.
    if (const CompositionNode* const pInfo = MapInfoWindow::GetInstance().GetRoot())
    {
        m_Renderer.Add(*pInfo);
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);
    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
}

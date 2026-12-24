#include "game/SystemShortScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/CItemDatabase.h"
#include "game/GameProgress.h"
#include "game/ItemUse.h"
#include "game/MenuParts.h"
#include "game/TaskSound.h"
#include "game/UIManager.h"
#include "game/UiColors.h"
#include "game/WeaponMan.h"
#include "game/WeaponTexts.h"
#include "game/WordDatabase.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

// The files and layers, from the widgets' parameters.
static constexpr const char* kFileName = "system_short.tanda";
static constexpr const char* kComposition = "system_short";
static constexpr const char* kListLayer = "menu_btn_list";
static constexpr const char* kCirclesLayer = "select_circle_list";
static constexpr const char* kLastButtonLayer = "menu_btn_11"; // only while the list glides
static constexpr const char* kItemLayer = "sta_item";
static constexpr const char* kWeaponLayer = "sta_weapon";

/** @brief The texts, of those that all maps share. In 0x1404CC970, 0x1404CBF40, 0x1404CCD10 and 0x1400D7280 (read). */
enum QuickText : int32_t
{
    QuickText_Count = 1201600,
    QuickText_ThingsKind = 1600000, // and the kinds of weapons behind it, one for every hundred
    QuickText_Level = 10050000,
};

static constexpr int32_t kNextText = 100;

/** @brief 0x1400C0E90 (read). */
static constexpr ButtonHelp::Entry kHelp[] = {
    { ButtonHelp::Button::UpDown, ButtonHelp::Words::Select },
    { ButtonHelp::Button::Decide, ButtonHelp::Words::Confirm },
    { ButtonHelp::Button::Back, ButtonHelp::Words::Back },
};

static void SetLayerShown(const CompositionNode& Owner, const char* Layer, bool IsShown)
{
    if (NodeBase* const pNode = Owner.Find(Layer))
    {
        pNode->SetVisible(IsShown);
    }
}

/** @brief Called every frame until the files are there. */
bool SystemShortScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Count] = { kPackName,
                                                kBackPackName,
                                                ui_colors::kPackName,
                                                menu_parts::kCirclePackName,
                                                menu_parts::kCheckPackName,
                                                menu_parts::kArrowPackName,
                                                WeaponPicture::kPart.m_PackName,
                                                ButtonHelp::kPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language),
                                                CTextDataMan::kCommonPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });
        m_bHoldsGame = true;
        UIManager::GetInstance().HoldGame(true);
    }

    if (std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsLoading(); }))
    {
        return false;
    }

    m_bHasFailed = !CreatePicture();

    if (m_bHasFailed)
    {
        capgras::Log("the quick menu cannot be shown");
        return true;
    }

    const bool HasOwnKey = !IsFromHome(m_Kind) && !InputManager::GetInstance().IsPadInUse(); // on the pad these go up and down the list
    m_Sequence.SetOwnButton(HasOwnKey ? std::optional(static_cast<size_t>(m_Kind)) : std::nullopt);
    m_Sequence.Start(FindRows(m_Kind), m_Cursors[static_cast<size_t>(m_Kind)]);

    return true;
}

bool SystemShortScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;
    static constexpr size_t kNameSize = 16;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) ||
        !m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Font.m_Language))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Help.Create(*m_Packs[Pack_Help], m_Font, m_Texts);
    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kComposition);
    m_Back = !IsFromHome(m_Kind) ? CompositionNode::Create(*m_Packs[Pack_Back], "back.tanda", "system_back") : nullptr;
    CompositionNode* const pList = m_Root ? m_Root->FindComposition(kListLayer) : nullptr;
    const CompositionNode* const pCircles = m_Root ? m_Root->FindComposition(kCirclesLayer) : nullptr;

    for (int32_t Row = 0; pList != nullptr && pCircles != nullptr && Row < kRows; ++Row)
    {
        char Name[kNameSize] = {};
        sprintf_s(Name, "menu_btn_%02d", Row + 1);
        m_Buttons[static_cast<size_t>(Row)] = pList->FindComposition(Name);
        sprintf_s(Name, "circle_%02d", Row + 1);
        m_Circles[static_cast<size_t>(Row)] = menu_parts::Attach(*pCircles, Name, *m_Packs[Pack_Circle], menu_parts::kCircleM);

        if (const CompositionNode* const pButton = m_Buttons[static_cast<size_t>(Row)])
        {
            if (CompositionNode* const pCheck = menu_parts::Attach(*pButton, "check_icon", *m_Packs[Pack_Check], menu_parts::kCheck))
            {
                pCheck->PlayMarker("show");
            }
        }
    }

    if (std::ranges::find(m_Buttons, nullptr) != m_Buttons.end())
    {
        m_Root.reset();
        return false;
    }

    menu_parts::Attach(*m_Root, "arrow_outline_up", *m_Packs[Pack_Arrow], menu_parts::kArrowUp);
    menu_parts::Attach(*m_Root, "arrow_outline_down", *m_Packs[Pack_Arrow], menu_parts::kArrowDown);

    if (const CompositionNode* const pPage = m_Root->FindComposition(kWeaponLayer))
    {
        m_WeaponPicture.Create(*pPage, "arms_img", *m_Packs[Pack_Weapon]);
    }

    pList->PlayMarker("init_position");
    SetLayerShown(*pList, kLastButtonLayer, false);
    SetLayerShown(*m_Root, kItemLayer, !HasWeapons(m_Kind));
    SetLayerShown(*m_Root, kWeaponLayer, HasWeapons(m_Kind));

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

bool SystemShortScreen::OnFinalize(void)
{
    if (std::exchange(m_bHoldsGame, false))
    {
        UIManager::GetInstance().HoldGame(false);
    }

    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Buttons = {};
    m_Circles = {};
    m_WeaponPicture.Clear();
    m_Back.reset();
    m_Root.reset();
    m_Help.Clear();
    m_Renderer.Finalize();
    m_Packs = {};
    m_bHasFailed = false;

    return true;
}

/** @brief The things, or the weapons of one kind or of all. In 0x1404CA690 (read). */
std::vector<QuickRow> SystemShortScreen::FindRows(Kind What)
{
    const GameProgress& Progress = GameProgress::GetInstance();
    std::vector<QuickRow> Rows;

    if (!HasWeapons(What))
    {
        for (const ItemRecord& Item : CItemDatabase::GetInstance().GetRecords())
        {
            if ((Item.m_Flags & ItemRecord::Flag_Usable) != 0 && Progress.GetItemCount(Item.m_Number) > 0)
            {
                Rows.push_back({ Item.m_Number, false });
            }
        }

        return Rows;
    }

    for (int32_t Weapon = 0; Weapon < static_cast<int32_t>(std::size(Progress.GetData().m_WeaponLevels)); ++Weapon)
    {
        const snow::WeaponSpec* const pSpec = WeaponMan::GetInstance().FindSpec(Weapon);
        const Kind ItsKind = pSpec != nullptr ? static_cast<Kind>(static_cast<int32_t>(pSpec->m_Kind) + 1) : Kind::Count;
        const bool IsOfKind = pSpec != nullptr && (What == Kind::Weapons || ItsKind == What);

        if (IsOfKind && Progress.GetData().m_WeaponLevels[Weapon] >= 0)
        {
            Rows.push_back({ Weapon, Weapon == WeaponMan::GetChosen() });
        }
    }

    return Rows;
}

std::string SystemShortScreen::GetName(const QuickRow& Row) const
{
    if (!HasWeapons(m_Kind))
    {
        const ItemRecord* const pItem = CItemDatabase::GetInstance().Find(Row.m_Number);

        return pItem != nullptr ? m_Texts.Get(pItem->m_NameText) : std::string();
    }

    const snow::WeaponSpec* const pWeapon = WeaponMan::GetInstance().FindSpec(Row.m_Number);

    return pWeapon != nullptr ? m_Texts.Get(pWeapon->m_NameText) : std::string();
}

void SystemShortScreen::Open(void)
{
    m_Root->PlayMarker((std::string("open_") + GetSide()).c_str(), true);
    const bool HasRows = !FindRows(m_Kind).empty();
    m_Help.Show(HasRows ? std::span<const ButtonHelp::Entry>(kHelp) : std::span<const ButtonHelp::Entry>(std::end(kHelp) - 1, 1));

    if (m_Back)
    {
        m_Back->PlayMarker("open", true);
    }

    if (!HasRows)
    {
        ShowNothing();
    }
}

void SystemShortScreen::Close(void)
{
    m_Root->PlayMarker((std::string("close_") + GetSide()).c_str());
    m_Help.Hide();
    m_Cursors[static_cast<size_t>(m_Kind)] = m_Sequence.GetCursor();

    if (m_Back)
    {
        m_Back->PlayMarker("close");
    }
}

const char* SystemShortScreen::GetSide(void) const noexcept
{
    switch (m_Kind)
    {
    case Kind::QuickItems:
    case Kind::Items:
        return "up";
    case Kind::LargeSwords:
        return "left";
    case Kind::Spears:
        return "right";
    default:
        return "down";
    }
}

/** @brief Nothing that can be used: one row says so. In 0x1404CA690 (read). */
void SystemShortScreen::ShowNothing(void)
{
    static constexpr int32_t kNothingText = 1601200;

    for (size_t Place = 0; Place < m_Buttons.size(); ++Place)
    {
        m_Buttons[Place]->SetVisible(Place == 0);

        if (m_Circles[Place] != nullptr)
        {
            m_Circles[Place]->SetVisible(false);
        }
    }

    m_Font.SetText(*m_Buttons.front(), "btn_txt", m_Texts.Get(kNothingText));
    m_Font.SetText(*m_Buttons.front(), "btn_shadow_txt", std::string());
    SetLayerShown(*m_Buttons.front(), "check_icon", false);
    SetLayerShown(*m_Root, "arrow_outline_up", false);
    SetLayerShown(*m_Root, "arrow_outline_down", false);
    SetLayerShown(*m_Root, kItemLayer, false);
}

void SystemShortScreen::ShowRows(std::span<const QuickRow> Rows, int32_t First)
{
    const auto Count = static_cast<int32_t>(Rows.size());
    m_ShownRows = std::min(Count - First, kRows);

    for (int32_t Place = 0; Place < kRows; ++Place)
    {
        CompositionNode& Button = *m_Buttons[static_cast<size_t>(Place)];
        const bool IsThere = Place < m_ShownRows;
        Button.SetVisible(IsThere);

        if (IsThere)
        {
            const QuickRow& Row = Rows[static_cast<size_t>(First + Place)];
            const std::string Name = GetName(Row);
            m_Font.SetText(Button, "btn_txt", Name);
            m_Font.SetText(Button, "btn_shadow_txt", Name);
            SetLayerShown(Button, "check_icon", Row.m_bIsInHand);
        }
    }

    SetLayerShown(*m_Root, "arrow_outline_up", First > 0);
    SetLayerShown(*m_Root, "arrow_outline_down", First + kRows < Count);
}

void SystemShortScreen::ShowCursor(int32_t Place, const QuickRow& Row)
{
    for (int32_t Other = 0; Other < kRows; ++Other)
    {
        m_Buttons[static_cast<size_t>(Other)]->PlayMarker(Other == Place ? "select" : "normal");

        if (CompositionNode* const pCircle = m_Circles[static_cast<size_t>(Other)])
        {
            pCircle->SetVisible(Other == Place);
            pCircle->PlayMarker("open", Other == Place);
        }
    }

    HasWeapons(m_Kind) ? ShowWeapon(Row.m_Number) : ShowItem(Row.m_Number);
}

/** @brief 0x1404CEDD5 (read in part). */
void SystemShortScreen::ShowItem(int32_t Item)
{
    const CompositionNode* const pPage = m_Root->FindComposition(kItemLayer);
    const ItemRecord* const pItem = CItemDatabase::GetInstance().Find(Item);

    if (pPage == nullptr || pItem == nullptr)
    {
        return;
    }

    m_Font.SetText(*pPage, "item_category_txt", m_Texts.Get(pItem->m_NameText));
    m_Font.SetText(*pPage, "content_txt_01", m_Texts.Get(pItem->m_DescriptionText));
    m_Font.SetText(*pPage, "item_have_txt", m_Texts.Get(QuickText_Count));
    m_Font.SetOwnText(*pPage, "slash");
    m_Font.SetText(*pPage, "num_01", std::to_string(GameProgress::GetInstance().GetItemCount(Item)));
    m_Font.SetText(*pPage, "num_02", std::to_string(pItem->GetMostCount()));
}

/** @brief Each number of the weapon in the hand beside that of the other one. 0x1404CBF40 and 0x1404CC970 (read). */
void SystemShortScreen::ShowWeapon(int32_t Weapon)
{
    static constexpr const char* kLineLayers[] = { "sta_txt_01", "sta_txt_02", "sta_txt_03" };
    static constexpr const char* kWordLayers[] = { "content_txt_01", "content_txt_02", "content_txt_03" };

    const CompositionNode* const pPage = m_Root->FindComposition(kWeaponLayer);
    const snow::WeaponSpec* const pNew = WeaponMan::GetInstance().FindSpec(Weapon);

    if (pPage == nullptr || pNew == nullptr)
    {
        return;
    }

    const auto GetLevel = [](int32_t Which) -> int32_t
    { return std::max<int32_t>(GameProgress::GetInstance().GetData().m_WeaponLevels[Which], 0); };

    const snow::WeaponSpec* const pHeld = WeaponMan::GetInstance().FindSpec(WeaponMan::GetChosen());
    const auto Now = weapon_texts::GetValues(pHeld, pHeld != nullptr ? GetLevel(pHeld->m_Number) : 0, m_Texts);
    const auto Then = weapon_texts::GetValues(pNew, GetLevel(Weapon), m_Texts);
    const std::vector<std::string> Words = WordDatabase::GetInstance().Describe(WordDatabase::GetWeapon(Weapon), m_Texts);
    const std::optional<ui_colors::TextColor> Lower = ui_colors::Find(*m_Packs[Pack_Colors], ui_colors::kLowerValue);

    for (size_t Line = 0; Line < std::size(kLineLayers); ++Line)
    {
        if (const CompositionNode* const pLine = pPage->FindComposition(kLineLayers[Line]))
        {
            m_Font.SetText(*pLine, "sta_category_txt", m_Texts.Get(weapon_texts::kTitles[Line]));
            m_Font.SetText(*pLine, "sta_arrow_txt", m_Texts.Get(weapon_texts::kArrow));
            m_Font.SetText(*pLine, "sta_content_txt_01", Now[Line].m_Text);
            m_Font.SetText(*pLine, "sta_content_txt_02", Then[Line].m_Text);
            ui_colors::Set(*pLine, "sta_content_txt_01", Now[Line].m_Rank < Then[Line].m_Rank ? Lower : std::nullopt);
            ui_colors::Set(*pLine, "sta_content_txt_02", Then[Line].m_Rank < Now[Line].m_Rank ? Lower : std::nullopt);
        }

        m_Font.SetText(*pPage, kWordLayers[Line], Line < Words.size() ? Words[Line] : std::string());
    }

    const int32_t KindText = QuickText_ThingsKind + (static_cast<int32_t>(pNew->m_Kind) + 1) * kNextText;
    m_Font.SetText(*pPage, "arms_category_txt", m_Texts.Get(KindText));
    m_Font.SetText(*pPage, "arms_lv_txt", m_Texts.Get(QuickText_Level));
    m_Font.SetText(*pPage, "arms_lv_num_txt", std::to_string(GetLevel(Weapon) + 1));
    m_WeaponPicture.Show(*pNew, GetLevel(Weapon));
}

int32_t SystemShortScreen::FindPlaceAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };
    const auto End = m_Buttons.begin() + m_ShownRows;
    const auto Found = std::find_if(m_Buttons.begin(), End, [&Point](const CompositionNode* pButton) { return pButton->Contains(Point); });

    return Found != End ? static_cast<int32_t>(Found - m_Buttons.begin()) : -1;
}

void SystemShortScreen::PlaySe(QuickSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }

bool SystemShortScreen::Take(const QuickRow& Row)
{
    if (HasWeapons(m_Kind))
    {
        PlaySe(Row.m_bIsInHand ? QuickSound::Done : QuickSound::TakeWeapon);
        WeaponMan::GetInstance().Choose(Row.m_Number);

        return true;
    }

    const bool IsUsed = ItemUse::Use(Row.m_Number);
    PlaySe(IsUsed ? QuickSound::Done : QuickSound::Refused);

    return IsUsed;
}

void SystemShortScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    m_Sequence.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_Root->UpdateTree(Frame.m_DeltaSeconds);

    if (m_Back)
    {
        m_Back->UpdateTree(Frame.m_DeltaSeconds);
    }

    m_Help.Update(Frame.m_DeltaSeconds);
}

void SystemShortScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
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

    if (m_Back)
    {
        m_Renderer.Add(*m_Back);
    }

    m_Renderer.Add(*m_Root);

    if (const CompositionNode* const pHelp = m_Help.GetRoot())
    {
        m_Renderer.Add(*pHelp);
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

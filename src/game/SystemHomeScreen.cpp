#include "game/SystemHomeScreen.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/CItemDatabase.h"
#include "game/CPlayerParam.h"
#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/ItemUse.h"
#include "game/MenuParts.h"
#include "game/TaskSound.h"
#include "game/UIManager.h"
#include "game/WeaponMan.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

// The files and layers, from the widgets' parameters.
static constexpr const char* kFileName = "home_menu.tanda";
static constexpr const char* kComposition = "home_menu";
static constexpr const char* kAllLayer = "home_menu_all"; // ROOT_BASE
static constexpr const char* kBackFileName = "back.tanda";
static constexpr const char* kBackComposition = "system_back";
static constexpr const char* kCentralLayer = "home_btn_group";
static constexpr const char* kStatusLayer = "status_txt";
static constexpr const char* kQuestLayer = "quest_txt";
static constexpr const char* kButtonLayers[] = { "menu_btn_01", "menu_btn_02", "menu_btn_03", "menu_btn_04" };

static constexpr const char* kLineLayers[] = { "01_category_txt", "02_category_txt", "03_category_txt" };

/** @brief The texts, of those that all maps share. In 0x1404D76C0 and 0x1404D8100 (read). */
enum HomeText : int32_t
{
    HomeText_Difficulty = 1500000,
    HomeText_MoneyUnit = 6611200,
    HomeText_FirstDifficulty = 6760000, // easy, and one more for every hundred
    HomeText_Magic = 10000000,
    HomeText_Book = 10000100,
    HomeText_Orders = 10000200,
    HomeText_Options = 10000600,
    HomeText_Items = 10000700,
    HomeText_Weapons = 10000800,
    HomeText_Level = 10050000,
    HomeText_NextLevel = 10050100,
    HomeText_Experience = 10050200,
    HomeText_Money = 10050300,
    HomeText_Weapon = 10050400,
    HomeText_ShadowOfMagic = 10010000,
    HomeText_ShadowOfBook = 10010100,
    HomeText_ShadowOfOrders = 10010200,
    HomeText_ShadowOfOptions = 10022500,
    HomeText_ShadowOfItems = 10022600,
    HomeText_ShadowOfWeapons = 10022700,
    HomeText_Tutorials = 30090000,
    HomeText_ShadowOfTutorials = 30090300,
};

/** @brief What stands faint behind a button: the same word, or an English one in the four languages with other letters (measured). */
static HomeText GetShadowOf(HomeEntry Entry) noexcept
{
    switch (Entry)
    {
    case HomeEntry::Items:
        return HomeText_ShadowOfItems;
    case HomeEntry::Weapons:
        return HomeText_ShadowOfWeapons;
    case HomeEntry::Orders:
        return HomeText_ShadowOfOrders;
    case HomeEntry::Magic:
        return HomeText_ShadowOfMagic;
    case HomeEntry::Book:
        return HomeText_ShadowOfBook;
    case HomeEntry::Tutorials:
        return HomeText_ShadowOfTutorials;
    default:
        return HomeText_ShadowOfOptions;
    }
}

static HomeText GetTextOf(HomeEntry Entry) noexcept
{
    switch (Entry)
    {
    case HomeEntry::Items:
        return HomeText_Items;
    case HomeEntry::Weapons:
        return HomeText_Weapons;
    case HomeEntry::Orders:
        return HomeText_Orders;
    case HomeEntry::Magic:
        return HomeText_Magic;
    case HomeEntry::Book:
        return HomeText_Book;
    case HomeEntry::Tutorials:
        return HomeText_Tutorials;
    default:
        return HomeText_Options;
    }
}

/** @brief Called every frame until the files are there. */
bool SystemHomeScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Count] = { kPackName,
                                                kBackPackName,
                                                menu_parts::kCirclePackName,
                                                menu_parts::kArrowPackName,
                                                menu_parts::kCheckPackName,
                                                ButtonHelp::kPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language),
                                                CTextDataMan::kCommonPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });
        HoldGame(true);
    }

    if (std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsLoading(); }))
    {
        return false;
    }

    m_bHasFailed = !CreatePicture();

    if (m_bHasFailed)
    {
        capgras::Log("the home menu cannot be shown");
        HoldGame(false);

        return true;
    }

    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    const SystemHomeRootSequence::Offers Offers =
        SystemHomeRootSequence::MakeOffers(Data.m_bHasWhiteBook != 0, ItemUse::HasUsable(), Data.m_bIsKaineStory == 1);
    ShowButtons(Offers);
    ShowStatus();
    ShowQuest();
    m_Sequence.Start(Offers);

    return true;
}

bool SystemHomeScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;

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
    m_Back = CompositionNode::Create(*m_Packs[Pack_Back], kBackFileName, kBackComposition);
    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kComposition);
    m_pAll = m_Root ? m_Root->FindComposition(kAllLayer) : nullptr;
    const CompositionNode* const pCentral = m_pAll != nullptr ? m_pAll->FindComposition(kCentralLayer) : nullptr;

    for (size_t Button = 0; pCentral != nullptr && Button < kButtonCount; ++Button)
    {
        m_Buttons[Button] = pCentral->FindComposition(kButtonLayers[Button]);

        if (m_Buttons[Button] != nullptr)
        {
            m_Circles[Button] = menu_parts::Attach(*m_Buttons[Button], "circle_s", *m_Packs[Pack_Circle], menu_parts::kCircleS);
        }
    }

    m_Tools.m_pFont = &m_Font;
    m_Tools.m_pTexts = &m_Texts;
    m_Tools.m_pArrow = &*m_Packs[Pack_Arrow];
    m_Tools.m_pCheck = &*m_Packs[Pack_Check];

    if (!m_Back || std::ranges::find(m_Buttons, nullptr) != m_Buttons.end() ||
        !m_Magic.Create(m_Tools, *m_Packs[Pack_Circle], *m_pAll) || !m_Orders.Create(m_Tools, *m_Packs[Pack_Circle], *m_pAll))
    {
        m_Root.reset();
        return false;
    }

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

bool SystemHomeScreen::OnFinalize(void)
{
    HoldGame(false);
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Magic = {};
    m_Orders = {};
    m_Tools = {};
    m_Buttons = {};
    m_Circles = {};
    m_pAll = nullptr;
    m_Root.reset();
    m_Back.reset();
    m_Help.Clear();
    m_Renderer.Finalize();
    m_Packs = {};
    m_bHasFailed = false;

    return true;
}

void SystemHomeScreen::HoldGame(bool IsHeld)
{
    if (std::exchange(m_bHoldsGame, IsHeld) != IsHeld)
    {
        UIManager::GetInstance().HoldGame(IsHeld);
    }
}

/** @brief In 0x1404D76C0 (read). */
void SystemHomeScreen::ShowButtons(const SystemHomeRootSequence::Offers& Offers)
{
    for (size_t Button = 0; Button < kButtonCount; ++Button)
    {
        const HomeEntry Entry = Offers[Button].m_Entry;
        const bool IsMagic = Entry == HomeEntry::Magic; // whose name changes
        const int32_t Text = IsMagic ? HomeMagicTitle::Get().m_Text : GetTextOf(Entry);
        const int32_t Shadow = IsMagic ? HomeMagicTitle::Get().m_Shadow : GetShadowOf(Entry);
        m_Font.SetText(*m_Buttons[Button], "btn_txt", m_Texts.Get(Text));
        m_Font.SetText(*m_Buttons[Button], "btn_shadow_txt", m_Texts.Get(Shadow));
    }
}

/** @brief 0x1404D8100 (read). */
void SystemHomeScreen::ShowStatus(void)
{
    static constexpr int32_t kNextDifficulty = 100;

    const CompositionNode* const pStatus = m_pAll->FindComposition(kStatusLayer);

    if (pStatus == nullptr)
    {
        return;
    }

    const CPlayerParam& Player = CPlayerParam::Get(0);
    m_Font.SetText(*pStatus, "lv_title_txt", m_Texts.Get(HomeText_Level));
    m_Font.SetText(*pStatus, "nextexp_title_txt", m_Texts.Get(HomeText_NextLevel));
    m_Font.SetText(*pStatus, "lv_detail_txt", std::to_string(Player.GetLevel() + 1));
    m_Font.SetText(*pStatus, "nextexp_detail_txt", std::to_string(Player.GetMissingExperience()) + m_Texts.Get(HomeText_Experience));

    const snow::WeaponSpec* const pWeapon = WeaponMan::GetInstance().FindSpec(WeaponMan::GetChosen());
    const SystemSaveData* const pSystem = GameSaveDataManager::GetInstance().GetSystemData();
    const int32_t Difficulty = pSystem != nullptr ? static_cast<int32_t>(pSystem->m_Difficulty) : 1;
    const std::string Money = std::to_string(GameProgress::GetInstance().GetData().m_Money) + m_Texts.Get(HomeText_MoneyUnit);
    const std::string Lines[][2] = {
        { m_Texts.Get(HomeText_Money), Money },
        { m_Texts.Get(HomeText_Weapon), pWeapon != nullptr ? m_Texts.Get(pWeapon->m_NameText) : std::string() },
        { m_Texts.Get(HomeText_Difficulty), m_Texts.Get(HomeText_FirstDifficulty + Difficulty * kNextDifficulty) },
    };

    for (size_t Line = 0; Line < std::size(Lines); ++Line)
    {
        if (const CompositionNode* const pLine = pStatus->FindComposition(kLineLayers[Line]))
        {
            m_Font.SetText(*pLine, "title_txt", Lines[Line][0]);
            m_Font.SetText(*pLine, "detail_txt", Lines[Line][1]);
        }
    }
}

/** @brief What the player is to do next, and what they need for it. 0x1404DD5D0 and 0x1404DD440 (read at their caller). */
void SystemHomeScreen::ShowQuest(void)
{
    static constexpr const char* kItemLayers[] = { "item_txt", "num_01", "slash", "num_02" };

    const CompositionNode* const pQuest = m_pAll->FindComposition(kQuestLayer);

    if (pQuest == nullptr)
    {
        return;
    }

    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    const ItemRecord* const pItem = CItemDatabase::GetInstance().Find(Data.m_NextStepItem);
    m_Font.SetText(*pQuest, "sta_category_txt", Data.m_NextStepText != 0 ? m_Texts.Get(Data.m_NextStepText) : std::string());

    for (const char* const pLayer : kItemLayers)
    {
        if (NodeBase* const pNode = pQuest->Find(pLayer))
        {
            pNode->SetVisible(pItem != nullptr);
        }
    }

    if (pItem != nullptr)
    {
        m_Font.SetText(*pQuest, "item_txt", m_Texts.Get(pItem->m_NameText));
        m_Font.SetOwnText(*pQuest, "slash");
        m_Font.SetText(*pQuest, "num_01", std::to_string(GameProgress::GetInstance().GetItemCount(Data.m_NextStepItem)));
        m_Font.SetText(*pQuest, "num_02", std::to_string(Data.m_NextStepItemCount));
    }
}

void SystemHomeScreen::Open(void)
{
    m_Back->PlayMarker("open", true);
    ShowPage();
}

void SystemHomeScreen::ShowPage(void)
{
    m_bHasPage = true;
    m_Help.Show(kHelp);
    m_Root->PlayMarker("show", true);
    m_pAll->PlayMarker("open", true);
    m_pAll->FindComposition(kCentralLayer)->PlayMarker("open", true);
}

void SystemHomeScreen::HidePage(void)
{
    m_bHasPage = false;
    m_Help.Hide();
    m_Root->PlayMarker("close");
}

void SystemHomeScreen::Close(void)
{
    if (m_bHasPage)
    {
        HidePage();
    }

    m_Back->PlayMarker("close");
}

bool SystemHomeScreen::IsOpened(void) const { return m_pAll->IsAtMarker("show"); }

bool SystemHomeScreen::IsGone(void) const { return m_Root->IsAtMarker("hide") && m_Back->IsAtMarker("hide"); }

void SystemHomeScreen::SetButtonLook(HomeButton Button, HomeLook Look)
{
    static constexpr const char* kMarkers[] = { "normal", "select", "disabled" };

    m_Buttons[static_cast<size_t>(Button)]->PlayMarker(kMarkers[static_cast<size_t>(Look)], true);

    if (CompositionNode* const pCircle = m_Circles[static_cast<size_t>(Button)])
    {
        pCircle->SetVisible(Look == HomeLook::Chosen);
        pCircle->PlayMarker("open", true);
    }
}

std::optional<HomeButton> SystemHomeScreen::FindButtonAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };
    const auto Found = std::ranges::find_if(m_Buttons, [&Point](const CompositionNode* pButton) { return pButton->Contains(Point); });

    return Found != m_Buttons.end() ? std::optional(static_cast<HomeButton>(Found - m_Buttons.begin())) : std::nullopt;
}

void SystemHomeScreen::OpenInner(HomeEntry Which)
{
    m_Inner = Which;

    // The other buttons get faint, and the picture in the middle goes. 0x1404DCC40 (read).
    for (size_t Button = 0; Button < kButtonCount; ++Button)
    {
        if (m_Circles[Button] == nullptr || !m_Circles[Button]->IsVisible())
        {
            m_Buttons[Button]->PlayMarker("unselected_in", true);
        }
    }

    BookTools::SetShown(*m_pAll->FindComposition(kCentralLayer), "neutral_img", false);

    if (Which == HomeEntry::Magic)
    {
        m_Magic.Open();
    }
    else
    {
        m_Orders.Open();
    }
}

HomePageResult SystemHomeScreen::UpdateInner(const MenuInput& Input, float DeltaSeconds)
{
    const bool IsMagic = m_Inner == HomeEntry::Magic;
    const HomePageResult Result = IsMagic ? m_Magic.Update(Input, DeltaSeconds) : m_Orders.Update(Input, DeltaSeconds);

    if (Result == HomePageResult::Back)
    {
        BookTools::SetShown(*m_pAll->FindComposition(kCentralLayer), "neutral_img", true);

        if (IsMagic)
        {
            m_pAll->PlayMarker("skill_close", true);
        }
    }

    return Result;
}

void SystemHomeScreen::PlaySe(HomeSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }

void SystemHomeScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    m_Sequence.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_Back->UpdateTree(Frame.m_DeltaSeconds);
    m_Root->UpdateTree(Frame.m_DeltaSeconds);
    m_Help.Update(Frame.m_DeltaSeconds);
}

void SystemHomeScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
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
    m_Renderer.Add(*m_Back);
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

#include "game/WhiteBookScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>

#include "capgras/Log.h"
#include "game/GameMenus.h"
#include "game/GameProgress.h"
#include "game/MapInfoWindow.h"
#include "game/MenuParts.h"
#include "game/MiniMap.h"
#include "game/TaskSound.h"
#include "game/TextDataMan.h"
#include "game/UIManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/tanda/ResFontSdf.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };
static constexpr const char* kFileName = "menu.tanda";
static constexpr size_t kNameSize = 16;

/** @brief A tab in the file: its composition, which is a marker of the tags too, and the layers and the text of its name. 0x1405336A0. */
struct TabNames
{
    const char* m_Name;
    const char* m_TextLayer;
    int32_t m_Text;
};

static constexpr TabNames kTabNames[] = {
    { "map", "map_txt", 6000300 },       { "item", "item_txt", 6000400 }, { "quest", "quest_txt", 6000100 },
    { "weapon", "weapon_txt", 6000200 }, { "word", "word_txt", 6000000 }, { "memo", "memo_txt", 6000500 },
    { "key", "key_txt", 6000700 },
};

static_assert(std::size(kTabNames) == static_cast<size_t>(WhiteBookScreen::Tab::Count));

// ---- Files -----------------------------------------------------------------------------------------------------------------------

/** @brief Called every frame until the files are there. */
bool WhiteBookScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Place] = { kPackName,
                                                kBackPackName,
                                                menu_parts::kCheckPackName,
                                                menu_parts::kArrowPackName,
                                                menu_parts::kLinePackName,
                                                menu_parts::kMarkPackName,
                                                menu_parts::kNewPackName,
                                                menu_parts::kIconPackName,
                                                menu_parts::kTitleIconPackName,
                                                WeaponPicture::kPart.m_PackName,
                                                AreaPicture::kIconPackName,
                                                ui_colors::kPackName,
                                                ButtonHelp::kPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language) };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });

        m_PlaceNumber = MiniMap::GetInstance().GetMap();
        const AreaMap* const pMap = AreaMap::GetInBook(m_PlaceNumber);

        if (pMap != nullptr && GameProgress::GetInstance().GetItemCount(pMap->m_Item) > 0)
        {
            m_Packs[Pack_Place] = tp::fwk::ResourceManager::GetInstance().LoadByHash(pMap->m_PictureHash);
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
        capgras::Log("the book cannot be shown");
        HoldGame(false);

        return true;
    }

    m_Tab = m_Tab == Tab::Fragments && !GameProgress::GetInstance().HasFragment() ? Tab::Maps : m_Tab;
    m_Tab = m_Purpose != Purpose::Reading ? Tab::Maps : m_Tab;
    m_bCloses = false;
    m_Tools.PlaySe(BookSound::Open);
    m_Back->PlayMarker("open", true);
    m_pBase->PlayMarker("open", true);
    m_pTags->PlayMarker(kTabNames[static_cast<size_t>(m_Tab)].m_Name);
    m_pPaper->PlayMarker("hide");
    m_Pages[static_cast<size_t>(m_Tab)]->PlayMarker("open", true);
    GetTab().Open();
    GetTab().ShowBox();
    BeginStory();

    return true;
}

bool WhiteBookScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x200000;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const auto IsThere = [](const auto& Pack) { return Pack && Pack->IsReady(); };
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.begin() + Pack_Place, IsThere);

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];

    // The texts of the map are there as long as a map is, and the book opens only over one.
    const CTextDataMan& Texts = CTextDataMan::GetInstance();
    m_Help.Create(*m_Packs[Pack_Help], m_Font, Texts);
    m_Back = CompositionNode::Create(*m_Packs[Pack_Back], "back.tanda", "menu_back");
    std::unique_ptr<CompositionNode> Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, "menu");

    if (!Root || !m_Back)
    {
        return false;
    }

    m_pBase = Root->FindComposition("base");
    m_pTags = m_pBase != nullptr ? m_pBase->FindComposition("book_category") : nullptr;
    m_pPaper = Root->FindComposition("page");
    std::ranges::transform(kTabNames, m_Pages.begin(), [&Root](const TabNames& One) { return Root->FindComposition(One.m_Name); });

    m_Tools.m_pFont = &m_Font;
    m_Tools.m_pTexts = &Texts;
    m_Tools.m_pCheck = &*m_Packs[Pack_Check];
    m_Tools.m_pArrow = &*m_Packs[Pack_Arrow];
    m_Tools.m_pLine = &*m_Packs[Pack_Line];
    m_Tools.m_pMark = &*m_Packs[Pack_Mark];
    m_Tools.m_pNew = &*m_Packs[Pack_New];
    m_Tools.m_pIcon = &*m_Packs[Pack_Icon];
    m_Tools.m_pTitleIcon = &*m_Packs[Pack_TitleIcon];
    m_Tools.m_pWeapon = &*m_Packs[Pack_Weapon];
    m_Tools.m_pMapIcons = &*m_Packs[Pack_MapIcons];
    m_Tools.m_pPlace = IsThere(m_Packs[Pack_Place]) ? &*m_Packs[Pack_Place] : nullptr;
    m_Tools.m_PlaceNumber = m_PlaceNumber;
    m_Tools.m_Grey = ui_colors::Find(*m_Packs[Pack_Colors], ui_colors::kGreyOnPaper);
    m_Tools.m_pBox = Root->FindComposition("explanation");

    if (m_pTags == nullptr || m_pPaper == nullptr || m_Tools.m_pBox == nullptr || std::ranges::find(m_Pages, nullptr) != m_Pages.end())
    {
        return false;
    }

    m_Tabs = MakeBookTabs();
    m_Tools.m_pBox->PlayMarker("hide");

    for (size_t Index = 0; Index < kTabs; ++Index)
    {
        m_Tools.SetText(*m_pTags, kTabNames[Index].m_TextLayer, kTabNames[Index].m_Text);
        m_Pages[Index]->PlayMarker("hide");

        if (!m_Tabs[Index]->Attach(m_Tools, *m_Pages[Index], *m_pBase))
        {
            capgras::Log("the book has no page called %s", kTabNames[Index].m_Name);
            return false;
        }
    }

    // The last tag is there only with something behind it: 0x140527580 (read at its caller).
    for (const char* const pLayer : { "husen_07", "off_husen_07", "key_txt" })
    {
        BookTools::SetShown(*m_pTags, pLayer, GameProgress::GetInstance().HasFragment() || m_Purpose != Purpose::Reading);
    }

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    m_Root = std::move(Root);

    return true;
}

bool WhiteBookScreen::OnFinalize(void)
{
    HoldGame(false);
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Tabs = {};
    m_Pages = {};
    m_pBase = m_pTags = m_pPaper = nullptr;
    m_Tools = {};
    m_Root.reset();
    m_Back.reset();
    m_Help.Clear();
    m_Renderer.Finalize();
    m_Packs = {};
    m_bHasFailed = false;

    return true;
}

void WhiteBookScreen::HoldGame(bool IsHeld)
{
    if (std::exchange(m_bHoldsGame, IsHeld) != IsHeld)
    {
        UIManager::GetInstance().HoldGame(IsHeld);
    }
}

// ---- The tabs --------------------------------------------------------------------------------------------------------------------

WhiteBookScreen::Tab WhiteBookScreen::FindNext(Tab From, int32_t Step, bool HasFragments) noexcept
{
    const int32_t Count = static_cast<int32_t>(Tab::Count) - (HasFragments ? 0 : 1);

    return static_cast<Tab>((static_cast<int32_t>(From) + Step + Count) % Count);
}

bool WhiteBookScreen::IsListening(void) const noexcept
{
    return m_Root != nullptr && !m_bCloses && m_pPaper->IsAtMarker("hide") && !GetTab().IsGliding() &&
           !GameMenus::GetInstance().IsRecordOpen();
}

void WhiteBookScreen::TurnTo(Tab Next, bool Forwards)
{
    m_Pages[static_cast<size_t>(m_Tab)]->PlayMarker(Forwards ? "page_close_forward" : "page_close_back", true);
    m_Tab = Next;
    m_Pages[static_cast<size_t>(m_Tab)]->PlayMarker(Forwards ? "page_open_forward" : "page_open_back", true);
    m_pPaper->PlayMarker(Forwards ? "page_forward" : "page_back", true);
    m_pTags->PlayMarker(kTabNames[static_cast<size_t>(Next)].m_Name);
    m_Tools.PlaySe(BookSound::TurnPage);
    GetTab().Open();
    GetTab().ShowBox();
}

/** @brief 0x140505B90 (read): from the last tab to the first the page turns back, and the other way round. */
bool WhiteBookScreen::UpdateTurning(const MenuInput& Input)
{
    const bool HasFragments = GameProgress::GetInstance().HasFragment();
    const uint8_t Right = Input.GetRight() | Input.m_PadRightShoulder;
    const uint8_t Left = Input.GetLeft() | Input.m_PadLeftShoulder;

    if ((Right & BUTTON_PRESSED) != 0)
    {
        const Tab Next = FindNext(m_Tab, 1, HasFragments);
        TurnTo(Next, Next != Tab::Maps);

        return true;
    }

    if ((Left & BUTTON_PRESSED) != 0)
    {
        const bool IsFirst = m_Tab == Tab::Maps;
        TurnTo(FindNext(m_Tab, -1, HasFragments), IsFirst);

        return true;
    }

    for (size_t Index = 0; Input.IsClicked() && Index < kTabs; ++Index)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), "hit_%02zu", Index + 1);
        const CompositionNode* const pPlace = m_pTags->FindComposition(Name);
        const bool IsUnder = pPlace != nullptr && pPlace->Contains({ Input.m_MouseX * kCanvasSize.m_X, Input.m_MouseY * kCanvasSize.m_Y });
        const auto Pointed = static_cast<Tab>(Index);

        if (IsUnder && Pointed != m_Tab && (Pointed != Tab::Fragments || HasFragments))
        {
            TurnTo(Pointed, Pointed > m_Tab);
            return true;
        }
    }

    return false;
}

void WhiteBookScreen::Close(void)
{
    m_bCloses = true;
    m_Tools.PlaySe(BookSound::Close);
    m_Back->PlayMarker("close");
    m_pBase->PlayMarker("close", true);
    m_Pages[static_cast<size_t>(m_Tab)]->PlayMarker("close", true);
    m_Tools.HideBox();
    m_Help.Hide();
}

// ---- Two scenes -------------------------------------------------------------------------------------------------------------------

/** @brief The composition with everything on a page. */
CompositionNode* WhiteBookScreen::FindWords(size_t Page) const
{
    return m_Pages[Page]->FindComposition((std::string("menu_") + kTabNames[Page].m_Name).c_str());
}

/** @brief The same marker for a composition and all in it that have one, for the lists of a page go by themselves. */
static void PlayInAll(CompositionNode& Root, const char* Marker, bool Restarts)
{
    Root.PlayMarker(Marker, Restarts);

    for (const auto& pChild : Root.GetChildren())
    {
        if (auto* const pInner = dynamic_cast<CompositionNode*>(pChild.get()))
        {
            PlayInAll(*pInner, Marker, Restarts);
        }
    }
}

void WhiteBookScreen::BeginStory(void)
{
    m_Step = Step::Wait;
    m_StepSeconds = 0.0f;

    if (m_Purpose != Purpose::FadingIn)
    {
        return;
    }

    for (size_t Page = 0; Page < kTabs; ++Page)
    {
        m_Font.SetText(*m_pTags, kTabNames[Page].m_TextLayer, {});

        if (CompositionNode* const pWords = FindWords(Page))
        {
            PlayInAll(*pWords, "hide", false);
        }
    }

    m_Tools.HideBox();
}

/**
 * @brief The seven parts of 0x1404763E0 and of 0x1404B2140, of which the first, the second and the last were read; the others are taken to
 * be like them. In all of them words fade line by line, which the markers of a page do.
 *
 * Not built: the noise over the picture at the end (event_flash_performance), and that a list of several pages is gone through.
 */
void WhiteBookScreen::UpdateStory(float DeltaSeconds)
{
    static constexpr float kBeforeFading = 0.8f; // seconds
    static constexpr float kAfterTag = 0.1f;
    static constexpr float kAfterWords = 0.8f;

    const bool FadesOut = m_Purpose == Purpose::FadingOut;
    const auto Page = static_cast<size_t>(m_Tab);
    const std::string Name = kTabNames[Page].m_Name;
    CompositionNode* const pWords = FindWords(Page);
    TaskSound& Sounds = TaskSound::GetInstance();
    m_StepSeconds += DeltaSeconds;

    const auto Begin = [this](Step Next)
    {
        m_Step = Next;
        m_StepSeconds = 0.0f;
    };

    if (m_bCloses || pWords == nullptr || !m_pPaper->IsAtMarker("hide"))
    {
        return;
    }

    const auto BeginTag = [&]
    {
        m_pTags->PlayMarker((Name + (FadesOut ? "_delete" : "_restore")).c_str(), true);
        Sounds.PlaySe(FadesOut ? "se_core_sys_woosh" : "se_core_sys_woosh_2");
        Begin(Step::Tag);
    };

    const auto BeginWords = [&]
    {
        PlayInAll(*pWords, FadesOut ? "delete" : "restore", true);
        Sounds.PlaySe(FadesOut ? "se_core_sys_disap_cont" : "se_core_sys_disap_title_2");
        Begin(Step::Words);
    };

    switch (m_Step)
    {
    case Step::Wait:
        if (FadesOut && m_StepSeconds > kBeforeFading)
        {
            BeginWords();
        }
        else if (!FadesOut)
        {
            m_Tools.SetText(*m_pTags, kTabNames[Page].m_TextLayer, kTabNames[Page].m_Text);
            BeginTag();
        }

        break;

    case Step::Words:
        if (pWords->IsAtMarker(FadesOut ? "hide" : "show"))
        {
            Sounds.PlaySe(FadesOut ? "se_core_sys_disap_title" : "se_core_sys_disap_period");

            if (FadesOut)
            {
                BeginTag();
            }
            else
            {
                Begin(Step::Rest);
            }
        }

        break;

    case Step::Tag:
        // Of those that come back only the first one ends at the name alone (measured).
        if (m_pTags->IsAtMarker((Name + (FadesOut ? "_delete_show" : "_restore_show")).c_str()) ||
            (!FadesOut && m_pTags->IsAtMarker(Name.c_str())))
        {
            if (FadesOut)
            {
                m_Font.SetText(*m_pTags, kTabNames[Page].m_TextLayer, {});
                Begin(Step::Rest);
            }
            else
            {
                BeginWords();
            }
        }

        break;

    case Step::Rest:
        if (m_StepSeconds <= (FadesOut ? kAfterTag : kAfterWords))
        {
            break;
        }

        if (Page + 1 == kTabs)
        {
            Close();

            if (FadesOut)
            {
                Sounds.PlaySe("se_core_sys_dend_wsh");
            }

            break;
        }

        TurnTo(static_cast<Tab>(Page + 1), true);
        Begin(Step::Wait);

        if (CompositionNode* const pNext = FadesOut ? nullptr : FindWords(Page + 1))
        {
            PlayInAll(*pNext, "hide", false);
        }

        m_Tools.HideBox();
        break;
    }
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void WhiteBookScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    const MenuInput& Input = m_Input.GetMenuInput();

    if (m_Purpose != Purpose::Reading)
    {
        UpdateStory(Frame.m_DeltaSeconds);
    }
    else if (IsListening())
    {
        BookTab& Shown = GetTab();
        const bool HasInfo = MapInfoWindow::GetInstance().IsOpen();

        if (!HasInfo && (Input.IsMenuPressed() || (Shown.CanClose() && Input.IsCancelPressed())))
        {
            Close();
        }
        else if (HasInfo || !Shown.CanTurn() || !UpdateTurning(Input))
        {
            Shown.Update(HasInfo ? MenuInput() : Input, Frame.m_DeltaSeconds);
        }
    }

    if (GameMenus::GetInstance().IsRecordOpen())
    {
        m_Help.Hide(); // the paper has its own
    }
    else if (!m_bCloses && m_Purpose == Purpose::Reading)
    {
        m_Help.Show(GetTab().GetHelp());
    }

    m_Back->UpdateTree(Frame.m_DeltaSeconds);
    m_Root->UpdateTree(Frame.m_DeltaSeconds);
    m_Help.Update(Frame.m_DeltaSeconds);
}

void WhiteBookScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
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

    for (const CompositionNode* const pRoot :
         { m_Help.GetRoot(), static_cast<const CompositionNode*>(MapInfoWindow::GetInstance().GetRoot()) })
    {
        if (pRoot != nullptr)
        {
            m_Renderer.Add(*pRoot);
        }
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

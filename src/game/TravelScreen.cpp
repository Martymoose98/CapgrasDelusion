#include "game/TravelScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/AreaPicture.h"
#include "game/MenuParts.h"
#include "game/TaskSound.h"

using tp::tanda::CompositionNode;

static constexpr const char* kBookPackName = "ui/tanda/menu/white_book/white_book";
static constexpr const char* kBookFileName = "menu.tanda";
static constexpr const char* kBackPackName = "ui/tanda/common/back";

/** @brief The layers of a line for signs, of which each has at most one. */
static constexpr const char* kSignLayers[] = { "player_a_icon", "port_icon",    "post_icon",    "save_icon",    "target_icon",
                                               "well_icon",     "player_b_icon", "warp_icon",   "shop_icon_01", "shop_icon_02",
                                               "shop_icon_03",  "shop_icon_04",  "shop_icon_05", "shop_icon_06", "shop_icon_07",
                                               "shop_icon_08",  "arrow_black_up", "arrow_black_down" };

TravelScreen::TravelScreen(const InputManager& Input)
    : TandaScreen(Input), m_WindowWidget([](InfoWindowSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }),
      m_Window(m_WindowWidget)
{
}

void TravelScreen::SetPlaces(uint32_t Kind, const Place& Here, std::vector<Place> Others)
{
    m_Kind = Kind;
    m_Here = Here;
    m_Others = std::move(Others);
    m_Others.resize(std::min(m_Others.size(), kMostOthers));
    m_Chosen.reset();
}

std::optional<size_t> TravelScreen::FindSign(int32_t Number) noexcept
{
    // Harbours have the numbers from 100 on, two of them with two landing places; wells those from 200 on.
    static constexpr std::pair<int32_t, size_t> kSigns[] = { { 100, 0 }, { 101, 1 }, { 102, 2 }, { 103, 3 }, { 105, 3 }, { 104, 4 },
                                                             { 106, 4 }, { 200, 0 }, { 201, 1 }, { 202, 2 }, { 203, 3 } };
    const auto Found = std::ranges::find(kSigns, Number, &std::pair<int32_t, size_t>::first);

    return Found != std::end(kSigns) ? std::optional(Found->second) : std::nullopt;
}

std::vector<const char*> TravelScreen::GetPackNames(void) const
{
    return { kBookPackName,
             kBackPackName,
             AreaPicture::kIconPackName,
             menu_parts::kLinePackName,
             menu_parts::kArrowPackName,
             menu_parts::kTitleIconPackName,
             InfoWindowTexts::kPackName,
             WindowInfoWidget::kPackName,
             WindowInfoWidget::kSelectPackName,
             WindowInfoWidget::kMarkPackName };
}

bool TravelScreen::CreateList(void)
{
    static constexpr size_t kNameSize = 32;

    const char* const pSign = m_Kind == kWells ? "well_icon" : m_Kind == kHarbours ? "port_icon" : "save_icon";
    CompositionNode* const pList = m_pContent->FindComposition("map_spot_list_02");

    if (pList == nullptr)
    {
        return false;
    }

    pList->PlayMarker("show");

    for (size_t Index = 0; Index < m_Lines.size(); ++Index)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), "map_spot_txt_%02zu", Index + 1);
        CompositionNode* const pLine = pList->FindComposition(Name);

        if (pLine == nullptr)
        {
            return false;
        }

        for (const char* const pLayer : kSignLayers)
        {
            BookTools::SetShown(*pLine, pLayer, false);
        }

        if (Index >= kFirstOther)
        {
            menu_parts::Attach(*pLine, pSign, *m_Tools.m_pMapIcons, { AreaPicture::kIconPackName, "map_icon.tanda", pSign });
            BookTools::SetShown(*pLine, pSign, true);
        }

        pLine->PlayMarker("normal");
        m_Lines[Index] = { pLine, menu_parts::Attach(*pLine, "decision_line", *m_Tools.m_pLine, menu_parts::kMenuLine) };
    }

    // The page has room for more, which the book uses.
    for (size_t Index = m_Lines.size();; ++Index)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), "map_spot_txt_%02zu", Index + 1);

        if (pList->FindComposition(Name) == nullptr)
        {
            return true;
        }

        BookTools::SetShown(*pList, Name, false);
    }
}

bool TravelScreen::CreatePicture(void)
{
    static constexpr int32_t kChoosePlace = 1400100;

    AddRoot(kBackPackName, "back.tanda", "menu_back");
    m_pBook = AddRoot(kBookPackName, kBookFileName, "base");
    m_pPage = AddRoot(kBookPackName, kBookFileName, "map");
    m_pContent = m_pPage != nullptr ? m_pPage->FindComposition("menu_map") : nullptr;
    CompositionNode* const pMap = m_pContent != nullptr ? m_pContent->FindComposition("map_world") : nullptr;

    if (m_pBook == nullptr || pMap == nullptr || m_Tools.m_pMapIcons == nullptr || !CreateList() ||
        !m_Map.Create(*pMap, *m_Tools.m_pMapIcons, m_Font))
    {
        return false;
    }

    const tp::res::ResourcePack* const pWindowTexts = FindPack(InfoWindowTexts::kPackName);
    const tp::res::ResourcePack* const pWindow = FindPack(WindowInfoWidget::kPackName);
    const tp::res::ResourcePack* const pSelect = FindPack(WindowInfoWidget::kSelectPackName);

    if (pWindowTexts == nullptr || pWindow == nullptr || pSelect == nullptr || !m_WindowTexts.Load(*pWindowTexts, m_Font.m_Language))
    {
        return false;
    }

    WindowInfoWidget::Files Files;
    Files.m_pWindow = pWindow;
    Files.m_pSelect = pSelect;
    Files.m_pMark = m_Tools.m_pMark;
    Files.m_pFontTextures = m_Font.m_pTextures;
    Files.m_pFont = m_Font.m_pFont;
    m_WindowWidget.SetFiles(Files);

    // Below the map of the place, which nobody sees here, without the marks of the book's other pages.
    if (CompositionNode* const pTags = m_pBook->FindComposition("book_category"))
    {
        pTags->PlayMarker("off");
    }

    m_Tools.AttachTitleIcon(*m_pContent, "title_txt_icon");
    m_Tools.SetHeading(*m_pContent, "title_txt_02", m_Tools.GetText(kChoosePlace));
    m_pContent->FindComposition("map_spot_list_01")->SetVisible(false);
    m_pContent->PlayMarker("show"); // without one its time runs on to where the words go
    m_pBook->PlayMarker("down_open", true);
    m_pPage->PlayMarker("warp_open", true);

    m_Cursor = 0;
    m_bAsks = false;
    m_Map.Show();
    Show();
    m_Help.Show(book_help::kDialog);
    m_Tools.PlaySe(BookSound::Open);

    return true;
}

void TravelScreen::Release(void)
{
    m_Window.Reset();
    m_WindowWidget.HideWindow();
    m_pBook = nullptr;
    m_pPage = nullptr;
    m_pContent = nullptr;
    m_Lines = {};
    m_Map = {};
}

/** @brief 0x140500F80 with 2 (read): this place, an empty line, and the others with their sign. */
void TravelScreen::Show(void)
{
    for (size_t Index = 0; Index < m_Lines.size(); ++Index)
    {
        const Line& Shown = m_Lines[Index];
        const bool IsOther = Index >= kFirstOther && Index - kFirstOther < m_Others.size();
        Shown.m_pNode->SetVisible(Index == 0 || IsOther);
        m_Tools.SetText(*Shown.m_pNode, "txt", Index == 0 ? m_Here.m_NameText : IsOther ? m_Others[Index - kFirstOther].m_NameText : 0);

        if (Shown.m_pMark != nullptr)
        {
            Shown.m_pMark->PlayMarker(IsOther && Index - kFirstOther == m_Cursor ? "open" : "hide");
        }
    }

    const std::optional<size_t> Wanted = m_Cursor < m_Others.size() ? FindSign(m_Others[m_Cursor].m_Number) : std::nullopt;
    m_Map.MarkWarp(m_Kind == kWells, Wanted, FindSign(m_Here.m_Number));
}

int32_t TravelScreen::FindLineAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };

    for (size_t Index = 0; Index < m_Others.size(); ++Index)
    {
        if (m_Lines[Index + kFirstOther].m_pNode->Contains(Point))
        {
            return static_cast<int32_t>(Index);
        }
    }

    return -1;
}

void TravelScreen::Ask(void)
{
    static constexpr uint32_t kTravelTo = 2257;

    const int32_t Name[] = { m_Others[m_Cursor].m_NameText };
    m_bAsks = true;
    m_Window.Open(m_WindowTexts.Find(kTravelTo, Name).value_or(InfoWindowText()));
    m_Tools.PlaySe(BookSound::Choose);
}

void TravelScreen::UpdateMenu(const MenuInput& Input, float DeltaSeconds)
{
    const bool WasOpen = m_Window.IsOpen();
    m_Window.Update(Input, DeltaSeconds);

    if (IsClosing() || WasOpen)
    {
        return;
    }

    const bool IsYes = std::exchange(m_bAsks, false) && m_Window.GetChoice() == 0;

    if (IsYes)
    {
        m_Chosen = m_Others[m_Cursor].m_Number;
    }

    if (IsYes || Input.IsCancelPressed() || m_Others.empty())
    {
        if (!IsYes)
        {
            m_Tools.PlaySe(BookSound::Back);
        }

        Close();
        m_pBook->PlayMarker("down_close", true);
        m_pPage->PlayMarker("warp_close", true);

        return;
    }

    const auto Count = static_cast<int32_t>(m_Others.size());
    const int32_t Step = m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds);
    const int32_t Pointed = Input.m_bHasMouseMoved || Input.IsClicked() ? FindLineAt(Input.m_MouseX, Input.m_MouseY) : -1;
    const auto Now = static_cast<int32_t>(m_Cursor);
    const int32_t Wanted = Step != 0 ? (Now + Step + Count) % Count : Pointed >= 0 ? Pointed : Now;

    if (Wanted != Now)
    {
        m_Cursor = static_cast<size_t>(Wanted);
        m_Tools.PlaySe(BookSound::Step);
        Show();
    }

    if (Input.IsDecidePressed() || (Input.IsClicked() && Pointed == Wanted))
    {
        Ask();
    }
}

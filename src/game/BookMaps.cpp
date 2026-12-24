#include <algorithm>
#include <cstdio>

#include "capgras/Log.h"
#include "game/BookTabs.h"
#include "game/Destinations.h"
#include "game/FlagPoints.h"
#include "game/GameProgress.h"
#include "game/MenuParts.h"
#include "game/WorldMap.h"

/**
 * @file
 * @brief The book's tab for maps: the place where the player is, and below it the world; and its last page, with the fragments.
 */

using tp::tanda::CompositionNode;

/** @brief The texts beside the signs. 0x140500F80 (read). */
enum MapText : int32_t
{
    MapText_Player = 6400000,
    MapText_Port = 6400200,
    MapText_Well = 6400400,
    MapText_SavePoint = 6400500,
    MapText_Goal = 6400600,
    MapText_LocalMap = 6410000,
    MapText_WorldMap = 6410100,
    MapText_NoMap = 6415000,
    MapText_Nothing = 30031900,
};

/** @brief A sign in the list: the layer for it, and the composition among the maps' pictures that goes there. */
struct SpotSign
{
    int32_t m_Sign;
    const char* m_Layer;
    const char* m_Composition;
};

static constexpr SpotSign kSpotSigns[] = {
    { MapSign_Player, "player_a_icon", "player_a_icon" }, { MapSign_Port, "port_icon", "port_icon" },
    { MapSign_Client, "post_icon", "post_icon" },         { MapSign_SavePoint, "save_icon", "save_icon" },
    { MapSign_Goal, "target_icon", "target_icon" },       { MapSign_Well, "well_icon", "well_icon" },
};

/** @brief Layers for signs that nothing here uses yet. */
static constexpr const char* kUnusedSigns[] = { "player_b_icon", "warp_icon",    "shop_icon_01", "shop_icon_02", "shop_icon_03",
                                                "shop_icon_04",  "shop_icon_05", "shop_icon_06", "shop_icon_07", "shop_icon_08" };

bool BookMaps::CreateList(const char* Layer, SpotList& New) const
{
    static constexpr size_t kNameSize = 32;

    const BookTools& Tools = GetTools();
    CompositionNode* const pList = m_pContent->FindComposition(Layer);

    if (pList == nullptr)
    {
        return false;
    }

    pList->PlayMarker("show");

    for (size_t Index = 0; Index < kSpots; ++Index)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), "map_spot_txt_%02zu", Index + 1);
        CompositionNode* const pRow = pList->FindComposition(Name);
        New.m_Rows[Index] = pRow;

        if (pRow == nullptr)
        {
            return false;
        }

        pRow->PlayMarker("normal");
        New.m_Lines[Index] = menu_parts::Attach(*pRow, "decision_line", *Tools.m_pLine, menu_parts::kMenuLine);
        menu_parts::Attach(*pRow, "arrow_black_up", *Tools.m_pArrow, menu_parts::kBlackArrowUp);
        menu_parts::Attach(*pRow, "arrow_black_down", *Tools.m_pArrow, menu_parts::kBlackArrowDown);

        for (const SpotSign& One : kSpotSigns)
        {
            if (CompositionNode* const pIcon = menu_parts::Attach(*pRow, One.m_Layer, *Tools.m_pMapIcons,
                                                                  { AreaPicture::kIconPackName, "map_icon.tanda", One.m_Composition }))
            {
                pIcon->PlayMarker("show");
            }
        }

        for (const char* const pUnused : kUnusedSigns)
        {
            BookTools::SetShown(*pRow, pUnused, false);
        }
    }

    return true;
}

bool BookMaps::Create(void)
{
    const BookTools& Tools = GetTools();
    m_pContent = FindContent("menu_map");
    CompositionNode* const pWorld = m_pContent != nullptr ? m_pContent->FindComposition("map_world") : nullptr;
    CompositionNode* const pPlace = m_pContent != nullptr ? m_pContent->FindComposition("map_current") : nullptr;

    if (pWorld == nullptr || pPlace == nullptr || !CreateList("map_spot_list_01", m_Local) || !CreateList("map_spot_list_02", m_World) ||
        !m_WorldMap.Create(*pWorld, *Tools.m_pMapIcons, *Tools.m_pFont))
    {
        return false;
    }

    Tools.AttachTitleIcon(*m_pContent, "title_txt_icon");
    Tools.SetHeading(*m_pContent, "title_txt_01", Tools.GetText(MapText_LocalMap));
    Tools.SetHeading(*m_pContent, "title_txt_02", Tools.GetText(MapText_WorldMap));

    // Without the thing that is the map there is only a line that says so.
    const AreaMap* const pMap = AreaMap::GetInBook(Tools.m_PlaceNumber);
    m_bHasPicture = pMap != nullptr && Tools.m_pPlace != nullptr &&
                    m_Picture.Create(*pMap, *pPlace, *Tools.m_pPlace, *Tools.m_pMapIcons, *Tools.m_pFont);
    Tools.SetText(*m_pContent, "nomap_txt", m_bHasPicture ? std::string() : Tools.GetText(MapText_NoMap));

    return true;
}

void BookMaps::Open(void)
{
    const BookTools& Tools = GetTools();
    const bool HasGoal = Destinations::GetInstance().Find(Destinations::kStory).has_value();
    m_Local.m_Spots.clear();
    m_World.m_Spots = { { MapSign_Up, Tools.GetText(MapText_LocalMap) } };

    if (m_bHasPicture)
    {
        m_Local.m_Spots.push_back({ MapSign_Player, Tools.GetText(MapText_Player) });

        if (FlagPoints::GetInstance().HasSavePointHere())
        {
            m_Local.m_Spots.push_back({ MapSign_SavePoint, Tools.GetText(MapText_SavePoint) });
        }

        if (HasGoal)
        {
            m_Local.m_Spots.push_back({ MapSign_Goal, Tools.GetText(MapText_Goal) });
        }
    }

    if (WorldMap::FindPlayer())
    {
        m_World.m_Spots.push_back({ MapSign_Player, Tools.GetText(MapText_Player) });
    }

    if (WorldMap::KnowsPorts())
    {
        m_World.m_Spots.push_back({ MapSign_Port, Tools.GetText(MapText_Port) });
    }

    if (WorldMap::KnowsWells())
    {
        m_World.m_Spots.push_back({ MapSign_Well, Tools.GetText(MapText_Well) });
    }

    m_World.m_Spots.push_back({ MapSign_SavePoint, Tools.GetText(MapText_SavePoint) });
    m_Local.m_Cursor = kSpots - 1; // the way to the other map has the last line for itself, and the mark begins there (read)
    m_World.m_Cursor = 0;
    capgras::NotBuilt(0x1404FBB60, "shops, harbours and who gives a quest beside the maps of the book");
    ShowList(m_Local);
    ShowList(m_World);
    m_WorldMap.Show();
}

/** @brief 0x14052BFF0 and 0x14052BEB0 (read at their callers). */
void BookMaps::ShowList(const SpotList& Shown) const
{
    const BookTools& Tools = GetTools();
    const bool IsLocal = &Shown == &m_Local;

    for (size_t Index = 0; Index < kSpots; ++Index)
    {
        const bool IsWay = IsLocal && Index == kSpots - 1;
        const bool IsNothing = IsLocal && Index == 0 && Shown.m_Spots.empty();
        const Spot* const pSpot = Index < Shown.m_Spots.size() ? &Shown.m_Spots[Index] : nullptr;
        const int32_t Sign = pSpot != nullptr ? pSpot->m_Sign : IsWay ? MapSign_Down : -1;
        CompositionNode& Row = *Shown.m_Rows[Index];
        Row.SetVisible(pSpot != nullptr || IsWay || IsNothing);
        Tools.SetText(Row, "txt",
                      pSpot != nullptr ? pSpot->m_Name
                      : IsWay          ? Tools.GetText(MapText_WorldMap)
                      : IsNothing      ? Tools.GetText(MapText_Nothing)
                                       : std::string());
        Tools.SetGrey(Row, "txt", IsNothing);
        BookTools::SetShown(Row, "arrow_black_up", Sign == MapSign_Up);
        BookTools::SetShown(Row, "arrow_black_down", Sign == MapSign_Down);

        for (const SpotSign& One : kSpotSigns)
        {
            BookTools::SetShown(Row, One.m_Layer, One.m_Sign == Sign);
        }

        if (Shown.m_Lines[Index] != nullptr)
        {
            Shown.m_Lines[Index]->PlayMarker(static_cast<int32_t>(Index) == Shown.m_Cursor ? "open" : "hide");
        }
    }
}

int32_t BookMaps::FindSpotAt(const SpotList& Shown, float X, float Y) const
{
    static constexpr float kWidth = 1920.0f;
    static constexpr float kHeight = 1080.0f;

    for (size_t Index = 0; Index < kSpots; ++Index)
    {
        if (Shown.m_Rows[Index]->IsDrawn() && Shown.m_Rows[Index]->Contains({ X * kWidth, Y * kHeight }))
        {
            return static_cast<int32_t>(Index);
        }
    }

    return -1;
}

/** @brief Over the lines that are there, and from one end to the other. */
bool BookMaps::Move(SpotList& Shown, const MenuInput& Input, float DeltaSeconds)
{
    const auto Count = static_cast<int32_t>(kSpots);
    const auto IsThere = [this, &Shown](int32_t Index)
    { return Index < static_cast<int32_t>(Shown.m_Spots.size()) || (&Shown == &m_Local && Index == static_cast<int32_t>(kSpots) - 1); };

    const int32_t Step = Shown.m_Steps.FindStep(Input.GetUp(), Input.GetDown(), DeltaSeconds);
    int32_t Wanted = Shown.m_Cursor;

    if (Step != 0)
    {
        do
        {
            Wanted = (Wanted + Step + Count) % Count;
        } while (!IsThere(Wanted));
    }
    else if (Input.m_bHasMouseMoved)
    {
        const int32_t Pointed = FindSpotAt(Shown, Input.m_MouseX, Input.m_MouseY);
        Wanted = Pointed >= 0 && IsThere(Pointed) ? Pointed : Wanted;
    }

    if (Wanted == Shown.m_Cursor)
    {
        return false;
    }

    Shown.m_Cursor = Wanted;
    GetTools().PlaySe(BookSound::Step);
    ShowList(Shown);

    return true;
}

void BookMaps::Update(const MenuInput& Input, float DeltaSeconds)
{
    if (const AreaMap* const pMap = m_bHasPicture ? AreaMap::GetInBook(GetTools().m_PlaceNumber) : nullptr)
    {
        m_Picture.Update(*pMap, GetTools().m_PlaceNumber, nullptr);
    }

    SpotList& Shown = IsDown() ? m_World : m_Local;
    const int32_t WayRow = IsDown() ? 0 : static_cast<int32_t>(kSpots) - 1;
    const bool WasOnWay = Shown.m_Cursor == WayRow;

    // Beyond the line that leads to the other map there is that map (0x1405090C0, read).
    const uint8_t Beyond = IsDown() ? Input.GetUp() : Input.GetDown();
    const bool GoesOn = WasOnWay && (Beyond & BUTTON_PRESSED) != 0;
    const bool IsClicked = Input.IsClicked() && FindSpotAt(Shown, Input.m_MouseX, Input.m_MouseY) == WayRow;
    const bool IsDecided = WasOnWay && (Input.IsDecidePressed() || IsClicked);
    const bool IsBack = IsDown() && Input.IsCancelPressed();

    if (GoesOn || IsDecided || IsBack)
    {
        GetTools().PlaySe(IsBack ? BookSound::Back : BookSound::Choose);
        Glide(!IsDown());
        m_Local.m_Cursor = static_cast<int32_t>(kSpots) - 1;
        m_World.m_Cursor = 0;
        ShowList(m_Local);
        ShowList(m_World);

        return;
    }

    if (Move(Shown, Input, DeltaSeconds) && IsDown())
    {
        m_WorldMap.Choose(m_World.m_Cursor < static_cast<int32_t>(m_World.m_Spots.size())
                              ? m_World.m_Spots[static_cast<size_t>(m_World.m_Cursor)].m_Sign
                              : -1);
    }
}

std::span<const ButtonHelp::Entry> BookMaps::GetHelp(void) const
{
    const bool IsOnWay = IsDown() ? m_World.m_Cursor == 0 : m_Local.m_Cursor == static_cast<int32_t>(kSpots) - 1;

    if (IsDown())
    {
        return IsOnWay ? std::span<const ButtonHelp::Entry>(book_help::kDialog) : std::span<const ButtonHelp::Entry>(book_help::kScroll);
    }

    static constexpr ButtonHelp::Entry kWithoutConfirm[] = { book_help::kTurn, book_help::kSelect, book_help::kBack };

    return IsOnWay ? std::span<const ButtonHelp::Entry>(book_help::kList) : std::span<const ButtonHelp::Entry>(kWithoutConfirm);
}

// ---- The last page ---------------------------------------------------------------------------------------------------------------

/** @brief A piece in the file: its three layers and the marker with which it comes. 0x14051C760 (read), but for the order of the markers. */
static constexpr const char* kFragmentLetters[] = { "a", "b", "c", "d", "e" };

static_assert(std::size(kFragmentLetters) == GameSaveData::kFragmentCount);

bool BookFragments::Create(void)
{
    m_pContent = FindContent("menu_key");

    return m_pContent != nullptr;
}

void BookFragments::ShowFragment(size_t Which, bool IsShown) const
{
    static constexpr const char* kLayers[] = { "skbn_%s", "skbn_%s_fade", "skbn_%s_sh" };
    static constexpr size_t kNameSize = 32;

    for (const char* const pLayer : kLayers)
    {
        char Name[kNameSize];
        snprintf(Name, sizeof(Name), pLayer, kFragmentLetters[Which]);
        BookTools::SetShown(*m_pContent, Name, IsShown);
    }
}

/** @brief 0x140532700 (read): what the page has shown already is there at once. */
void BookFragments::Open(void)
{
    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    m_Next = 0;

    for (size_t Which = 0; Which < GameSaveData::kFragmentCount; ++Which)
    {
        const bool IsNew = ((Data.m_NewFragments >> Which) & 1) != 0;
        ShowFragment(Which, Data.m_Fragments[Which] >= 0 && !IsNew);
    }

    m_pContent->PlayMarker("show");
}

/** @brief One new piece after the other, in the order in which they lie. */
void BookFragments::Update(const MenuInput&, float)
{
    static constexpr auto kCount = static_cast<int32_t>(GameSaveData::kFragmentCount);

    GameSaveData& Data = GameProgress::GetInstance().GetData();

    if (!m_pContent->IsAtMarker("show") || m_Next >= kCount)
    {
        return;
    }

    for (; m_Next < kCount; ++m_Next)
    {
        const auto Found = std::ranges::find(Data.m_Fragments, m_Next);
        const auto Which = static_cast<size_t>(Found - std::begin(Data.m_Fragments));

        if (Found == std::end(Data.m_Fragments) || ((Data.m_NewFragments >> Which) & 1) == 0)
        {
            continue;
        }

        static constexpr size_t kNameSize = 32;

        char Marker[kNameSize];
        snprintf(Marker, sizeof(Marker), "firstopen_%s", kFragmentLetters[Which]);
        ShowFragment(Which, true);
        m_pContent->PlayMarker(Marker, true);
        Data.m_NewFragments = static_cast<uint8_t>(Data.m_NewFragments & ~(1u << Which));
        GetTools().PlaySe(BookSound::Fragment);
        ++m_Next;

        return;
    }
}

// ---- All of them -----------------------------------------------------------------------------------------------------------------

std::array<std::unique_ptr<BookTab>, kBookTabs> MakeBookTabs(void)
{
    return { std::make_unique<BookMaps>(),     std::make_unique<BookThings>(), std::make_unique<BookQuests>(),
             std::make_unique<BookWeapons>(),  std::make_unique<BookWords>(),  std::make_unique<BookNotes>(),
             std::make_unique<BookFragments>() };
}

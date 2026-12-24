#include "game/WorldMap.h"

#include <cstdio>
#include <numbers>
#include <string>

#include "game/AreaMaps.h"
#include "game/GameProgress.h"
#include "game/MiniMap.h"
#include "game/TextDataMan.h"
#include "game/TextTags.h"

using tp::tanda::CompositionNode;
using tp::tanda::Vector2;

static constexpr const char* kIconFile = "map_icon.tanda";

/** @brief A part of the world: its short name in the file, the text, and the two flags with which the player knows it. 0x140C15700. */
struct WorldArea
{
    const char* m_ShortName;
    int32_t m_NameText;
    int32_t m_Flags[2];
};

static constexpr WorldArea kAreaTable[] = {
    { "cevi", 6420000, { 71, 72 } },   { "stfi", 30031100, { 75, 76 } }, { "clvi", 6422600, { 79, 80 } },
    { "soma", 6422000, { 104, 105 } }, { "deto", 6420300, { 87, 88 } },  { "dete", 30033200, { 89, 90 } },
    { "seto", 6421200, { 81, 82 } },   { "mofi", 1403200, { 98, 99 } },  { "fofi", 6422700, { 93, 94 } },
};

static constexpr int32_t kPortsFlag = 685;
static constexpr int32_t kWellsFlag = 397;
static constexpr int32_t kFirstWellFlag = 398; // one for each

static bool IsOn(int32_t Flag) { return GameProgress::GetInstance().IsFlagOn(GameProgress::Set::Game, Flag); }

bool WorldMap::KnowsPorts(void) { return IsOn(kPortsFlag); }
bool WorldMap::KnowsWells(void) { return IsOn(kWellsFlag); }

CompositionNode* WorldMap::Attach(const char* Layer, const char* Composition) const
{
    CompositionNode* const pPlace = m_pMap->FindComposition(Layer);
    std::unique_ptr<CompositionNode> New = pPlace != nullptr ? CompositionNode::Create(*m_pIcons, kIconFile, Composition) : nullptr;

    if (New)
    {
        New->PlayMarker("show");
        pPlace->Attach(std::move(New));
    }

    return pPlace;
}

bool WorldMap::Create(CompositionNode& Map, const tp::res::ResourcePack& Icons, const UiFont& Font)
{
    static_assert(std::size(kAreaTable) == kAreas);
    static constexpr size_t kNameSize = 32;

    m_pMap = &Map;
    m_pIcons = &Icons;

    for (size_t Index = 0; Index < kAreas; ++Index)
    {
        const std::string Short = kAreaTable[Index].m_ShortName;
        const std::string Layer = "spot_txt_" + Short;
        CompositionNode* const pPlace = Map.FindComposition(Layer.c_str());
        std::unique_ptr<CompositionNode> Name = pPlace != nullptr ? CompositionNode::Create(Icons, kIconFile, "spot_txt") : nullptr;

        if (Name)
        {
            Font.SetText(*Name, "txt", ExpandTextTags(CTextDataMan::GetInstance().Get(kAreaTable[Index].m_NameText)));
            Name->PlayMarker("show");
            pPlace->Attach(std::move(Name));
        }

        m_SavePoints[Index] = Attach(("save_icon_" + Short).c_str(), "save_icon");
    }

    const auto AttachMany = [this](auto& Places, const char* Prefix, const char* Composition)
    {
        for (size_t Index = 0; Index < Places.size(); ++Index)
        {
            char Name[kNameSize];
            snprintf(Name, sizeof(Name), "%s_%02zu", Prefix, Index + 1);
            Places[Index] = Attach(Name, Composition);
        }
    };

    AttachMany(m_Ports, "port_icon", "port_icon");
    AttachMany(m_Wells, "well_icon", "well_icon");
    AttachMany(m_PortArrows, "warp_icon_port", "warp_icon");
    AttachMany(m_WellArrows, "warp_icon_well", "warp_icon");
    AttachMany(m_PortFigures, "player_b_icon_port", "player_b_icon");
    AttachMany(m_WellFigures, "player_b_icon_well", "player_b_icon");
    m_pPlayer = Attach("player_a_icon", "player_a_icon");
    m_pGoal = Attach("target_icon", "target_icon");
    Attach("post_icon", "post_icon");

    return m_pPlayer != nullptr;
}

std::optional<Vector2> WorldMap::FindPlayer(void)
{
    // In these four places the player is nowhere on this map.
    static constexpr int32_t kFirstWithout = 31;
    static constexpr int32_t kLastWithout = 34;

    const int32_t Number = MiniMap::GetInstance().GetMap();
    const AreaMap* const pMap = AreaMap::Get(Number);

    if (pMap == nullptr || (Number >= kFirstWithout && Number <= kLastWithout) || pMap->m_InWorld.m_X < 0.0f || pMap->m_InWorld.m_Y < 0.0f)
    {
        return std::nullopt;
    }

    return pMap->m_InWorld;
}

static void SetVisible(CompositionNode* pNode, bool IsVisible)
{
    if (pNode != nullptr)
    {
        pNode->SetVisible(IsVisible);
    }
}

void WorldMap::Show(void)
{
    if (m_pMap == nullptr)
    {
        return;
    }

    for (size_t Index = 0; Index < kAreas; ++Index)
    {
        const WorldArea& Area = kAreaTable[Index];
        const bool IsKnown = IsOn(Area.m_Flags[0]) || IsOn(Area.m_Flags[1]);
        SetVisible(m_pMap->FindComposition((std::string("spot_txt_") + Area.m_ShortName).c_str()), IsKnown);
        SetVisible(m_SavePoints[Index], IsKnown);
    }

    for (CompositionNode* const pPort : m_Ports)
    {
        SetVisible(pPort, KnowsPorts());
    }

    for (size_t Index = 0; Index < kWells; ++Index)
    {
        SetVisible(m_Wells[Index], KnowsWells() && IsOn(kFirstWellFlag + static_cast<int32_t>(Index)));
    }

    MarkWarp(false, std::nullopt, std::nullopt);
    SetVisible(m_pGoal, false);
    SetVisible(m_pMap->FindComposition("post_icon"), false);

    const std::optional<Vector2> Player = FindPlayer();
    m_pPlayer->SetVisible(Player.has_value());

    if (Player)
    {
        Put(*m_pPlayer, *Player);
    }
}

/** @brief Signs begin in the middle. */
void WorldMap::Put(CompositionNode& Sign, const Vector2& Place) const
{
    Sign.SetOffset({ Place.m_X - m_pMap->GetSize().m_X / 2.0f, Place.m_Y - m_pMap->GetSize().m_Y / 2.0f });
}

void WorldMap::ShowClient(const Vector2& Place)
{
    if (CompositionNode* const pClient = m_pMap != nullptr ? m_pMap->FindComposition("post_icon") : nullptr)
    {
        pClient->SetVisible(true);
        Put(*pClient, Place);
    }
}

void WorldMap::ShowGoal(const Vector2& Place)
{
    SetVisible(m_pGoal, true);

    if (m_pGoal != nullptr)
    {
        Put(*m_pGoal, Place);
    }
}

void WorldMap::MarkWarp(bool IsWell, std::optional<size_t> Wanted, std::optional<size_t> Here)
{
    const auto Mark = [](auto& Nodes, bool IsKind, const std::optional<size_t>& Which)
    {
        for (size_t Index = 0; Index < Nodes.size(); ++Index)
        {
            SetVisible(Nodes[Index], IsKind && Which == Index);
        }
    };

    Mark(m_PortArrows, !IsWell, Wanted);
    Mark(m_WellArrows, IsWell, Wanted);
    Mark(m_PortFigures, !IsWell, Here);
    Mark(m_WellFigures, IsWell, Here);
}

/** @brief 0x1404F9590 (read): the signs of the kind that is marked in the list get a ring. */
void WorldMap::Choose(int32_t Sign)
{
    const auto Mark = [](CompositionNode* pPlace, const char* Choice, bool IsChosen)
    {
        if (pPlace == nullptr || pPlace->GetChildren().empty())
        {
            return;
        }

        if (auto* const pIcon = dynamic_cast<CompositionNode*>(pPlace->GetChildren().front().get()))
        {
            pIcon->PlayMarker(IsChosen ? "choice" : "show");

            if (CompositionNode* const pRing = pIcon->FindComposition(Choice))
            {
                pRing->SetVisible(IsChosen);
            }
        }
    };

    Mark(m_pPlayer, "player_a_choice", Sign == MapSign_Player);
    Mark(m_pGoal, "target_choice", Sign == MapSign_Goal);
    Mark(m_pMap != nullptr ? m_pMap->FindComposition("post_icon") : nullptr, "post_choice", Sign == MapSign_Client);

    for (CompositionNode* const pPlace : m_SavePoints)
    {
        Mark(pPlace, "save_choice", Sign == MapSign_SavePoint);
    }

    for (CompositionNode* const pPlace : m_Ports)
    {
        Mark(pPlace, "port_choice", Sign == MapSign_Port);
    }

    for (CompositionNode* const pPlace : m_Wells)
    {
        Mark(pPlace, "well_choice", Sign == MapSign_Well);
    }
}

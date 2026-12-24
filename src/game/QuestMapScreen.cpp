#include "game/QuestMapScreen.h"

#include "capgras/Log.h"
#include "game/MapSigns.h"
#include "game/LargeMapScreen.h"
#include "game/MenuParts.h"
#include "game/MiniMap.h"
#include "game/WhiteBookScreen.h"

using tp::tanda::CompositionNode;

static constexpr const char* kFileName = "show_menu_pic.tanda";
static constexpr const char* kBackPackName = "ui/tanda/common/back";

uint32_t QuestMapScreen::GetPlaceHash(void) const
{
    const AreaMap* const pMap = AreaMap::GetInBook(m_Client.m_Map);

    return pMap != nullptr ? pMap->m_PictureHash : 0;
}

std::vector<const char*> QuestMapScreen::GetPackNames(void) const
{
    return { kPackName, kBackPackName, AreaPicture::kIconPackName, WhiteBookScreen::kPackName, LargeMapScreen::kPackName };
}

bool QuestMapScreen::CreatePicture(void)
{
    const AreaMap* const pMap = AreaMap::GetInBook(m_Client.m_Map);
    AddRoot(kBackPackName, "back.tanda", "menu_back");
    m_pWorld = AddRoot(kPackName, kFileName, "show_map_world");
    m_pPlace = AddRoot(kPackName, kFileName, "show_map_menu");

    // Two parts come out of other menus' files, as the widgets' parameters say (measured).
    static constexpr menu_parts::Part kWorldMap = { WhiteBookScreen::kPackName, "menu.tanda", "map_world" };
    static constexpr menu_parts::Part kAreaName = { LargeMapScreen::kPackName, "current_map.tanda", "area_name" };

    const tp::res::ResourcePack* const pBookPack = FindPack(WhiteBookScreen::kPackName);
    const tp::res::ResourcePack* const pMapPack = FindPack(LargeMapScreen::kPackName);
    CompositionNode* const pWorld =
        m_pWorld != nullptr && pBookPack != nullptr ? menu_parts::Attach(*m_pWorld, "map_world", *pBookPack, kWorldMap) : nullptr;
    CompositionNode* const pPlace = m_pPlace != nullptr ? m_pPlace->FindComposition("menu_map") : nullptr;

    if (pWorld == nullptr || pPlace == nullptr || pMap == nullptr || m_Tools.m_pMapIcons == nullptr || m_Tools.m_pPlace == nullptr ||
        !m_World.Create(*pWorld, *m_Tools.m_pMapIcons, m_Font) ||
        !m_Picture.Create(*pMap, m_Client.m_Map, AreaPicture::Use::Book, *pPlace, *m_Tools.m_pPlace, *m_Tools.m_pMapIcons, m_Font))
    {
        return false;
    }

    if (CompositionNode* const pName = pMapPack != nullptr ? menu_parts::Attach(*m_pPlace, "area_name", *pMapPack, kAreaName) : nullptr)
    {
        m_Tools.SetText(*pName, "erea_txt", pMap->m_NameText); // spelled so in the file
    }

    m_Picture.ShowOnlyClient(map_signs::GetPlaceOnPicture(m_Client.m_OnMap));
    m_World.Show();
    m_World.ShowClient(map_signs::GetPlaceOnPicture(m_Client.m_InWorld));
    m_pWorld->PlayMarker("hide");
    m_bShowsWorld = false;
    m_Tools.PlaySe(BookSound::TurnPage);

    return true;
}

void QuestMapScreen::Release(void)
{
    m_pPlace = nullptr;
    m_pWorld = nullptr;
    m_Picture.Clear();
    m_World = {};
}

/** @brief Every button goes on: to the world, and from there back to the game. 0x14044E960 (read). */
void QuestMapScreen::UpdateMenu(const MenuInput& Input, float)
{
    if (IsClosing() || !(Input.IsDecidePressed() || Input.IsCancelPressed() || Input.IsClicked()))
    {
        return;
    }

    m_Tools.PlaySe(BookSound::TurnPage);

    if (m_bShowsWorld)
    {
        Close();
        return;
    }

    m_pPlace->PlayMarker("close", true);
    m_pWorld->PlayMarker("open", true);
    m_bShowsWorld = true;
}

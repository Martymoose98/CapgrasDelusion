#pragma once

#include <cstdint>
#include <vector>

#include "game/AreaPicture.h"
#include "game/TandaScreen.h"
#include "game/WorldMap.h"

/**
 * @brief Menu number 11: where to find the one who has a quest to give. First the map of the place with the client's sign, then that of the
 * world. DebolMapRootSequence in retail (vtable 0x140BC1CC0): 0x14044E120, 0x14044E510 and 0x14044E960 (read).
 */
class QuestMapScreen final : public TandaScreen
{
public:
    static constexpr const char* kPackName = "ui/tanda/event/event_show_menu_pic";

    /** @brief What a quest's record says about its client. */
    struct Client
    {
        int32_t m_Map = AreaMap::kNone; // which place, by AreaMap's numbers
        int32_t m_OnMap[2] = {};        // from the corner, in the points of the older game's smaller picture
        int32_t m_InWorld[2] = {};      // the same on the map of the world
    };

    using TandaScreen::TandaScreen;

    /** @brief To be set before it is shown. */
    void SetClient(const Client& Wanted) noexcept { m_Client = Wanted; }

protected:
    std::vector<const char*> GetPackNames(void) const override;
    bool CreatePicture(void) override;
    void UpdateMenu(const MenuInput& Input, float DeltaSeconds) override;
    void Release(void) override;
    uint32_t GetPlaceHash(void) const override;

private:
    Client m_Client;
    tp::tanda::CompositionNode* m_pPlace = nullptr; // the page with the map of the place, and that with the world
    tp::tanda::CompositionNode* m_pWorld = nullptr;
    AreaPicture m_Picture;
    WorldMap m_World;
    bool m_bShowsWorld = false; // +0x3E0 is 0
};

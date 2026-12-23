#pragma once

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "game/AreaMaps.h"
#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The picture of a place with its names, its ways out and the signs for who is where: the small map moves it under a frame, the
 * large one shows it whole. Both functions do the same in retail (0x140458B40 and 0x14046D939, read). Not built: who has a quest to give
 * (sign 16, 0x1403BA0E0), signs of shops, animals, wells and warps.
 */
class AreaPicture
{
public:
    static constexpr const char* kIconPackName = "ui/tanda/common/map_icon";

    /**
     * @brief Puts the picture into its place, which owns it from then on. The PACKs and the font must outlive it.
     * @return false when the file has none
     */
    bool Create(const AreaMap& Map, tp::tanda::CompositionNode& Place, const tp::res::ResourcePack& Picture,
                const tp::res::ResourcePack& Icons, const UiFont& Font);

    /** @brief To be called when the place goes. */
    void Clear(void) noexcept;

    /** @param pFrame of so much of it the player is the middle; null to show it whole */
    void Update(const AreaMap& Map, int32_t Number, const tp::tanda::Vector2* pFrame);

    /** @brief How far on the picture it is from the player to where the story goes on, if a script has said that; sign 13. */
    std::optional<tp::tanda::Vector2> GetWayToGoal(const AreaMap& Map) const noexcept;

private:
    /** @brief Whose signs there can be many of. */
    enum class Sign : size_t
    {
        Person,   // retail's 16: who speaks when the player comes near
        Talker,   // 17: who has something to say from afar
        Enemy,    // 18
        Friend,   // 20
        Count,
    };

    struct Signs
    {
        tp::tanda::CompositionNode* m_pPlace = nullptr;
        std::vector<tp::tanda::CompositionNode*> m_Nodes;
        size_t m_Used = 0;
    };

    void WriteNames(const char* LayerPrefix, const char* Composition, const AreaMap::Names& Texts);
    void ShowSigns(const AreaMap& Map, const tp::tanda::Vector2& Centre, const tp::tanda::Vector2* pFrame);
    tp::tanda::CompositionNode* AddSign(Sign Kind, const tp::tanda::Vector2& Place);

    const tp::res::ResourcePack* m_pIcons = nullptr;
    const UiFont* m_pFont = nullptr;
    tp::tanda::CompositionNode* m_pMap = nullptr;    // the picture with all that is on it
    tp::tanda::CompositionNode* m_pPlayer = nullptr;  // the player's sign
    tp::tanda::CompositionNode* m_pGoal = nullptr;    // where the story goes on; the small map has its own, outside of the picture
    tp::tanda::Vector2 m_Size;                        // of the picture
    std::vector<tp::tanda::NodeBase*> m_Pictures;     // one, or one for each floor
    std::array<Signs, static_cast<size_t>(Sign::Count)> m_Signs;
};

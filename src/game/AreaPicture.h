#pragma once

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "game/AreaMaps.h"
#include "game/MapSigns.h"
#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

class CActorHumanNpc;

/**
 * @brief The picture of a place with its names, its ways out and the signs for who is where: the small map moves it under a frame, the
 * large one and the book show it whole. Only the small map knows who can be spoken to and where enemies are (0x140458B40); the large one
 * (0x14046D900) and the book (0x140500F80) have the player, the goal and what stays where it is: shops, boats, wells and mail boxes (read).
 */
class AreaPicture
{
public:
    static constexpr const char* kIconPackName = "ui/tanda/common/map_icon";

    /** @brief Who shows it. */
    enum class Use : uint8_t
    {
        Small,
        Large,
        Book,
    };

    /**
     * @brief Puts the picture into its place, which owns it from then on. The PACKs and the font must outlive it.
     * @param Number of the map, by which some of the names go
     * @return false when the file has none
     */
    bool Create(const AreaMap& Map, int32_t Number, Use For, tp::tanda::CompositionNode& Place, const tp::res::ResourcePack& Picture,
                const tp::res::ResourcePack& Icons, const UiFont& Font);

    /** @brief To be called when the place goes. */
    void Clear(void) noexcept;

    /** @brief The sign for who has a quest to give, seen from the picture's corner. */
    void ShowClient(const tp::tanda::Vector2& Place);

    /** @brief The same and nobody else: another place than here. 0x1404F9290 (read). */
    void ShowOnlyClient(const tp::tanda::Vector2& Place);

    /** @brief Where somebody is, seen from the picture's corner. */
    tp::tanda::Vector2 GetPlace(const AreaMap& Map, const tp::K_MATH::CVector& Place) const noexcept;

    /** @brief Makes the signs of a kind pulse, or none; the numbers are those of MapSign. 0x1404F9590 (read). */
    void Choose(int32_t Sign);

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
        Animal,   // 19
        Friend,   // 20
        Count,
    };

    struct Signs
    {
        tp::tanda::CompositionNode* m_pPlace = nullptr;
        std::vector<tp::tanda::CompositionNode*> m_Nodes;
        size_t m_Used = 0;
    };

    static constexpr size_t kPorts = 2;
    static constexpr size_t kWells = 4;

    tp::tanda::CompositionNode* AddFixed(const char* Layer, const char* Composition);
    tp::tanda::CompositionNode* FindNameLayer(const char* LayerPrefix, size_t Index) const;
    void WriteNames(const char* LayerPrefix, const char* Composition, const AreaMap::Names& Texts);
    void ShowSigns(const AreaMap& Map, const tp::tanda::Vector2& Centre, const tp::tanda::Vector2* pFrame);
    void ShowPlaces(void) const;
    void ShowPerson(const CActorHumanNpc& Person, const tp::tanda::Vector2& Place, int32_t Client);
    tp::tanda::CompositionNode* AddSign(Sign Kind, const tp::tanda::Vector2& Place);

    int32_t m_Number = AreaMap::kNone;
    Use m_Use = Use::Small;
    map_signs::Shops m_HiddenShops; // whose people have something to say, for the small map
    const tp::res::ResourcePack* m_pIcons = nullptr;
    const UiFont* m_pFont = nullptr;
    tp::tanda::CompositionNode* m_pMap = nullptr;    // the picture with all that is on it
    tp::tanda::CompositionNode* m_pPlayer = nullptr;  // the player's sign
    tp::tanda::CompositionNode* m_pGoal = nullptr;    // where the story goes on; the small map has its own, outside of the picture
    tp::tanda::CompositionNode* m_pClient = nullptr;
    tp::tanda::CompositionNode* m_pSavePoint = nullptr;
    std::array<tp::tanda::CompositionNode*, kPorts> m_Ports = {};
    std::array<tp::tanda::CompositionNode*, kWells> m_Wells = {};
    std::array<tp::tanda::CompositionNode*, map_signs::kShops> m_Shops = {};
    tp::tanda::Vector2 m_Size;                        // of the picture
    std::vector<tp::tanda::NodeBase*> m_Pictures;     // one, or one for each floor
    std::array<Signs, static_cast<size_t>(Sign::Count)> m_Signs;
};

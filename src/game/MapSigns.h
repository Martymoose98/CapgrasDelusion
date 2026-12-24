#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>

#include "game/AreaMaps.h"

class CActorHumanNpc;

/**
 * @brief What the maps show of the place where the player is, by the flags of the story and by who is there. 0x140455BD0 has it for the
 * small map, 0x14046D900 for the large one and 0x140500F80 for the book (read).
 */
namespace map_signs
{

/** @brief What somebody sells, as _SetShopNpc says it, in the order of 0x14019F640 (read). */
enum class Shop : int32_t
{
    Tools,
    Materials,
    Flowers,
    Food,
    Weapons,
    Fish,
    Fishing, // what one needs for it
    Brothers,
    Count,
};

static constexpr size_t kShops = static_cast<size_t>(Shop::Count);

using Shops = std::bitset<kShops>;

/** @brief The number of a shop's sign among the pictures: shop_icon_01 and on. 0x14019F640 with the widgets' parameters (read). */
int32_t GetPicture(Shop Kind) noexcept;

/** @brief What the people sell who are here. In 0x1404FBB60 (read). */
Shops FindShops(void);

/** @brief Whether the player can take a boat from here. 0x1404FBA80 (read). */
bool HasPort(void);

/** @brief Whether one of the four wells is known. In 0x14046D900 (read). */
bool HasWell(size_t Index);

/** @brief Whether one can save here, on the small and on the large map. In 0x140455BD0 (read). */
bool HasSavePoint(int32_t Map);

/** @brief The same beside the map in the book. 0x1404FB980 (read). */
bool HasSavePointInBook(int32_t Map);

/** @brief From the points of the older game's pictures, which the tables and the saves have, to those of ours. In 0x1404FB3E0 (read). */
template<typename Number>
tp::tanda::Vector2 GetPlaceOnPicture(const Number (&Place)[2]) noexcept
{
    static constexpr float kWider = 1.5f;
    static constexpr float kHigher = 1.3462499f;

    return { static_cast<float>(Place[0]) * kWider, static_cast<float>(Place[1]) * kHigher };
}

/** @brief Who gives the quest that a mediator has told the player about, or -1. 0x1403BA0E0 (read). */
int32_t GetClient(void);

/**
 * @brief The names on a map now: some places get theirs only when the player has been there, and some ways are there only then. Slot 9 of
 * the classes MinimapWidget_* and slot 3 of MenuMapWidget_* (read).
 * @param Side 0 for the names in the middle, 1 for those on the left and 2 for those on the right
 */
AreaMap::Names GetNames(const AreaMap& Map, int32_t Number, bool IsInBook, int32_t Side);

/** @brief Whether the player can see the way behind a layer area_change_01 and on. The same functions, and 0x140440790 (read). */
bool IsWayKnown(int32_t Number, bool IsInBook, int32_t Way);

} // namespace map_signs

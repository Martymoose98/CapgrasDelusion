#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "game/UiFont.h"
#include "libtp/res/ResourcePack.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The map of the world with its signs, a composition that two menus have: the book and the one for travelling. 0x14052C9A0,
 * 0x1404F9590 and 0x1405251B0 (read in part). The player's sign goes by the table of the places; retail also moves it with the way inside a
 * place (0x1403B7C70, not built).
 */
class WorldMap
{
public:
    static constexpr size_t kPorts = 5;
    static constexpr size_t kWells = 4;

    /** @brief Puts signs and names into a composition map_world. The PACK and the font must outlive it. */
    bool Create(tp::tanda::CompositionNode& Map, const tp::res::ResourcePack& Icons, const UiFont& Font);

    /** @brief The signs that the player has got to know by now. */
    void Show(void);

    /** @brief Whether the place where the player is has a place on this map. In 0x1404FB590 (read). */
    static std::optional<tp::tanda::Vector2> FindPlayer(void);

    /** @brief Whether the player knows the harbours, or the wells: flags of the story. In 0x1404FBA80 and 0x14052C9A0 (read). */
    static bool KnowsPorts(void);
    static bool KnowsWells(void);

    /** @brief The sign for who has a quest to give, seen from the corner of the map. 0x140527A00 with 3 (read). */
    void ShowClient(const tp::tanda::Vector2& Place);

    /** @brief The sign for where the story goes on, in the same way. */
    void ShowGoal(const tp::tanda::Vector2& Place);

    /** @brief Makes one of the signs pulse, or none. */
    void Choose(int32_t Sign);

    /** @brief One harbour or well among all, for travelling: the arrow over it, and the small figure where the player is. */
    void MarkWarp(bool IsWell, std::optional<size_t> Wanted, std::optional<size_t> Here);

private:
    static constexpr size_t kAreas = 9;

    void Put(tp::tanda::CompositionNode& Sign, const tp::tanda::Vector2& Place) const;
    tp::tanda::CompositionNode* Attach(const char* Layer, const char* Composition) const;

    tp::tanda::CompositionNode* m_pMap = nullptr;
    const tp::res::ResourcePack* m_pIcons = nullptr;
    tp::tanda::CompositionNode* m_pPlayer = nullptr;
    tp::tanda::CompositionNode* m_pGoal = nullptr;
    std::array<tp::tanda::CompositionNode*, kAreas> m_SavePoints = {};
    std::array<tp::tanda::CompositionNode*, kPorts> m_Ports = {};
    std::array<tp::tanda::CompositionNode*, kWells> m_Wells = {};
    std::array<tp::tanda::CompositionNode*, kPorts> m_PortArrows = {};
    std::array<tp::tanda::CompositionNode*, kWells> m_WellArrows = {};
    std::array<tp::tanda::CompositionNode*, kPorts> m_PortFigures = {};
    std::array<tp::tanda::CompositionNode*, kWells> m_WellFigures = {};
};

/** @brief The numbers of the signs on the maps and in the lists beside them. 0x140500F80 (read). */
enum MapSign : int32_t
{
    MapSign_Player = 0,
    MapSign_Port = 2,
    MapSign_Client = 3,
    MapSign_SavePoint = 4,
    MapSign_FirstShop = 5, // and seven more
    MapSign_Goal = 13,
    MapSign_Well = 15,
    MapSign_Up = 100, // ours: to the other map
    MapSign_Down = 101,
};

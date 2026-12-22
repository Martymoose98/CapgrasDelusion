#pragma once

#include <cstdint>
#include <vector>

#include "libtp/math/KMath.h"

class ScriptTable;
struct ScriptArea;

/** @brief One line of a map's sheet "enemy_group": so many enemies of one kind in one of the map's places. The name is ours. */
struct EnemyGroupRow
{
    static constexpr int32_t kAnywhere = -1;

    int32_t m_Enemy = 0; // its number in the map's sheet "enemy"
    const ScriptArea* m_pArea = nullptr;
    int32_t m_Count = 0;
    float m_Angle = 0.0f; // radians to the left
    int32_t m_MoveArea = kAnywhere; // the number of the area that they do not leave for long
};

/** @brief Where one of them comes. */
struct EnemyPlace
{
    int32_t m_Enemy = 0;
    tp::K_MATH::CMatrix m_Place;
    float m_Turn = 1.0f; // when it comes: the share of the time that all of its line take
    int32_t m_MoveArea = EnemyGroupRow::kAnywhere;
};

/** @brief How a script's groups of enemies spread over a map. The functions stand by themselves in retail; the name is ours. */
class EnemyGroups
{
public:
    /**
     * @brief The lines of a group, in the table's order. A part of 0x140423530 (read).
     * @param Game the table of all maps: what it does not know in "enemy_base" is left out
     */
    static std::vector<EnemyGroupRow> Find(const ScriptTable& Map, const ScriptTable& Game, int32_t Group);

    /**
     * @brief Places for the whole group. Lines that follow each other and have the same place share it out among them, so that nobody
     * stands in somebody else. The rest of 0x140423530 with 0x140425BA0 (read).
     */
    static std::vector<EnemyPlace> Spread(const std::vector<EnemyGroupRow>& Rows);

    /**
     * @brief So many places by chance: the area is cut into cells, at least four for each, and everybody gets the middle of one. A single
     * one stands in the middle of the area. 0x140423EB0 (read), which can also set up lines, squares and rings; no table asks for them.
     */
    static std::vector<tp::K_MATH::CVector> DrawPlaces(const ScriptArea& Area, int32_t Count);
};

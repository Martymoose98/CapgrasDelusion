#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "game/ScriptTable.h"

namespace snow
{
struct DifficultParam;
}

/**
 * @brief What a kind of enemy is worth in a map: 40 numbers, most of them in the order of the columns of the sheet "enemy", from 2 on. The
 * names are ours, by who asks for them; the others are kept as they are.
 */
struct EnemyParam
{
    static constexpr int32_t kColumnCount = 36;
    static constexpr int32_t kFirstColumn = 2;

    int32_t m_Unknown00;          // column 2
    int32_t m_Level;              // 3
    float m_SightDistance_maybe;  // 4, metres
    float m_SightAngle_maybe;     // 5, degrees
    float m_Eagerness;            // 6: chance in percent to run to the player; below 0 it does not fight at all (0x1402A41E0)
    float m_AttackWish;           // 7: with the one before the chance to strike and not to wait (0x1402A41F0)
    float m_FarAttackWish;        // 8: the same for a blow or a shot from afar (0x1402A4110)
    float m_EvadeChance;          // 9, in percent: to step aside when somebody strikes (0x1402A40E0)
    float m_Unknown20[7];         // 10 to 16, each class has its own use for them. Of shades the first is a chance in percent: that a blow
                                  // has something more, another blow (0x1402F65C0) or a bullet (0x1402D7E50)
    int32_t m_MagicOfDeath;       // 17: what the player gets who beats it, like
    int32_t m_Experience;         // 18: this (0x1402A6600)
    int32_t m_DropItem_maybe;     // 19
    int32_t m_Life;               // 20
    int32_t m_Endurance;          // 21
    int32_t m_Guard;              // 22
    int32_t m_MagicAttack_maybe;  // 23
    int32_t m_Attack;             // 24
    int32_t m_EnduranceAttack;    // 25
    int32_t m_GuardAttack;        // 26
    int32_t m_Defence;            // 27
    int32_t m_MagicDefence_maybe; // 28
    int32_t m_Unknown6C;          // 29
    int32_t m_BlowsToFall;        // 30: of a giant, which then does not die before a mark on it is broken (0x1401BBD10)
    int32_t m_LaterMarks[2];      // 31 and 32: the same for the second and the third part of the fight with the classes 41 to 43, in percent
    int32_t m_Unknown7C;          // 33
    float m_LifeShares[3];        // 34 to 36: of the same, at which share of their life the parts of the fight change (0x1401DCFC0)
    float m_Unknown8C;            // 37
    int64_t m_Unknown90[2];       // 0
};

static_assert(offsetof(EnemyParam, m_Life) == 0x48 && offsetof(EnemyParam, m_MagicDefence_maybe) == 0x68);
static_assert(sizeof(EnemyParam) == 160);

/** @brief The tables that an enemy's numbers come from. */
class EnemyTables
{
public:
    static constexpr const char* kSheet = "enemy";          // of a map
    static constexpr const char* kBaseSheet = "enemy_base"; // of the table that is there in all maps

    /** @brief A row of the base sheet, whose columns are one further to the left. False for an unknown name. 0x140424FB0 (read). */
    static bool FindBase(const ScriptTable& Common, std::string_view Model, EnemyParam& Base) noexcept;

    /** @brief The row of the map's sheet for the number by which a script asks, or -1. */
    static int32_t FindRow(const ScriptTable& Map, int32_t Number) noexcept;

    /**
     * @brief The base with what the map says instead; what it does not say grows with the level. 0x140420050 (read).
     * @param IsLate a bit of the story (0x144374F90, 0x400000): then the difficulty has other factors
     */
    static EnemyParam Make(const EnemyParam& Base, const ScriptTable& Map, int32_t Row, const snow::DifficultParam& Difficulty,
                           bool IsLate) noexcept;
};

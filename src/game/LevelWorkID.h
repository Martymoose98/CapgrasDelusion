#pragma once

#include <cstdint>

namespace xp
{

/**
 * @brief The layers of a level, one for each kind of work on it. The type's name is retail's (RTTI, xp::LevelWorkID), and so are the names,
 * "Efect" included: the table 0x141306000 (read), by which the scripts name a layer.
 */
enum class LevelWorkID : uint8_t
{
    BG_Base = 0,
    BG_Base1 = 1,
    BG_Base_Near = 2,
    BG_Base_Far = 3,
    Efect = 4,
    Efect1 = 5,
    Efect2 = 6,
    Efect3 = 7,
    Efect4 = 8,
    Efect5 = 9,
    Gimmick = 10,
    Sound = 11,
    Lighting = 12,
    Lighting1 = 13,
    Lighting2 = 14,
    Camera = 15,
    Event = 16,
    Enemy = 17,
    EnemyHard = 18,
    Item = 19,
    Demo0 = 20,
    Demo1 = 21,
    Demo2 = 22,
    Demo3 = 23,
    Debug = 24,
    MayaImport = 25, // what was placed in Maya: most of the plants and rocks
    ObjDisable = 26, // boxes in which nothing is drawn
    Sound2 = 27,
    Max = 28,
};

/** @brief 0x1406DDA50 (read). Null for a number that is no layer, where retail says "invalid". */
const char* GetName(LevelWorkID Work) noexcept;

/** @brief The layer called Name, or Max. The loop of 0x1406E4330 (read). */
LevelWorkID FindLevelWorkID(const char* Name) noexcept;

} // namespace xp

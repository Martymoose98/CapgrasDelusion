#pragma once

#include <array>
#include <cstdint>

#include "libtp/math/KMath.h"
#include "libtp/tanda/Node.h"

/**
 * @brief The maps that the player sees of the places of the game, by the number that a level's script names with _SetCurrentMap. The table
 * at 0x1412060F0 and the two functions with it (read). A place with several floors has a map for each.
 */
struct AreaMap
{
    static constexpr int32_t kCount = 41;
    static constexpr int32_t kNone = -1;
    static constexpr size_t kNamesAtMost = 3;

    using Names = std::array<int32_t, kNamesAtMost>; // text numbers, 0 for none

    uint32_t m_PictureHash;         // of the name of the small map's file
    float m_Corner[2];              // x and z in the world, of what the picture shows
    float m_OtherCorner[2];         //
    float m_TurnDegrees;            // of the world under the picture
    tp::tanda::Vector2 m_InWorld;   // where the place is on the map of the world
    tp::tanda::Vector2 m_Offset;    // of the picture's middle, in its own points
    int32_t m_Item;                 // who has this thing sees the picture
    int32_t m_NameText;
    Names m_CentreNames;            // of the places that one can go to from here: spot_txt_01 and on,
    Names m_LeftNames;              // spot_txt_l_01 and on,
    Names m_RightNames;             // spot_txt_r_01 and on

    /** @brief Null for a number that no map has. */
    static const AreaMap* Get(int32_t Number) noexcept;

    /** @brief The same place as the book shows it: another picture, with its names in other places. */
    static const AreaMap* GetInBook(int32_t Number) noexcept;

    /** @brief Where something is on the picture: from -0.5 to 0.5 of its width and its height, seen from the middle. 0x1403B7A30 (read). */
    tp::tanda::Vector2 GetShare(const tp::K_MATH::CVector& Place) const noexcept;

    /** @brief How far a sign that points down on the picture has to turn to point where somebody looks, in radians. 0x1403B7950 (read). */
    float GetTurn(const tp::K_MATH::CVector& Forward) const noexcept;
};

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"

namespace snow
{

/** @brief The three kinds of weapons, by which the players' motions differ. */
enum class WeaponKind : uint8_t
{
    Sword = 0,
    LargeSword = 1,
    Spear = 2,
};

/** @brief A weapon: a row of weapon_spec.bxon. Its places are those behind the name, as in the code. The names of the fields are ours. */
struct WeaponSpec
{
    static constexpr uint32_t kLevels = 4;

    /** @brief How far a weapon is moved along the axes of the bone that it hangs on, so that the hand has it by the grip. */
    struct Offset
    {
        float m_Place[3];
    };

    tp::xon::hash_utf8_ptr m_Name;       // "sword010"
    uint8_t m_Unknown00[8];              //
    tp::fnd::RelPtr<char> m_Title;       // +0x08, in Japanese
    tp::fnd::RelPtr<char> m_Model;       // +0x0C, "sword010"; the last digit gives way to the weapon's level
    int32_t m_Number;                    // +0x10, by which the save knows it
    uint8_t m_Unknown14[64];             //
    Offset m_OnBack;                     // +0x54, of all players but the first Nier
    Offset m_OnBoysBack;                 // +0x60
    Offset m_InHand;                     // +0x6C
    Offset m_InBoysHand;                 // +0x78
    uint8_t m_Unknown84[232];            // for each level, how it fights
    WeaponKind m_Kind;                   // +0x16C
    uint8_t m_Unknown16D[7];             //
};

static_assert(offsetof(WeaponSpec, m_Number) == 0x18 && offsetof(WeaponSpec, m_OnBack) == 0x5C);
static_assert(offsetof(WeaponSpec, m_Kind) == 0x174 && sizeof(WeaponSpec) == 380);

/** @brief The payload of weapon_spec.bxon in param/xon/weapon_param. The type name and id are the file's. Read in 0x140408B80. */
struct WeaponSpecPackage
{
    static constexpr uint32_t kTypeId = 0x88D7E983;

    int32_t m_Count;
    tp::fnd::RelPtr<WeaponSpec> m_Weapons;

    /** @brief The rows, or none when they leave the file. Ours. */
    std::span<const WeaponSpec> Get(std::span<const uint8_t> File) const noexcept;
};

} // namespace snow

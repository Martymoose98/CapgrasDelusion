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

static constexpr int32_t kLightest = 5;

/** @brief How heavy a weapon is called in the menus: 5 for the lightest, 0 for what is off the scale. 0x1404078E0 (read). */
constexpr int32_t GetWeightClass(WeaponKind Kind, int32_t Weight) noexcept
{
    // The heaviest that is still of a class, from 5 down to 1. The scale of a spear has no end.
    constexpr int32_t kLimits[][kLightest] = { { 25, 27, 30, 32, 35 }, { 22, 25, 28, 31, 35 }, { 25, 27, 30, 32, INT32_MAX } };

    for (int32_t Step = 0; Step < kLightest; ++Step)
    {
        if (Weight <= kLimits[static_cast<size_t>(Kind)][Step])
        {
            return kLightest - Step;
        }
    }

    return 0;
}

/** @brief How a weapon fights at one level, in percent of the player's own numbers. Read in 0x140407ED0 and those next to it. */
struct WeaponStrength
{
    int32_t m_Attack;
    int32_t m_Magic;
    int32_t m_Guard;     // against a guard
    int32_t m_Endurance; // against endurance
    float m_EffectSize; // about its length in metres: a factor for the places of its hits and effects (0x14066DFF0)
    int32_t m_Weight;   // against StatusSpecLevel::m_Power: 0x140407850
    float m_Unknown18[2];
};

static_assert(sizeof(WeaponStrength) == 32);

/** @brief A later level, and what the smith wants for it. */
struct WeaponUpgrade
{
    struct Need
    {
        int32_t m_Item; // -1 for none
        int32_t m_Count;
    };

    WeaponStrength m_Strength;
    int32_t m_Price;
    Need m_Needs[3];
};

static_assert(sizeof(WeaponUpgrade) == 60);

/** @brief A weapon: a row of weapon_spec.bxon. Its places are those behind the name, as in the code. The names of the fields are ours. */
struct WeaponSpec
{
    static constexpr uint32_t kLevels = 4;

    /** @brief How far a weapon is moved along the axes of the bone that it hangs on, so that the hand has it by the grip. */
    struct Offset
    {
        float m_Place[3];
    };

    tp::xon::hash_utf8_ptr m_Name; // "sword010"
    uint8_t m_Unknown00[8];        //
    tp::fnd::RelPtr<char> m_Title; // +0x08, in Japanese
    tp::fnd::RelPtr<char> m_Model; // +0x0C, "sword010"; the last digit gives way to the weapon's level
    int32_t m_Number;              // +0x10, by which the save knows it
    int32_t m_NameText;            // +0x14, in nier_text.txd: 0x1404D8100 (read)
    int32_t m_DescriptionTexts[4]; // +0x18, one for each level: 0x1403B6C22 (read)
    int32_t m_StoryTexts[4];       // +0x28, one for each level (read at the book's stories, 0x1405339A0)
    int32_t m_Order;               // +0x38, in the list of what can have words: 0x1403C2A30 (read)
    Offset m_OnBackInScene;        // +0x3C, of those who play them in a scene
    Offset m_OnBoysBackInScene;    // +0x48
    Offset m_OnBack;               // +0x54, of all players but the first Nier
    Offset m_OnBoysBack;           // +0x60
    Offset m_InHand;               // +0x6C
    Offset m_InBoysHand;           // +0x78
    int32_t m_SellPrice;           // +0x84, and the next: 0x1403B6C22 (read)
    int32_t m_BuyPrice;            // +0x88
    uint8_t m_Unknown8C[8];        //
    WeaponStrength m_Strength;     // +0x94, at the first level
    WeaponUpgrade m_Upgrades[kLevels - 1]; // +0xB4
    int32_t m_IsNotCounted;        // +0x168, 1 for Kaine's and the four that were an addition: 0x1403B6530 (read)
    WeaponKind m_Kind;             // +0x16C
    uint8_t m_Sizes[kLevels];      // +0x16D, how thick it sounds at each level: 0x140408B40 (read)
    uint8_t m_Unknown171[3];       //

    /** @brief One that nobody has has the first level (-1); null past the last one. */
    const WeaponStrength* GetStrength(int32_t Level) const noexcept
    {
        if (Level >= static_cast<int32_t>(kLevels))
        {
            return nullptr;
        }

        return Level <= 0 ? &m_Strength : &m_Upgrades[Level - 1].m_Strength;
    }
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

/** @brief The payload of weapon_swing_app.bxon, next to the table above: from which share of power and weight on a level holds. */
struct WeaponSwingPackage
{
    static constexpr uint32_t kTypeId = 0xDB0222BF;
    static constexpr size_t kLevels = 10;

    float m_Shares[kLevels];

    /** @brief 0 to 9. 0x140408690 (read). */
    size_t FindLevel(float Share) const noexcept;
};

} // namespace snow

#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/TextDataMan.h"
#include "game/WeaponSpec.h"

/** @brief What the menus write about a weapon: attack, magic and weight, in this order. In 0x1404CBF40 and 0x1404C8953 (read). */
namespace weapon_texts
{

static constexpr size_t kLines = 3;
static constexpr int32_t kArrow = 1201900; // between the value of before and that of afterwards
static constexpr int32_t kTitles[kLines] = { 1200200, 1201800, 1200300 };

struct Value
{
    std::string m_Text;
    int32_t m_Rank = 0; // the lower one of two gets a colour of its own in some menus
};

/** @brief The values at a level from 0 on; empty without a weapon or without that level. */
std::array<Value, kLines> GetValues(const snow::WeaponSpec* pWeapon, int32_t Level, const CTextDataMan& Texts);

} // namespace weapon_texts

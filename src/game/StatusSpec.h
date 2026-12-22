#pragma once

#include <cstddef>
#include <cstdint>

#include "libtp/fnd/RelPtr.h"

namespace snow
{

/** @brief How one of the three gauges comes back: Rate * (Upper - share) ^ Exponent a second. In 0x140544150 (read). */
struct StatusRecovery
{
    float m_Rate;
    float m_Upper;
    float m_Exponent;
    float m_Pause; // seconds before it begins
    float m_LeastRate;
};

/** @brief What somebody who fights on the player's side is worth at one level. The names are ours, by where CPlayerParam puts them. */
struct StatusSpecLevel
{
    int32_t m_Life;
    StatusRecovery m_LifeRecovery; // +0x04, with a rate of 0 for all
    float m_Magic; // +0x18
    StatusRecovery m_MagicRecovery; // +0x1C
    float m_Unknown30;
    int32_t m_Guard; // +0x34
    StatusRecovery m_GuardRecovery; // +0x38
    int32_t m_Attack;          // +0x4C
    int32_t m_MagicAttack;     // +0x50
    int32_t m_GuardAttack;     // +0x54
    int32_t m_EnduranceAttack; // +0x58
    int32_t m_Unknown5C;
    int32_t m_Defence;            // +0x60
    int32_t m_MagicDefence_maybe; // +0x64
    int32_t m_Power;     // +0x68, against a weapon's weight: 0x140407D10
    int32_t m_NextLevel; // +0x6C: the experience, counted from the start, that leads to the next one
    float m_MagicShareAfterSpent; // +0x70: who has used all of it cannot shoot before so much is there again
};

static_assert(offsetof(StatusSpecLevel, m_Guard) == 0x34 && offsetof(StatusSpecLevel, m_Defence) == 0x60);
static_assert(sizeof(StatusSpecLevel) == 116);

/** @brief The levels of one, from the first on. */
struct StatusSpec
{
    uint32_t m_Count;
    tp::fnd::RelPtr<StatusSpecLevel> m_Levels;
};

static_assert(sizeof(StatusSpec) == 8);

/** @brief The payload of status_spec.bxon in param/xon/player_param. The type name and id are the file's. */
struct StatusSpecPackage
{
    static constexpr uint32_t kTypeId = 0x955CE662;
    static constexpr uint32_t kSpecCount = 7;

    StatusSpec m_Specs[kSpecCount]; // the first is for whoever is played, but for one seed, which has the second: 0x1406CCE20 (read)
};

static_assert(sizeof(StatusSpecPackage) == 56);

} // namespace snow

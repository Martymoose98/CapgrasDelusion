#pragma once

#include <cstddef>
#include <cstdint>

#include "game/CActor.h"
#include "libtp/math/KMath.h"

namespace snow
{
struct HitRates;

namespace command
{
struct DamageHitSpec;
}
} // namespace snow

/** @brief What is special about a hit. +0xA0 of it. Only what was read has a name; the names are ours. */
enum DamageFlag : uint32_t
{
    DamageFlag_Magic_maybe = 0x1,    // against the second defence. Every hit of the third kind has it (0x1403713C0)
    DamageFlag_SparesGuard = 0x2,    // the guard holds and loses nothing
    DamageFlag_Middle = 0x4,         // three strengths of a blow: without one of these two it is a light one
    DamageFlag_Heavy = 0x8,          //
    DamageFlag_NoDefence = 0x10,     // the defence does not count
    DamageFlag_HasDirection = 0x20,  // it pushes where m_Direction says
    DamageFlag_ByFacing = 0x40,      // it pushes to the side of the attacker
    DamageFlag_Throws = 0x80,        // off the feet, with m_ThrowForce
    DamageFlag_ThrowsFar = 0x100,    // the same, and rolling on (inferred)
    DamageFlag_HitsAlways = 0x1000,  // also somebody who has just been hit
    DamageFlag_HitsBullet = 0x2000,  // a bullet
    DamageFlag_HitsBullets = 0x4000, // all of them
    DamageFlag_InWorld = 0x10000,    // the matrix is a place in the world, and none of the attacker's
    DamageFlag_Ailments = 0x1E0000,  // four that stay for a while: 0x1400FC610
    DamageFlag_Drains = 0x600000,    // a part of the life goes over to the attacker
    DamageFlag_Unknown200 = 0x200, // of nearly all blows of enemies
    DamageFlag_Unknown800 = 0x800,
    DamageFlag_Unknown800000 = 0x800000,
    DamageFlag_Unknown2000000 = 0x2000000, // the player does not reel
    DamageFlag_Unknown1000000 = 0x1000000, // hits whatever stands against it
    DamageFlag_BySword = 0x10000000,       // of the player: 0x1406B77C0
    DamageFlag_ByLargeSword = 0x20000000,
    DamageFlag_BySpear = 0x40000000,
    DamageFlag_OnlyOne = 0x80000000, // is over with the first one that it meets
};

/** @brief What came of a hit. The first word of what the one who is hit writes down; the names are ours. */
enum DamageResultFlag : uint32_t
{
    DamageResult_None = 0x2,
    DamageResult_Life = 0x4,         // life was lost
    DamageResult_GuardHeld = 0x8,    // something is left of the guard
    DamageResult_GuardSpared = 0x10, //
    DamageResult_NoStrength = 0x200, // the hit has no strength at all
    DamageResult_Dead = 0x400,       //
    DamageResult_GuardEmpty = 0x800, // the guard is gone
    DamageResult_Staggers = 0x1000,  // the endurance is gone
    DamageResult_Invulnerable = 0x2000,
    DamageResult_InTime = 0x20000, // guarded at the right moment
    DamageResult_Crushed = 0x40000,      // dead, by one and a half times the full life
    DamageResult_GuardThrough = 0x80000, // by one and a half times the full guard
    DamageResult_LifeKept = 0x10000000,  // would be dead, but keeps 1
    DamageResult_GuardKept = 0x20000000, // would have lost the guard, but keeps 1
    DamageResult_EnduranceKept = 0x40000000,
};

/** @brief The least that a hit takes, whatever stands against it. Fields +0x14 to +0x1C of what an action says about a blow. */
struct LeastDamage
{
    int32_t m_Life = 0;
    int32_t m_Endurance = 0;
    int32_t m_Guard = 0;
};

/**
 * @brief A hit: where it is, whom it can meet and how strong it is. It lasts for one frame; whoever strikes for longer makes a new one in
 * each, with the number of the same blow. 304 bytes in DamageMan's list with its links; the names are ours, retail's have none.
 */
struct DamageInfo
{
    // The numbers in m_Number that are treated in a special way.
    static constexpr int32_t kFirstOfCommand127 = 21; // made by the action command 127 (0x14067B060)
    static constexpr int32_t kLastOfCommand127 = 22;
    static constexpr int32_t kFirstElectric = 257; // two of them made by bosses' CStateBattleElectricStick (0x1402D08A0, 0x1402F0E40)
    static constexpr int32_t kLastElectric = 259;

    /** @brief Whom it is tried on. */
    enum class Reach : int32_t
    {
        Target = 0, // m_Target alone
        All = 1,
        Near = 2,
        AllToo = 3, // the same as All, as far as 0x14036F9B0 goes (read)
    };

    tp::K_MATH::CMatrix m_Matrix;                        // +0x00, how it is turned: with the attacker, or not by DamageFlag_InWorld
    CActor::Handle m_Attacker;                           // +0x40
    CActor::Handle m_Target;                             // +0x48, who is asked first and in any case
    CActor::Handle m_Spared;                             // +0x50
    int32_t m_Kind = 1;                                  // +0x58, 1 to 3: 3 is magic
    Reach m_Reach = Reach::Near;                         // +0x5C
    uint32_t m_Blow = 0;                                 // +0x60, DamageMan::MakeBlow: nobody is hit twice by one
    int32_t m_Life = 0;                                  // +0x64, its strength against each of the three
    int32_t m_Endurance = 0;                             // +0x68
    int32_t m_Guard = 0;                                 // +0x6C
    float m_ThrowForce = 0.0f;                           // +0x70, up to 1; the stronger, the less a defence helps
    float m_Bonus = 0.0f;                                // +0x74, up to 1: a tenth more by its square and chance
    tp::K_MATH::CVector m_Point;                         // +0x80, its middle, in the world in any case
    tp::K_MATH::CVector m_Direction;                     // +0x90
    uint32_t m_Flags = 0;                                // +0xA0, DamageFlag
    uint32_t m_Teams = 0;                                // +0xA4, CActor::Kind: whom it can meet
    float m_Size = 1.0f;                                 // +0xA8
    tp::K_MATH::CVector m_Extent = { 1.0f, 1.0f, 1.0f }; // +0xB0, half its axes as parts of the size; metres below 0, for a ring
    float m_Ring = -1.0f;                                // +0xC0, how thick a ring of the size it is; below 0 it is a ball or an ellipsoid
    int32_t m_MostTargets = -1;                          // +0xC4, any number when it is not above 0
    int32_t m_Number = 0;                                // +0xD0, what kind of blow it is: the numbers are the game's
    int32_t m_LeastLife = 0;                             // +0xDC, without m_pLeast
    const LeastDamage* m_pLeast = nullptr;               // +0xF0, of a blow out of an action
    const snow::HitRates* m_pRates = nullptr;            // +0xF8, by who is hit and with what: 0x1400E34B0
    const snow::command::DamageHitSpec* m_pSpec = nullptr; // +0xF0, all that the action says

    bool Has(uint32_t Flags) const noexcept { return (m_Flags & Flags) != 0; }

    bool IsOfCommand127(void) const noexcept { return m_Number >= kFirstOfCommand127 && m_Number <= kLastOfCommand127; }
    bool IsElectric(void) const noexcept { return m_Number >= kFirstElectric && m_Number <= kLastElectric; }

    /** @brief +0xE8: all three axes alike. Set in 0x1403715F0 (read). */
    bool IsBall(void) const noexcept { return m_Extent.m_X == m_Extent.m_Y && m_Extent.m_Y == m_Extent.m_Z; }

    /** @brief Where it pushes whoever is hit: away from the attacker, level with the ground, or where the hit says. 0x140372670 (read). */
    tp::K_MATH::CVector GetPush(const CActor& Whom) const noexcept;
};

/** @brief What a hit has done. 184 bytes in retail. */
struct DamageResult
{
    uint32_t m_Flags = 0;               // DamageResultFlag
    int32_t m_Ball = -1;                // +0x04, which of the balls of the one who is hit
    const DamageInfo* m_pHit = nullptr; // +0x08
    CollisionHit m_Touch;               // +0x10, where it has met the collision of a body, whose number is then in m_Ball

    // How much has gone, and how much would have gone if there had been as much.
    int32_t m_LostLife = 0;      // +0x70
    int32_t m_LostGuard = 0;     // +0x74
    int32_t m_LostEndurance = 0; // +0x78
    int32_t m_Life = 0;          // +0x7C
    int32_t m_Guard = 0;         // +0x80
    int32_t m_Endurance = 0;     // +0x84

    CActor::Handle m_Attacker; // +0x8C
    CActor::Handle m_Target;   // +0x94

    bool Has(uint32_t Flags) const noexcept { return (m_Flags & Flags) != 0; }

    /** @brief Whether it has met somebody with CActor::GetBodyNumber, and m_Touch says where. */
    bool HasMetBody(void) const noexcept { return m_Touch.m_bHit; }
};

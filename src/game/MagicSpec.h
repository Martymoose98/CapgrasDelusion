#pragma once

#include <cstddef>
#include <cstdint>

#include "game/AttackKey.h"
#include "game/FightCommands.h"
#include "libtp/fnd/RelPtr.h"

namespace snow
{

/** @brief What every magic has at the head of its part. Read in 0x140566DD0, 0x14063E220 and 0x14063E2A0; the names are ours. */
struct MagicHead
{
    float m_StepSeconds;           // how long a step of the charge takes; without one there is none
    int32_t m_Steps;               // how many there are
    float m_PauseSeconds;          // +0x08, before it charges again while the button stays down; 0 for not at all
    float m_ShootSeconds;          // +0x0C, how long it shoots before it is over
    float m_Unknown10;
    float m_Cost;                  // +0x14, magic power
    float m_StepCost;              // +0x18, for each step more, and for each further shot of the blast
    tp::fnd::RelPtr<char> m_Place; // +0x1C, the book's places: a BookLocationSet
};

/** @brief How far from the book the ground may be for a shot to go over it, by how far down it looks. Read in 0x140568C90. */
struct GroundReach
{
    float m_Pitches[2]; // radians down, from this
    float m_Metres[2];  // so far, to that
};

/** @brief The dark blast, the first part of the package. 344 bytes. */
struct BlackBulletSpec
{
    MagicHead m_Head;
    uint8_t m_bUnknown20;
    uint8_t m_Filler[3];
    int32_t m_FirstShot;         // +0x24, rows of ShootAbility: the first,
    int32_t m_NextShot;          // +0x28, those that follow as long as the button is down,
    float m_AttackShare;         // +0x2C, times the attack with magic
    int32_t m_ChargedShot;       // +0x30, and the one that was charged
    float m_ChargedPitch;        // +0x34, radians: it goes up before it flies to its aim
    float m_ChargedCost;         // +0x38
    float m_FirstSeconds;        // +0x3C, from the first to the second
    float m_NextSeconds;         // +0x40, and from one to the next
    int32_t m_Unknown44[3];      // for the first, the next and the charged: BulletOrder::m_Unknown28
    float m_Muzzle[3];           // +0x50, metres from the middle of the book, along the shot
    float m_Range;               // +0x5C, metres: how far away the point is that the camera shows
    float m_MostYaw;             // +0x60, radians, that it goes to the side of where the camera looks
    float m_RangeOverGround;     // +0x64, metres before the player, instead of a shot into the ground
    float m_Reticle[2];          // +0x68, where in the picture it aims, -1 to 1
    uint8_t m_Unknown70[8];
    float m_ReticleOverGround[2]; // +0x78
    uint8_t m_Unknown80[8];
    GroundReach m_Ground;         // +0x88
    uint8_t m_Unknown98[192];     // +0x98, the same for riding (inferred), effects, and two sets of numbers for parts of the story
};

static_assert(offsetof(BlackBulletSpec, m_FirstShot) == 0x24 && offsetof(BlackBulletSpec, m_Muzzle) == 0x50);
static_assert(offsetof(BlackBulletSpec, m_Ground) == 0x88 && sizeof(BlackBulletSpec) == 0x158);

/** @brief The dark lance. 1168 bytes. Read in 0x140574270, 0x140576560, 0x140577E70 and 0x140572D00. */
struct BlackLanceSpec
{
    MagicHead m_Head;
    uint8_t m_Unknown20[4];
    float m_SalvoSeconds; // +0x24, from the first to the last of a full charge
    uint8_t m_Unknown28[8];
    float m_GroundReach;  // +0x30, metres: if the ground is nearer than that where it aims, it goes over it
    float m_Range;        // +0x34, see BlackBulletSpec::m_Range
    float m_Speed;        // +0x38, metres a second
    float m_Seconds;      // +0x3C, for which one flies
    uint8_t m_Unknown40[32];
    float m_Center[3];    // +0x60, of the lances, from the book, along the book's axes
    float m_Radius;       // +0x6C, how far behind it one waits that aims through it
    float m_Roll;         // +0x70, radians
    float m_Spread;       // +0x74, radians from the first to the last of a full charge, to the side of the book
    uint8_t m_Unknown78[304];
    command::DamageHitSpec m_Hit; // +0x1A8
    uint8_t m_Unknown2EC[420];
};

static_assert(offsetof(BlackLanceSpec, m_Range) == 0x34 && offsetof(BlackLanceSpec, m_Center) == 0x60);
static_assert(offsetof(BlackLanceSpec, m_Hit) == 0x1A8 && sizeof(BlackLanceSpec) == 0x490);

/** @brief The payload of magic_spec_app.bxon in param/xon/player_param, as far as it is known. The type name and id are the file's. */
struct MagicSpecPackage
{
    static constexpr uint32_t kTypeId = 0x1191286B;

    BlackBulletSpec m_Blast;
    BlackLanceSpec m_Lance; // +0x158
    uint8_t m_Others[7716]; // +0x5E8, the parts of the others, as far as the last head

    /** @brief The head of the part that belongs to a wish. 0x14063CB50 (read). */
    const MagicHead& GetHead(Wish Which) const noexcept;
};

static_assert(offsetof(MagicSpecPackage, m_Others) == 0x5E8 && sizeof(MagicSpecPackage) == 0x240C);

} // namespace snow

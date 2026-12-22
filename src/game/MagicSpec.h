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
    uint8_t m_Unknown3E4[172];
};

static_assert(offsetof(BlackLanceSpec, m_Range) == 0x34 && offsetof(BlackLanceSpec, m_Center) == 0x60);
static_assert(offsetof(BlackLanceSpec, m_Hit) == 0x1A8 && sizeof(BlackLanceSpec) == 0x490);

/** @brief The arrow in front of the player as long as a hand is held: where it will strike. Read in 0x1406B8570; the names are ours. */
struct MagicMarkerSpec
{
    enum class Base : uint8_t
    {
        Book = 1, // on its side the first number of the offset is the other way round; every other number is the player's waist
    };

    tp::fnd::RelPtr<char> m_Effect; // "efP_magicMarker"
    float m_Offset[3];              // +0x04, metres
    float m_Sizes[2];               // +0x10, for a camera that is so near
    float m_Distances[2];           // +0x18, or so far
    Base m_Base;                    // +0x20
    uint8_t m_bByBase;              // +0x21, the offset goes along the axes of the base instead of those of the arrow
    uint8_t m_Filler22[2];
};

static_assert(sizeof(MagicMarkerSpec) == 36);

/** @brief How a material comes and goes with the model that it is on. Read in 0x1406A5310; the names are ours. */
struct MaterialFade
{
    enum class Kind : int32_t
    {
        Threshold = 1, // gAlphaThreshold: 1 leaves nothing of it
        Color = 2,     // gColorScale
    };

    struct Value
    {
        Kind m_Kind;
        float m_Values[4];    // when all of it is there
        uint8_t m_bOnlyAlpha; // the colour stays
        uint8_t m_Filler15[3];
    };

    tp::fnd::RelPtr<char> m_Material;
    int32_t m_Count;
    tp::fnd::RelPtr<tp::fnd::RelPtr<Value>> m_Values;
};

/** @brief The dark hand. 4096 bytes. Read in 0x1405713F0, 0x1405724A0 and 0x1406277B0. */
struct BlackHandSpec
{
    /** @brief How large the hand is that so many have become, and how high the book has to be for it in the air. */
    struct Size
    {
        float m_Size;
        float m_Ahead[3]; // from the player's waist, where the floor is looked for
        float m_Height;   // metres over it
        float m_MostRise;
        float m_RiseRate; // a share of the way in 1/60 s
    };

    /** @brief One of the nine blows. */
    struct Strike
    {
        float m_VanishFrames;
        float m_WaveFrom; // frames of the motion
        float m_WaveTo;   // below 0 up to its end
        EffectOfActor m_Wave;
        EffectOfActor m_Vanish;
    };

    static constexpr int32_t kSizes = 6;
    static constexpr int32_t kStrikes = 9;

    MagicHead m_Head;
    uint8_t m_Unknown20[16];
    float m_ShrinkSeconds;     // +0x30, after a blow, until it has its own size again
    float m_StrikeFrames;      // +0x34, in which it appears that strikes at once
    float m_AppearFrames;      // +0x38, and the others
    float m_Unknown3C;
    float m_SizeRate;          // +0x40, a share of the way in 1/60 s
    Size m_Sizes[kSizes];      // +0x44, by how many it was; the first for one that was not charged
    HitStopSpec m_JoinStop;    // +0xEC
    int32_t m_FadeCount;       // +0x104
    tp::fnd::RelPtr<MaterialFade> m_Fades;
    float m_CancelFrames;      // +0x10C
    Strike m_Strikes[kStrikes]; // +0x110
    EffectOfActor m_Appear;    // +0xCBC
    EffectOfActor m_Trail;     // +0xD5C
    EffectOfActor m_TrailOfGuard; // +0xDFC, nobody was seen to use it
    EffectOfActor m_Join;      // +0xE9C
    EffectOfActor m_Cancel;    // +0xF3C
    MagicMarkerSpec m_Marker;  // +0xFDC
};

static_assert(offsetof(BlackHandSpec, m_JoinStop) == 0xEC && offsetof(BlackHandSpec, m_Strikes) == 0x110);
static_assert(offsetof(BlackHandSpec, m_Appear) == 0xCBC && sizeof(BlackHandSpec) == 0x1000);

/** @brief The payload of magic_spec_app.bxon in param/xon/player_param, as far as it is known. The type name and id are the file's. */
struct MagicSpecPackage
{
    static constexpr uint32_t kTypeId = 0x1191286B;

    BlackBulletSpec m_Blast;
    BlackLanceSpec m_Lance; // +0x158
    BlackHandSpec m_Hand;   // +0x5E8
    uint8_t m_Others[3620]; // +0x15E8, the parts of the others, as far as the last head

    /** @brief The head of the part that belongs to a wish. 0x14063CB50 (read). */
    const MagicHead& GetHead(Wish Which) const noexcept;
};

static_assert(offsetof(MagicSpecPackage, m_Hand) == 0x5E8 && offsetof(MagicSpecPackage, m_Others) == 0x15E8 && sizeof(MagicSpecPackage) == 0x240C);

} // namespace snow

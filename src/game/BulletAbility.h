#pragma once

#include <cstddef>
#include <cstdint>

/**
 * @brief The three tables of the bullets, in snow/struct2bin/struct_2_bin: rows one behind the other, each with its number first. The
 * files' names are ShootAbilityOrigin, BulletAbilityOrigin and BulletAbilityEffectOrigin; the names of the fields are ours. Read at their users.
 */

/** @brief A shot: how many bullets, how and at whom. Read in 0x140312C90. */
struct ShootAbility
{
    enum class Pattern : int32_t
    {
        Same = 0, // one like the other, 0x14031E6D0
        Unknown1 = 1, // 0x14031DE60
        Unknown2 = 2,
        Fan = 3, // 0x14031E560
        FanToo = 4,
        Prepared = 5, // directions worked out before, 0x14031E040
        Unknown6 = 6, // 0x14031CD00
    };

    /** @brief How whoever is near is chosen, if nobody has been given. 0x1403138E0. */
    enum class AimChoice : int32_t
    {
        None = 0,
        Chance = 1,
        Nearest = 2,
    };

    /** @brief Whom the bullets can hit, if the one who shoots does not say it: a set of CActor::Kind each. */
    enum class Against : int32_t
    {
        ShootersTargets = 0,
        Friends = 1,
        Enemies = 2,
        EnemiesToo = 3,
        FriendsToo = 4,
        All = 5,
        AllOfNobody = 6, // all, and nobody has shot it
    };

    int32_t m_Number;
    int32_t m_Bullet;    // +0x04, a row of BulletAbility
    Pattern m_Pattern;   // +0x08
    float m_Pitch;       // +0x0C, degrees up
    float m_LevelsOut;   // +0x10, above 0 a player's shot is turned to an enemy ahead, or along the ground
    float m_FanAngle;    // +0x14, degrees from one to the next
    float m_Unknown18;
    float m_Unknown1C;
    int32_t m_Count;     // +0x20
    float m_Interval;    // +0x24, seconds from one to the next
    AimChoice m_Choice;  // +0x28
    int32_t m_AimCount;  // +0x2C
    Against m_Against;   // +0x30
    float m_AimDistance; // +0x34, metres; without one there is no limit
    float m_AimCone;     // +0x38, degrees, the whole of it; 0 for all round
};

static_assert(offsetof(ShootAbility, m_Count) == 0x20 && sizeof(ShootAbility) == 60);

/** @brief A sound by its number, and how loud it is. None below 1. */
struct BulletSound
{
    int32_t m_Number;
    float m_Volume;
};

/** @brief What a bullet is. Read in 0x1403237E0 and where the bullet uses it. */
struct BulletAbility
{
    /** @brief How it flies: the functions in the table at 0x143290CD0. */
    enum class Flight : int32_t
    {
        Straight = 1,
        StraightToo = 3,
        StraightAlso = 4,
        Homing = 5,
        FirstWithAim = 5, // these take one of the aims of the shot: 5 to 7, 15 and 16
        LastWithAim = 7,
        FirstWithAimToo = 15,
        LastWithAimToo = 16,
        Stands = 19, // where it was made: a beam, a pillar. It takes its last shape in m_AimSeconds and keeps it: 0x14031F770 (read)
    };

    /** @brief Whom it throws over. */
    enum class Throw : int32_t
    {
        None = 0,
        Near = 1,
        Far = 2,
    };

    int32_t m_Number;
    Flight m_Flight;           // +0x04
    float m_AimSeconds;        // +0x08, how long it turns to its aim; 0 for ever. Straight ones pass walls with it
    float m_AimDelay;          // +0x0C, before that
    float m_TurnRate;          // +0x10, the share of the way to the aim in 1/60 s
    float m_Speed;             // +0x14, km/h
    float m_Seconds;           // +0x18, its life
    int32_t m_MoreTargets;     // +0x1C, how many more it hits; below 0 any number
    int32_t m_Unknown20[2];
    int32_t m_Electric;        // +0x28, 1 and 2 for the two kinds
    int32_t m_Life;            // +0x2C, its strength, times that of the shot
    int32_t m_Endurance;       // +0x30
    int32_t m_Guard;           // +0x34, below 0 a guard loses nothing
    int32_t m_Gift;            // +0x38, not 0 for one that hurts nobody: it heals, for one
    int32_t m_Unknown3C[2];
    float m_RepeatSeconds;     // +0x44, after which it hits the same one again; never below 0
    Throw m_Throw;             // +0x48
    float m_ThrowForce;        // +0x4C
    float m_Bonus;             // +0x50, see DamageInfo::m_Bonus
    float m_Size;              // +0x54, metres
    float m_Extent[3];         // +0x58, see DamageInfo::m_Extent
    float m_Ring;              // +0x64
    float m_LastSize;          // +0x68, at the end of its life; below 0 the same
    float m_LastExtent[3];     // +0x6C
    float m_LastRing;          // +0x78
    float m_Ahead;             // +0x7C, how far before the bullet the middle of the hit is
    float m_EffectSize;        // +0x80, above 0 its effects grow with it
    int32_t m_GroundEffect;    // +0x84, an effect on the ground below
    float m_GroundDepth;       // +0x88
    float m_GroundScale;       // +0x8C
    int32_t m_Unknown90;
    float m_MarkInterval;      // +0x94
    int32_t m_MarkWhen;        // +0x98, when it shoots itself: 0x14031D520
    int32_t m_Unknown9C;
    int32_t m_ShakeWhen;       // +0xA0, when it shakes the camera
    BulletSound m_Begins;      // +0xA4
    BulletSound m_Flies;       // +0xAC
    BulletSound m_Expires;     // +0xB4
    BulletSound m_Hurts;       // +0xBC
    BulletSound m_GuardHeld;   // +0xC4
    BulletSound m_GuardBroken; // +0xCC
    BulletSound m_UnknownD4;
    BulletSound m_MeetsLevel;  // +0xDC
    BulletSound m_IsDestroyed; // +0xE4
};

static_assert(offsetof(BulletAbility, m_Life) == 0x2C && offsetof(BulletAbility, m_Size) == 0x54);
static_assert(offsetof(BulletAbility, m_Begins) == 0xA4 && offsetof(BulletAbility, m_IsDestroyed) == 0xE4 && sizeof(BulletAbility) == 236);

/** @brief An effect by its number, none below 1. */
struct BulletEffect
{
    int32_t m_Number;
    float m_Scale;
    float m_Unknown08;
    float m_Color[3]; // as the eye sees it, 0 to 1
};

/** @brief How a bullet looks. Read in 0x140321780, 0x140321FE0, 0x140322760 and 0x140321CF0. */
struct BulletLook
{
    static constexpr size_t kFlying = 4;

    int32_t m_Number;
    int32_t m_BeginNumber; // +0x04, the effect where it begins
    float m_BeginScale;
    float m_BeginAhead;    // +0x0C, metres
    float m_Unknown10;
    float m_BeginColor[3]; // +0x14
    float m_Unknown20[8];
    int32_t m_FlyingNumbers[kFlying]; // +0x40, those that go along
    float m_FlyingScales[kFlying];    // +0x50
    float m_FlyingColors[3][kFlying]; // +0x60, red, green and blue of each
    float m_Unknown90[8];
    BulletEffect m_Expires;           // +0xB0
    uint8_t m_UnknownC8[28];
    BulletEffect m_Hurts;             // +0xE4
    uint8_t m_UnknownFC[28];
    BulletEffect m_GuardHeld;         // +0x118
    uint8_t m_Unknown130[28];
    BulletEffect m_GuardBroken;       // +0x14C
    uint8_t m_Unknown164[80];
    int32_t m_LevelNumber;            // +0x1B4, where it meets the level
    int32_t m_LevelByNormal;          // +0x1B8, stands on the wall, or else along the way
    float m_LevelScale;               // +0x1BC
    float m_Unknown1C0;
    float m_LevelColor[3];            // +0x1C4
    uint8_t m_Unknown1D0[28];
    BulletEffect m_IsDestroyed;       // +0x1EC
    uint8_t m_Unknown204[28];
};

static_assert(offsetof(BulletLook, m_FlyingNumbers) == 0x40 && offsetof(BulletLook, m_Expires) == 0xB0);
static_assert(offsetof(BulletLook, m_Hurts) == 0xE4 && offsetof(BulletLook, m_GuardHeld) == 0x118 && offsetof(BulletLook, m_GuardBroken) == 0x14C);
static_assert(offsetof(BulletLook, m_LevelNumber) == 0x1B4 && offsetof(BulletLook, m_IsDestroyed) == 0x1EC && sizeof(BulletLook) == 544);

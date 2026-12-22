#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "game/ActionCommands.h"
#include "game/DamageInfo.h"
#include "game/HitStop.h"
#include "game/WeaponSpec.h"

namespace snow::command
{

/** @brief The game stops for a moment, as if a blow had met. 0x14067C070 (read). */
struct StopForHit
{
    static constexpr uint32_t kType = 153;

    uint32_t m_Type;
    float m_Seconds; // the first of a HitStopSpec
    float m_OtherSeconds;
    float m_Rate;
    float m_OtherRate;
    uint8_t m_Unknown14;
    uint8_t m_bAlways;
    uint8_t m_Unknown16; // 1: the number at 0x14435AF10 becomes 3
};

static_assert(offsetof(StopForHit, m_bAlways) == 21);

/** @brief The game goes slower, or as usual again. Class name from RTTI; 0x14067BCB0 (read). */
struct SetGameSpeed
{
    static constexpr uint32_t kType = 154;

    uint32_t m_Type;
    float m_Rate;
    float m_Seconds; // until it goes that fast
    uint8_t m_Unknown0C; // 1 and 2
    uint8_t m_Until;     // a GameSpeed::Until
};

/** @brief How fast the motions go, by how easy the weapon is for the player: 0x14067CD70 (read). */
struct MotionSpeedBySwingLevel
{
    static constexpr uint32_t kType = 61;

    uint32_t m_Type;
    float m_Speeds[snow::WeaponSwingPackage::kLevels];
};

/** @brief Turns the body to whom the player aims at. Class name from RTTI; 0x14069CE90 and 0x140555580 (read). */
struct RotateToActionTarget
{
    static constexpr uint32_t kType = 88;

    uint32_t m_Type;
    float m_Speed;  // radians in a second
    float m_Frames; // for so long
    float m_Pitch;  // not when the target is further up or down
    float m_Reach;  // or further away; below 0 for any
    uint8_t m_bUnknown14;
    uint8_t m_bByStick; // or to where the stick points, if that is quite elsewhere
};

/** @brief What hits may do to the actor, from now on. Class name from RTTI; 0x14067B360 (read). See snow::HitAnswer. */
struct DamageHitStatus
{
    static constexpr uint32_t kType = 131;

    enum class Scope : uint8_t
    {
        Action = 0,
        State = 1,
        Nothing = 2, // the command does nothing
    };

    uint32_t m_Type;
    float m_Frames; // 0 in all of the game's files
    Scope m_Scope;
    uint32_t m_Answers;
};

/** @brief How much the actor falls during the action. Class name from RTTI; 0x14067BD00 (read). */
struct GravityControl
{
    static constexpr uint32_t kType = 84;

    uint32_t m_Type;
    float m_Rate;
};

/** @brief What may cut the action short, from now on. 0x1406982B0 (read). See snow::ActionCancel. */
struct SetCancel
{
    static constexpr uint32_t kType = 105;

    enum class Scope : uint8_t
    {
        Action = 0,
        State = 1,
        Nothing = 2, // the command does nothing
    };

    uint32_t m_Type;
    uint8_t m_What;
    uint8_t m_By;
    uint8_t m_bValue;
    Scope m_Scope;
};

/** @brief Where something of an action is: a hit or an effect. The names are ours; read in 0x140619A00. */
struct ActionPlace
{
    enum class Owner : uint8_t
    {
        Actor = 0,
        Waist = 1, // the actor's axes in the middle of its body
        Bone = 2,
        Part = 3, // one of the places of a player: PlayerPart
    };

    float m_Offset[3];       // along the owner's axes
    float m_WeaponOffset[3]; // the same, but as parts of how long the weapon is
    tp::fnd::RelPtr<char> m_Bone;
    int32_t m_Part;
    uint8_t m_bStays; // where it was in the first frame
    Owner m_Owner;
    uint8_t m_Filler22[2];
    float m_FloorAbove;
    float m_FloorBelow;
    uint8_t m_bOnFloor;
    uint8_t m_Unknown2D[3];
    float m_Angles[3];
    uint8_t m_Unknown3C[28];
};

static_assert(offsetof(ActionPlace, m_Bone) == 0x18 && offsetof(ActionPlace, m_Angles) == 0x30 && sizeof(ActionPlace) == 88);

/** @brief What a blow does to whom it meets. The names are ours; read in 0x140371D40, 0x140537470 and 0x14036F9B0. */
struct DamageHitSpec
{
    enum class Kind : uint8_t
    {
        First = 0,
        Second = 1, // what most blows of a weapon are
        Magic = 2,
    };

    float m_Unknown00;
    float m_Interval; // so many frames later it counts as a new blow
    float m_LifeRate; // of what the attacker is worth
    float m_EnduranceRate;
    float m_GuardRate;
    LeastDamage m_Least; // +0x14
    uint8_t m_Unknown20[8];
    float m_BloodAngles[3];      // +0x28, radians: how the blood that spurts out is turned, mostly like the blade
    float m_BloodAngleSpread[3]; // +0x34, by chance so much more or less
    uint8_t m_bOneBlow; // +0x40, however long it lasts
    uint8_t m_bOnlyOne; // DamageFlag_OnlyOne
    uint8_t m_Unknown42[2];
    Kind m_Kind;
    uint8_t m_Strength; // +0x45, 1 middle, 2 heavy
    uint8_t m_bBleeds; // +0x46
    uint8_t m_bBleedsWidely; // +0x47, of thrusts: an effect of its own
    uint8_t m_Unknown48;
    uint8_t m_Bullets; // +0x49, 1 one of them, 2 all
    uint8_t m_bSparesGuard;
    uint8_t m_bNoDefence;
    uint8_t m_bHitsAlways;
    uint8_t m_bUnknown800; // the flag of that number
    uint8_t m_AimsAt;      // +0x4E, 1 or 2: whoever the player aims at is asked first or spared; 1 also means that nobody else is asked
    uint8_t m_bNoTeams;
    float m_Size; // +0x50
    float m_Extent[3];
    float m_Ring; // +0x60
    uint8_t m_bHasRing;
    uint8_t m_Filler65[3];
    float m_Bonus; // +0x68
    uint8_t m_Unknown6C[8];
    float m_OwnPush[3]; // +0x74, moves the attacker: metres, seconds, and degrees to either side
    float m_ThrowForce; // +0x80
    float m_Unknown84;
    float m_ThrowAngles[3]; // +0x88, up, how much more or less, and to either side
    uint8_t m_Throw;        // +0x94, 1 or 2: DamageFlag_Throws, DamageFlag_ThrowsFar
    uint8_t m_Filler95[3];
    HitStopSpec m_Stop; // +0x98
    uint8_t m_UnknownB0[0x88];
    float m_SwingAngles[3]; // +0x138, radians: the third says to which side the ground is stained
};

static_assert(offsetof(DamageHitSpec, m_bOneBlow) == 0x40 && offsetof(DamageHitSpec, m_Bullets) == 0x49);
static_assert(offsetof(DamageHitSpec, m_Size) == 0x50 && offsetof(DamageHitSpec, m_Bonus) == 0x68);
static_assert(offsetof(DamageHitSpec, m_BloodAngles) == 0x28 && offsetof(DamageHitSpec, m_bBleeds) == 0x46);
static_assert(offsetof(DamageHitSpec, m_SwingAngles) == 0x138);
static_assert(offsetof(DamageHitSpec, m_ThrowForce) == 0x80 && offsetof(DamageHitSpec, m_Stop) == 0x98);

/** @brief One hit of a blow, from now on. Class name from RTTI; 0x14067B1D0 (read). */
struct DamageHit
{
    static constexpr uint32_t kType = 126;

    uint32_t m_Type;
    int32_t m_Id;    // by which EndDamageHit finds it
    int32_t m_Group; // the hits of one group are one blow; 0 for none
    uint8_t m_bForState;
    uint8_t m_Filler0D[3];
    ActionPlace m_Place;
    DamageHitSpec m_Spec;
};

static_assert(offsetof(DamageHit, m_Place) == 0x10 && offsetof(DamageHit, m_Spec) == 0x68);

/**
 * @brief How the blows of this action stain the ground. In retail it leaves command::ReserveGroundBloodParam::Work behind; 0x14067E2C0, and
 * 0x1401920A0 which goes by it (read). A pair of numbers below 0 leaves it to the table of whoever is hit.
 */
struct ReserveGroundBlood
{
    static constexpr uint32_t kType = 129;

    uint32_t m_Type;
    int32_t m_Count[2];  // +0x04, of one hit: the least and the most
    float m_Size[2];     // +0x0C
    float m_Radius[2];   // +0x14, metres from whoever is hit
    int32_t m_Limit;     // +0x1C, of the whole action; any number below 0
    uint8_t m_bAround;   // +0x20, to all sides, instead of towards the attacker
    uint8_t m_bBeginsAnew; // +0x21, those before it do not count for the limit
    uint8_t m_Filler22[2];
};

static_assert(offsetof(ReserveGroundBlood, m_bAround) == 0x20 && sizeof(ReserveGroundBlood) == 36);

/** @brief The end of the hits with an id, or of all. 0x14067B310 and 0x140561D30 (read). */
struct EndDamageHit
{
    static constexpr uint32_t kType = 130;

    uint32_t m_Type;
    int32_t m_Id; // all when it is not above 0
};

} // namespace snow::command

namespace snow
{

/** @brief Puts the commands for fighting into the table. */
void AddFightHandlers(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept;

/** @brief Carries out a flag that has to do with fighting. False for any other. Part of 0x14069AAB0 (read). */
bool RaiseFightFlag(ActorActionBody& Actor, const command::RaiseFlag& Raised) noexcept;

} // namespace snow

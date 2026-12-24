#pragma once

#include <cstddef>
#include <cstdint>

#include "game/ActorFace.h"
#include "game/HitStop.h"
#include "game/TargetSpec.h"
#include "game/WeaponSpec.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/xon/Bxon.h"

namespace snow
{

/** @brief Where a speed points while it grows. */
enum class SpeedDirection : uint8_t
{
    ByStick = 0,    // the whole speed turns with the stick at once
    ByFacing = 1,   // it goes where the actor looks
    Added = 2,      // the stick pushes, and what was there stays
    OfStage = 0xFF, // for an actor that leaves it to its numbers
};

/** @brief How somebody walks, runs or dashes. Lengths in metres, times in seconds, angles in radians. The names are ours. */
struct MoveStage
{
    float m_Speed;
    float m_Unknown04;
    float m_Acceleration;
    float m_Braking; // for what is faster than m_Speed
    float m_TurnSpeed;
    float m_TurnAcceleration; // 0: at once
    float m_TurnBraking;      // 0: at once
    SpeedDirection m_Direction;
    uint8_t m_Filler[3];
    float m_LeanFrom; // the turning speed from which the body leans (0x1406735C0, read), and up to which it leans more
    float m_LeanTo;
    float m_LeanAngle;
    float m_LeanRate;          // +0x2C, of the way there in a sixtieth of a second, and
    float m_LeanFullAngle;     // from none to this angle
    float m_LeanFurtherRate;   // so much is added on the way out,
    float m_LeanBackRate;      // or taken off on the way back
    float m_LeanLeastSpeed;    // +0x3C
    float m_LeanSideStep;      // how far the body goes to the side with it
    uint8_t m_bLeanBackEvenly; // the way back does not slow down with the angle
    uint8_t m_Filler45[3];
    float m_StickLength; // from which the stick asks for it
};

static_assert(sizeof(MoveStage) == 76);

/** @brief The same for what can turn round on the spot: running and dashing. */
struct RunStage : MoveStage
{
    // For turning round (0x1406A34C0, 0x1406A2670, 0x1406AAEE0, read).
    float m_TurnRoundSpeed; // +0x4C, so fast it has to be; 0: it never turns round
    float m_StopBraking;    // +0x50, 0x14066EE70: instead of m_Braking while a dash turns round
    float m_TurnRoundAngle; // the stick goes straight to the other side: no further off than half of this
    float m_TurnRoundTime;  // and in this time
    float m_TurnRoundStick; // until it is out so far
};

static_assert(sizeof(RunStage) == 96);

/** @brief A jump: how fast it begins, and what becomes of the stage above it in the air. */
struct AirStage
{
    float m_JumpSpeed; // upwards
    float m_SpeedRate;
    float m_Acceleration;
    float m_Braking;
    float m_TurnRate;
    float m_TurnAccelerationRate;
    float m_TurnBrakingRate;
    SpeedDirection m_Direction;
    uint8_t m_Filler[3];
    float m_LateTime; // how long after leaving the ground it may still begin; of a second jump, how long the first one has to last
};

static_assert(sizeof(AirStage) == 36);

/** @brief How somebody turns the head to what there is to look at. Angles in radians but for the limits. Read in 0x140622280. */
struct NeckSpec
{
    static constexpr size_t kTargetKinds = 9;

    /** @brief From where on something is not looked at; 0 or less for no limit. */
    struct Limit
    {
        float m_Distance;
        float m_Yaw;   // degrees from straight ahead, to either side
        float m_Pitch; // and up or down
    };

    float m_MovingYaw;            // how far to either side while walking, running or dashing
    float m_YawMax;               // and otherwise to the left
    float m_YawMin;               // and to the right, below 0
    float m_PitchMin;             // up, below 0
    float m_PitchMax;             // down
    float m_LeastRate;            // the share of the way in 1/60 s: this one
    float m_GreatestRate;         // up to this one
    float m_LeastAngle;           // when the way is so long
    float m_GreatestAngle;        // or so long
    float m_ReturnRate;           // straight ahead again
    Limit m_Limits[kTargetKinds]; // by player_neck_controller::Target
};

static_assert(sizeof(NeckSpec) == 148);

/**
 * @brief How a character moves: a row of player_spec_app.bxon. The vtable of the class that reads it is called snow::RunnerSpecWork, and
 * its places here are those behind the name, as in the code. Whoever carries something walks and runs by a stage of its own; which one is
 * read in 0x140670890 and 0x1406708D0.
 */
struct RunnerSpec
{
    tp::xon::hash_utf8_ptr m_Name; // "nierB"

    float m_WaistHeight; // +0x00, the middle of the sphere that keeps it off the walls
    float m_Radius;      // +0x04, of that sphere
    float m_ActorRadius; // +0x08, of the same sphere for other actors
    float m_Gravity;               // +0x0C, in times of the earth's
    float m_StopTime;              // +0x10, how long the stick has to be let go
    float m_CameraTurnSpeed_maybe; // +0x14, 0x14066E0A0 for one that turns with the camera
    float m_LeanEndRate;           // +0x18, how the body comes upright when it does not turn
    float m_LeanSideRate;          // +0x1C, how it follows the lean to the side
    float m_LeanTurnRate;          // +0x20, how fast the lean sees the turning
    float m_FastDashTime;          // +0x24, after so long a dash is a fast one (0x14069F400)
    float m_DashTime;              // +0x28, after so long a run becomes a dash (0x14069F340)
    uint8_t m_bNoDashArmed;        // +0x2C, but not with a weapon in the hand
    uint8_t m_Filler2D[3];
    MoveStage m_Walk;              // +0x30
    MoveStage m_WalkCarrying[4];   // +0x7C
    MoveStage m_WalkHolding_maybe; // +0x1AC
    RunStage m_Run;                // +0x1F8
    RunStage m_RunCarrying[3];     // +0x258
    RunStage m_RunHolding_maybe;   // +0x378
    RunStage m_Dash;               // +0x3D8
    RunStage m_FastDash;           // +0x438
    uint8_t m_Unknown498[332];
    float m_HighFall;              // +0x5E4, metres down from which a fall is a deep one
    AirStage m_Jump;               // +0x5E8
    AirStage m_SecondJump;         // +0x60C
    AirStage m_DashJump;           // +0x630
    AirStage m_FastDashJump;       // +0x654
    AirStage m_SecondDashJump;     // +0x678
    AirStage m_SecondFastDashJump; // +0x69C
    AirStage m_CarryingJump;       // +0x6C0
    AirStage m_RoomJump;           // +0x6E4, for ActionMode::Room
    AirStage m_OtherJump;          // +0x708, for ActionMode::Other
    uint8_t m_Unknown72C[96];      // the feet that find the ground, from +0x788 on
    float m_FootDepth_maybe;       // +0x78C, how far under a foot the ground is looked for
    uint8_t m_Unknown790[192];     //
    NeckSpec m_Neck;               // +0x850
};

static_assert(sizeof(RunnerSpec) == 2284);

/** @brief How a character takes hits: another row of player_spec_app.bxon. The names are ours, by who asks for them. */
struct DamageSpec
{
    /** @brief One of the balls that make up the body for a hit: at a bone, moved along its axes. Read in 0x1406BBA50 and 0x140619430. */
    struct HitBall
    {
        float m_Radius;
        float m_Offset[3];
        float m_Angles_maybe[3]; // 0 in the file
        tp::fnd::RelPtr<char> m_Bone;
        uint32_t m_Unknown20[15]; // the same in all of them
    };

    static_assert(sizeof(HitBall) == 92);

    tp::xon::hash_utf8_ptr m_Name;

    float m_UnhittableTime; // +0x00, seconds after an electric hit: 0x1406C7B90
    float m_Unknown04;
    int32_t m_BallCount; // +0x08
    tp::fnd::RelPtr<HitBall> m_Balls;
    float m_GuardAngle;  // +0x10, the whole of it: 0x140670F30
    float m_InTimeAngle; // +0x14, the same for a guard just in time: 0x1406B2620
    HitStopSpec m_InTimeStops[3];  // +0x18, after that guard: of a light, a middle and a heavy blow (0x140593230),
    float m_InTimePush;            // +0x60, how fast whoever has struck goes back,
    float m_InTimePushFades;       // +0x64
    uint8_t m_bInTimePushReplaces; // +0x68, or is that added to where they are pushed already?
    uint8_t m_Filler69[3];
    int32_t m_LeastEndurance[3]; // +0x6C, that its blows take, by the kind of weapon: 0x140670BD0
};

static_assert(sizeof(DamageSpec) == 128 && offsetof(DamageSpec, m_InTimePush) == 0x60 + sizeof(tp::xon::hash_utf8_ptr));

/** @brief A place on a player, for weapons, effects and what is carried: a bone, and from there a way and a turn. Read in 0x1406BB070. */
struct PlayerPart
{
    /** @brief Those that the code names. */
    enum Number : int32_t
    {
        Number_Hand = 200,    // "RightWeapon"
        Number_Sheathe = 201, // "RightSheathe"
    };

    enum class Owner : uint8_t
    {
        Player = 0,
        Weapon = 1,
        Book = 2,
    };

    int32_t m_Number;
    tp::fnd::RelPtr<char> m_Bone; // none: the place of the owner
    float m_Offset[3];            // along the axes of the bone
    float m_Angles[3];            // degrees, about x first, then y, then z
    uint8_t m_bUpright;           // with the axes of the owner instead of the bone's
    Owner m_Owner;
    uint8_t m_Filler[2];
};

static_assert(sizeof(PlayerPart) == 36);

/** @brief The places of one player or of one kind of clothes. */
struct PlayerParts
{
    tp::xon::hash_utf8_ptr m_Name; // "nier_common"
    int32_t m_Count;
    tp::fnd::RelPtr<PlayerPart> m_Parts;
};

static_assert(sizeof(PlayerParts) == 16);

/** @brief What a player in other clothes has of its own: the name of a row, by that of the model. Read in 0x1406AB5D0. */
struct PlayerClothes
{
    tp::xon::hash_utf8_ptr m_Model; // "NIER-COSC011"
    tp::fnd::RelPtr<char> m_Row;
};

static_assert(sizeof(PlayerClothes) == 12);

/** @brief Which rows of the tables make up a player, by their names: +0x2C of a PlayerSeed names a row. 208 bytes, read in 0x1406CCE20. */
struct PlayerSetup
{
    tp::xon::hash_utf8_ptr m_Name; // "PlayerBoy"
    uint32_t m_Unknown08[2];
    tp::fnd::RelPtr<char> m_Runner; // the name of a RunnerSpec
    tp::fnd::RelPtr<char> m_Damage; // +0x14, and of a DamageSpec
    uint32_t m_Unknown18;
    tp::fnd::RelPtr<char> m_Target; // of a PlayerTargetSpec
    tp::fnd::RelPtr<char> m_Parts;  // +0x20, of PlayerParts
    uint32_t m_Unknown24[3];
    uint32_t m_PartsOfClothesCount; // +0x30, and their PlayerParts, which go first
    tp::fnd::RelPtr<PlayerClothes> m_PartsOfClothes;
    uint8_t m_Unknown38[16];
    tp::fnd::RelPtr<char> m_ClothesSound; // +0x48, "kaine_def": the switch "costume" of the sound engine, but for the clothes in the list
    uint32_t m_ClothesSoundCount;
    tp::fnd::RelPtr<PlayerClothes> m_ClothesSounds;
    uint8_t m_Unknown54[52];
    FaceSpec m_Face; // +0x88
};

static_assert(offsetof(PlayerSetup, m_ClothesSound) == 0x48 && offsetof(PlayerSetup, m_Face) == 0x88 && sizeof(PlayerSetup) == 208);

/** @brief What a kind of weapon changes about a hit on a kind of enemy. The names are ours, by who asks for them. */
struct HitRates
{
    float m_Unknown00;
    float m_Life;
    float m_StopRate; // of HitStopSpec: how fast the time goes, and
    float m_StopTime; // for how long
    float m_EffectSize;  // +0x10, of what is seen where it meets, and
    float m_EffectSpeed; // how fast it goes
    float m_BloodSize; // +0x18, of what spurts out: 0x1401920A0
    tp::fnd::RelPtr<char> m_Shake; // of the camera, instead of the one that the blow has
    tp::fnd::RelPtr<char> m_Pad;
    float m_BlurLength; // +0x24, away from the place of the hit
    float m_BlurStrength;
    float m_Unknown2C;
    float m_BlurSeconds; // +0x30
    float m_Unknown34;
    tp::fnd::RelPtr<char> m_SoftSound; // +0x38
    tp::fnd::RelPtr<char> m_HardSound;
};

static_assert(offsetof(HitRates, m_BloodSize) == 0x18 && sizeof(HitRates) == 64);

/** @brief What is the same for all who can be played. The names are ours. */
struct PlayerCommonSpec
{
    static constexpr size_t kWeaponKinds = 4; // one more than there are

    /** @brief One set for the usual blow, and one for the blow that makes the combo reach its next grade. */
    struct RatesOfEnemy
    {
        HitRates m_Usual[kWeaponKinds];
        HitRates m_NextGrade[kWeaponKinds];
    };

    static constexpr size_t kPlayerWeaponKinds = 3;
    static constexpr size_t kWeaponSizes = 3;

    // For the sound engine: three groups, and what the weapon in the hand is in each of them. 0x1406AC370 (read).
    tp::fnd::RelPtr<char> m_WeaponKindSwitch;  // "weapon_kind"
    tp::fnd::RelPtr<char> m_WeaponSpeedSwitch; // "weapon_speed"
    tp::fnd::RelPtr<char> m_WeaponSizeSwitch;  // "weapon_size"
    tp::fnd::RelPtr<char> m_WeaponKinds[kPlayerWeaponKinds];
    tp::fnd::RelPtr<char> m_WeaponSpeeds[WeaponSwingPackage::kLevels];
    tp::fnd::RelPtr<char> m_WeaponSizes[kWeaponSizes];

    float m_LongPress;     // +0x4C, frames after which a button counts as held
    float m_LongPressView; // +0x50, the same of the button for the view
    uint8_t m_Unknown054[12];
    float m_DodgeFrontWidth; // +0x60, radians: how far to the side a dodge still counts as one to the front
    uint8_t m_Unknown064[8];

    // When there is not enough power for a magic: 0x1406CA720.
    float m_NoMagicSeconds;                // +0x6C, until all this comes again
    tp::fnd::RelPtr<char> m_NoMagicScreen; // for the whole picture
    tp::fnd::RelPtr<char> m_NoMagicMotion; // of the book, like the next
    tp::fnd::RelPtr<char> m_NoMagicFlash;
    tp::fnd::RelPtr<char> m_NoMagicSound;
    uint8_t m_Unknown080[300];

    /** @brief What is heard besides when a guard has held and no more than this share of it is left. */
    struct GuardLeft
    {
        tp::fnd::RelPtr<char> m_Sound;
        float m_Share;
    };

    tp::fnd::RelPtr<char> m_GuardSounds[4]; // +0x1AC, of a light, a middle and a heavy blow and of magic: 0x1406C7B90
    int32_t m_GuardLeftCount;               // +0x1BC
    tp::fnd::RelPtr<GuardLeft> m_GuardLeft;
    uint8_t m_Unknown1C4[236];
    int32_t m_GroundBlood[2]; // +0x2B0, two kinds of decals, by chance: 0x1406B7820
    uint8_t m_Unknown2B8[64];

    /** @brief How the player lights up who has used a thing: at once, and as long as it works. 0x1406C9890 */
    struct ItemFlash
    {
        tp::fnd::RelPtr<char> m_AtOnce;
        tp::fnd::RelPtr<char> m_Lasting;
    };

    static constexpr size_t kBenefits = 8;

    ItemFlash m_ItemFlashes[kBenefits]; // +0x2F8, by what the thing does
    RatesOfEnemy m_ToEnemy;  // +0x338
    RatesOfEnemy m_ToSlot53; // +0x538, for those whose slot 53 says yes
};

static_assert(offsetof(PlayerCommonSpec, m_DodgeFrontWidth) == 0x60 && offsetof(PlayerCommonSpec, m_NoMagicSeconds) == 0x6C && offsetof(PlayerCommonSpec, m_GuardSounds) == 0x1AC &&
              offsetof(PlayerCommonSpec, m_GroundBlood) == 0x2B0 &&
              offsetof(PlayerCommonSpec, m_ToEnemy) == 0x338 && offsetof(PlayerCommonSpec, m_ToSlot53) == 0x538);

/** @brief A row of the table by which PlayerSetup names it; the file has one. */
struct PlayerTargetSpec
{
    tp::xon::hash_utf8_ptr m_Name;
    TargetSpec m_Spec;
};

static_assert(sizeof(PlayerTargetSpec) == 0xBC);

/** @brief The payload of player_spec_app.bxon. The type name and id are the file's. */
struct PlayerSpecPackage
{
    static constexpr uint32_t kTypeId = 0x6C7EA895;

    uint32_t m_RunnerCount;
    tp::fnd::RelPtr<RunnerSpec> m_Runners; // by hash, like every table here
    uint32_t m_DamageCount;
    tp::fnd::RelPtr<DamageSpec> m_Damages;
    uint32_t m_Unknown10[2]; // one more table
    uint32_t m_TargetCount;  // +0x18
    tp::fnd::RelPtr<PlayerTargetSpec> m_Targets;
    uint32_t m_PartsCount;                 // +0x20
    tp::fnd::RelPtr<PlayerParts> m_Parts;
    uint32_t m_Unknown28[6]; // and three more
    uint32_t m_SetupCount;   // +0x40
    tp::fnd::RelPtr<PlayerSetup> m_Setups;
    PlayerCommonSpec m_Common; // +0x48
};

static_assert(offsetof(PlayerSpecPackage, m_Common) == 0x48);

} // namespace snow

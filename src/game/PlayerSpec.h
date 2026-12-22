#pragma once

#include <cstdint>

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
    float m_Lean2C[4];
    float m_LeanLeastSpeed; // +0x3C
    float m_Unknown40;
    uint8_t m_Lean44;
    uint8_t m_Filler45[3];
    float m_StickLength; // from which the stick asks for it
};

static_assert(sizeof(MoveStage) == 76);

/** @brief The same for what can turn round on the spot: running and dashing. */
struct RunStage : MoveStage
{
    float m_Unknown4C;
    float m_StopBraking; // +0x50, 0x14066EE70: instead of m_Braking when a dash is called off
    float m_TurnAngle_maybe;
    float m_Unknown58;
    float m_Unknown5C;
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
    float m_Unknown08;
    float m_Gravity;               // +0x0C, in times of the earth's
    float m_StopTime;              // +0x10, how long the stick has to be let go
    float m_CameraTurnSpeed_maybe; // +0x14, 0x14066E0A0 for one that turns with the camera
    float m_LeanTime;              // +0x18
    float m_Unknown1C[5];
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
    AirStage m_Unknown6C0[3];      // of those who carry something
    uint8_t m_Unknown72C[440];
};

static_assert(sizeof(RunnerSpec) == 2284);

/** @brief Which rows of the tables make up a player, by their names: +0x2C of a PlayerSeed names a row. 208 bytes, read in 0x1406CCE20. */
struct PlayerSetup
{
    tp::xon::hash_utf8_ptr m_Name; // "PlayerBoy"
    uint32_t m_Unknown08[2];
    tp::fnd::RelPtr<char> m_Runner; // the name of a RunnerSpec
    uint8_t m_Unknown14[188];
};

static_assert(sizeof(PlayerSetup) == 208);

/** @brief The payload of player_spec_app.bxon. The type name and id are the file's. */
struct PlayerSpecPackage
{
    static constexpr uint32_t kTypeId = 0x6C7EA895;

    uint32_t m_RunnerCount;
    tp::fnd::RelPtr<RunnerSpec> m_Runners; // by hash, like every table here
    uint32_t m_Unknown08[14];              // seven more tables
    uint32_t m_SetupCount;                 // +0x40
    tp::fnd::RelPtr<PlayerSetup> m_Setups;
};

} // namespace snow

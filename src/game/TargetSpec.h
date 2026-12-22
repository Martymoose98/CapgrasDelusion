#pragma once

#include <cstddef>

namespace snow
{

/** @brief The numbers by which the player's targets are found: a row in the fourth table of player_spec_app.bxon. The names are ours. */
struct TargetSpec
{
    /** @brief Round a point beside the player. */
    struct Reach
    {
        float m_Radius;
        float m_KeepRadius; // of the one that was the target before
        float m_Offset[3];
    };

    /** @brief How much it is worth to be straight ahead: the best within the first angle, the worst beyond the second. Radians. */
    struct ByAngle
    {
        float m_Up[2];
        float m_Down[2];
        float m_Side[2];
        float m_WorstPitch;
        float m_BestPitch;
        float m_WorstYaw;
        float m_BestYaw;
    };

    struct ByDistance
    {
        float m_Metres[2];
        float m_Worst;
        float m_Best;
    };

    // Of each two the first is for the player's own camera, the second for any other.
    float m_StickWinsAngle;     // the stick has to point so far away from the target to turn a blow by itself: 0x14069CE90
    Reach m_Reaches[2];         // +0x04
    ByAngle m_ByAngle[2];       // +0x2C
    ByDistance m_ByDistance[2]; // +0x7C
    float m_SameHeightFactor;   // +0x9C, both on the ground or both in the air
    float m_OtherHeightFactor;  // +0xA0
    float m_AttackerSeconds;    // +0xA4
    float m_StickAngle;         // +0xA8
    float m_LastHitSeconds;     // +0xAC
    float m_LastTargetSeconds;  // +0xB0
};

static_assert(offsetof(TargetSpec, m_ByAngle) == 0x2C && offsetof(TargetSpec, m_ByDistance) == 0x7C && sizeof(TargetSpec) == 0xB4);

} // namespace snow

#pragma once

#include <cstdint>

/**
 * @brief A row of <map>_camera.ctfl: how the camera is while a script wants it so. The numbers are read in 0x140346B30; the names are ours,
 * angles are in degrees and lengths in metres.
 */
struct CameraStatus
{
    static constexpr uint32_t kVersion = 102;

    /** @brief Which camera it is about. */
    enum class Kind : int32_t
    {
        Free = 0,        // CSnowCamera, behind the player
        LooksAtHim = 1,  // CFixPositionCamera, from m_Place at the player
        LooksAhead = 2,  // the same, along m_Pitch and m_Yaw
    };

    Kind m_Kind;
    int32_t m_Unknown04;  // 0 in all rows of the first village
    float m_PitchRange;   // +0x08, to either side of m_Pitch; half a turn and more is no limit
    float m_Pitch;        // +0x0C, looking down is positive
    float m_Unknown10;    // 0 and 20
    float m_YawRange;     // +0x14, to either side of m_Yaw
    float m_Yaw;          // +0x18
    float m_Unknown1C;    // 0 and 20
    float m_Distance;     // +0x20, 0 leaves it as it is
    float m_TargetHeight; // +0x24, over the player's feet for LooksAtHim, over what it looks at for the free one
    float m_View;         // +0x28, how much it sees from top to bottom, 0 leaves it as it is
    int32_t m_Unknown2C;  // goes to +0x384 of the camera
    float m_Place[3];     // +0x30
};

static_assert(sizeof(CameraStatus) == 60);

#pragma once

#include <cstddef>
#include <cstdint>

#include "game/CActor.h"
#include "game/CCamera.h"
#include "game/PlayerInput.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/** @brief How a stick turns the camera about one axis. 52 bytes; the names are ours. */
struct CameraRotateParam
{
    float m_DeadZone;
    float m_Unknown04;
    float m_TopSpeed; // degrees a second
    float m_SpeedUp;  // seconds until the camera turns with all of it
    float m_Unknown10[3];
    float m_SlowDown; // seconds until it stands
    float m_Unknown20[5];
};

static_assert(sizeof(CameraRotateParam) == 52);

/**
 * @brief How the camera follows in one situation. A value of -10000 is left to the record's base stage. The places are those in 0x140649300
 * (read), the names ours.
 */
struct CameraStage
{
    static constexpr float kNotSet = -10000.0f;

    uint8_t m_Unknown00[4];
    float m_DistanceOffset;  // +0x04, metres on top of the distance that the scene or a script sets
    float m_DistanceSeconds; // +0x08, until it is there
    uint8_t m_Unknown0C[12];
    float m_TargetOffset[3]; // +0x18, from the feet to what it looks at
    uint8_t m_Unknown24[20];
    float m_FarthestLag; // +0x38, metres that what it looks at may be behind the player: 0x140654290 (read)
    uint8_t m_Unknown3C[32];
    float m_Pitch;        // +0x5C, degrees, looking down is positive
    float m_LowestPitch;  // +0x60
    float m_HighestPitch; // +0x64
    uint8_t m_Unknown68[20];
    CameraRotateParam m_Yaw;           // +0x7C
    CameraRotateParam m_PitchRotation; // +0xB0
    float m_NarrowestView;             // +0xE4, degrees, and up to +0xF0: beyond these, stages change neither view nor distance
    float m_WidestView;
    float m_LeastDistance;
    float m_GreatestDistance;
    uint8_t m_UnknownF4[300];
};

static_assert(sizeof(CameraStage) == 544);
static_assert(offsetof(CameraStage, m_NarrowestView) == 0xE4);

/** @brief One of the two in the file, copied as it is to +0x540 of the camera. 0x140657450 (read). */
struct CameraRecord
{
    static constexpr uint32_t kSets = 12;
    static constexpr uint32_t kStages = 4; // standing, walking, running and dashing

    struct Set
    {
        float m_Unknown000;
        uint8_t m_Unknown004[4];
        CameraStage m_Stages[kStages];
    };

    tp::fnd::RelPtr<char> m_Name; // "snow_camera_base"; "boy_camera_base" has what is different for the first Nier
    CameraStage m_Base;           // for whatever a set leaves open
    Set m_Sets[kSets];
};

static_assert(sizeof(CameraRecord) == 26756);

/** @brief The payload of game_camera_param.bxon, as far as it is read. The type name and id are the file's. */
struct GameCameraParam
{
    static constexpr uint32_t kTypeId = 0x482ED3C0;

    uint8_t m_Unknown0000[8208];
    float m_Radius; // of the camera itself. Retail's pointer to all this, 0x1432E82C0, begins here.
    uint8_t m_Unknown2014[84];
    uint32_t m_RecordCount;
    tp::fnd::RelPtr<CameraRecord> m_Records;
};

static_assert(sizeof(GameCameraParam) == 8304);

/**
 * @brief The camera behind the player, turned by the right stick or the mouse. Class name from RTTI (vtable 0x140C82270, 54 functions, over
 * CFreeCamera). Only its main lines are built: it looks at a point above the player's feet from the distance for standing, turns at
 * retail's speeds and between retail's limits, and stays in front of walls. Retail's (0x14064B110 and what it calls, 80 KB) also lags and
 * swings after the player, comes nearer when it looks up, changes with every action, and keeps an enemy in sight.
 */
class CSnowCamera final : public CCamera
{
public:
    /** @brief 0x14511D640. */
    static CSnowCamera& GetInstance(void);

    /** @brief The records. Retail loads them with the game's other parameters. */
    void LoadFiles(void);
    bool AreFilesLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }
    void Finalize(void) noexcept;

    /** @brief Whom it follows, beginning from behind. 0x140648FA0 (read in parts). */
    void Follow(const CActor& Actor, bool IsBoy);

    /** @brief Turns it by the stick and the mouse. In retail part of slot 8, 0x140648880 (read). */
    void Turn(const PlayerInput& Input, float Seconds) noexcept;

    void Calculate(bool IsActive) override;

    float GetYaw(void) const noexcept { return m_Yaw; }
    float GetPitch(void) const noexcept { return m_Pitch; }

private:
    /** @brief One axis of the stick, which takes a moment to have its effect. */
    struct Turning
    {
        float m_Speed = 0.0f; // radians a second

        float Update(float Stick, const CameraRotateParam& Param, float Seconds) noexcept;
    };

    /** @brief The numbers for standing. The first Nier has another record over the one for all. 0x140648D80, 0x140657450 (read). */
    void ReadStage(bool IsBoy);

    /** @brief Nearer to its target when something is in between. 0x1403426F0 (read), but that retail's goes back from a wall slowly. */
    tp::K_MATH::CVector StayInFrontOfWalls(tp::K_MATH::CVector Target, tp::K_MATH::CVector Eye) const noexcept;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    CActor::Handle m_Followed; // +0xCF04
    CameraStage m_Stage = {};  // +0x760, and a pointer to the one in use at +0x6DC0
    bool m_bHasStage = false;
    float m_Radius = 0.25f; // what 0x1406481E0 says without a file
    float m_Yaw = 0.0f;     // radians
    float m_Pitch = 0.0f;   // radians
    Turning m_YawTurning;
    Turning m_PitchTurning;
};

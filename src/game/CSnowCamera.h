#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "game/ActionCamera.h"
#include "game/ActorActionBody.h"
#include "game/CCamera.h"
#include "game/CameraStatus.h"
#include "game/LerpParameter.h"
#include "game/PlayerInput.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/** @brief How the stick turns the camera about one axis. Rates are shares of what is left in a sixtieth of a second. 0x140647460 (read). */
struct CameraRotateParam
{
    float m_DeadZone;    // of the stick; what is left of it counts from 0 to 1
    int32_t m_Unhurried; // frames until a stick that is let go has its effect
    float m_Unknown08;   // 130 and 90; nothing was seen to read what the camera makes of it
    float m_Rate;        // +0x0C, to the speed that the stick asks for
    float m_RateSeconds; // until this rate is the one that counts, after another stage
    float m_RateCurve;
    float m_TurnBackRate; // +0x18, when the stick points the other way
    float m_LetGoRate;    // +0x1C, to a stop
    float m_LetGoSeconds;
    float m_LetGoCurve;
    float m_Unknown28[3];
};

static_assert(sizeof(CameraRotateParam) == 52);

/** @brief How the camera turns after a player who looks elsewhere. 0x14064C4D0 (read). Angles in degrees. */
struct CameraSwingParam
{
    float m_Delay;      // seconds
    float m_YawOutside; // it begins from here on,
    float m_PitchOutside;
    float m_YawInside; // and ends so near to it
    float m_PitchInside;
    float m_YawRate; // +0x14, the share of what is left in a sixtieth of a second,
    float m_PitchRate;
    float m_YawSpeed; // +0x1C, but no more degrees a second than this
    float m_PitchSpeed;
    float m_YawSpeedRate; // +0x24, how that speed is reached
    float m_PitchSpeedRate;
    float m_StartRate; // +0x2C, how the whole begins
    float m_StopRate;  // +0x30, and how it ends
    int32_t m_Unknown34;
};

static_assert(sizeof(CameraSwingParam) == 56);

/**
 * @brief How the camera follows in one situation. A value of -10000 is left to the record's base stage. The places are those in 0x140649300
 * and the functions that use them (read), the names ours.
 */
struct CameraStage
{
    static constexpr float kNotSet = -10000.0f;

    float m_DistanceRate;
    float m_DistanceOffset; // +0x04, metres on top of the distance that the scene or a script sets
    float m_DistanceSeconds;
    float m_DistanceCurve;
    float m_DistanceScale;   // +0x10
    float m_GreatestOfAll;   // +0x14
    float m_TargetOffset[3]; // +0x18, from the feet to what it looks at
    float m_OffsetSeconds;
    float m_OffsetCurve;
    float m_FollowRate; // +0x2C, how what it looks at comes after the player
    float m_FollowSeconds;
    float m_FollowCurve;
    float m_FarthestLag; // +0x38, metres that it may be behind
    float m_LagSeconds;
    float m_LagCurve;
    float m_HeightRateNear; // +0x44, the same for its height, by how far that is off,
    float m_HeightRateFar;
    float m_HeightNear; // +0x4C, from here
    float m_HeightFar;  // to there
    float m_HeightSeconds;
    float m_HeightCurve;
    float m_Pitch;        // +0x5C, degrees, looking down is positive
    float m_LowestPitch;  // +0x60
    float m_HighestPitch; // +0x64
    float m_Unknown68[2];
    float m_ResetSeconds; // +0x70, when it goes back behind the player
    float m_ResetCurve;
    float m_ResetHandOver;
    CameraRotateParam m_Yaw;           // +0x7C
    CameraRotateParam m_PitchRotation; // +0xB0
    float m_NarrowestView;             // +0xE4, degrees, and up to +0xF0: beyond these, nothing below changes the view or the distance
    float m_WidestView;
    float m_LeastDistance;
    float m_GreatestDistance;
    float m_ForEnemies_maybe[12]; // +0xF4, how it goes back when there are many. 0x14064D440
    int32_t m_TurningPulls;       // +0x124, not 0: turning quickly pulls the camera nearer; 0: it changes the view
    float m_Unknown128;
    float m_TurningRate; // +0x12C
    float m_TurnedRate;
    float m_TurningPull;       // +0x134, metres
    float m_TurningSpeedLeast; // +0x138, degrees a second, from which it begins
    float m_TurningSpeedMost;
    float m_Unknown140;
    float m_LookUpPitchFar;  // +0x144, looking up further than this brings the camera nearer, when it is far away,
    float m_LookUpPitchNear; // and when it is near
    float m_LookUpFar;       // +0x14C, metres
    float m_LookUpNear;
    float m_Unknown154[2];
    float m_LookUpDistance; // +0x15C, metres, looking up as far as it goes
    float m_LookUpRate;
    float m_ShoulderPitch;     // +0x164, looking up further than this it looks past the player,
    float m_ShoulderOffset[3]; // by this much to the left, up and ahead
    float m_ShoulderRate;
    float m_Unknown178[14];
    CameraSwingParam m_Swing;       // +0x1B0
    CameraSwingParam m_SwingAtOnce; // +0x1E8, for a setting that no menu was seen to offer
};

static_assert(sizeof(CameraStage) == 544);
static_assert(offsetof(CameraStage, m_NarrowestView) == 0xE4 && offsetof(CameraStage, m_ShoulderPitch) == 0x164);
static_assert(offsetof(CameraStage, m_Swing) == 0x1B0);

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

/** @brief How the mouse's movements are smoothed: quick ones have their effect sooner. 0x140646F00 (read). */
struct MouseSmoothing
{
    float m_CountRate[2]; // from the first to the second,
    float m_CountStopRate;
    float m_Counts[2]; // for so many counts in a frame
    float m_TurnRate[2];
    float m_TurnStopRate;
    float m_TurnSpeeds[2]; // degrees a second
};

/** @brief What the ten steps of an option in the menu mean. Class name from RTTI (snow::camera_option), names of the fields ours. */
struct CameraOptionTables
{
    static constexpr int32_t kSteps = 10;

    float m_Distance[2][kSteps]; // metres more, without and with enemies
    float m_StickSpeed[kSteps];  // +0x50
    float m_MouseSpeed[kSteps];  // +0x78
    float m_StickRate[2][kSteps];
    float m_SwingDelay[kSteps]; // +0xF0
    float m_SwingSpeed[kSteps];
    float m_Unknown140[kSteps];
    float m_FollowRate[kSteps]; // +0x168
    float m_HeightRate[kSteps]; // +0x190
    float m_Unknown1B8[kSteps];
};

/** @brief The payload of game_camera_param.bxon, as far as it is read. The type name and id are the file's. */
struct GameCameraParam
{
    static constexpr uint32_t kTypeId = 0x482ED3C0;

    uint8_t m_Unknown0000[8208];
    float m_Radius;       // of the camera itself. Retail's pointer to all this, 0x1432E82C0, begins here.
    float m_FromWallRate; // +0x04, how it goes back from a wall
    float m_Unknown2018[6];
    float m_StickSpeed; // +0x20, degrees a second
    float m_MouseSpeed; // +0x24, degrees a second for a count in every sixtieth of one
    float m_MouseMost[2];
    MouseSmoothing m_Mouse; // +0x30
    uint32_t m_RecordCount; // +0x58
    tp::fnd::RelPtr<CameraRecord> m_Records;
    uint8_t m_Unknown2070[36];
    CameraOptionTables m_Options; // +0x84
};

static_assert(offsetof(GameCameraParam, m_RecordCount) == 8296 && offsetof(GameCameraParam, m_Options) == 8340);

/** @brief The player's options for the camera, steps from 1 to 10. Every new save has these: 0x1403B3110 (read). */
struct CameraSettings
{
    bool m_bInvertsYaw = false;
    bool m_bInvertsPitch = false;
    int32_t m_Distance = 5;
    int32_t m_YawSpeed = 5;
    int32_t m_PitchSpeed = 5;
    int32_t m_FollowRate = 5;
    int32_t m_HeightRate = 5;
    int32_t m_YawRate = 5;
    int32_t m_PitchRate = 5;
    int32_t m_SwingSpeed = 5;
    int32_t m_SwingDelay = 5;
    bool m_bTurningPulls = true;
};

/**
 * @brief The camera behind the player, turned by the right stick or the mouse. Class name from RTTI (vtable 0x140C82270, 54 functions, over
 * CFreeCamera). It comes after the player with a lag, slower in height, turns after them when they walk elsewhere, comes nearer when it is
 * turned quickly, when it looks up and in front of walls. Not built, for they need it: what fights, weapons and scripts do with it.
 */
class CSnowCamera final : public CCamera
{
public:
    CSnowCamera(void);

    /** @brief 0x14511D640. */
    static CSnowCamera& GetInstance(void);

    /** @brief The records. Retail loads them with the game's other parameters. */
    void LoadFiles(void);
    bool AreFilesLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }
    void Finalize(void) noexcept;

    void SetSettings(const CameraSettings& Settings) noexcept { m_Settings = Settings; }

    /** @brief Whom it follows, beginning from behind. 0x140648FA0 and 0x140648D80 (read). */
    void Follow(const snow::ActorActionBody& Actor, bool IsBoy);

    /** @brief 38: how far it is from what it looks at, reached by a rate; 1 is at once. 0x140648E90 (read). */
    void SetDistance(float Metres, float Rate) noexcept;

    /** @brief 53: back behind the player at once. 0x140654AF0 (read) without the way there. */
    void LookFromBehind(void) noexcept;

    /** @brief The same with everything else: nothing of what a script or a fight has made of it is left. 0x140648D80 (read). */
    void BeginAgain(void);

    /** @brief So far to the left of behind the player, and lower than usual; radians. 0x140654D80 (read). */
    void TurnFromBehind(float Yaw, float Pitch, const LerpOption& Option) noexcept;

    /** @brief To an angle about the axis that points up. 0x140349C90 (read). */
    void TurnTo(float Yaw, const LerpOption& Option) noexcept;

    /** @brief It goes on from where another camera is. 0x140647E90 (read), but for a scene's camera. */
    void GoOnFrom(const CCamera& Other) noexcept;

    /**
     * @brief An action's layer begins: 0x140566010, 0x1405637B0, 0x140562F00, 0x140562C00, 0x1405666A0 and 0x1405632B0 (read).
     * @param Value one number is in its x. @param EndsByHand it goes as soon as the player's hands turn the camera, +0xAB28.
     */
    void StartForAction(snow::ActionLayer Layer, const tp::K_MATH::CVector& Value, bool Adds, bool EndsByHand,
                        const LerpOption& Option) noexcept;
    void EndForAction(snow::ActionLayer Layer, const LerpOption& Option) noexcept;

    /** @brief What the player's hands do in this frame. */
    void SetInput(const PlayerInput& Input) noexcept;

    /** @brief 7 to 11: 0x140647D30, 0x1406491A0, 0x140649190 and 0x140647970, then 0x1403426F0 (read). */
    void Calculate(bool IsActive, float Seconds) override;

    float GetYaw(void) const noexcept override { return m_Yaw; }
    float GetPitch(void) const noexcept override { return m_Pitch; }
    float GetDistance(void) const noexcept override { return m_EyeDistance; }
    bool IsNearEnoughToShake(float Farthest) const noexcept override;
    tp::K_MATH::CVector GetTarget(void) const noexcept override { return m_Target; }

    /**
     * @brief How far it is, how much it sees, and how far the hands may turn it: a row of the map's, for a script. For the first kind of
     * 0x140346B30 (read).
     */
    void UseStatus(const CameraStatus& Status, const LerpOption& Option, const LerpOption& LimitOption) noexcept;

private:
    using Vector = tp::K_MATH::CVector;

    /** @brief The camera's angle about one axis, in steps of a frame. +0x9FB0 and +0xA2E8, 824 bytes. */
    class Turning
    {
    public:
        void SetParam(const CameraRotateParam& Param, bool AtOnce) noexcept;
        void Prepare(float Seconds) noexcept;

        /** @brief 0x140647460 (read). @param Step what the stick asks for in this frame, radians. */
        void TurnByStick(float Stick, float Step, float Rate, float Seconds) noexcept;

        /** @brief 0x140646F00 (read). @param Speed degrees a second for a count in every sixtieth of one. */
        void TurnByMouse(float Counts, float Speed, float Most, const MouseSmoothing& Smoothing, float Seconds) noexcept;

        void Stop(void) noexcept { m_Step.Set(0.0f); }

        lerp_parameter_rad m_Step = { 0.0f, 0.1f, 1e-4f, 1e-4f };
        lerp_parameter<float> m_Rate = { 0.0f, 0.1f, 1e-3f, 1e-3f };      // +0x140
        lerp_parameter<float> m_LetGoRate = { 0.0f, 0.1f, 1e-3f, 1e-3f }; // +0x1E0
        int32_t m_LetGoFrames = 0;                                        // +0x280
        bool m_bTurns = false;                                            // +0x284
        lerp_parameter<float> m_Counts = { 0.0f, 0.1f, 1e-3f, 1e-3f };    // +0x288
        float m_Factor = 1.0f;                                            // +0x328, less near the last angle
        const CameraRotateParam* m_pParam = nullptr;                      // +0x330
    };

    /** @brief Turns the camera to an angle about one axis, besides the player's hands. */
    class Rotator
    {
    public:
        void Start(float From, float To, const LerpOption& Option, bool EndsByHand) noexcept; // 0x14034A210 (read)
        void End(const LerpOption& Option) noexcept;

        /** @brief 0x14064B6B0 (read): the step of this frame. */
        float Update(float Angle, float Seconds, bool IsTurnedByHand) noexcept;

        bool m_bIsOn = false;
        bool m_bEnds = false;
        bool m_bEndsByHand = false; // +0x03
        lerp_parameter_rad m_Angle = { 0.0f, 0.1f, 1e-4f, 1e-4f };
        lerp_parameter_rad m_Step = { 0.0f, 1.0f, 1e-3f, 1e-5f }; // +0xA8
        float m_MostSpeed = -1.0f;                                // +0x14C, degrees a second
    };

    /** @brief 688 bytes. */
    struct Turner
    {
        Rotator m_Yaw;
        Rotator m_Pitch; // +0x158
    };

    /** @brief Whose they are; one with a higher number goes before those with a lower one. Only those that are built have a name. */
    enum TurnerNumber : size_t
    {
        Turner_Swing = 0,
        Turner_Action = 5,
        Turner_FromBehind = 6,
        Turner_Script = 7,
        kTurners = 9,
    };

    /**
     * @brief Whether one may begin: 0x140125260 (read). None that goes before it may be on. Those behind it end, and the hands' last step.
     * @param IfNotByHand not while the player's hands turn the camera. @param AtOnce the others do not run out.
     */
    bool ClaimTurner(TurnerNumber Number, bool IfNotByHand, bool AtOnce) noexcept;

    /** @brief One axis of 0x14064C4D0. */
    struct Swing
    {
        float m_Seconds = 0.0f;                                     // since it could begin
        bool m_bIsOn = false;                                       // turns already
        lerp_parameter<float> m_Start = { 0.0f, 0.0f, 0.0f, 0.0f }; // +0xC6D8, 0 to 1
        lerp_parameter<float> m_Speed = { 0.0f, 0.0f, 0.0f, 0.0f }; // +0xC778, degrees a second
    };

    /** @brief The numbers. The first Nier has another record over the one for all. 0x140648D80, 0x140657450 (read). */
    void ReadStages(bool IsBoy);
    void TakeStages(const GameCameraParam& Param, bool IsBoy) noexcept;
    void Begin(const snow::ActorActionBody& Actor);

    /** @brief 0x140655440 (read) for who does not fight. */
    size_t ChooseStage(const snow::ActorActionBody& Actor) const noexcept;

    /** @brief 0x140649300 (read). */
    void UseStage(size_t Index, bool AtOnce);

    /** @brief Whether the stage may change the view and the distance as they are. Inlined at many places. */
    bool IsWithinLimits(void) const noexcept;

    void EndByHand(void) noexcept;                                               // in 0x14064B110 and what it calls (read)
    void PullWhileTurning(void) noexcept;                                        // 0x14064EA90 (read)
    void LookUp(float Seconds) noexcept;                                         // 0x1406504F0 (read)
    void UpdateDistance(float Seconds) noexcept;                                 // 0x140658C10 (read)
    void UpdateWanted(const snow::ActorActionBody& Actor, float Seconds);        // 0x14065AA30 (read)
    void UpdateHeightRate(float Seconds) noexcept;                               // 0x14065B560 (read)
    void TurnByHand(float Seconds) noexcept;                                     // 0x14064E320 (read)
    void SwingAfter(const snow::ActorActionBody& Actor, float Seconds) noexcept; // 0x14064C4D0 (read)
    void EndSwing(Swing& Which, Rotator& Turner) noexcept;
    void SwingAxis(Swing& Which, Rotator& Turner, const CameraSwingParam& Param, float Angle, float Target, bool IsYaw,
                   float Seconds) noexcept;
    void LimitYaw(float Before, float Seconds) noexcept;
    void UpdateAngles(const snow::ActorActionBody& Actor, float Seconds) noexcept; // 0x140658900, 0x14064BA70 (read)
    void FollowTarget(float Seconds) noexcept;                                     // 0x14064EE80 (read)
    void LimitLag(void) noexcept;                                                  // 0x140654290 (read)

    /** @brief Nearer to its target when something is in between, and slowly back again. 0x1403426F0 (read). */
    void StayInFrontOfWalls(const snow::ActorActionBody& Actor, float Seconds);

    Vector GetPlaceOf(const snow::ActorActionBody& Actor) const noexcept; // 0x140652700
    const CameraStage& GetStage(void) const noexcept { return m_Stages[m_Stage]; }

    static constexpr size_t kDistanceLayers = 12;
    static constexpr size_t kViewLayers = 4;
    static constexpr size_t kOffsetLayers = 3;
    static constexpr size_t kRateLayers = 3;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    const GameCameraParam* m_pParam = nullptr;
    CameraSettings m_Settings;
    PlayerInput m_Input;
    CActor::Handle m_Followed;                                    // +0xCF04
    std::array<CameraStage, CameraRecord::kStages> m_Stages = {}; // the first set at +0x760
    size_t m_Stage = 0;                                           // +0x6DD6
    bool m_bHasStage = false;                                     // +0x6DC0

    LayeredValue<float, kDistanceLayers> m_Distance{ 1.0f };           // +0x6DD8, metres
    LayeredValue<float, kViewLayers> m_View{ 30.0f };                  // +0x7640, degrees
    LayeredValue<Vector, kOffsetLayers> m_TargetOffset{ {} };          // +0x7908
    LayeredValue<float, kRateLayers> m_FollowRate{ 0.1f };             // +0x7BE8
    LayeredValue<float, kRateLayers> m_FarthestLag{ 5.0f };            // +0x7E00
    LayeredValue<float, 2> m_HeightRate{ 0.0f };                       // +0x8158
    lerp_parameter<float> m_HeightNear = { 0.0f, 0.1f, 1e-3f, 1e-4f }; // +0x8018
    lerp_parameter<float> m_HeightFar = { 1.0f, 0.1f, 1e-3f, 1e-4f };  // +0x80B8
    lerp_parameter<float> m_Height = { 0.0f, 0.1f, 1e-3f, 1e-4f };     // +0x82C0, of the target

    Vector m_Target;      // +0x3A0, what it looks at
    Vector m_Wanted;      // +0x3B0, what it should look at
    float m_Yaw = 0.0f;   // +0x9E90, radians
    float m_Pitch = 0.0f; // +0x9F30

    std::array<bool, snow::kActionLayers> m_bEndsByHand = {}; // the bits of +0xAB28

    Turning m_YawTurning;                   // +0x9FB0
    Turning m_PitchTurning;                 // +0xA2E8
    float m_YawStep = 0.0f;                 // +0xA620, all that has turned it in the last frame
    float m_HandSeconds = 0.0f;             // +0xA628
    bool m_bIsTurnedByHand = false;         // +0xA62C
    Swing m_YawSwing;                       // +0xC6D0
    Swing m_PitchSwing;                     // +0xC820
    std::array<Turner, kTurners> m_Turners; // +0x8640

    bool m_bIsYawLimited = false;                                          // +0xAB30, the first of six
    float m_YawMiddle = 0.0f;                                              // +0xAB34, radians
    lerp_parameter_rad m_YawRange = { 0.0f, 0.1f, 0.0f, 0.0f };            // +0xAB38, radians to either side
    lerp_parameter_rad m_YawIntoRange = { 0.0f, 0.1f, 0.0f, 0.0f };        // +0x9E70
    lerp_parameter<float> m_LowestPitch = { -180.0f, 0.1f, 1e-3f, 1e-3f }; // +0xAF20, degrees, the first of six: a script's
    lerp_parameter<float> m_HighestPitch = { 180.0f, 0.1f, 1e-3f, 1e-3f }; // +0xB348

    float m_EyeDistance = 0.0f;                                            // +0x3E0
    bool m_bIsMouse = false;                                               // the mouse was what turned it last
    float m_LookUpWeight = 0.0f;                                           // +0xB774
    lerp_parameter<float> m_LookedDistance = { 0.0f, 0.1f, 1e-3f, 1e-3f }; // +0xB900
    lerp_parameter<Vector> m_Shoulder = { Vector{}, 0.1f, 0.0f, 1e-3f };   // +0xB820
    lerp_parameter<float> m_PulledIn = { 0.0f, 0.1f, 1e-3f, 1e-3f };       // the manager's, 0x1432E7E28: metres in front of a wall
};

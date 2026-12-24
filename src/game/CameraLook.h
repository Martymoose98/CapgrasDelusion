#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "game/CActor.h"
#include "game/LerpParameter.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/math/KMath.h"

/** @brief How the camera looks at somebody by itself: a row of game_camera_param.bxon, by its name. "Degrees" where that is said. */
struct CameraLookParam
{
    /** @brief A value between two, by how much is left to turn, in radians. */
    struct ByWay
    {
        float m_Least;
        float m_Most;
        float m_Range[2];
    };

    tp::fnd::RelPtr<char> m_Name;

    // It begins only if they are no farther away, and if there is at least so much to turn; 0: always. The angles are degrees.
    float m_FarthestAtStart;   // +0x04, metres
    float m_LeastYawAtStart;   // +0x08
    float m_LeastPitchAtStart; // +0x0C

    // So far to the side of the middle the target may be, far away and near.
    float m_BesideFar;      // +0x10
    float m_BesideNear;     // +0x14
    float m_BesideRange[2]; // +0x18, metres

    // So much more than straight at the target it looks down, near and far. Degrees, as the limits are.
    float m_Over[2];      // +0x20
    float m_OverRange[2]; // +0x28, metres
    float m_LowestPitch;  // +0x30, none from 180 on
    float m_HighestPitch; // +0x34

    // Its first way there: a time, or none if that is below 0.
    float m_StartSeconds;  // +0x38
    float m_StartCurve;    // +0x3C
    float m_StartHandOver; // +0x40
    float m_StartRate;     // +0x44

    ByWay m_YawRate;       // +0x48
    float m_YawRateBeside; // +0x58, as long as the target is not farther to the side than it may be
    ByWay m_PitchRate;     // +0x5C

    float m_YawSpeed[2];        // +0x6C, degrees a second, least and most,
    float m_PitchSpeed[2];      // +0x74
    float m_YawSpeedRange[2];   // +0x7C, by how much is left
    float m_PitchSpeedRange[2]; // +0x84
    float m_YawSpeedRate;       // +0x8C, nobody is known who reads these two once they are handed over
    float m_PitchSpeedRate;     // +0x90
    float m_FarFactor;          // +0x94, of the speed of yaw when more is left
    float m_FarRange[2];        // +0x98, degrees

    // How far away the camera is: a distance, or if that is 0 so much more or less than without the look.
    float m_NearDistance; // +0xA0
    float m_FarDistance;  // +0xA4
    float m_NearMore;     // +0xA8
    float m_FarMore;      // +0xAC
    float m_DistanceRate; // +0xB0
    float m_NearBegin;    // +0xB4, metres to the target over the ground, from where on it counts, and
    float m_FarBegin;     // +0xB8
    float m_NearEnd;      // +0xBC, where it counts in full
    float m_FarEnd;       // +0xC0

    float m_UnknownC4[5];
    float m_Offset[3];   // +0xD8, along the target's own axes
    float m_NearlyThere; // +0xE4
    float m_UnknownE8;

    // When it is over; 0: never for that reason.
    float m_EndsFrom;   // +0xEC, metres
    float m_EndsYaw;    // +0xF0, degrees that the target is off
    float m_EndsAfter;  // +0xF4, seconds
    float m_AgainAfter; // +0xF8, seconds that it waits before it begins again when something else has ended its turning

    uint8_t m_bGoesOnBeside;        // +0xFC, it keeps the target where it is allowed to be, and else it does not turn at all there
    uint8_t m_bHoldsHands;          // +0xFD, the player cannot turn the camera
    uint8_t m_bHoldsHandsOnceThere; // +0xFE, or not after it is nearly there
    uint8_t m_bHandsDoNotEnd;       // +0xFF
    uint8_t m_bIgnoresScripts;      // +0x100, scripts cannot turn the camera behind the player
    uint8_t m_bEndsThere;           // +0x101
    uint8_t m_bLastsUntilThere;     // +0x102, whatever else would end it
    uint8_t m_Unknown103;
};

static_assert(sizeof(CameraLookParam) == 260);
static_assert(offsetof(CameraLookParam, m_StartSeconds) == 0x38 && offsetof(CameraLookParam, m_YawSpeed) == 0x6C);
static_assert(offsetof(CameraLookParam, m_NearDistance) == 0xA0 && offsetof(CameraLookParam, m_Offset) == 0xD8);
static_assert(offsetof(CameraLookParam, m_bGoesOnBeside) == 0xFC);

/** @brief At whom the camera looks: whom the player has locked on to, or whom or what a script names. */
struct LookTarget
{
    CActor::Handle m_Actor;
    int32_t m_Ball = 0;      // the point of it: CActor::GetHitBallCenter
    bool m_bIsPart = false;  // bit 2 of +0x10: that is the number of one of the places on its model, CActorModelBase::GetPartPlace
    std::optional<tp::K_MATH::CVector> m_Place; // bit 0: no actor at all

    bool operator==(const LookTarget& Other) const noexcept
    {
        return IsSameActor(Other) && m_Ball == Other.m_Ball;
    }

    bool IsSameActor(const LookTarget& Other) const noexcept
    {
        return m_Actor.m_Index == Other.m_Actor.m_Index && m_Actor.m_Serial == Other.m_Actor.m_Serial;
    }

    /** @brief A place always is; an actor may be gone. */
    bool IsThere(void) const noexcept { return m_Place.has_value() || CActor::Find(m_Actor) != nullptr; }
};

/**
 * @brief One of the five things that the camera behind the player can look at by itself: who has just hit the player, whom the player has
 * locked on to, what a script names. It says where the camera should turn to and how fast; CSnowCamera turns. 664 bytes from +0xB9D8 of
 * the camera on, without type information, so the names are ours.
 */
class CameraLook
{
public:
    struct Angles
    {
        float m_Pitch = 0.0f; // +0x00, downwards
        float m_Yaw = 0.0f;
    };

    /** @brief Where the camera is with its own turning. */
    struct View
    {
        tp::K_MATH::CVector m_Place; // what it should look at without this: the player
        Angles m_Angles;
    };

    /** @brief Forgets all but the rates. In 0x140658620 and 0x1406545C0 (read). */
    void Clear(void) noexcept;

    /** @brief Whom it looks at, and how. In 0x1406545C0 (read). @param Offset more than that of the row, along the target's own axes */
    void Set(const CameraLookParam& Param, const LookTarget& Target, const tp::K_MATH::CVector& Offset = {}) noexcept;

    /** @brief Somebody else, and the rest goes on. 0x14065B8D0 (read). */
    void Retarget(const LookTarget& Target, const tp::K_MATH::CVector& Offset) noexcept;

    /** @brief It is on from now on: in 0x140657E00 (read), after the first Measure. @param IsAgain its time goes on */
    void Begin(bool IsAgain) noexcept;

    /** @brief Its first way there: in a time that the row says, or by a rate. @param pOther a script's own way, if it has a time */
    LerpOption GetStartOption(bool IsAgain, const LerpOption* pOther = nullptr) const noexcept;

    bool HasParam(void) const noexcept { return m_pParam != nullptr; }
    const CameraLookParam& GetParam(void) const noexcept { return *m_pParam; }
    const LookTarget& GetTarget(void) const noexcept { return m_Target; }

    /** @brief How it is to the target now, and where the camera should turn. 0x140659920 (read). False if the target is gone. */
    bool Measure(const View& From) noexcept;

    /** @brief Whether it may begin as the target is. In 0x140657E00 and 0x14064F630 (read). */
    bool MayBegin(void) const noexcept;

    /** @brief 0x140653090 (read). */
    bool IsOver(void) const noexcept;

    /** @brief The rates follow what Measure has found. 0x14064F630 (read). */
    void UpdateRates(float Seconds) noexcept;
    void SetRatesNow(void) noexcept;

    /** @brief Degrees a second. */
    float GetYawSpeed(void) const noexcept;
    float GetPitchSpeed(void) const noexcept;

    /** @brief How many metres farther than usual the camera should be, if the look has something to say about it. In 0x14064F630 (read). */
    std::optional<float> GetMoreDistance(float Usual) const noexcept;

    bool m_bIsOn = false;           // +0x10, bit 1
    bool m_bIsBeside = false;       // bit 3: the target has been as near to the middle as it has to be, since the look began;
    bool m_bIsLevel = false;        // bit 4: the same for pitch
    bool m_bIsNearlyBeside = false; // bits 5 and 6
    bool m_bIsNearlyLevel = false;
    bool m_bHasLevelled = false;                                      // in this frame
    Angles m_Goal;                                                    // +0x5C
    lerp_parameter<float> m_YawRate = { 0.1f, 0.1f, 1e-3f, 1e-4f };   // +0x110
    lerp_parameter<float> m_PitchRate = { 0.1f, 0.1f, 1e-3f, 1e-4f }; // +0x1B0
    float m_Seconds = 0.0f;                                           // +0x250, that it has turned, or has not
    float m_WaitedSeconds = 0.0f;                                     // +0x254

private:
    static Angles GetWay(const Angles& From, const Angles& To) noexcept; // 0x140649200 (read)
    float LimitPitch(float Pitch) const noexcept;                        // 0x140647300 (read)

    const CameraLookParam* m_pParam = nullptr;                      // +0x08
    LookTarget m_Target;                                            // +0x14, a place at +0x20
    tp::K_MATH::CVector m_Offset;                                   // +0x2C
    float m_Distance = 0.0f;                                        // +0x44, metres
    float m_FlatDistance = 0.0f;                                    // +0x48, over the ground
    float m_Steepness = 0.0f;                                       // +0x294, 1: straight above or below
    Angles m_ToTarget;                                              // +0x4C
    Angles m_Left;                                                  // +0x54, to there
    Angles m_LeftToGoal;                                            // +0x64
    lerp_parameter<float> m_Beside = { 0.0f, 0.08f, 1e-3f, 1e-4f }; // +0x70
};

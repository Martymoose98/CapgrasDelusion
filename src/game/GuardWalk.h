#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "libtp/fnd/RelPtr.h"
#include "libtp/fwk/ActionCommandExecutor.h"
#include "libtp/math/KMath.h"

namespace snow
{

class ActorActionBody;

/** @brief The ways to walk with the weapon held up, seen from the body. Retail's numbers. Two pairs are the same way with other feet. */
enum class WalkWay : int32_t
{
    Front = 0,
    Right = 1,
    Back = 2,
    Left = 3,
    RightBack = 4, // right and back, as one who walks to the right
    BackRight = 5, // and as one who walks back
    LeftFront = 6, // left and ahead, as one who walks to the left
    FrontLeft = 7,
    Count = 8,
    None = 9,
};

namespace command
{

/** @brief The motions to walk on guard, by the kind of weapon; each has an end for every way. 0x14067EDA0, 0x1405936C0 (read). */
struct GuardWalkMotions
{
    static constexpr uint32_t kType = 78;
    static constexpr uint32_t kWeapons = 3;

    uint32_t m_Type;
    tp::fnd::RelPtr<char> m_Motions[kWeapons];
    float m_BlendFrames;
    float m_BlendCurve_maybe; // nobody reads it
    float m_ShareFrames;      // how long the two ways take to reach their shares
    uint8_t m_bGoesOn;        // from the frame at which the motion before is
};

/** @brief 0x14067B6D0 and 0x1405930B0 (read). */
struct GuardWalkPhase
{
    static constexpr uint32_t kType = 79;

    enum class Phase : uint8_t
    {
        Begin = 1,
        Loop = 2,
        End = 3,
        FromStart = 4, // not a phase: the next motions begin with their first frame
    };

    uint32_t m_Type;
    Phase m_Phase;
};

/** @brief Which foot is ahead from which frame on, for each way. 0x14067ED10 and 0x1405916B0 (read). */
struct GuardWalkFeet
{
    static constexpr uint32_t kType = 80;

    struct Foot
    {
        float m_Frame; // below 0: none
        float m_BlendFrames;
        uint8_t m_bOther; // what follows is the motion for the other foot
        uint8_t m_Filler[3];
    };

    struct Feet
    {
        int32_t m_Count;
        tp::fnd::RelPtr<Foot> m_Feet;
    };

    uint32_t m_Type;
    Feet m_OfFront;
    Feet m_OfBack;
    Feet m_OfLeft;
    Feet m_OfRight;
    Feet m_OfRightBack;
    Feet m_OfBackRight;
    Feet m_OfLeftFront;
    Feet m_OfFrontLeft;
};

/** @brief How long it takes from one way to another. 0x14067EC80 and 0x1405939D0 (read). */
struct GuardWalkBlends
{
    static constexpr uint32_t kType = 81;
    static constexpr size_t kPairs = 24;

    struct Blend
    {
        float m_Frames;
        float m_Curve_maybe; // nobody reads it
    };

    uint32_t m_Type;
    Blend m_Blends[kPairs];
};

} // namespace command

/** @brief Two ways and how much each counts; a way of the lower track counts in full, and the other one lies over it. */
struct WalkMix
{
    WalkWay m_First = WalkWay::None;
    WalkWay m_Second = WalkWay::None;
    float m_FirstShare = 1.0f;
    float m_SecondShare = 0.0f;
};

/**
 * @brief The walk of somebody who holds the weapon up and does not turn to where they go: two motions of the whole body at once, for the
 * two ways next to where the stick points. In retail a part of snow::StateActionGuard, from +0xF4 on; the class is ours.
 */
class GuardWalk
{
public:
    /**
     * @brief The middle of 0x140592020 (read).
     * @param Angle from where the body looks to where the stick points, radians, to the left positive
     * @param HasDiagonals whether there are motions for all eight ways, and not for the first four alone
     */
    static WalkMix Choose(float Angle, bool HasDiagonals) noexcept;

    void SetPhase(command::GuardWalkPhase::Phase Phase) noexcept;
    void SetMotions(ActorActionBody& Actor, const command::GuardWalkMotions& Motions);
    void SetFeet(const command::GuardWalkFeet& Feet) noexcept;
    void SetBlends(const command::GuardWalkBlends& Blends) noexcept;

    /** @brief In every frame while the guard goes on. 0x140592020 (read). */
    void Update(ActorActionBody& Actor, float Seconds) { Update(Actor, Seconds, false, true); }

private:
    static constexpr size_t kWays = static_cast<size_t>(WalkWay::Count);
    static constexpr size_t kMostFeet = 3;
    static constexpr float kBlendFrames = 4.0f; // from one way to another, unless a command says something else

    struct Way
    {
        int32_t m_Motion = -1;                                              // +0x00
        std::array<command::GuardWalkFeet::Foot, kMostFeet> m_Feet = {};    // +0x08
        size_t m_FeetCount = 0;                                             //
        float m_FootFrame = 0.0f;                                           // +0x2C, of the foot that was ahead when the phase began
        float m_FootBlend = 0.0f;                                           // +0x30
    };

    void Update(ActorActionBody& Actor, float Seconds, bool IsFirst, bool GoesOn);
    void FindMotion(ActorActionBody& Actor, WalkWay Which, const char* Name);
    void Play(ActorActionBody& Actor, WalkWay Which, float Share, bool IsFirst, bool GoesOn, bool Moves, float Frame);
    bool HasDiagonals(void) const noexcept;

    bool m_bIsActive = false;                                                      // +0xF4
    float m_BlendFrames = 0.0f;                                                    // +0xF8
    float m_ShareFrames = 0.0f;                                                    // +0xFC
    command::GuardWalkPhase::Phase m_Phase = command::GuardWalkPhase::Phase::Begin; // +0x104, one less there
    bool m_bFromStart = false;                                                     // +0x108
    WalkWay m_First = WalkWay::None;                                               // +0x118
    WalkWay m_Second = WalkWay::None;                                              // +0x11C
    float m_OtherSeconds = 0.0f;                                                   // +0x120, for so long it has been another pair
    bool m_bHasNewPhase = false;                                                   // +0x124
    std::array<Way, kWays> m_Ways;                                                 // +0x128
    std::array<std::array<float, kWays>, kWays> m_Blends = {};                     // +0x2E8, from one way to another
};

/** @brief Puts these four into the table by type. */
void AddGuardWalkCommands(std::span<tp::fwk::ActionCommandExecutorBase::Handler> Handlers) noexcept;

} // namespace snow

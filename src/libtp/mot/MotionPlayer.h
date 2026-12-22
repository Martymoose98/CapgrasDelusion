#pragma once

#include <bitset>
#include <cstdint>
#include <span>
#include <vector>

#include "libtp/mot/BonePose.h"
#include "libtp/mot/Cjf.h"
#include "libtp/mot/Cmf.h"

namespace tp::mot
{

using BoneMask = std::bitset<Cjf::kMaxBones>;

/** @brief How a motion is to be played; what retail passes to 0x140846B20 one by one. The names are ours. */
struct MotionOrder
{
    enum class Start
    {
        Anew = 0,        // from its first frame, even if it plays already
        AnewInPlace = 1, // the same, but the motion that plays already gives way instead of a second one of it
        GoOn = 2,        // a motion that plays already only takes the new loop and speed
        FromKept = 3,    // out of the pose of this moment, which is kept and does not move on
        Carried = 4,     // out of the last two poses, whose movement runs out (PoseInertia)
    };

    int32_t m_Motion = 0;
    float m_BlendTime = 0.0f; // in seconds
    bool m_bLoops = false;
    Start m_Start = Start::Anew;
    float m_Speed = 1.0f;
    float m_Frame = 0.0f;
};

/**
 * @brief One motion of a channel: where it is and how much it counts. 600 bytes in retail, in arrays that go with the channel. The name is
 * ours; made by 0x140044CB0 (read).
 */
class MotionPlayer
{
public:
    static constexpr int32_t kNoMotion = -1;

    explicit MotionPlayer(Engine PlayerEngine) noexcept : m_Engine(PlayerEngine) {}

    /** @brief 0x140842880 (read). */
    void Start(const Cjf& Skeleton, const Cmf& Motion, const MotionOrder& Order);

    /** @brief How much the motion counts, and what that becomes within some seconds. 0x140841630 (read). */
    void Fade(float From, float To, float Seconds, float Curve) noexcept;

    /** @brief One step of time. A motion that has faded out stops. 0x14083F9C0 (read). */
    void Advance(float Seconds) noexcept;

    /**
     * @brief The pose of this moment. What the motion does not move rests, or in a difference does nothing. 0x14083DBA0 (read); without a
     * mask neither that nor the motion's own list of bones is asked, only the tracks: 0x1403FE7B0 (read).
     */
    void GetPose(std::span<BonePose> Pose, const BoneMask* Mask) const noexcept;

    /** @brief How far the first track went during the last step, also over the end of a loop. 0x14083FDB0 and 0x1404012B0 (read). */
    K_MATH::CMatrix GetRootStep(void) const noexcept;

    void Stop(void) noexcept { m_Motion = kNoMotion; }
    void SetLoop(bool Loops) noexcept { m_bLoops = Loops; }
    void SetSpeed(float Speed) noexcept { m_Speed = Speed; }

    /** @brief It goes on from there, and is not at its end any more. 0x140842110 (read). */
    void SetFrame(float Frame) noexcept;

    void SetWithScale(bool WithScale) noexcept { m_bWithScale = WithScale; }
    void SetDifference(bool Difference) noexcept { m_bDifference = Difference; }

    bool IsPlaying(void) const noexcept { return m_Motion >= 0; }
    int32_t GetMotion(void) const noexcept { return m_Motion; }
    const Cmf& GetData(void) const noexcept { return m_Data; }
    float GetFrame(void) const noexcept { return m_Frame; }
    float GetWeight(void) const noexcept { return m_Weight; }
    bool IsLooping(void) const noexcept { return m_bLoops; }

    /** @brief Whether it still becomes more or less. Inlined in 0x140675280 (read). */
    bool IsFading(void) const noexcept { return m_Weight != m_FadeTo; }

    /** @brief Whether the last step reached the end, or in a loop went over it. */
    bool HasEnded(void) const noexcept { return m_bEnded; }

private:
    void AdvanceFade(float Seconds) noexcept;

    Engine m_Engine;                  // ours
    int32_t m_Motion = kNoMotion;     // +0x000
    float m_Frame = 0.0f;             // +0x004
    float m_PreviousFrame = 0.0f;     // +0x008
    float m_Speed = 1.0f;             // +0x010
    const Cjf* m_pSkeleton = nullptr; // +0x018
    Cmf m_Data;                       // +0x020
    std::vector<int32_t> m_Tracks;    // +0x028 and +0x038: the track of each bone
    float m_Weight = 0.0f;            // +0x238
    float m_FadeCurve = 1.0f;         // +0x23C: an exponent; 1 is a straight line
    float m_FadePassed = -1.0f;       // +0x240
    float m_FadeTime = -1.0f;         // +0x244
    float m_FadeFrom = 0.0f;          // +0x248
    float m_FadeTo = 0.0f;            // +0x24C
    bool m_bLoops = false;            // +0x250
    bool m_bEnded = false;            // +0x251
    bool m_bWithScale = false;        // +0x252
    bool m_bDifference = false;       // +0x253
};

/** @brief A step as GetRootStep gives it, with its way turned as the model stands in the world. Inlined in 0x140846240 (read). */
K_MATH::CMatrix TurnIntoWorld(const K_MATH::CMatrix& Step, const K_MATH::CMatrix& Root) noexcept;

} // namespace tp::mot

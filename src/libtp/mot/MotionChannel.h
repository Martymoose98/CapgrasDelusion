#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "libtp/mot/MotionPlayer.h"
#include "libtp/mot/PoseInertia.h"

namespace tp::mot
{

/**
 * @brief The motions of one part of what a model does, of which usually one plays and others fade out. A model has up to eight channels,
 * laid over each other. 120 bytes in retail; made by 0x140044D30 (read). The name is ours; the actors' part of it is the template
 * CActorMotionChannel in RTTI.
 */
class MotionChannel
{
public:
    enum class Mode
    {
        Difference = 0, // its motions are put on top of the channels below
        Replace = 1,
    };

    /** @param PlayerCount how many motions may play at once: 3 for the models of 0x140045A80. */
    MotionChannel(int32_t PlayerCount, Mode ChannelMode, Engine ChannelEngine = Engine::Libtp);

    /** @brief 0x14083D600 (read). The skeleton has to stay where it is. */
    void SetSkeleton(const Cjf* Skeleton) noexcept { m_pSkeleton = Skeleton; }

    /** @brief The state that a model begins with, but for the mode. Part of 0x140846630 and 0x140401C00 (read). */
    void Reset(void) noexcept;

    /** @brief Plays a motion; the others fade out. False if the channel is switched off. 0x1408421F0 and 0x140402D90 (read). */
    bool Play(const Cmf& Motion, const MotionOrder& Order);

    /** @brief All its motions, at once. 0x140842AC0 and 0x140403620 (read). */
    void Stop(void) noexcept;

    /** @brief Those from this number on, whose file goes. True if the current one was among them. Ours. */
    bool StopFrom(int32_t FirstMotion) noexcept;

    /** @brief One step of time. 0x14083FBD0 and 0x140400F40 (read). */
    void Advance(float Seconds) noexcept;

    /** @brief The pose of all its motions together. 0x14083E000 and 0x1403FEA90 (read). */
    void GetPose(std::span<BonePose> Pose);

    /** @brief How far the current motion went during the last step. 0x140840140 (read). */
    K_MATH::CMatrix GetRootStep(void) const noexcept;

    /** @brief Whether a motion plays, or one that counts. 0x1408402D0 (read). */
    bool IsPlaying(void) const noexcept;
    bool HasWeightedMotion(void) const noexcept;

    /** @brief Whether a motion with sizes plays. 0x1408403E0 (read). */
    bool HasScales(void) const noexcept;

    /** @brief Whether the current motion is at its end. 0x140840480 (read). */
    bool HasEnded(void) const noexcept;

    /** @brief The current motion, or null. */
    const MotionPlayer* GetCurrent(void) const noexcept;

    /** @brief What the slot of the current motion holds, even after the motion has stopped; or no motion. */
    const Cmf& GetCurrentData(void) const noexcept;
    std::span<const MotionPlayer> GetPlayers(void) const noexcept { return m_Players; }

    /** @brief How fast the current motion goes. Slot 16 of snow::MotionWork, 0x140675D00 (read at its caller). */
    void SetSpeed(float Speed) noexcept;

    /** @brief Where the current motion goes on. 0x140842820 (read). */
    void SetFrame(float Frame) noexcept;

    /** @brief Whether the current motion begins again at its end. */
    void SetLoop(bool Loops) noexcept;

    /** @brief How much the channel counts, reached within some seconds. Inlined in 0x140675500 (read). */
    void SetWeight(float Weight, float Seconds) noexcept;
    float GetWeight(void) const noexcept { return m_Weight; }

    /** @brief 0x1408415D0 (read) tells the motions. */
    void SetMode(Mode ChannelMode) noexcept;
    Mode GetMode(void) const noexcept { return m_Mode; }

    /** @brief 0x140842850 (read). */
    void SetWithScale(bool WithScale) noexcept;

    void SetMask(const BoneMask& Mask) noexcept { m_Mask = Mask; }
    const BoneMask& GetMask(void) const noexcept { return m_Mask; }
    void SetEnabled(bool Enabled) noexcept { m_bEnabled = Enabled; }

    /** @brief The bend of the fades that begin from now on. */
    void SetFadeCurve(float Exponent) noexcept { m_FadeCurve = Exponent; }

    /**
     * @brief To be asked for once the skeleton is set. Without these two an order that needs them is carried out Anew, or for Carried
     * without the passage, as in retail.
     */
    void UseKeptPose(bool Use) { m_KeptPose.resize(Use && m_pSkeleton != nullptr ? m_pSkeleton->GetRestPose().size() : 0); }
    void UseInertia(bool Use) { m_pInertia = Use ? std::make_unique<PoseInertia>() : nullptr; }

private:
    int32_t FindPlayer(const MotionOrder& Order, bool& Plays) const noexcept;
    int32_t FindFreePlayer(void) const noexcept;
    void PlayAlone(const Cmf& Motion, const MotionOrder& Order);

    const Cjf* m_pSkeleton = nullptr;        // +0x00
    int32_t m_Current = -1;                  // +0x08
    std::vector<MotionPlayer> m_Players;     // +0x0C and +0x10
    Mode m_Mode;                             // +0x18
    Engine m_Engine;                         // ours
    float m_Weight = 1.0f;                   // +0x1C
    float m_WeightFrom = 1.0f;               // +0x24
    float m_WeightTo = 1.0f;                 // +0x28
    float m_WeightTime = 0.0f;               // +0x2C
    float m_WeightPassed = 0.0f;             // +0x30
    float m_KeptPassed = 0.0f;               // +0x38
    float m_KeptTime = 0.0f;                 // +0x3C
    std::vector<BonePose> m_KeptPose;        // +0x40
    std::vector<BonePose> m_Other;           // on the stack in retail
    bool m_bWithScale = false;               // +0x48
    BoneMask m_Mask;                         // +0x49
    bool m_bEnabled = true;                  // +0x69
    float m_FadeCurve = 1.0f;                // +0x6C
    std::unique_ptr<PoseInertia> m_pInertia; // +0x70
};

} // namespace tp::mot

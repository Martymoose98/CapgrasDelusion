#pragma once

#include <memory>
#include <optional>

#include "wwise/AkTypes.h"
#include "wwise/CAkAction.h"
#include "wwise/CAkContainers.h"
#include "wwise/CAkMediaCache.h"
#include "wwise/CAkParameterNodeBase.h"

/** @brief Where a playing sound's samples come from. After Wwise's CAkVPLSrcCbxNode, which also filters them; that is not built. */
class CAkVPLSrc
{
public:
    virtual ~CAkVPLSrc(void) = default;

    /** @brief A sound that is not ready waits without a break in anything else. */
    virtual bool IsReady(void) const = 0;

    /** @brief Adds the next frames, two channels, to Output, with a gain that moves evenly. False when nothing is left. */
    virtual bool Mix(float* Output, uint32_t FrameCount, float FromGain, float ToGain) = 0;
};

/** @brief One file from its start to its end, once, a number of times, or with 0 forever. */
class CAkFileSource final : public CAkVPLSrc
{
public:
    CAkFileSource(std::shared_ptr<const AkMedia> Media, int32_t PlayCount) noexcept
        : m_Media(std::move(Media)), m_PlaysLeft(PlayCount > 0 ? PlayCount : kForever)
    {
    }

    bool IsReady(void) const override { return m_Media->m_bIsReady; }
    bool Mix(float* Output, uint32_t FrameCount, float FromGain, float ToGain) override;

private:
    std::shared_ptr<const AkMedia> m_Media;
    static constexpr int32_t kForever = -1;

    int64_t m_Position = 0;
    int32_t m_PlaysLeft;
};

/** @brief What to do with running sounds and waiting actions, and with which. After Wwise's ActionParams (0x140A18050, read). */
struct AkActionParams
{
    AkActionKind m_Kind = AkActionKind::Stop; // Stop, Pause or Resume
    AkNodeRef m_Target;                       // no number: all
    const CAkRegisteredObj* m_pObject = nullptr;
    AkPlayingId m_PlayingId = kAkInvalidPlayingId; // 0: any
    uint32_t m_TransitionTime = 0;                 // milliseconds
    AkCurveInterpolation m_Curve = AkCurveInterpolation::Linear;
    bool m_bIsMaster = false; // "resume" takes back all pauses at once
    const std::vector<AkNodeRef>* m_pExceptions = nullptr;

    /** @brief True for what stands below the target, on the object, from the event. */
    bool Matches(const CAkParameterNodeBase* Node, const CAkRegisteredObj* Object, AkPlayingId PlayingId) const noexcept;
};

/**
 * @brief A sound that is playing. After Wwise's class of that name; its fades and pauses as in 0x1409EB300, 0x1409E9980, 0x1409EB570 and
 * 0x1409E8AB0 (read).
 */
class CAkPBI
{
public:
    /** @param Extra on top of what Node and all above it say: chosen by chance for this sound */
    CAkPBI(const CAkParameterNodeBase& Node, std::unique_ptr<CAkVPLSrc> Source, const AkSoundParams& Extra, const AkPlayParams& Params);

    /** @brief The fade that a play action asks for. */
    void FadeIn(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept;

    /** @brief Even without a fade the sound is let out over one tick, so that it does not click. */
    void Stop(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept;
    void Pause(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept;

    /** @brief Takes back one pause, or all of them. */
    void Resume(uint32_t Milliseconds, AkCurveInterpolation Curve, bool IsMaster, uint32_t Tick) noexcept;

    /** @brief One tick, added to Output. False when it is over. */
    bool Render(float* Output, uint32_t Tick, const CAkRTPCMgr& Values);

    const CAkParameterNodeBase& GetNode(void) const noexcept { return m_Node; }
    const CAkRegisteredObj* GetObject(void) const noexcept { return m_pObject.get(); }
    AkPlayingId GetPlayingId(void) const noexcept { return m_PlayingId; }
    bool IsPaused(void) const noexcept { return m_bIsPaused; }

    /** @brief Else it ends by itself, and what is meant to come after it does. */
    bool WasStopped(void) const noexcept { return m_bIsStopping; }
    const std::shared_ptr<CAkContinuation>& GetContinuation(void) const noexcept { return m_Continuation; }

private:
    float GetGain(uint32_t Tick, const CAkRTPCMgr& Values) const;

    const CAkParameterNodeBase& m_Node;
    std::shared_ptr<CAkRegisteredObj> m_pObject;
    AkPlayingId m_PlayingId;
    std::unique_ptr<CAkVPLSrc> m_Source;
    std::shared_ptr<CAkContinuation> m_Continuation;
    AkSoundParams m_Extra;
    uint32_t m_StartFrame; // within the first tick

    CAkTransition m_PlayStopFade{ 1.0f };    // +0x208, its value at +0x240
    CAkTransition m_PauseResumeFade{ 1.0f }; // +0x210, its value at +0x244
    uint32_t m_PauseCount = 0;               // +0x2B4
    std::optional<float> m_LastGain;         // empty until it has sounded
    bool m_bIsStopping = false;
    bool m_bIsPausing = false;
    bool m_bIsPaused = false;
};

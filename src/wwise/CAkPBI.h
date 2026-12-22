#pragma once

#include <memory>
#include <optional>
#include <vector>

#include "wwise/AkMedia.h"
#include "wwise/AkTypes.h"
#include "wwise/CAkAction.h"
#include "wwise/CAkContainers.h"
#include "wwise/CAkLEngine.h"
#include "wwise/CAkParameterNodeBase.h"
#include "wwise/CAkResampler.h"
#include "wwise/CAkSrcLpHpFilter.h"

/** @brief One file or generator from its start to its end, once, a number of times, or with 0 forever. */
class CAkFileSource final : public CAkVPLSrc
{
public:
    CAkFileSource(std::shared_ptr<const AkMedia> Media, int32_t PlayCount) noexcept
        : m_Media(std::move(Media)), m_PlayCount(PlayCount > 0 ? PlayCount : kForever), m_PlaysLeft(m_PlayCount)
    {
    }

    bool IsReady(void) const override { return m_Media == nullptr || m_Media->IsReady(); }
    uint32_t GetChannelCount(void) override { return Open() ? m_Reader->GetFormat().m_ChannelCount : 0; }
    uint32_t GetSampleRate(void) override { return Open() ? m_Reader->GetFormat().m_SampleRate : 0; }
    uint32_t Read(float* Output, uint32_t FrameCount) override;
    bool IsOver(void) const override { return m_bIsOver; }
    void Restart(void) override;

private:
    static constexpr int32_t kForever = -1;

    /** @brief True when there is something to read. */
    bool Open(void);

    std::shared_ptr<const AkMedia> m_Media;
    std::unique_ptr<AkSampleReader> m_Reader;
    uint64_t m_Position = 0;
    int32_t m_PlayCount;
    int32_t m_PlaysLeft;
    bool m_bIsOver = false;
};

/** @brief What the music asks of one of its pieces while that plays. Both hold it. */
struct AkMusicSound
{
    float m_Gain = 1.0f;               // at the end of the tick
    float m_LowPass = 0.0f;            // on top of what the nodes say
    float m_HighPass = 0.0f;
    uint32_t m_StopFrame = UINT32_MAX; // in this tick: it ends there, without a fade
    bool m_bFadesOut = false;          // it ends with this tick, silent
    bool m_bIsPaused = false;
    uint64_t m_LateFrames = 0; // which it could not play, because its file was not there yet
};

/** @brief A piece of a file, from somewhere on. */
class CAkMusicSource final : public CAkVPLSrc
{
public:
    /** @param Start frames of the output */
    CAkMusicSource(std::shared_ptr<const AkMedia> Media, uint32_t Start, bool IsRepeated, std::shared_ptr<AkMusicSound> Sound) noexcept
        : m_Media(std::move(Media)), m_Start(Start), m_bIsRepeated(IsRepeated), m_Sound(std::move(Sound))
    {
    }

    bool IsReady(void) const override { return m_Media == nullptr || m_Media->IsReady(); }
    uint32_t GetChannelCount(void) override { return Open() ? m_Reader->GetFormat().m_ChannelCount : 0; }
    uint32_t GetSampleRate(void) override { return Open() ? m_Reader->GetFormat().m_SampleRate : 0; }
    uint32_t Read(float* Output, uint32_t FrameCount) override;
    bool IsOver(void) const override { return m_bIsOver; }

private:
    bool Open(void);

    std::shared_ptr<const AkMedia> m_Media;
    std::unique_ptr<AkSampleReader> m_Reader;
    uint32_t m_Start;
    bool m_bIsRepeated;
    std::shared_ptr<AkMusicSound> m_Sound;
    uint64_t m_Position = 0;
    bool m_bIsOver = false;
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

    /**
     * @brief Lets the music decide how loud it is and when it ends; actions only reach it by way of the music. After Wwise's CAkMusicPBI.
     * @param Delay frames from the start of this tick; can be many ticks
     */
    void SetMusicSound(std::shared_ptr<AkMusicSound> Sound, uint32_t Delay) noexcept
    {
        m_MusicSound = std::move(Sound);
        m_StartFrame = Delay;
    }

    bool IsMusic(void) const noexcept { return m_MusicSound != nullptr; }

    /** @brief The fade that a play action asks for. */
    void FadeIn(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept;

    /** @brief Even without a fade the sound is let out over one tick, so that it does not click. */
    void Stop(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept;
    void Pause(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept;

    /** @brief Takes back one pause, or all of them. */
    void Resume(uint32_t Milliseconds, AkCurveInterpolation Curve, bool IsMaster, uint32_t Tick) noexcept;

    /** @brief The effects of its node, at work on this sound alone. */
    void SetEffects(std::vector<std::unique_ptr<CAkEffect>> Effects) noexcept { m_Effects = std::move(Effects); }

    /** @brief One tick, into the first bus that mixes. False when it is over. */
    bool Render(CAkLEngine& Engine, uint32_t Tick, const CAkRTPCMgr& Values);

    const CAkParameterNodeBase& GetNode(void) const noexcept { return m_Node; }
    const CAkRegisteredObj* GetObject(void) const noexcept { return m_pObject.get(); }
    AkPlayingId GetPlayingId(void) const noexcept { return m_PlayingId; }
    bool IsPaused(void) const noexcept { return m_bIsPaused; }

    float GetPriority(void) const noexcept { return m_Priority; }
    void SetPriority(float Priority) noexcept { m_Priority = Priority; }

    /** @brief One that is virtual is not heard, but goes on as its node says. 0x1409E8F20 (inferred from its callers). */
    bool IsVirtual(void) const noexcept { return m_bIsVirtual; }
    void SetVirtual(bool IsVirtual) noexcept { m_bIsVirtual = IsVirtual; }

    /** @brief Else it ends by itself, and what is meant to come after it does. */
    bool WasStopped(void) const noexcept { return m_bIsStopping; }
    const std::shared_ptr<CAkContinuation>& GetContinuation(void) const noexcept { return m_Continuation; }

private:
    /** @brief Goes on for as long as an effect has something left to say. False when there is nothing. */
    bool ApplyEffects(uint32_t FrameCount, bool HasInput);
    AkSoundParams GetParams(uint32_t Tick, const CAkRTPCMgr& Values) const;

    /** @brief One tick that nobody hears. False when it is over. */
    bool PassVirtual(uint32_t FrameCount, float PitchCents);

    const CAkParameterNodeBase& m_Node;
    std::shared_ptr<CAkRegisteredObj> m_pObject;
    AkPlayingId m_PlayingId;
    std::unique_ptr<CAkVPLSrc> m_Source;
    CAkResampler m_Resampler;
    std::vector<std::unique_ptr<CAkEffect>> m_Effects;
    uint32_t m_ChannelCount = 0; // from the moment its source is there
    CAkSrcLpHpFilter m_Filter;
    CAkSrcLpHpFilter m_OutputFilter; // what the buses ask for before the first one that mixes
    std::vector<float> m_Samples; // of one tick
    std::shared_ptr<CAkContinuation> m_Continuation;
    AkSoundParams m_Extra;
    uint32_t m_StartFrame; // from the start of the next tick
    std::shared_ptr<AkMusicSound> m_MusicSound;

    CAkTransition m_PlayStopFade{ 1.0f };    // +0x208, its value at +0x240
    CAkTransition m_PauseResumeFade{ 1.0f }; // +0x210, its value at +0x244
    uint32_t m_PauseCount = 0;               // +0x2B4
    std::optional<float> m_LastGain;         // empty until it has sounded
    float m_Priority = 0.0f;
    bool m_bIsVirtual = false;
    bool m_bStartsAgain = false; // when it is heard again
    bool m_bIsStopping = false;
    bool m_bIsPausing = false;
    bool m_bIsPaused = false;
};

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "wwise/AkMedia.h"
#include "wwise/CAkContainers.h"
#include "wwise/CAkMusicNode.h"
#include "wwise/CAkPBI.h"
#include "wwise/CAkTransition.h"

/*
 * What of the music is playing now is a tree of contexts, one for each node: a switch container holds its children, a playlist its
 * segments, and a segment the pieces of files on its tracks. All of it counts in frames, and every context has a time of its own that
 * begins where its first segment is entered. 0x140A2D060 to 0x140A430C0; the functions that are named here are read.
 */

/** @brief A piece of a file that is to be heard. */
struct AkMusicClipStart
{
    const CAkMusicTrack& m_Track;
    std::shared_ptr<const AkMedia> m_Media;
    uint32_t m_SourceStart; // frames of the output
    bool m_bRepeats;        // it is longer than the rest of its file
    uint32_t m_Delay;       // frames from the start of this tick
    std::shared_ptr<AkMusicSound> m_Sound;
};

/** @brief What the music needs from the rest of the sound engine. */
class CAkMusicHost
{
public:
    virtual ~CAkMusicHost(void) = default;

    virtual uint32_t GetMusicTick(void) const = 0;

    /** @brief How far the fades have been moved on: this tick while messages are handled, then the next one. */
    virtual uint32_t GetFadeTick(void) const = 0;

    /** @brief Null when there is none. */
    virtual const CAkParameterNodeBase* FindMusicNode(uint32_t Id) const = 0;

    /** @brief 0 for none. */
    virtual uint32_t GetGroupValue(bool IsState, uint32_t GroupId, AkGameObjectId ObjectId) const = 0;

    /** @brief Has a file read ahead of its time. */
    virtual std::shared_ptr<const AkMedia> PrepareFile(const AkBankSourceData& Source) = 0;
    virtual void PlayClip(const AkMusicClipStart& Start, const AkPlayParams& Params) = 0;
};

/** @brief The clock of one piece of music that was started, and what started it. After Wwise's class of that name. */
struct CAkMatrixSequencer
{
    CAkMusicHost& m_Host;
    AkPlayParams m_Params;
    int64_t m_Time = 0; // +8
};

/** @brief Something of the music that is playing, with its fades. After Wwise's class of that name. */
class CAkMusicCtx
{
public:
    /** @brief A stop that is not at one frame: the sound is let out over the tick. */
    static constexpr uint32_t kWholeTick = UINT32_MAX;

    CAkMusicCtx(CAkMatrixSequencer& Sequencer, CAkMusicCtx* Parent) noexcept : m_Sequencer(Sequencer), m_pParent(Parent) {}
    virtual ~CAkMusicCtx(void) = default;

    CAkMusicCtx(const CAkMusicCtx&) = delete;
    CAkMusicCtx& operator=(const CAkMusicCtx&) = delete;

    /** @brief The fade's offset lets it begin later. Also takes back a stop that is still fading. 0x140A2ECA0. */
    void Play(const AkMusicFade& Fade);

    /** @param DelayFrames where in this tick, when there is no fade. 0x140A2EF10. */
    void Stop(const AkMusicFade& Fade, uint32_t DelayFrames);

    /** @brief With all that is in it. 0x140A2E770. */
    void StopNow(uint32_t DelayFrames);

    /** @brief 0x140A2EBC0 and 0x140A2EDE0. Only for what has no parent. */
    void Pause(uint32_t Milliseconds, AkCurveInterpolation Curve);
    void Resume(uint32_t Milliseconds, AkCurveInterpolation Curve, bool IsMaster);

    /** @brief Fades that are over take effect. Retail's transition manager does it before the music's turn. */
    void BeginTick(void);

    /** @brief What was stopped in this tick is over. 0x140A2E710. */
    virtual void EndTick(void);

    bool IsPlaying(void) const noexcept { return m_State == State::Playing || m_State == State::Stopping; }
    bool IsOver(void) const noexcept { return m_State == State::Stopped; }
    bool IsPaused(void) const noexcept { return m_Pause == PauseState::Paused; }

    /** @brief The fades of this and of all above it. */
    float GetGain(void) const noexcept;

protected:
    enum class State : uint8_t
    {
        Idle,
        Playing,
        Stopping, // until the end of this tick
        Stopped,
    };

    /** @brief Idle or playing. */
    bool CanStillPlay(void) const noexcept { return m_State == State::Idle || m_State == State::Playing; }

    /** @brief No further than to the frame where it stops. */
    uint32_t LimitFrames(uint32_t FrameCount) const noexcept
    {
        return m_State == State::Stopping && m_StopDelay != kWholeTick ? m_StopDelay : FrameCount;
    }

    virtual void OnPlayed(void) {}
    virtual void OnStop(uint32_t) {}
    virtual void OnPause(bool) {}
    virtual void VisitChildren(const std::function<void(CAkMusicCtx&)>&) {}

    CAkMatrixSequencer& m_Sequencer;
    CAkMusicCtx* m_pParent; // +0x10
    State m_State = State::Idle;
    uint32_t m_StopDelay = kWholeTick; // +0x5C

private:
    enum class PauseState : uint8_t
    {
        None,
        FadingOut,
        LastTick, // silent at its end
        Paused,
    };

    void SetPaused(bool IsPaused);
    uint32_t GetTick(void) const { return m_Sequencer.m_Host.GetMusicTick(); }
    uint32_t GetFadeTick(void) const { return m_Sequencer.m_Host.GetFadeTick(); }

    CAkTransition m_Fade{ 1.0f };      // +0x40
    CAkTransition m_PauseFade{ 1.0f }; // +0x48
    bool m_bIsFadingOut = false;
    PauseState m_Pause = PauseState::None;
    uint32_t m_PauseCount = 0; // +0x60
};

/** @brief A segment with the pieces of files on its tracks. After Wwise's class of that name. Positions count from the segment's entry. */
class CAkSegmentCtx final : public CAkMusicCtx
{
public:
    CAkSegmentCtx(CAkMatrixSequencer& Sequencer, CAkMusicCtx* Parent, const CAkMusicSegment& Segment) noexcept
        : CAkMusicCtx(Sequencer, Parent), m_Segment(Segment)
    {
    }

    ~CAkSegmentCtx(void) override;

    const CAkMusicSegment& GetSegment(void) const noexcept { return m_Segment; }
    int32_t GetStartPosition(void) const noexcept { return m_StartPosition; }

    /**
     * @brief Decides from where on it will be heard. 0x140A359B0 and 0x140A33C20.
     * @return how long before that it has to be begun, for the sake of the disk
     */
    int32_t Prepare(int32_t Position);

    /** @brief 0x140A35A50, 0x140A33AA0 and 0x140A331E0. */
    void Process(int32_t Position, uint32_t FrameCount);

protected:
    void OnStop(uint32_t DelayFrames) override;
    void OnPause(bool IsPaused) override;

private:
    /** @brief Frames that count from the segment's own start. */
    struct Clip
    {
        const CAkMusicTrack* m_pTrack;
        uint32_t m_Index;
        int32_t m_Origin; // where its curves begin
        int32_t m_Begin;  // when it has to be started
        int32_t m_LookAhead;
        int32_t m_End;
        int32_t m_SourceStart;
        std::shared_ptr<const AkMedia> m_Media;
        std::shared_ptr<AkMusicSound> m_Sound; // while it plays
        bool m_bWasStarted = false;
    };

    void Start(Clip& Piece, int32_t Position);

    /** @brief The curves over a piece, as they are at the end of the tick. 0x140A2F4F0. */
    void Automate(Clip& Piece, int32_t Position);
    static void StopSound(AkMusicSound& Sound, uint32_t DelayFrames) noexcept;

    const CAkMusicSegment& m_Segment; // +0x80
    int32_t m_StartPosition = 0;      // +0xA0
    std::vector<Clip> m_Clips;
};

struct CAkScheduleWindow;

/** @brief Where a piece of music is entered when it is not at its start. */
struct AkMusicSeek
{
    int32_t m_Position = 0;        // frames from the entry
    uint32_t m_PlaylistItemId = 0; // 0: where the playlist stands
};

/** @brief A context that others can be scheduled after. After Wwise's class of that name. */
class CAkMatrixAwareCtx : public CAkMusicCtx
{
public:
    enum class CueResult
    {
        Failed,
        Done,
        Again, // something was skipped: the rule may be another one now
    };

    CAkMatrixAwareCtx(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent) noexcept : CAkMusicCtx(Sequencer, Parent) {}

    /**
     * @brief Sets where it is entered, which becomes the start of its time.
     * @param Rule null for its own start
     * @param Seek what is left of it after the call
     * @param LookAhead how long before its entry it has to be begun
     * @param IsWrapped a position behind the end counts on from the start
     */
    virtual CueResult Cue(const AkMusicTransitionRule* Rule, AkMusicSeek& Seek, int32_t& LookAhead, bool IsWrapped) = 0;

    /** @param CutOff no segment that is entered there or later is begun */
    virtual void Process(int64_t Time, uint32_t FrameCount, std::optional<int64_t> CutOff) = 0;

    /** @brief To the segment that plays now, or from the one in Window to the next. */
    virtual void FindNextWindow(CAkScheduleWindow& Window) = 0;

    /** @brief Null for silence. */
    virtual const CAkMusicNode* GetNode(void) const noexcept = 0;

    /** @brief False once one of its segments was held back. */
    virtual bool CanGoOn(void) const noexcept = 0;

    /** @brief A state or a switch has changed. */
    virtual void OnGroupChanged(bool, uint32_t, uint32_t) {}

    /** @brief Nothing above it is changing any more, so that it may. */
    virtual void OnParentSettled(void) {}

    int64_t m_SyncTime = 0; // +0x70: its own 0, in the time of its parent

protected:
    CAkMatrixAwareCtx* GetParent(void) const noexcept { return static_cast<CAkMatrixAwareCtx*>(m_pParent); }

    /** @brief The sequencer's time, in its own. 0x140A2F790. */
    int64_t GetNow(void) const noexcept;
};

/** @brief Makes what plays a node; null when it cannot be played. 0x140A40400 and slot 76 of the nodes. */
std::unique_ptr<CAkMatrixAwareCtx> CreateMusicContext(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent, uint32_t NodeId);

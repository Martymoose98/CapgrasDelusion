#include "wwise/CAkMusicCtx.h"

#include <algorithm>

#include "wwise/CAkChainCtx.h"
#include "wwise/CAkMusicSwitchCtx.h"

// ---- Fades, stops and pauses -----------------------------------------------------------------------------------------------------

void CAkMusicCtx::Play(const AkMusicFade& Fade)
{
    if (!CanStillPlay())
    {
        return;
    }

    const auto Milliseconds = static_cast<uint32_t>(std::max(Fade.m_TransitionTime, 0));

    if (m_Fade.IsRunning(GetFadeTick()))
    {
        m_Fade.StartOrHasten(1.0f, Milliseconds, Fade.m_Curve, GetTick(), GetFadeTick());
    }
    else if (Milliseconds != 0)
    {
        m_Fade = CAkTransition(0.0f);
        m_Fade.Start(1.0f, Milliseconds, Fade.m_Curve, GetTick(), GetFadeTick());
        m_Fade.Delay(Fade.m_Offset / static_cast<int32_t>(kAkFramesPerTick));
    }

    m_bIsFadingOut = false;

    if (m_State == State::Idle)
    {
        OnPlayed();
    }

    m_State = State::Playing;
}

void CAkMusicCtx::Stop(const AkMusicFade& Fade, uint32_t DelayFrames)
{
    const bool IsRunning = m_Fade.IsRunning(GetFadeTick());

    if (IsPaused() || Fade.m_TransitionTime <= 0 || (!IsRunning && !IsPlaying()))
    {
        StopNow(DelayFrames);
        return;
    }

    m_Fade.StartOrHasten(0.0f, static_cast<uint32_t>(Fade.m_TransitionTime), Fade.m_Curve, GetTick(), GetFadeTick());
    m_bIsFadingOut = true;
}

void CAkMusicCtx::StopNow(uint32_t DelayFrames)
{
    VisitChildren([DelayFrames](CAkMusicCtx& Child) { Child.StopNow(DelayFrames); });
    OnStop(DelayFrames);
    m_StopDelay = std::min(m_StopDelay, DelayFrames);

    if (m_StopDelay == 0 || m_State == State::Idle || IsPaused())
    {
        m_State = State::Stopped;
    }
    else if (IsPlaying())
    {
        m_State = State::Stopping;
    }
}

void CAkMusicCtx::Pause(uint32_t Milliseconds, AkCurveInterpolation Curve)
{
    ++m_PauseCount;
    m_PauseFade.StartOrHasten(0.0f, Milliseconds, Curve, GetTick(), GetFadeTick());
    m_Pause = m_Pause == PauseState::None ? PauseState::FadingOut : m_Pause;
}

void CAkMusicCtx::Resume(uint32_t Milliseconds, AkCurveInterpolation Curve, bool IsMaster)
{
    if (!IsMaster && m_PauseCount > 1)
    {
        --m_PauseCount;
        return;
    }

    m_PauseCount = 0;
    m_PauseFade.StartOrHasten(1.0f, Milliseconds, Curve, GetTick(), GetFadeTick());
    SetPaused(false);
    m_Pause = PauseState::None;
}

void CAkMusicCtx::SetPaused(bool IsPaused)
{
    VisitChildren([IsPaused](CAkMusicCtx& Child) { Child.SetPaused(IsPaused); });
    OnPause(IsPaused);
}

void CAkMusicCtx::BeginTick(void)
{
    VisitChildren([](CAkMusicCtx& Child) { Child.BeginTick(); });

    if (m_bIsFadingOut && !m_Fade.IsRunning(GetFadeTick()))
    {
        m_bIsFadingOut = false;
        StopNow(kWholeTick);
    }

    if (m_Pause == PauseState::LastTick)
    {
        m_Pause = PauseState::Paused;
        SetPaused(true);
    }
    else if (m_Pause == PauseState::FadingOut && !m_PauseFade.IsRunning(GetFadeTick()))
    {
        m_Pause = PauseState::LastTick;
    }
}

void CAkMusicCtx::EndTick(void)
{
    VisitChildren([](CAkMusicCtx& Child) { Child.EndTick(); });
    m_State = m_State == State::Stopping ? State::Stopped : m_State;
}

float CAkMusicCtx::GetGain(void) const noexcept
{
    const float Above = m_pParent != nullptr ? m_pParent->GetGain() : 1.0f;

    return Above * m_Fade.GetValue(GetFadeTick()) * m_PauseFade.GetValue(GetFadeTick());
}

int64_t CAkMatrixAwareCtx::GetNow(void) const noexcept
{
    return (m_pParent != nullptr ? GetParent()->GetNow() : m_Sequencer.m_Time) - m_SyncTime;
}

// ---- Segments --------------------------------------------------------------------------------------------------------------------

/** @brief What still sounds is not looked after any more, and must end. */
CAkSegmentCtx::~CAkSegmentCtx(void)
{
    OnStop(kWholeTick);
}

int32_t CAkSegmentCtx::Prepare(int32_t Position)
{
    CAkMusicHost& Host = m_Sequencer.m_Host;
    const int32_t From = Position + m_Segment.GetPreEntryDuration();
    int32_t LookAhead = 0;

    m_StartPosition = Position;
    m_Clips.clear();

    for (const uint32_t TrackId : m_Segment.GetChildren())
    {
        const auto* Track = dynamic_cast<const CAkMusicTrack*>(Host.FindMusicNode(TrackId));

        if (Track == nullptr)
        {
            continue;
        }

        LookAhead = std::max(LookAhead, Track->ComputeMinSrcLookAhead(From));

        for (uint32_t Index = 0; Index < Track->GetPlaylist().size(); ++Index)
        {
            const AkTrackSrcInfo& Info = Track->GetPlaylist()[Index];
            const AkBankSourceData* Source = Track->FindSource(Info.m_SourceId);
            const int32_t Skipped = std::max(From - Info.m_PlayAt, 0);

            if (Source == nullptr || Info.m_SourceDuration <= 0 || Skipped >= Info.m_Duration)
            {
                continue;
            }

            Clip Piece;
            Piece.m_pTrack = Track;
            Piece.m_Index = Index;
            Piece.m_Origin = Info.m_PlayAt;
            Piece.m_LookAhead = Track->GetLookAhead(Info, From);
            Piece.m_Begin = Info.m_PlayAt + Skipped - Piece.m_LookAhead;
            Piece.m_End = Info.m_PlayAt + Info.m_Duration;
            Piece.m_SourceStart = (Info.m_SourceStart + Skipped) % Info.m_SourceDuration;
            Piece.m_Media = Host.PrepareFile(*Source);
            m_Clips.push_back(std::move(Piece));
        }
    }

    return LookAhead;
}

/**
 * @brief 0x140A2F1D0: a piece that fades in begins with a tick, whose ends are where volumes are set. Its samples stay where they are: it
 * takes more of the file, or less.
 */
static void AlignToTick(int32_t& Delay, int32_t& SourceStart) noexcept
{
    static constexpr int32_t kTick = kAkFramesPerTick;
    const int32_t Rest = Delay % kTick;

    if (Rest > kTick / 2 || Rest > SourceStart)
    {
        Delay += kTick - Rest;
        SourceStart += kTick - Rest;
    }
    else
    {
        Delay -= Rest;
        SourceStart -= Rest;
    }
}

void CAkSegmentCtx::Start(Clip& Piece, int32_t Position)
{
    const AkTrackSrcInfo& Info = Piece.m_pTrack->GetPlaylist()[Piece.m_Index];
    const AkBankSourceData* Source = Piece.m_pTrack->FindSource(Info.m_SourceId);
    int32_t Delay = std::max(Piece.m_Begin - Position, 0) + Piece.m_LookAhead;
    int32_t SourceStart = Piece.m_SourceStart;

    if (Piece.m_pTrack->FindAutomation(Piece.m_Index, AkClipAutomationType::FadeIn) != nullptr &&
        (SourceStart != 0 || !Source->m_bIsPrefetched))
    {
        AlignToTick(Delay, SourceStart);
    }

    // What is left of the file after its beginning was cut off, against what is left of the piece.
    const int32_t Length = Piece.m_End - (Piece.m_Begin + Piece.m_LookAhead);
    const bool IsRepeated = Piece.m_SourceStart + Length > Info.m_SourceDuration;

    Piece.m_Sound = std::make_shared<AkMusicSound>();
    Piece.m_bWasStarted = true;
    Automate(Piece, Position + static_cast<int32_t>(kAkFramesPerTick));
    m_Sequencer.m_Host.PlayClip({ *Piece.m_pTrack, Piece.m_Media, static_cast<uint32_t>(SourceStart), IsRepeated,
                                  static_cast<uint32_t>(Delay), Piece.m_Sound },
                                m_Sequencer.m_Params);

    if (m_State == State::Stopping)
    {
        StopSound(*Piece.m_Sound, m_StopDelay);
    }
}

void CAkSegmentCtx::Automate(Clip& Piece, int32_t Position)
{
    const auto Evaluate = [&Piece, Position](AkClipAutomationType Type, float Default)
    {
        const AkClipAutomation* Curve = Piece.m_pTrack->FindAutomation(Piece.m_Index, Type);

        return Curve != nullptr ? AkEvaluateCurve(Curve->m_Points, static_cast<float>(Position - Piece.m_Origin)) : Default;
    };

    // The volume's curve goes from -1, which is silence, to 0; retail adds 1 (at 0x140A2F56B).
    Piece.m_Sound->m_Gain = GetGain() * (Evaluate(AkClipAutomationType::Volume, 0.0f) + 1.0f) *
                            Evaluate(AkClipAutomationType::FadeIn, 1.0f) * Evaluate(AkClipAutomationType::FadeOut, 1.0f);
    Piece.m_Sound->m_LowPass = Evaluate(AkClipAutomationType::LowPass, 0.0f);
    Piece.m_Sound->m_HighPass = Evaluate(AkClipAutomationType::HighPass, 0.0f);
}

void CAkSegmentCtx::Process(int32_t Position, uint32_t FrameCount)
{
    const int32_t From = Position + m_Segment.GetPreEntryDuration();
    const int32_t End = From + static_cast<int32_t>(LimitFrames(FrameCount));

    for (Clip& Piece : m_Clips)
    {
        if (!Piece.m_bWasStarted && Piece.m_Begin < End)
        {
            Start(Piece, From);
        }

        if (!Piece.m_Sound)
        {
            continue;
        }

        Automate(Piece, End);

        if (Piece.m_End < End)
        {
            // 0x140A2F390: on the frame, but a curve that fades out has its last tick to itself.
            StopSound(*Piece.m_Sound, static_cast<uint32_t>(std::max(Piece.m_End - From, 0)));
            Piece.m_Sound->m_bFadesOut |= Piece.m_pTrack->FindAutomation(Piece.m_Index, AkClipAutomationType::FadeOut) != nullptr;
            Piece.m_Sound.reset();
        }
    }
}

void CAkSegmentCtx::StopSound(AkMusicSound& Sound, uint32_t DelayFrames) noexcept
{
    // Whoever is told both ends on the frame.
    Sound.m_StopFrame = std::min(Sound.m_StopFrame, DelayFrames);
    Sound.m_bFadesOut = Sound.m_StopFrame == kWholeTick;
}

void CAkSegmentCtx::OnStop(uint32_t DelayFrames)
{
    for (const Clip& Piece : m_Clips)
    {
        if (Piece.m_Sound)
        {
            StopSound(*Piece.m_Sound, DelayFrames);
        }
    }
}

void CAkSegmentCtx::OnPause(bool IsPaused)
{
    for (const Clip& Piece : m_Clips)
    {
        if (Piece.m_Sound)
        {
            Piece.m_Sound->m_bIsPaused = IsPaused;
        }
    }
}

// ---- Which context a node has ----------------------------------------------------------------------------------------------------

std::unique_ptr<CAkMatrixAwareCtx> CreateMusicContext(CAkMatrixSequencer& Sequencer, CAkMatrixAwareCtx* Parent, uint32_t NodeId)
{
    const CAkParameterNodeBase* Node = NodeId != 0 ? Sequencer.m_Host.FindMusicNode(NodeId) : nullptr;

    if (const auto* Switch = dynamic_cast<const CAkMusicSwitchCntr*>(Node))
    {
        auto Ctx = std::make_unique<CAkMusicSwitchCtx>(Sequencer, Parent, *Switch);

        return Ctx->Init() ? std::move(Ctx) : nullptr;
    }

    if (const auto* Playlist = dynamic_cast<const CAkMusicRanSeqCntr*>(Node))
    {
        auto Ctx = std::make_unique<CAkSequenceCtx>(Sequencer, Parent, *Playlist);

        return Ctx->Init() ? std::move(Ctx) : nullptr;
    }

    if (const auto* Segment = dynamic_cast<const CAkMusicSegment*>(Node))
    {
        auto Ctx = std::make_unique<CAkSequencableSegmentCtx>(Sequencer, Parent, *Segment);

        return Ctx->Init() ? std::move(Ctx) : nullptr;
    }

    return nullptr;
}

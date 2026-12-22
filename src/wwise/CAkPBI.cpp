#include "wwise/CAkPBI.h"

#include <algorithm>

#include "wwise/CAkLEngine.h"

bool CAkFileSource::Mix(float* Output, uint32_t FrameCount, float FromGain, float ToGain)
{
    const AkPcm& Pcm = m_Media->m_Pcm;
    AkMixInto(Output, Pcm, m_Position, FrameCount, FromGain, (ToGain - FromGain) / static_cast<float>(FrameCount));
    m_Position += FrameCount;

    return m_Position < static_cast<int64_t>(Pcm.GetFrameCount());
}

bool AkActionParams::Matches(const CAkParameterNodeBase* Node, const CAkRegisteredObj* Object, AkPlayingId PlayingId) const noexcept
{
    if ((m_pObject != nullptr && m_pObject != Object) || (m_PlayingId != kAkInvalidPlayingId && m_PlayingId != PlayingId))
    {
        return false;
    }

    if (m_Target.m_Id != 0 && (Node == nullptr || !Node->IsUnder(m_Target)))
    {
        return false;
    }

    // 0x14098FDF0 (read): an exception holds for all that is below it.
    const auto IsAbove = [Node](const AkNodeRef& Exception) { return Node->IsUnder(Exception); };

    return m_pExceptions == nullptr || Node == nullptr || std::none_of(m_pExceptions->begin(), m_pExceptions->end(), IsAbove);
}

CAkPBI::CAkPBI(const CAkParameterNodeBase& Node, std::unique_ptr<CAkVPLSrc> Source, float BaseVolumeDb, const AkPendingAction& Cause)
    : m_Node(Node), m_pObject(Cause.m_pObject), m_PlayingId(Cause.m_PlayingId), m_Source(std::move(Source)), m_BaseVolumeDb(BaseVolumeDb),
      m_StartFrame(Cause.m_LaunchFrame)
{
}

void CAkPBI::FadeIn(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept
{
    if (Milliseconds != 0)
    {
        m_PlayStopFade = CAkTransition(0.0f);
        m_PlayStopFade.Start(1.0f, Milliseconds, Curve, Tick);
    }
}

void CAkPBI::Stop(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept
{
    m_bIsStopping = true;

    // What cannot be heard needs no fade.
    const bool IsSilent = m_bIsPaused || !m_LastGain;
    m_PlayStopFade.StartOrHasten(0.0f, IsSilent ? 0 : Milliseconds, Curve, Tick);
}

void CAkPBI::Pause(uint32_t Milliseconds, AkCurveInterpolation Curve, uint32_t Tick) noexcept
{
    ++m_PauseCount;
    m_bIsPausing = !m_bIsPaused;
    m_PauseResumeFade.StartOrHasten(0.0f, Milliseconds, Curve, Tick);

    if (!m_LastGain && Milliseconds == 0)
    {
        m_bIsPaused = true;
        m_bIsPausing = false;
    }
}

void CAkPBI::Resume(uint32_t Milliseconds, AkCurveInterpolation Curve, bool IsMaster, uint32_t Tick) noexcept
{
    if (!IsMaster && m_PauseCount > 1)
    {
        --m_PauseCount;
        return;
    }

    m_PauseCount = 0;
    m_bIsPausing = false;
    m_bIsPaused = false;
    m_PauseResumeFade.StartOrHasten(1.0f, Milliseconds, Curve, Tick);
}

float CAkPBI::GetGain(uint32_t Tick) const noexcept
{
    const AkModifiedVolume Volume = m_Node.GetModifiedVolume(m_pObject ? m_pObject->GetId() : kAkInvalidGameObject, Tick);

    return AkDecibelsToGain(m_BaseVolumeDb + Volume.m_OffsetDb) * Volume.m_MuteRatio * m_PlayStopFade.GetValue(Tick) *
           m_PauseResumeFade.GetValue(Tick);
}

bool CAkPBI::Render(float* Output, uint32_t Tick)
{
    if (m_bIsStopping && (m_bIsPaused || !m_LastGain))
    {
        return false;
    }

    if (m_bIsPaused || !m_Source->IsReady())
    {
        return true;
    }

    const float Gain = GetGain(Tick);
    const float LastGain = m_LastGain.value_or(Gain);
    const uint32_t StartFrame = std::min(m_StartFrame, kAkFramesPerTick - 1);
    const bool HasMore =
        m_Source->Mix(Output + size_t{ StartFrame } * kAkOutputChannels, kAkFramesPerTick - StartFrame, LastGain, Gain);

    m_StartFrame = 0;
    m_LastGain = Gain;

    if (m_bIsPausing && !m_PauseResumeFade.IsRunning(Tick))
    {
        m_bIsPausing = false;
        m_bIsPaused = true;
    }

    return HasMore && !(m_bIsStopping && !m_PlayStopFade.IsRunning(Tick));
}

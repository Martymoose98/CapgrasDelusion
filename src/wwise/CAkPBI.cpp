#include "wwise/CAkPBI.h"

#include <algorithm>

#include "capgras/Log.h"
#include "wwise/CAkLEngine.h"
#include "wwise/CAkRTPCMgr.h"

bool CAkFileSource::Mix(float* Output, uint32_t FrameCount, float FromGain, float ToGain)
{
    const AkPcm& Pcm = m_Media->m_Pcm;
    const auto Length = static_cast<int64_t>(Pcm.GetFrameCount());
    const float GainStep = (ToGain - FromGain) / static_cast<float>(FrameCount);

    for (uint32_t Done = 0; Done < FrameCount && Length > 0 && m_PlaysLeft != 0;)
    {
        const int64_t Count = std::min<int64_t>(FrameCount - Done, Length - m_Position);
        const float Gain = FromGain + GainStep * static_cast<float>(Done);
        AkMixInto(Output + size_t{ Done } * kAkOutputChannels, Pcm, m_Position, Count, Gain, GainStep);
        m_Position += Count;
        Done += static_cast<uint32_t>(Count);

        if (m_Position == Length)
        {
            m_Position = 0;
            m_PlaysLeft -= m_PlaysLeft > 0 ? 1 : 0;
        }
    }

    return Length > 0 && m_PlaysLeft != 0;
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

CAkPBI::CAkPBI(const CAkParameterNodeBase& Node, std::unique_ptr<CAkVPLSrc> Source, const AkSoundParams& Extra, const AkPlayParams& Params)
    : m_Node(Node), m_pObject(Params.m_Cause.m_pObject), m_PlayingId(Params.m_Cause.m_PlayingId), m_Source(std::move(Source)),
      m_Continuation(Params.m_Continuation), m_Extra(Extra), m_StartFrame(Params.m_Cause.m_LaunchFrame)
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

float CAkPBI::GetGain(uint32_t Tick, const CAkRTPCMgr& Values) const
{
    const AkSoundParams Params = m_Node.GetAudioParameters({ Values, m_pObject ? m_pObject->GetId() : kAkInvalidGameObject, Tick });

    if (Params.m_PitchCents + m_Extra.m_PitchCents != 0.0f)
    {
        capgras::NotBuilt(0x1409ED1C0, "sounds at another pitch than their own");
    }

    if (Params.m_LowPass + m_Extra.m_LowPass != 0.0f || Params.m_HighPass + m_Extra.m_HighPass != 0.0f)
    {
        capgras::NotBuilt(0x1409ED1C0, "low and high pass filters");
    }

    return AkDecibelsToGain(Params.m_VolumeDb + m_Extra.m_VolumeDb) * Params.m_MuteRatio * m_PlayStopFade.GetValue(Tick) *
           m_PauseResumeFade.GetValue(Tick);
}

bool CAkPBI::Render(float* Output, uint32_t Tick, const CAkRTPCMgr& Values)
{
    if (m_bIsStopping && (m_bIsPaused || !m_LastGain))
    {
        return false;
    }

    if (m_bIsPaused || !m_Source->IsReady())
    {
        return true;
    }

    const float Gain = GetGain(Tick, Values);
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

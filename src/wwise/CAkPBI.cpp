#include "wwise/CAkPBI.h"

#include <algorithm>

#include "wwise/CAkLEngine.h"
#include "wwise/CAkRTPCMgr.h"

bool CAkFileSource::Open(void)
{
    if (!m_Reader && !m_bIsOver)
    {
        m_Reader = m_Media ? m_Media->Open() : nullptr;
        m_bIsOver = !m_Reader || m_Reader->GetFormat().m_FrameCount == 0;
    }

    return m_Reader != nullptr;
}

uint32_t CAkFileSource::Read(float* Output, uint32_t FrameCount)
{
    if (!Open())
    {
        return 0;
    }

    const AkMediaFormat& Format = m_Reader->GetFormat();
    uint32_t Done = 0;

    while (Done < FrameCount && !m_bIsOver)
    {
        // The last time goes on behind the loop, to the end of the file.
        const bool IsLastTime = m_PlaysLeft == 1;
        const uint64_t End = IsLastTime ? Format.m_FrameCount : Format.m_LoopEnd;
        const auto Count = static_cast<uint32_t>(std::min<uint64_t>(FrameCount - Done, End > m_Position ? End - m_Position : 0));

        m_Reader->Read(Output + size_t{ Done } * Format.m_ChannelCount, Count);
        Done += Count;
        m_Position += Count;

        if (m_Position >= End)
        {
            m_bIsOver = IsLastTime;

            if (!IsLastTime)
            {
                m_PlaysLeft -= m_PlaysLeft > 0 ? 1 : 0;
                m_Position = Format.m_LoopStart;
                m_Reader->Seek(m_Position);
            }
        }
    }

    return Done;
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

AkSoundParams CAkPBI::GetParams(uint32_t Tick, const CAkRTPCMgr& Values) const
{
    AkSoundParams Params = m_Node.GetAudioParameters({ Values, m_pObject ? m_pObject->GetId() : kAkInvalidGameObject, Tick });
    Params.m_VolumeDb += m_Extra.m_VolumeDb;
    Params.m_PitchCents += m_Extra.m_PitchCents;
    Params.m_LowPass += m_Extra.m_LowPass;
    Params.m_HighPass += m_Extra.m_HighPass;

    return Params;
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

    const AkSoundParams Params = GetParams(Tick, Values);
    const float Gain =
        AkDecibelsToGain(Params.m_VolumeDb) * Params.m_MuteRatio * m_PlayStopFade.GetValue(Tick) * m_PauseResumeFade.GetValue(Tick);
    const float LastGain = m_LastGain.value_or(Gain);

    const uint32_t StartFrame = std::min(m_StartFrame, kAkFramesPerTick - 1);
    const uint32_t FrameCount = kAkFramesPerTick - StartFrame;
    const uint32_t ChannelCount = m_Source->GetChannelCount();
    m_Samples.resize(size_t{ FrameCount } * ChannelCount);

    // The source, its rate and pitch, its filters, then its volume on the way into the mix.
    const uint32_t Count = m_Resampler.Process(*m_Source, m_Samples.data(), FrameCount, Params.m_PitchCents);
    m_Filter.Process(m_Samples.data(), ChannelCount, Count, Params.m_LowPass, Params.m_HighPass);
    AkMixInto(Output + size_t{ StartFrame } * kAkOutputChannels, m_Samples.data(), ChannelCount, Count, LastGain,
              (Gain - LastGain) / static_cast<float>(FrameCount));

    m_StartFrame = 0;
    m_LastGain = Gain;

    if (m_bIsPausing && !m_PauseResumeFade.IsRunning(Tick))
    {
        m_bIsPausing = false;
        m_bIsPaused = true;
    }

    return !m_Resampler.IsOver(*m_Source) && !(m_bIsStopping && !m_PlayStopFade.IsRunning(Tick));
}

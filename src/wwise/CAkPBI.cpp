#include "wwise/CAkPBI.h"

#include <algorithm>
#include <cmath>

#include "wwise/CAkLEngine.h"
#include "wwise/CAkRTPCMgr.h"

bool CAkFileSource::Open(void)
{
    if (!m_Reader && !m_bIsOver)
    {
        m_Reader = m_Media ? m_Media->Open() : nullptr;
        m_bIsOver = !m_Reader || m_Reader->GetFormat().m_FrameCount == 0;

        if (!m_bIsOver && m_StartMilliseconds != 0)
        {
            Seek(m_StartMilliseconds);
        }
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

float CAkFileSource::GetDuration(void)
{
    if (!Open() || m_PlayCount == kForever)
    {
        return 0.0f;
    }

    const AkMediaFormat& Format = m_Reader->GetFormat();
    const auto LoopFrames = static_cast<float>(Format.m_LoopEnd - Format.m_LoopStart);

    return (LoopFrames * static_cast<float>(m_PlayCount - 1) + static_cast<float>(Format.m_FrameCount)) * kAkMillisecondsPerSecond /
           static_cast<float>(Format.m_SampleRate);
}

AkSourcePosition CAkFileSource::GetPosition(void)
{
    if (!Open())
    {
        return {};
    }

    const AkMediaFormat& Format = m_Reader->GetFormat();

    return { static_cast<uint32_t>(m_Position), 1.0f, static_cast<uint32_t>(Format.m_FrameCount), Format.m_SampleRate };
}

void CAkFileSource::Restart(void)
{
    m_PlaysLeft = m_PlayCount;
    m_Position = 0;
    m_bIsOver = m_Reader == nullptr;

    if (m_Reader)
    {
        m_Reader->Seek(0);
    }
}

void CAkFileSource::Seek(uint32_t Milliseconds)
{
    m_StartMilliseconds = Milliseconds;

    if (!m_Reader)
    {
        return;
    }

    const AkMediaFormat& Format = m_Reader->GetFormat();
    m_Position = std::min(uint64_t{ Milliseconds } * Format.m_SampleRate / kAkMillisecondsPerSecond, Format.m_FrameCount);
    m_bIsOver = m_Position == Format.m_FrameCount;
    m_Reader->Seek(m_Position);
}

bool CAkMusicSource::Open(void)
{
    if (!m_Reader && !m_bIsOver)
    {
        m_Reader = m_Media ? m_Media->Open() : nullptr;
        m_bIsOver = !m_Reader || m_Reader->GetFormat().m_FrameCount == 0;

        if (!m_bIsOver)
        {
            const AkMediaFormat& Format = m_Reader->GetFormat();
            const uint64_t Position = (m_Start + m_Sound->m_LateFrames) * Format.m_SampleRate / kAkSampleRate;
            m_Position = m_bIsRepeated ? Position % Format.m_FrameCount : Position;
            m_bIsOver = m_Position >= Format.m_FrameCount;
        }

        if (!m_bIsOver && m_Position != 0)
        {
            m_Reader->Seek(m_Position);
        }
    }

    return m_Reader != nullptr;
}

uint32_t CAkMusicSource::Read(float* Output, uint32_t FrameCount)
{
    uint32_t Done = 0;

    while (Open() && Done < FrameCount && !m_bIsOver)
    {
        const AkMediaFormat& Format = m_Reader->GetFormat();
        const auto Count = static_cast<uint32_t>(std::min<uint64_t>(FrameCount - Done, Format.m_FrameCount - m_Position));

        m_Reader->Read(Output + size_t{ Done } * Format.m_ChannelCount, Count);
        Done += Count;
        m_Position += Count;

        if (m_Position == Format.m_FrameCount)
        {
            m_bIsOver = !m_bIsRepeated;
            m_Position = 0;

            if (m_bIsRepeated)
            {
                m_Reader->Seek(0);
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

float AkGetRadiusShare(const AkSoundPlacing& Placing, const CAkAttenuation* Attenuation, const CAkRegisteredObj* Object,
                       const CAkListener& Listener) noexcept
{
    const bool IsInSpace = Placing.m_pPositioning->m_bIsListenerRelative && Object != nullptr;
    const float Radius = IsInSpace && Attenuation != nullptr ? Attenuation->GetRadius() : 0.0f;

    if (Radius <= 0.0f)
    {
        return 0.0f;
    }

    return std::min(CAkListener::GetDistance(Listener.GetPlace(Object->GetTransform().m_Position)) / Radius, 1.0f);
}

CAkPBI::CAkPBI(const CAkParameterNodeBase& Node, std::unique_ptr<CAkVPLSrc> Source, const AkSoundParams& Extra, const AkPlayParams& Params)
    : m_Node(Node), m_pObject(Params.m_Cause.m_pObject), m_PlayingId(Params.m_Cause.m_PlayingId), m_Source(std::move(Source)),
      m_Continuation(Params.m_Continuation), m_Extra(Extra), m_Placing(Node.GetPlacing()), m_StartFrame(Params.m_Cause.m_LaunchFrame)
{
    if (Params.m_RunningFade)
    {
        m_PlayStopFade = *Params.m_RunningFade;
        m_bIsStopping = m_PlayStopFade.GetTarget() == 0.0f;
    }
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

void CAkPBI::Seek(uint32_t Milliseconds)
{
    m_Source->Seek(Milliseconds);
    m_Resampler = CAkResampler();
}

AkSoundParams CAkPBI::GetParams(uint32_t Tick, const CAkRTPCMgr& Values) const
{
    const AkGameObjectId ObjectId = m_pObject ? m_pObject->GetId() : kAkInvalidGameObject;
    AkSoundParams Params = m_Node.GetAudioParameters({ Values, ObjectId, Tick, &m_Modulation });
    Params.m_VolumeDb += m_Extra.m_VolumeDb;
    Params.m_PitchCents += m_Extra.m_PitchCents + (m_pObject ? m_pObject->GetPitchCents() : 0.0f);
    Params.m_LowPass += m_Extra.m_LowPass;
    Params.m_HighPass += m_Extra.m_HighPass;

    if (m_MusicSound)
    {
        Params.m_LowPass += m_MusicSound->m_LowPass;
        Params.m_HighPass += m_MusicSound->m_HighPass;
    }

    return Params;
}

AkVector CAkPBI::GetPosition(uint32_t Tick) const noexcept
{
    if (!m_pObject)
    {
        return {};
    }

    const AkTransform& Object = m_pObject->GetTransform();
    const AkPositioning& Positioning = *m_Placing.m_pPositioning;

    if (Positioning.m_Path.empty())
    {
        return Object.m_Position;
    }

    // The way turns with the object.
    return Object.ToWorld(CAkPath(Positioning.m_Path, Positioning.m_bLoopsPath, m_PathTick.value_or(Tick)).GetPosition(Tick));
}

AkHearing CAkPBI::Hear(uint32_t Tick, const CAkListener& Listener) const noexcept
{
    AkHearing Hearing;

    if (!m_Placing.m_pPositioning->m_bIsListenerRelative)
    {
        return Hearing;
    }

    Hearing.m_Place = Listener.GetPlace(GetPosition(Tick));
    Hearing.m_Distance = CAkListener::GetDistance(Hearing.m_Place);

    if (m_pAttenuation != nullptr && m_Placing.m_pPositioning->m_bIsAttenuated)
    {
        Hearing.m_Gain = m_pAttenuation->Get(AkAttenuationCurve::Volume, Hearing.m_Distance, 1.0f);
        Hearing.m_LowPass = std::max(m_pAttenuation->Get(AkAttenuationCurve::LowPass, Hearing.m_Distance, 0.0f), 0.0f);
        Hearing.m_HighPass = std::max(m_pAttenuation->Get(AkAttenuationCurve::HighPass, Hearing.m_Distance, 0.0f), 0.0f);
    }

    return Hearing;
}

AkMixMatrix CAkPBI::GetMatrix(uint32_t OutputSpeakers, const AkHearing& Hearing) const
{
    const uint32_t Speakers = AkGetSpeakers(m_ChannelCount);
    const AkPositioning& Positioning = *m_Placing.m_pPositioning;
    const AkBalance& Balance = m_Placing.m_Balance;
    const bool IsInSpace = Positioning.m_bIsListenerRelative && Positioning.m_Spatialization != AkSpatialization::None;

    const AkMixMatrix Flat = Positioning.m_PannerType == AkPannerType::Balance
                                 ? AkGetBalanceMatrix(Speakers, OutputSpeakers, Balance)
                                 : AkGetMixMatrix(Speakers, OutputSpeakers, Balance.m_Center);

    if (!IsInSpace)
    {
        return Flat;
    }

    AkSpaceSettings Settings;
    Settings.m_Center = Balance.m_Center;

    if (m_pAttenuation != nullptr && Positioning.m_bIsAttenuated && Hearing.m_Distance > 0.0f)
    {
        // The height does not count here.
        const float FlatDistance = std::hypot(Hearing.m_Place.m_X, Hearing.m_Place.m_Z);
        Settings.m_Spread = m_pAttenuation->Get(AkAttenuationCurve::Spread, FlatDistance, 0.0f);
        Settings.m_Focus = m_pAttenuation->Get(AkAttenuationCurve::Focus, FlatDistance, 0.0f);
    }

    const AkMixMatrix Space = AkGetSpaceMatrix(Speakers, OutputSpeakers, Hearing.m_Place, Settings);

    return m_Placing.m_SpaceShare < 1.0f ? AkBlend(Flat, Space, m_Placing.m_SpaceShare) : Space;
}

bool CAkPBI::ApplyEffects(uint32_t FrameCount, bool HasInput)
{
    std::vector<float> Samples(size_t{ FrameCount } * m_ChannelCount);
    std::vector<float*> Channels;

    for (uint32_t Channel = 0; Channel < m_ChannelCount; ++Channel)
    {
        Channels.push_back(Samples.data() + size_t{ Channel } * FrameCount);
    }

    for (size_t Index = 0; Index < Samples.size(); ++Index)
    {
        Samples[Index % m_ChannelCount * FrameCount + Index / m_ChannelCount] = m_Samples[Index];
    }

    bool HasSound = HasInput;

    for (const std::unique_ptr<CAkEffect>& Effect : m_Effects)
    {
        HasSound = Effect->Execute(Channels, FrameCount, HasSound);
    }

    for (size_t Index = 0; Index < Samples.size(); ++Index)
    {
        m_Samples[Index] = Samples[Index % m_ChannelCount * FrameCount + Index / m_ChannelCount];
    }

    return HasSound;
}

bool CAkPBI::PassVirtual(uint32_t FrameCount, float PitchCents)
{
    switch (m_Node.GetVirtualSettings().m_VirtualQueueBehavior)
    {
    case AkVirtualQueueBehavior::FromBeginning:
        m_bStartsAgain = true;
        return true;

    case AkVirtualQueueBehavior::FromElapsedTime:
        m_Samples.resize(size_t{ FrameCount } * m_ChannelCount);
        m_Resampler.Process(*m_Source, m_Samples.data(), FrameCount, PitchCents);
        return !m_Resampler.IsOver(*m_Source);

    case AkVirtualQueueBehavior::Resume:
        return true;
    }

    return true;
}

bool CAkPBI::Render(CAkLEngine& Engine, uint32_t Tick, const CAkRTPCMgr& Values, const CAkListener& Listener)
{
    if (m_bIsStopping && (m_bIsPaused || (!m_LastGain && !m_PlayStopFade.IsRunning(Tick))))
    {
        return false;
    }

    const bool IsMusicPaused = m_MusicSound && m_MusicSound->m_bIsPaused;
    const uint32_t EndFrame = m_MusicSound ? std::min(m_MusicSound->m_StopFrame, kAkFramesPerTick) : kAkFramesPerTick;
    const bool IsMusicEnding = m_MusicSound && (m_MusicSound->m_bFadesOut || EndFrame < kAkFramesPerTick);

    if (IsMusicEnding && (IsMusicPaused || m_StartFrame >= EndFrame))
    {
        return false;
    }

    if (m_bIsPaused || IsMusicPaused)
    {
        // Ours; what retail tells of a paused sound was not read.
        if (m_SourcePosition)
        {
            m_SourcePosition->m_Rate = 0.0f;
        }

        return true;
    }

    if (m_StartFrame >= kAkFramesPerTick)
    {
        m_StartFrame -= kAkFramesPerTick;
        return true;
    }

    if (!m_Source->IsReady())
    {
        if (m_MusicSound)
        {
            m_MusicSound->m_LateFrames += kAkFramesPerTick - m_StartFrame;
            m_StartFrame = 0;
        }

        return !IsMusicEnding;
    }

    if (!m_PathTick)
    {
        m_PathTick = Tick;
    }

    const AkSoundParams Params = GetParams(Tick, Values);
    const AkHearing Hearing = Hear(Tick, Listener);
    const float MusicGain = m_MusicSound ? (m_MusicSound->m_bFadesOut ? 0.0f : m_MusicSound->m_Gain) : 1.0f;
    float Gain = AkDecibelsToGain(Params.m_VolumeDb + Params.m_Output.m_VolumeDb) * Params.m_MuteRatio * m_PlayStopFade.GetValue(Tick) *
                 m_PauseResumeFade.GetValue(Tick) * MusicGain * Hearing.m_Gain;

    // 0x140A02570 (read) and what follows from it: too quiet to be worth the work.
    static constexpr float kThresholdDb = -80.0f; // the bank's global setting
    bool IsVirtual = m_bIsVirtual;

    if (AkGainToDecibels(Gain * m_Modulation.GetPeakGain()) <= kThresholdDb && !m_MusicSound)
    {
        AkBelowThresholdBehavior Behavior = m_Node.GetVirtualSettings().m_BelowThresholdBehavior;

        if (Behavior == AkBelowThresholdBehavior::KillIfOneShotElseVirtual)
        {
            const bool IsOneShot = m_Node.GetProps().GetInt(AkPropId_Loop, 1) == 1;
            Behavior = IsOneShot ? AkBelowThresholdBehavior::KillVoice : AkBelowThresholdBehavior::SetAsVirtualVoice;
        }

        if (Behavior == AkBelowThresholdBehavior::KillVoice)
        {
            return false;
        }

        IsVirtual |= Behavior == AkBelowThresholdBehavior::SetAsVirtualVoice;
    }

    Gain = IsVirtual ? 0.0f : Gain;
    const float LastGain = m_LastGain.value_or(Gain);

    if (m_bIsPositionWanted)
    {
        m_SourcePosition = m_Source->GetPosition();
    }

    const uint32_t StartFrame = std::min(m_StartFrame, EndFrame);
    const uint32_t FrameCount = EndFrame - StartFrame;

    if (m_ChannelCount == 0)
    {
        m_ChannelCount = m_Source->GetChannelCount();
        m_bHasJustBegun = true;

        for (const std::unique_ptr<CAkEffect>& Effect : m_Effects)
        {
            Effect->Init(m_ChannelCount, kAkSampleRate);
        }
    }

    if (IsVirtual && LastGain == 0.0f)
    {
        m_LastGain = 0.0f;
        m_StartFrame = 0;

        return PassVirtual(FrameCount, Params.m_PitchCents) && !m_bIsStopping;
    }

    if (std::exchange(m_bStartsAgain, false))
    {
        m_Source->Restart();
        m_Resampler = CAkResampler();
    }

    // The source, its rate and pitch, modulators, its effects and filters, then its volume on the way into the bus.
    m_Samples.assign(size_t{ FrameCount } * m_ChannelCount, 0.0f);
    uint32_t Count = m_Resampler.Process(*m_Source, m_Samples.data(), FrameCount, Params.m_PitchCents);
    m_Modulation.ApplyGains(m_Samples.data(), m_ChannelCount, StartFrame, Count);
    const bool IsEffectOver = m_Effects.empty() || !ApplyEffects(FrameCount, Count != 0);
    Count = IsEffectOver ? Count : FrameCount;

    m_Filter.Process(m_Samples.data(), m_ChannelCount, Count, Params.m_LowPass, Params.m_HighPass);

    // Of what the distance and the buses take away, the larger part counts.
    m_OutputFilter.Process(m_Samples.data(), m_ChannelCount, Count, std::max(Params.m_Output.m_LowPass, Hearing.m_LowPass),
                           std::max(Params.m_Output.m_HighPass, Hearing.m_HighPass));

    const AkMixMatrix Matrix = GetMatrix(CAkLEngine::GetSpeakers(Params.m_pBus), Hearing);
    const AkMixMatrix& LastMatrix = m_LastMatrix.m_OutputCount == Matrix.m_OutputCount ? m_LastMatrix : Matrix;
    Engine.Mix(Params.m_pBus, m_Samples.data(), AkScale(LastMatrix, LastGain), AkScale(Matrix, Gain), StartFrame, Count, FrameCount);
    m_LastMatrix = Matrix;

    m_StartFrame = 0;
    m_LastGain = Gain;

    if (m_bIsPausing && !m_PauseResumeFade.IsRunning(Tick))
    {
        m_bIsPausing = false;
        m_bIsPaused = true;
    }

    return !IsMusicEnding && !(m_Resampler.IsOver(*m_Source) && IsEffectOver) && !(m_bIsStopping && !m_PlayStopFade.IsRunning(Tick));
}

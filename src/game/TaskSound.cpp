#include "game/TaskSound.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "game/CAudioMan.h"
#include "libtp/fwk/ResourceManager.h"

static constexpr const char* kSoundFolder = "data/sound/";
static constexpr const char* kProgramName = "NieR Replicant ver.1.22474487139.exe";
static constexpr const char* kStartMusicEvent = "music_init";
static constexpr const char* kStopMusicEvent = "music_stop";
static constexpr const char* kMusicFader = "BGM_Fader";
static constexpr const char* kVolumeNames[] = { "BGM_MASTER", "SE_MASTER", "SYS_MASTER", "VOICE_MASTER" };

// Retail numbers its objects from 0x10000000 on (0x1407C8B20, read) and takes one from a pool for every effect; ours has one for all.
static constexpr AkGameObjectId kGlobalObject = 0x10000000;
static constexpr AkGameObjectId kEffectObject = 0x10000001;
static constexpr AkGameObjectId kFirstObject = 0x10000002;
static constexpr AkGameObjectId kListenerObject = 10; // the first of eight; the others are not used by the game's own side (read)
static constexpr AkGameObjectId kMusicObject = 20;

static uint32_t ToMilliseconds(float Seconds) noexcept
{
    return static_cast<uint32_t>(std::max(Seconds, 0.0f) * static_cast<float>(kAkMillisecondsPerSecond));
}

TaskSound& TaskSound::GetInstance(void)
{
    static TaskSound s_Instance;

    return s_Instance;
}

/** @brief Called every frame until the list is there. The engine reads its banks meanwhile. */
bool TaskSound::OnInitialize(State)
{
    if (!m_List)
    {
        m_List = tp::fwk::ResourceManager::GetInstance().Load(snow::SoundMap::kPackName);
        StartEngine();
    }

    if (m_List && m_List->IsLoading())
    {
        return false;
    }

    m_bIsReady = m_List && m_List->IsReady() && m_Numbers.Initialize(*m_List);
    StartBgm(); // that somebody has asked for meanwhile

    return true;
}

void TaskSound::StartEngine(void)
{
    AkInitSettings Settings;
    Settings.m_SoundFolder = m_GameFolder + kSoundFolder;
    Settings.m_ProgramPath = m_GameFolder + kProgramName;
    Settings.m_Language = m_VoiceLanguage;
    Settings.m_OutputFile = m_OutputFile;
    m_Engine.Init(Settings);
    m_bIsRunning = true;
    m_NextObject = kFirstObject;
    m_Engine.RegisterGameObject(kListenerObject, "Listener(Default).0");
    m_Engine.SetDefaultListener(kListenerObject);
    m_Engine.RegisterGameObject(kGlobalObject, "audio_global_obj");
    m_Engine.RegisterGameObject(kEffectObject, "effects");
    m_Engine.RegisterGameObject(kMusicObject, "BGM ch.0");
    m_Engine.PostEvent(AkGetIdFromString(kStartMusicEvent), kGlobalObject);
}

void TaskSound::SetVoiceLanguage(const std::string& Language)
{
    if (m_VoiceLanguage == Language)
    {
        return;
    }

    m_VoiceLanguage = Language;

    if (m_bIsRunning)
    {
        m_Engine.Term();
        StartEngine();
        StartBgm();
    }
}

bool TaskSound::OnFinalize(void)
{
    CAudioMan::GetInstance().Finalize();
    m_Engine.Term();
    m_List.Reset();
    m_bIsRunning = false;
    m_bIsReady = false;

    return true;
}

void TaskSound::OnPostUpdate(const tp::fwk::FrameInfo& Frame)
{
    // 0x1403C7E60 (read).
    if (m_bIsFadingOut)
    {
        m_FadeElapsed += Frame.m_DeltaSeconds;

        if (m_FadeElapsed > m_FadeSeconds)
        {
            m_Engine.PostEvent(AkGetIdFromString(kStopMusicEvent), kGlobalObject);
            m_bIsFadingOut = false;
            m_PlayingBgm = 0;
        }
        else
        {
            m_Engine.SetRTPCValue(AkGetIdFromString(kMusicFader), 1.0f - m_FadeElapsed / m_FadeSeconds);
        }
    }

    CAudioMan::GetInstance().Update();
    m_Engine.RenderAudio();
}

// ---- Objects and events ----------------------------------------------------------------------------------------------------------

static AkVector ToEngine(const tp::K_MATH::CVector& Vector) noexcept
{
    return { -Vector.m_X, Vector.m_Y, Vector.m_Z };
}

AkGameObjectId TaskSound::CreateObject(const char* Name)
{
    if (!m_bIsRunning)
    {
        return kAkInvalidGameObject;
    }

    m_Engine.RegisterGameObject(m_NextObject, Name);

    return m_NextObject++;
}

void TaskSound::RemoveObject(AkGameObjectId ObjectId)
{
    if (m_bIsRunning && ObjectId != kAkInvalidGameObject)
    {
        m_Engine.UnregisterGameObject(ObjectId);
    }
}

void TaskSound::PlaceObject(AkGameObjectId ObjectId, const tp::K_MATH::CVector& Position, const tp::K_MATH::CVector& Front,
                            const tp::K_MATH::CVector& Up)
{
    if (m_bIsRunning && ObjectId != kAkInvalidGameObject)
    {
        m_Engine.SetPosition(ObjectId, { ToEngine(Front), ToEngine(Up), ToEngine(Position) });
    }
}

void TaskSound::SetPitch(AkGameObjectId ObjectId, float Cents)
{
    if (m_bIsRunning && ObjectId != kAkInvalidGameObject)
    {
        m_Engine.SetPitch(ObjectId, Cents);
    }
}

void TaskSound::PlaceListener(const tp::K_MATH::CVector& Position, const tp::K_MATH::CVector& Front, const tp::K_MATH::CVector& Up)
{
    PlaceObject(kListenerObject, Position, Front, Up);
}

AkPlayingId TaskSound::PostEvent(uint32_t EventId, AkGameObjectId ObjectId, bool KeepsPosition)
{
    const uint32_t Flags = KeepsPosition ? AkCallback_EnableGetSourcePlayPosition : 0;

    return m_bIsRunning ? m_Engine.PostEvent(EventId, ObjectId, Flags) : kAkInvalidPlayingId;
}

void TaskSound::PostGlobalEvent(const char* Name)
{
    PostEvent(AkGetIdFromString(Name), kGlobalObject);
}

void TaskSound::StopEvent(uint32_t EventId, AkGameObjectId ObjectId, AkPlayingId PlayingId, float Seconds)
{
    if (m_bIsRunning)
    {
        m_Engine.ExecuteActionOnEvent(EventId, AkActionKind::Stop, ObjectId, ToMilliseconds(Seconds), AkCurveInterpolation::Linear,
                                      PlayingId);
    }
}

void TaskSound::SetEventPaused(uint32_t EventId, AkGameObjectId ObjectId, AkPlayingId PlayingId, bool IsPaused)
{
    if (m_bIsRunning)
    {
        m_Engine.ExecuteActionOnEvent(EventId, IsPaused ? AkActionKind::Pause : AkActionKind::Resume, ObjectId, 0,
                                      AkCurveInterpolation::Linear, PlayingId);
    }
}

void TaskSound::SeekEvent(AkPlayingId PlayingId, float Seconds)
{
    if (m_bIsRunning)
    {
        m_Engine.SeekOnEvent(PlayingId, ToMilliseconds(Seconds));
    }
}

float TaskSound::GetDuration(AkPlayingId PlayingId) const
{
    const std::optional<CAkPlayingMgr::Entry> Entry = m_Engine.GetPlayingMgr().Find(PlayingId);

    return Entry ? Entry->m_Duration / static_cast<float>(kAkMillisecondsPerSecond) : 0.0f;
}

double TaskSound::GetSourcePosition(AkPlayingId PlayingId) const
{
    const std::optional<int32_t> Milliseconds = m_Engine.GetSourcePlayPosition(PlayingId, true);

    return Milliseconds ? static_cast<double>(*Milliseconds) / kAkMillisecondsPerSecond : 0.0;
}

void TaskSound::SetValue(const char* Name, float Value, float Seconds, AkGameObjectId ObjectId)
{
    if (m_bIsRunning)
    {
        m_Engine.SetRTPCValue(AkGetIdFromString(Name), Value, ObjectId, ToMilliseconds(Seconds));
    }
}

void TaskSound::SetVolumes(float Music, float Effects, float System, float Voices)
{
    const float Volumes[] = { Music, Effects, System, Voices };

    for (size_t Index = 0; Index < std::size(Volumes); ++Index)
    {
        m_Engine.SetRTPCValue(AkGetIdFromString(kVolumeNames[Index]), std::clamp(Volumes[Index], 0.0f, 1.0f));
    }
}

void TaskSound::SetAllMuted(bool IsMuted)
{
    if (m_bIsReady)
    {
        m_Engine.PostEvent(AkGetIdFromString(IsMuted ? "system_mute_all" : "system_unmute_all"), kEffectObject);
    }
}

void TaskSound::PlaySe(uint32_t Number)
{
    if (const uint32_t EventId = FindEffect(Number); EventId != 0)
    {
        m_Engine.PostEvent(EventId, kEffectObject);
    }
}

void TaskSound::PlaySe(const char* Name)
{
    if (m_bIsRunning)
    {
        m_Engine.PostEvent(AkGetIdFromString(Name), kEffectObject);
    }
}

void TaskSound::PlayBgm(uint32_t Number)
{
    SetValue(kMusicFader, 1.0f, 0.0f);
    m_bIsFadingOut = false;

    if (Number == m_PlayingBgm)
    {
        return;
    }

    // Without sound the number is all there is: scripts ask for it.
    m_PlayingBgm = Number;
    StartBgm();
}

void TaskSound::StartBgm(void)
{
    if (const uint32_t EventId = m_bIsReady ? m_Numbers.FindMusic(m_PlayingBgm) : 0; EventId != 0)
    {
        m_Engine.PostEvent(EventId, kMusicObject);
    }
}

void TaskSound::StopBgm(float Seconds)
{
    if (!m_bIsRunning)
    {
        m_PlayingBgm = 0;
    }

    if (m_PlayingBgm != 0)
    {
        m_bIsFadingOut = true;
        m_FadeSeconds = Seconds;
        m_FadeElapsed = 0.0f;
    }
}

void TaskSound::SetState(const char* Group, const char* State)
{
    if (m_bIsRunning)
    {
        m_Engine.SetState(AkGetIdFromString(Group), AkGetIdFromString(State));
    }
}

void TaskSound::SetSwitch(const char* Group, const char* Value, AkGameObjectId ObjectId)
{
    if (m_bIsRunning && ObjectId != kAkInvalidGameObject)
    {
        m_Engine.SetSwitch(AkGetIdFromString(Group), AkGetIdFromString(Value), ObjectId);
    }
}

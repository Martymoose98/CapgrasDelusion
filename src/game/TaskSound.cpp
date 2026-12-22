#include "game/TaskSound.h"

#include <algorithm>
#include <iterator>

#include "capgras/Log.h"
#include "libtp/fwk/ResourceManager.h"

static constexpr const char* kSoundFolder = "data/sound/";
static constexpr const char* kProgramName = "NieR Replicant ver.1.22474487139.exe";
static constexpr const char* kVoiceLanguage = "english(us)"; // the title has no voices; retail asks its settings
static constexpr const char* kStartMusicEvent = "music_init";
static constexpr const char* kStopMusicEvent = "music_stop";
static constexpr const char* kMusicFader = "BGM_Fader";
static constexpr const char* kVolumeNames[] = { "BGM_MASTER", "SE_MASTER", "SYS_MASTER", "VOICE_MASTER" };

// Retail numbers its objects from 0x10000000 on (0x1407C8B20, read) and takes one from a pool for every effect; ours has one for all.
static constexpr AkGameObjectId kGlobalObject = 0x10000000;
static constexpr AkGameObjectId kEffectObject = 0x10000001;
static constexpr AkGameObjectId kMusicObject = 20;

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

        AkInitSettings Settings;
        Settings.m_SoundFolder = m_GameFolder + kSoundFolder;
        Settings.m_ProgramPath = m_GameFolder + kProgramName;
        Settings.m_Language = kVoiceLanguage;
        m_Engine.Init(Settings);
        m_Engine.RegisterGameObject(kGlobalObject, "audio_global_obj");
        m_Engine.RegisterGameObject(kEffectObject, "effects");
        m_Engine.RegisterGameObject(kMusicObject, "BGM ch.0");
        m_Engine.PostEvent(AkGetIdFromString(kStartMusicEvent), kGlobalObject);
    }

    if (m_List && m_List->IsLoading())
    {
        return false;
    }

    m_bIsReady = m_List && m_List->IsReady() && m_Numbers.Initialize(*m_List);

    return true;
}

bool TaskSound::OnFinalize(void)
{
    m_Engine.Term();
    m_List.Reset();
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
        }
        else
        {
            m_Engine.SetRTPCValue(AkGetIdFromString(kMusicFader), 1.0f - m_FadeElapsed / m_FadeSeconds);
        }
    }

    m_Engine.RenderAudio();
}

void TaskSound::SetVolumes(float Music, float Effects, float System, float Voices)
{
    const float Volumes[] = { Music, Effects, System, Voices };

    for (size_t Index = 0; Index < std::size(Volumes); ++Index)
    {
        m_Engine.SetRTPCValue(AkGetIdFromString(kVolumeNames[Index]), std::clamp(Volumes[Index], 0.0f, 1.0f));
    }
}

void TaskSound::PlaySe(uint32_t Number)
{
    const uint32_t EventId = m_bIsReady ? m_Numbers.FindEffect(Number) : 0;

    if (EventId != 0)
    {
        m_Engine.PostEvent(EventId, kEffectObject);
    }
}

void TaskSound::PlayBgm(uint32_t Number)
{
    m_Engine.SetRTPCValue(AkGetIdFromString(kMusicFader), 1.0f);
    m_bIsFadingOut = false;

    const uint32_t EventId = m_bIsReady && Number != m_PlayingBgm ? m_Numbers.FindMusic(Number) : 0;

    if (EventId != 0)
    {
        m_PlayingBgm = Number;
        m_Engine.PostEvent(EventId, kMusicObject);
    }
}

void TaskSound::StopBgm(float Seconds)
{
    if (m_PlayingBgm != 0)
    {
        m_PlayingBgm = 0;
        m_bIsFadingOut = true;
        m_FadeSeconds = Seconds;
        m_FadeElapsed = 0.0f;
    }
}

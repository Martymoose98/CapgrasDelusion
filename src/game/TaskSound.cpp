#include "game/TaskSound.h"

#include "capgras/Log.h"
#include "libtp/fnd/Hash.h"
#include "libtp/fwk/ResourceManager.h"

static constexpr const char* kSoundFolder = "data/sound/";
static constexpr const char* kProgramName = "NieR Replicant ver.1.22474487139.exe";
static constexpr const char* kVoiceLanguage = "english(us)"; // the title has no voices; retail asks its settings
static constexpr const char* kStartMusicEvent = "music_init";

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
        m_Engine.PostEvent(tp::fnd::HashText(kStartMusicEvent));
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

void TaskSound::PlaySe(uint32_t Number)
{
    const uint32_t EventId = m_bIsReady ? m_Numbers.FindEffect(Number) : 0;

    if (EventId != 0)
    {
        m_Engine.PostEvent(EventId);
    }
}

void TaskSound::PlayBgm(uint32_t Number)
{
    const uint32_t EventId = m_bIsReady && Number != m_PlayingBgm ? m_Numbers.FindMusic(Number) : 0;

    if (EventId != 0)
    {
        m_PlayingBgm = Number;
        m_Engine.PostEvent(EventId);
    }
}

void TaskSound::StopBgm(float Seconds)
{
    m_PlayingBgm = 0;
    m_Engine.StopMusic(Seconds);
}

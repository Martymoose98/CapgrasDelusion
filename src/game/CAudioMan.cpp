#include "game/CAudioMan.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include "capgras/Log.h"
#include "game/TaskSound.h"

using tp::K_MATH::CVector;
using tp::sound::GameObject;

CAudioMan& CAudioMan::GetInstance(void)
{
    static CAudioMan s_Instance;

    return s_Instance;
}

// ---- Effects ---------------------------------------------------------------------------------------------------------------------

std::unique_ptr<GameObject> CAudioMan::TakeObject(void)
{
    if (!m_FreeObjects.empty())
    {
        std::unique_ptr<GameObject> Object = std::move(m_FreeObjects.back());
        m_FreeObjects.pop_back();

        return Object;
    }

    if (m_ObjectCount == kMaxSounds)
    {
        return nullptr;
    }

    ++m_ObjectCount;

    return std::make_unique<GameObject>("SoundPool");
}

SoundHandle CAudioMan::Start(uint32_t EventId, GameObject* Object, const CVector* Position, float Volume, float Seconds, bool KeepsPosition,
                             float PitchCents)
{
    if (EventId == 0 || m_Sounds.size() == kMaxSounds || !TaskSound::GetInstance().IsRunning())
    {
        return {};
    }

    Sound New;

    if (Object == nullptr)
    {
        New.m_Pooled = TakeObject();
        Object = New.m_Pooled.get();
    }

    if (Object == nullptr)
    {
        return {};
    }

    Object->SetVolume(Volume, Seconds);

    // Those of the pool may have been somebody else's before.
    if (New.m_Pooled)
    {
        TaskSound::GetInstance().SetPitch(Object->GetId(), PitchCents);
    }

    if (Position != nullptr)
    {
        Object->SetPosition(*Position);
    }

    New.m_EventId = EventId;
    New.m_ObjectId = Object->GetId();
    New.m_PlayingId = Object->PostEvent(EventId, KeepsPosition);

    if (New.m_PlayingId == kAkInvalidPlayingId)
    {
        if (New.m_Pooled)
        {
            m_FreeObjects.push_back(std::move(New.m_Pooled));
        }

        return {};
    }

    New.m_Number = ++m_LastNumber;
    m_Sounds.push_back(std::move(New));

    return { m_LastNumber };
}

SoundHandle CAudioMan::PlaySe(uint32_t Number, const CVector* Position, float Volume, float Seconds, float PitchCents)
{
    return Start(TaskSound::GetInstance().FindEffect(Number), nullptr, Position, Volume, Seconds, false, PitchCents);
}

SoundHandle CAudioMan::PlaySe(const char* Name, const CVector* Position, float Volume, float Seconds)
{
    return Start(AkGetIdFromString(Name), nullptr, Position, Volume, Seconds);
}

SoundHandle CAudioMan::PlaySe(const char* Name, GameObject& Object, float Volume, float Seconds)
{
    return Start(AkGetIdFromString(Name), &Object, nullptr, Volume, Seconds);
}

SoundHandle CAudioMan::PlayVoice(const char* LineName, float Volume)
{
    static constexpr const char* kPrefix = "ra_";

    return Start(TaskSound::GetInstance().FindVoice((std::string(kPrefix) + LineName).c_str()), nullptr, nullptr, Volume, 0.0f);
}

SoundHandle CAudioMan::PlayScene(const char* Name, float Volume, float Seconds)
{
    const uint32_t EventId = TaskSound::GetInstance().FindVoice(Name);

    if (EventId == 0 && TaskSound::GetInstance().IsRunning())
    {
        capgras::Log("there is no sound called %s", Name);
    }

    return Start(EventId, nullptr, nullptr, Volume, Seconds, true);
}

SoundHandle CAudioMan::FindScene(const char* Name) const noexcept
{
    const auto IsIt = [EventId = AkGetIdFromString(Name)](const Sound& Entry) { return Entry.m_EventId == EventId; };
    const auto Found = std::find_if(m_Sounds.begin(), m_Sounds.end(), IsIt);

    return { Found != m_Sounds.end() ? Found->m_Number : 0 };
}

double CAudioMan::GetPosition(SoundHandle Which) const
{
    const Sound* Found = Find(Which);

    return Found != nullptr ? TaskSound::GetInstance().GetSourcePosition(Found->m_PlayingId) : 0.0;
}

const CAudioMan::Sound* CAudioMan::Find(SoundHandle Which) const noexcept
{
    const auto IsIt = [Which](const Sound& Entry) { return Entry.m_Number == Which.m_Number; };
    const auto Found = std::find_if(m_Sounds.begin(), m_Sounds.end(), IsIt);

    return Found != m_Sounds.end() ? &*Found : nullptr;
}

void CAudioMan::SetPosition(SoundHandle Which, const CVector& Position)
{
    const Sound* Found = Find(Which);

    if (Found != nullptr && Found->m_Pooled)
    {
        Found->m_Pooled->SetPosition(Position);
    }
}

void CAudioMan::SetVolume(SoundHandle Which, float Volume, float Seconds)
{
    const Sound* Found = Find(Which);

    if (Found != nullptr && Found->m_Pooled)
    {
        Found->m_Pooled->SetVolume(Volume, Seconds);
    }
}

void CAudioMan::Stop(SoundHandle Which, float Seconds)
{
    if (const Sound* Found = Find(Which))
    {
        TaskSound::GetInstance().StopEvent(Found->m_EventId, Found->m_ObjectId, Found->m_PlayingId, Seconds);
    }
}

void CAudioMan::SetPaused(SoundHandle Which, bool IsPaused)
{
    if (const Sound* Found = Find(Which))
    {
        TaskSound::GetInstance().SetEventPaused(Found->m_EventId, Found->m_ObjectId, Found->m_PlayingId, IsPaused);
    }
}

void CAudioMan::Seek(SoundHandle Which, float Seconds)
{
    if (const Sound* Found = Find(Which))
    {
        TaskSound::GetInstance().SeekEvent(Found->m_PlayingId, Seconds);
    }
}

float CAudioMan::GetDuration(SoundHandle Which) const
{
    const Sound* Found = Find(Which);

    return Found != nullptr ? TaskSound::GetInstance().GetDuration(Found->m_PlayingId) : 0.0f;
}

void CAudioMan::Update(void)
{
    const auto IsPlaying = [](const Sound& Entry) { return TaskSound::GetInstance().IsPlaying(Entry.m_PlayingId); };
    const auto FirstEnded = std::stable_partition(m_Sounds.begin(), m_Sounds.end(), IsPlaying);

    for (auto Ended = FirstEnded; Ended != m_Sounds.end(); ++Ended)
    {
        if (Ended->m_Pooled)
        {
            m_FreeObjects.push_back(std::move(Ended->m_Pooled));
        }
    }

    m_Sounds.erase(FirstEnded, m_Sounds.end());
}

void CAudioMan::Finalize(void) noexcept
{
    m_Sounds.clear();
    m_FreeObjects.clear();
    m_ObjectCount = 0;
    m_EnvironmentSounds.clear();
}

// ---- A map -----------------------------------------------------------------------------------------------------------------------

bool CAudioMan::AddEnvironmentSound(uint32_t Number, const CVector& Position, float Volume)
{
    if (m_EnvironmentSounds.size() == kMaxEnvironmentSounds)
    {
        return false;
    }

    m_EnvironmentSounds.push_back({ Number, Position, Volume });

    return true;
}

void CAudioMan::BeginMap(void)
{
    static constexpr const char* kResumeEvents[] = { "se088581_am_resume", "se088583_ba_resume", "amb_resume" };

    // The end of the map before has turned them down.
    for (const char* Name : kResumeEvents)
    {
        if (m_bResumesEnvironment)
        {
            TaskSound::GetInstance().PostGlobalEvent(Name);
        }
    }

    size_t Started = 0;

    for (const EnvironmentSound& Entry : m_EnvironmentSounds)
    {
        Started += PlaySe(Entry.m_Number, &Entry.m_Position, Entry.m_Volume) ? 1 : 0;
    }

    if (!m_EnvironmentSounds.empty())
    {
        capgras::Log("%zu of the level's %zu sounds have begun", Started, m_EnvironmentSounds.size());
    }
}

void CAudioMan::EndMap(void)
{
    static constexpr float kFadeSeconds = 1.25f; // 0x1412091AC

    for (const Sound& Entry : m_Sounds)
    {
        Stop({ Entry.m_Number }, kFadeSeconds);
    }

    TaskSound::GetInstance().PostGlobalEvent("exit_game");
    m_bResumesEnvironment = true;
    m_EnvironmentSounds.clear();
}

// ---- Music -----------------------------------------------------------------------------------------------------------------------

void CAudioMan::SetBgmVolume(float Volume, float Seconds)
{
    TaskSound::GetInstance().SetValue("BGM_Volume", Volume, Seconds);
}

void CAudioMan::SetBgmLayerVolume(uint32_t Layer, float Volume, float Seconds)
{
    static constexpr const char* kLayerValues[kMusicLayers] = { "OCHE", "RYTHM", "VOCAL_A", "VOCAL_B" };

    if (Layer < kMusicLayers)
    {
        TaskSound::GetInstance().SetValue(kLayerValues[Layer], Volume, Seconds);
    }
}

void CAudioMan::SetReverb(float Amount)
{
    TaskSound::GetInstance().SetValue("SetReverb", Amount, 0.0f);
}

// ---- The ears --------------------------------------------------------------------------------------------------------------------

void CAudioMan::UpdateListener(const CVector& Eye, const CVector& Forward, const CVector& Up, const CVector* Player)
{
    CVector Position = Eye;

    if (m_bIsListenerNearPlayer && Player != nullptr)
    {
        const CVector Way = Eye - *Player;
        const float Distance = std::sqrt(Way.m_X * Way.m_X + Way.m_Y * Way.m_Y + Way.m_Z * Way.m_Z);

        if (Distance > m_ListenerDistance)
        {
            Position = *Player + Way * (m_ListenerDistance / Distance);
        }
    }

    m_ListenerPosition = Position;
    TaskSound::GetInstance().PlaceListener(Position, Forward, Up);
}

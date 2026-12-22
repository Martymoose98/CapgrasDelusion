#include "game/ScriptSounds.h"

#include <algorithm>
#include <cctype>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "libtp/res/ResFile.h"
#include "libtp/res/ResourcePack.h"

static constexpr const char* kPathPack = "snow/path/ai_path_all"; // up to three files for each level
static constexpr const char* kSoundPathEnding = "_ai_path002.scrl";

ScriptSounds& ScriptSounds::GetInstance(void)
{
    static ScriptSounds s_Instance;

    return s_Instance;
}

// ---- Files and maps --------------------------------------------------------------------------------------------------------------

void ScriptSounds::LoadFiles(void)
{
    if (!m_PathFiles)
    {
        m_PathFiles = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPathPack);
    }
}

bool ScriptSounds::IsLoading(void) const noexcept
{
    return m_PathFiles && m_PathFiles->IsLoading();
}

void ScriptSounds::Finalize(void) noexcept
{
    m_PathFiles.Reset();
}

void ScriptSounds::BeginMap(std::string Level)
{
    std::transform(Level.begin(), Level.end(), Level.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    const std::string Name = Level + kSoundPathEnding;
    const auto* const pFile = m_PathFiles && m_PathFiles->IsReady()
                                  ? dynamic_cast<const tp::res::ResFile*>(m_PathFiles->Find(tp::fnd::HashTextPtr(Name.c_str())))
                                  : nullptr;

    m_Paths = pFile != nullptr ? PathGraph::Read(pFile->GetHeader()) : PathGraph();
}

void ScriptSounds::EndMap(void)
{
    m_Slots = {};
    m_PathSounds.clear();
    m_Paths = {};
}

void ScriptSounds::Update(const tp::K_MATH::CVector& Listener)
{
    for (PathSound& Sound : m_PathSounds)
    {
        Sound.Update(m_Paths, Listener);
    }
}

// ---- Effects ---------------------------------------------------------------------------------------------------------------------

void ScriptSounds::PlaySe(uint32_t Number, size_t Slot, float Volume, float Seconds, const tp::K_MATH::CVector* pPosition)
{
    if (Slot < kSlots)
    {
        Keep(CAudioMan::GetInstance().PlaySe(Number, pPosition, Volume, Seconds), Slot);
    }
}

void ScriptSounds::PlayScene(const char* Name, size_t Slot, float Volume, float Seconds)
{
    if (Slot < kSlots)
    {
        Keep(CAudioMan::GetInstance().PlayScene(Name, Volume, Seconds), Slot);
    }
}

void ScriptSounds::Keep(SoundHandle Sound, size_t Slot)
{
    if (Sound)
    {
        std::erase_if(m_Slots[Slot], [](SoundHandle Old) { return !CAudioMan::GetInstance().IsPlaying(Old); });
        m_Slots[Slot].push_back(Sound);
    }
}

void ScriptSounds::StopSe(size_t Slot, float Seconds)
{
    if (Slot >= kSlots)
    {
        return;
    }

    for (const SoundHandle Sound : m_Slots[Slot])
    {
        CAudioMan::GetInstance().Stop(Sound, Seconds);
    }

    m_Slots[Slot].clear();
}

void ScriptSounds::SetSeVolume(size_t Slot, float Volume, float Seconds)
{
    if (Slot < kSlots)
    {
        for (const SoundHandle Sound : m_Slots[Slot])
        {
            CAudioMan::GetInstance().SetVolume(Sound, Volume, Seconds);
        }
    }
}

bool ScriptSounds::StartPathSound(int32_t Line, uint32_t FirstNumber, int32_t Count)
{
    static constexpr int32_t kMostEmitters = 3; // the room that retail has; one script asks for 31

    if (!m_Paths.HasLine(Line) || Count <= 0)
    {
        capgras::Log("the level has no line %d for sound %u", Line, FirstNumber);
        return false;
    }

    capgras::Log("sound %u lies along line %d of the level", FirstNumber, Line);
    m_PathSounds.emplace_back(Line, FirstNumber, static_cast<size_t>(std::min(Count, kMostEmitters)));

    return true;
}

void ScriptSounds::StopPathSound(int32_t Line, int32_t FirstNumber)
{
    const auto IsMeant = [Line, FirstNumber](const PathSound& Sound)
    { return (Line <= 0 || Sound.GetLine() == Line) && (FirstNumber < 0 || Sound.GetFirstNumber() == static_cast<uint32_t>(FirstNumber)); };

    for (PathSound& Sound : m_PathSounds)
    {
        if (IsMeant(Sound))
        {
            Sound.Stop();
        }
    }

    std::erase_if(m_PathSounds, IsMeant);
}

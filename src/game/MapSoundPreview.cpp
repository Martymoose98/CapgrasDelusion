#include "game/MapSoundPreview.h"

#include <algorithm>
#include <array>
#include <cctype>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/CAudioMan.h"
#include "game/ScriptSounds.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResFile.h"
#include "libtp/res/ResourcePack.h"

using Value = LuaProgram::Value;

static constexpr const char* kMusicFunction = "SET_DEFAULT_BGM";
static constexpr const char* kSurroundingsFunction = "Set_Env_Sound";

void MapSoundPreview::Load(const std::string& Map)
{
    m_Name = Map;
    std::transform(m_Name.begin(), m_Name.end(), m_Name.begin(), [](unsigned char Letter) { return static_cast<char>(toupper(Letter)); });
    m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Script, ("snow/script/" + m_Name).c_str());
}

bool MapSoundPreview::IsLoading(void) const noexcept
{
    return m_Pack && m_Pack->IsLoading();
}

void MapSoundPreview::Begin(void)
{
    static constexpr size_t kLongestName = 31; // the packages cut their names there

    const auto* const pFile = m_Pack && m_Pack->IsReady()
                                  ? dynamic_cast<const tp::res::ResFile*>(m_Pack->Find(tp::fnd::HashTextPtr((m_Name + ".pak").c_str())))
                                  : nullptr;

    if (pFile == nullptr)
    {
        return;
    }

    const tp::res::Kpk Parts(pFile->GetHeader());
    m_Program = LuaProgram::Read(Parts.GetBytes(Parts.Find((m_Name + ".lub").substr(0, kLongestName).c_str())));

    if (!m_Program)
    {
        return;
    }

    LuaRunner::Host& Game = *this;
    LuaRunner Runner(*m_Program, Game);

    if (!Runner.Start())
    {
        capgras::Log("the script could not be followed to its end: some of its functions have no names");
    }

    for (const char* Name : { kMusicFunction, kSurroundingsFunction })
    {
        if (Runner.Has(Name) && !Runner.Call(Name))
        {
            capgras::Log("the script's %s could not be followed to its end", Name);
        }
    }

    const ScriptSounds& Sounds = ScriptSounds::GetInstance();
    capgras::Log("the script asks for music %u and %zu sounds at once", Sounds.GetBgm(), Sounds.GetPlayingCount());
}

void MapSoundPreview::End(void) noexcept
{
    m_Program.reset();
    m_Pack.Reset();
}

Value MapSoundPreview::Call(std::string_view Name, std::span<const Value> Arguments)
{
    ScriptSounds& Sounds = ScriptSounds::GetInstance();
    CAudioMan& Audio = CAudioMan::GetInstance();
    const auto GetFloat = [Arguments](size_t Index) { return static_cast<float>(GetNumber(Arguments, Index)); };
    const auto GetInteger = [Arguments](size_t Index) { return static_cast<int32_t>(GetNumber(Arguments, Index)); };
    const auto GetIndex = [&GetInteger](size_t Index) { return static_cast<size_t>(static_cast<uint32_t>(GetInteger(Index))); };

    if (Name == "_PlayBgm" || Name == "_PlayBgmForce")
    {
        Sounds.PlayBgm(static_cast<uint32_t>(GetInteger(0)));
    }
    else if (Name == "_PlayBgmSetVolume")
    {
        static constexpr size_t kFirstLayer = 3;
        std::array<ScriptSounds::Layer, CAudioMan::kMusicLayers> Layers;

        for (size_t Index = 0; Index < Layers.size(); ++Index)
        {
            Layers[Index] = { GetFloat(kFirstLayer + 2 * Index), GetFloat(kFirstLayer + 2 * Index + 1) };
        }

        Sounds.PlayBgm(static_cast<uint32_t>(GetInteger(0)), { GetFloat(1), GetFloat(2) }, Layers);
    }
    else if (Name == "_GetPlayBgm")
    {
        return double{ static_cast<float>(Sounds.GetBgm()) };
    }
    else if (Name == "_StopBgm")
    {
        Sounds.StopBgm(GetFloat(0));
    }
    else if (Name == "_SetBgmMasterVolume")
    {
        Audio.SetBgmVolume(GetFloat(0), GetFloat(1));
    }
    else if (Name == "_SetBgmLayerVolume")
    {
        Audio.SetBgmLayerVolume(static_cast<uint32_t>(GetInteger(0)), GetFloat(1), GetFloat(2));
    }
    else if (Name == "_PlaySe")
    {
        Sounds.PlaySe(static_cast<uint32_t>(GetInteger(0)), GetIndex(1), GetFloat(2), GetFloat(3));
    }
    else if (Name == "_StopSe")
    {
        Sounds.StopSe(GetIndex(0), GetFloat(1));
    }
    else if (Name == "_StartPathSound")
    {
        Sounds.StartPathSound(GetInteger(0), static_cast<uint32_t>(GetInteger(1)), GetInteger(2));
    }
    else if (Name == "_SetReverb")
    {
        Audio.SetReverb(GetFloat(0));
    }
    else if (Name == "_SetListenerPoint")
    {
        Audio.SetListenerNearPlayer(GetInteger(0) == 1);
    }
    else if (Name == "_SetListenerOffset")
    {
        Audio.SetListenerDistance(GetFloat(0));
    }
    else if (Name == "LIB_IsNowWeatherFine") // of a script that all maps share; it asks a counter, and 0 is fine weather
    {
        return 1.0;
    }

    return 0.0;
}

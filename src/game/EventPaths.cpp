#include "game/EventPaths.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <span>

#include "capgras/ByteRange.h"
#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/res/ResFile.h"

static constexpr float kFramesPerSecond = 60.0f;

/** @brief "A_way.emt" becomes "a_way". */
static std::string MakePathName(std::string File)
{
    std::transform(File.begin(), File.end(), File.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    return File.substr(0, File.find(".emt"));
}

void EventPaths::Load(const std::string& Folder, const std::string& File)
{
    if (File.empty())
    {
        return;
    }

    const std::string Name = MakePathName(File);
    const auto [Path, IsNew] = m_Paths.try_emplace(Name);

    if (!IsNew)
    {
        return;
    }

    // Nearly all have small letters, whatever the scene writes; a few have the capitals that it does. Which retail asks for was not read.
    tp::res::AssetArchiveContainer& Archives = tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives();
    const std::string AsWritten = Folder + File.substr(0, File.find(".emt")) + "_emtl";
    const bool IsThere = Archives.Find(tp::fnd::HashTextPtr(AsWritten.c_str())).m_pFile != nullptr;

    Path->second.m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::EventScene,
                                                           (IsThere ? AsWritten : Folder + Name + "_emtl").c_str());
}

void EventPaths::Open(void)
{
    for (auto& [Name, Way] : m_Paths)
    {
        const tp::res::ResFile* pFile = nullptr;

        if (Way.m_Pack && Way.m_Pack->IsReady())
        {
            for (const std::unique_ptr<tp::res::Resource>& File : Way.m_Pack->GetResources())
            {
                pFile = pFile != nullptr ? pFile : dynamic_cast<const tp::res::ResFile*>(File.get());
            }
        }

        if (pFile == nullptr)
        {
            capgras::Log("a scene has no way %s", Name.c_str());
            continue;
        }

        const std::span<const uint8_t> File = pFile->GetHeader();
        const auto* const pHeader = reinterpret_cast<const tp::effect_lib::EmtHeader*>(File.data());
        const capgras::ByteRange Bytes(File.data(), File.size());
        Way.m_Player = tp::effect_lib::CEmtPlayer(Bytes, pHeader);
        Way.m_Light = tp::effect_lib::CEmtLightPlayer(Bytes, pHeader);
    }
}

const EventPaths::Path* EventPaths::Find(const std::string& File) const
{
    const auto Way = !File.empty() ? m_Paths.find(MakePathName(File)) : m_Paths.end();

    return Way != m_Paths.end() ? &Way->second : nullptr;
}

bool EventPaths::GetMatrix(const std::string& File, float Seconds, tp::K_MATH::CMatrix& Result) const
{
    const Path* const pWay = Find(File);

    return pWay != nullptr && pWay->m_Player.GetMatrix(Seconds * kFramesPerSecond, Result);
}

std::optional<tp::effect_lib::CEmtLightPlayer::Light> EventPaths::GetLight(const std::string& File, float Seconds) const
{
    const Path* const pWay = Find(File);

    return pWay != nullptr && pWay->m_Light.IsReady() ? std::optional(pWay->m_Light.GetLight(Seconds * kFramesPerSecond)) : std::nullopt;
}

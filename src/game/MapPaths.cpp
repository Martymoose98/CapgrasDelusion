#include "game/MapPaths.h"

#include <algorithm>
#include <cctype>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "libtp/fnd/Text.h"
#include "libtp/res/ResFile.h"
#include "libtp/res/ResourcePack.h"

static constexpr const char* kPack = "snow/path/ai_path_all";

MapPaths& MapPaths::GetInstance(void)
{
    static MapPaths s_Instance;

    return s_Instance;
}

void MapPaths::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPack);
    }
}

bool MapPaths::IsLoading(void) const noexcept { return m_Files && m_Files->IsLoading(); }

void MapPaths::Finalize(void) noexcept
{
    EndMap();
    m_Files.Reset();
}

void MapPaths::BeginMap(std::string Level)
{
    static constexpr int32_t kNameLength = 256;

    EndMap();

    if (!m_Files || !m_Files->IsReady())
    {
        return;
    }

    std::transform(Level.begin(), Level.end(), Level.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });

    int32_t FoundCount = 0;

    for (size_t Index = 0; Index < m_Nets.size(); ++Index)
    {
        const tp::fnd::TextFormat<kNameLength> Name("%s_ai_path%03u.scrl", Level.c_str(), static_cast<uint32_t>(Index));
        const auto* const pFile = dynamic_cast<const tp::res::ResFile*>(m_Files->Find(tp::fnd::HashTextPtr(Name.Get())));
        m_Nets[Index] = pFile != nullptr ? PathGraph::Read(pFile->GetHeader()) : PathGraph();
        FoundCount += pFile != nullptr ? 1 : 0;
    }

    capgras::Log("%s: %d nets of ways", Level.c_str(), FoundCount);
}

void MapPaths::EndMap(void) { m_Nets = {}; }

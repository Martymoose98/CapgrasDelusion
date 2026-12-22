#include "game/AssetManager.h"

#include <algorithm>

#include "libtp/fwk/ResourceManager.h"

using tp::fnd::SharedHandle;
using tp::res::ResourcePack;

AssetManager& AssetManager::GetInstance(void)
{
    static AssetManager s_Instance;

    return s_Instance;
}

const SharedHandle<ResourcePack>* AssetManager::Find(const char* Name) const noexcept
{
    for (const std::vector<AssetInfo>& List : m_Lists)
    {
        for (const AssetInfo& Asset : List)
        {
            if (Asset.m_Name == Name)
            {
                return &Asset.m_Pack;
            }
        }
    }

    return nullptr;
}

SharedHandle<ResourcePack> AssetManager::Load(Owner List, const char* Name)
{
    if (const SharedHandle<ResourcePack>* Known = Find(Name))
    {
        return *Known;
    }

    SharedHandle<ResourcePack> Pack = tp::fwk::ResourceManager::GetInstance().Load(Name);

    if (Pack)
    {
        m_Lists[static_cast<size_t>(List)].push_back({ Pack, Name });
    }

    return Pack;
}

bool AssetManager::IsLoading(Owner List) const noexcept
{
    const std::vector<AssetInfo>& Assets = m_Lists[static_cast<size_t>(List)];

    return std::any_of(Assets.begin(), Assets.end(), [](const AssetInfo& Asset) { return Asset.m_Pack->IsLoading(); });
}

void AssetManager::ReleaseMap(void) noexcept
{
    for (size_t List = static_cast<size_t>(Owner::Always) + 1; List < m_Lists.size(); ++List)
    {
        m_Lists[List].clear();
    }
}

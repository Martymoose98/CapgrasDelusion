#include "libtp/res/AssetArchiveContainer.h"

#include <algorithm>
#include <string_view>

namespace tp::res
{

bool AssetArchiveContainer::OpenBase(const char* Folder, std::string& Error)
{
    m_bHasBase = m_Base.Open(Folder, nullptr, Error);

    return m_bHasBase;
}

bool AssetArchiveContainer::AddArchive(const char* Root, std::string& Error)
{
    const std::lock_guard<std::mutex> Guard(m_Lock);
    const auto IsSame = [Root](const AddedArchive& Other) { return Other.m_Root == Root; };

    if (std::any_of(m_Added.begin(), m_Added.end(), IsSame))
    {
        Error = std::string("already there: ") + Root;
        return false;
    }

    auto Added = std::make_unique<AssetArchive>();

    if (!Added->Open("", Root, Error))
    {
        return false;
    }

    m_Added.push_back({ Root, std::move(Added) });

    return true;
}

const char* AssetArchiveContainer::FindName(uint32_t Hash)
{
    if (const char* const pName = m_bHasBase ? m_Base.FindName(Hash) : nullptr)
    {
        return pName;
    }

    const std::lock_guard<std::mutex> Guard(m_Lock);

    for (const AddedArchive& Other : m_Added)
    {
        if (const char* const pName = Other.m_pArchive->FindName(Hash))
        {
            return pName;
        }
    }

    return nullptr;
}

std::vector<std::string> AssetArchiveContainer::FindNames(const std::string& Beginning)
{
    std::vector<std::string> Names;

    const auto AddFrom = [&Names, &Beginning](const AssetArchive& Archive)
    {
        for (uint32_t Index = 0; Index < Archive.GetFileCount(); ++Index)
        {
            const char* const pName = Archive.GetFile(Index).m_Name.m_Text.Get();

            if (pName != nullptr && std::string_view(pName).starts_with(Beginning))
            {
                Names.emplace_back(pName);
            }
        }
    };

    if (m_bHasBase)
    {
        AddFrom(m_Base);
    }

    const std::lock_guard<std::mutex> Guard(m_Lock);

    for (const AddedArchive& Other : m_Added)
    {
        AddFrom(*Other.m_pArchive);
    }

    return Names;
}

AssetArchiveContainer::FoundFile AssetArchiveContainer::Find(const fnd::HashTextPtr& Name)
{
    const tpArchiveFileParam::File* Found = m_bHasBase ? m_Base.Find(Name) : nullptr;

    if (Found != nullptr)
    {
        return { &m_Base, Found };
    }

    const std::lock_guard<std::mutex> Guard(m_Lock);

    for (const AddedArchive& Other : m_Added)
    {
        Found = Other.m_pArchive->Find(Name);

        if (Found != nullptr)
        {
            return { Other.m_pArchive.get(), Found };
        }
    }

    return {};
}

} // namespace tp::res

#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "libtp/res/AssetArchive.h"

namespace tp::res
{

/** @brief The base game's archives and, behind them, any that were added. Class name from RTTI. */
class AssetArchiveContainer
{
public:
    struct FoundFile
    {
        AssetArchive* m_pArchive = nullptr;
        const tpArchiveFileParam::File* m_pFile = nullptr;
    };

    AssetArchiveContainer(void) = default;
    virtual ~AssetArchiveContainer(void) = default;

    AssetArchiveContainer(const AssetArchiveContainer&) = delete;
    AssetArchiveContainer& operator=(const AssetArchiveContainer&) = delete;

    /** @brief The base game's index in Folder, which ends in a slash. 0x1408ED580 (read). */
    bool OpenBase(const char* Folder, std::string& Error);

    /** @brief Whether the base game's index is open. 0x1408ED720 (read). */
    bool HasBase(void) const noexcept { return m_bHasBase; }

    /** @brief One more index, whose paths all start with Root. False for a root that is there already. 0x1408ECAD0 (read). */
    bool AddArchive(const char* Root, std::string& Error);

    /** @brief Looks in the base first, then in the others in the order they came. 0x1408ED140 (read). */
    FoundFile Find(const fnd::HashTextPtr& Name);

    /** @brief The name of a file by its hash, in the same order; null when there is none. Ours. */
    const char* FindName(uint32_t Hash);

    /** @brief The names of all files that begin so, those of every index, in no order. Ours. */
    std::vector<std::string> FindNames(const std::string& Beginning);

private:
    struct AddedArchive
    {
        std::string m_Root;
        std::unique_ptr<AssetArchive> m_pArchive;
    };

    AssetArchive m_Base;
    bool m_bHasBase = false;
    std::vector<AddedArchive> m_Added;
    std::mutex m_Lock;
};

} // namespace tp::res

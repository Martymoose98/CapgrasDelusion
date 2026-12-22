#pragma once

#include <memory>
#include <string>
#include <vector>

#include "libtp/res/AssetArchive.h"

/**
 * @brief The indexes of one installed game: the base game's, then each DLC's. Ours.
 */
struct Game
{
    struct Part
    {
        std::string m_Name; // "base game", or the DLC's folder
        std::unique_ptr<tp::res::AssetArchive> m_pArchive;
    };

    struct FoundFile
    {
        const tp::res::AssetArchive* m_pArchive = nullptr;
        const tp::res::tpArchiveFileParam::File* m_pFile = nullptr;
    };

    std::vector<Part> m_Parts;

    /** @brief Opens every index under Folder: the game's folder, or any folder with an info.arc in it. Says what failed. */
    bool Open(const char* Folder);

    FoundFile Find(const char* Name) const;

private:
    bool AddPart(const std::string& Name, const std::string& Folder);
};

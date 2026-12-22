#include "Game.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

static constexpr const char* kIndexName = "info.arc";

bool Game::Open(const char* Folder)
{
    const std::filesystem::path Root(Folder);
    const std::filesystem::path Data = Root / "data";

    if (!std::filesystem::exists(Data / kIndexName))
    {
        if (std::filesystem::exists(Root / kIndexName))
        {
            return AddPart(Root.filename().string(), Root.generic_string() + "/");
        }

        fprintf(stderr, "no %s in this folder or its data folder: %s\n", kIndexName, Folder);
        return false;
    }

    if (!AddPart("base game", Data.generic_string() + "/"))
    {
        return false;
    }

    const std::filesystem::path Dlc = Root / "dlc";
    std::vector<std::filesystem::path> DlcFolders;

    if (std::filesystem::is_directory(Dlc))
    {
        for (const std::filesystem::directory_entry& Entry : std::filesystem::directory_iterator(Dlc))
        {
            if (std::filesystem::exists(Entry.path() / kIndexName))
            {
                DlcFolders.push_back(Entry.path());
            }
        }
    }

    std::sort(DlcFolders.begin(), DlcFolders.end());

    for (const std::filesystem::path& DlcFolder : DlcFolders)
    {
        if (!AddPart(DlcFolder.filename().string(), DlcFolder.generic_string() + "/"))
        {
            return false;
        }
    }

    return true;
}

Game::FoundFile Game::Find(const char* Name) const
{
    for (const Part& GamePart : m_Parts)
    {
        const tp::res::tpArchiveFileParam::File* pFile = GamePart.m_pArchive->Find(Name);

        if (pFile != nullptr)
        {
            return { GamePart.m_pArchive.get(), pFile };
        }
    }

    return {};
}

bool Game::AddPart(const std::string& Name, const std::string& Folder)
{
    auto pArchive = std::make_unique<tp::res::AssetArchive>();
    std::string Error;

    if (!pArchive->Open(Folder.c_str(), nullptr, Error))
    {
        fprintf(stderr, "%s: %s\n", Name.c_str(), Error.c_str());
        return false;
    }

    m_Parts.push_back({ Name, std::move(pArchive) });

    return true;
}

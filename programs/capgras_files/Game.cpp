#include "Game.h"

#include <cstdio>

static constexpr const char* kIndexName = "info.arc";
static constexpr const char* kDataFolder = "data/";
static constexpr const char* kDlcFolder = "dlc/dlc01/"; // the only one the exe names

static bool HasIndex(const std::string& Folder)
{
    tp::fs::File Index;

    return Index.Open((Folder + kIndexName).c_str());
}

bool Game::Open(const char* Folder)
{
    const std::string Root = std::string(Folder) + "/";

    if (HasIndex(Root))
    {
        return AddPart(Folder, Root);
    }

    if (!HasIndex(Root + kDataFolder))
    {
        fprintf(stderr, "no %s in this folder or its data folder: %s\n", kIndexName, Folder);
        return false;
    }

    return AddPart("base game", Root + kDataFolder) && (!HasIndex(Root + kDlcFolder) || AddPart("dlc01", Root + kDlcFolder));
}

Game::FoundFile Game::Find(const char* Name) const
{
    for (const Part& GamePart : m_Parts)
    {
        const tp::res::tpArchiveFileParam::File* File = GamePart.m_pArchive->Find(tp::fnd::HashTextPtr(Name));

        if (File != nullptr)
        {
            return { GamePart.m_pArchive.get(), File };
        }
    }

    return {};
}

bool Game::AddPart(const std::string& Name, const std::string& Folder)
{
    auto Archive = std::make_unique<tp::res::AssetArchive>();
    std::string Error;

    if (!Archive->Open(Folder.c_str(), nullptr, Error))
    {
        fprintf(stderr, "%s: %s\n", Name.c_str(), Error.c_str());
        return false;
    }

    m_Parts.push_back({ Name, std::move(Archive) });

    return true;
}

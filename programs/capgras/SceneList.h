#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

/** @brief One scene of the story, as far as its files say something about it. */
struct SceneEntry
{
    std::string m_Folder; // in snow/event/, in small letters as all of it
    std::string m_Name;   // as the scripts write it: its other files go by that, and the archives tell small letters from capitals
    std::string m_Phase; // the script that starts it, whose map it is played in; empty: not known
    bool m_bIsPhaseGuessed = false; // no script names it, so it is that of the scene before it
    size_t m_CutCount = 0;
    float m_Seconds = 0.0f;
    std::vector<std::string> m_Lacks; // what is not built yet, or not there
    std::string m_Obstacle;           // why it cannot be played; empty: it can

    bool IsPlayable(void) const noexcept { return m_Obstacle.empty(); }

    /** @brief In words, for the list and the log. */
    std::string GetState(void) const;
};

/**
 * @brief All scenes that the archives have, and what each needs. Ours: the game has no such list. Nothing in here knows a scene by name:
 * the names are those of the folders in snow/event/, and a scene's map is that of the script which names it.
 */
class SceneList
{
public:
    /** @brief Asks for the texts of all scenes and for all scripts. */
    void Load(void);

    /** @brief Looks through what has come. Once a frame. @return whether that was all */
    bool Update(void);
    bool IsLoading(void) const noexcept { return !m_Files.empty(); }

    /** @brief How many files there are, and how many are still to come. */
    size_t GetFileCount(void) const noexcept { return m_FileCount; }
    size_t GetFilesLeft(void) const noexcept { return m_Files.size(); }

    /** @brief By folder, which is the order of the story as far as the numbers in it go. */
    const std::vector<SceneEntry>& GetScenes(void) const noexcept { return m_Scenes; }

    void Clear(void) noexcept;

private:
    struct File
    {
        std::string m_Name; // of the scene or the script
        bool m_bIsScript = false;
        tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
    };

    static SceneEntry ReadScene(const std::string& FolderName, const tp::res::ResourcePack& Pack);
    void ReadScript(const std::string& Name, const tp::res::ResourcePack& Pack);

    /** @brief Once all scripts are read. */
    void FindPhases(void);

    std::vector<File> m_Files; // that have not come yet
    size_t m_FileCount = 0;
    std::vector<SceneEntry> m_Scenes;
    std::map<std::string, std::vector<std::string>> m_ScenesOfScripts; // their names as they stand there
};

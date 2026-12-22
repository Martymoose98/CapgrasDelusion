#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>

#include "libtp/fnd/SharedHandle.h"

namespace tp::res
{
class ResourcePack;
}

/**
 * @brief The short scenes that a script plays in the map itself, such as the coming of the giant in the first one: a file "CPF" for each,
 * snow/path/<level>_path000_scrl, with a camera's ride and actors with motions. Not built is the scene: it is over at once, and what it
 * would leave behind is there. In retail a part of CScriptMan (0x140418290 and 0x140428800, read).
 */
class ScriptPathScenes
{
public:
    static ScriptPathScenes& GetInstance(void);

    /** @brief _LoadPathScene: before the map is there. */
    void Want(int32_t Number) { m_Files.try_emplace(Number); }

    void LoadFiles(std::string Level);
    bool IsLoading(void) const noexcept;

    /** @brief With the script that has asked for them. */
    void Clear(void) noexcept { m_Files.clear(); }

    /**
     * @brief _StartPathScene. The enemies that belong to the scene stay, known to the script as kEnemyId.
     * @return whether there is such a scene
     */
    bool Start(int32_t Number, const std::function<void(void)>& OnDone);

    static constexpr int32_t kEnemyId = 1001; // 0x1404259C0 (read)

private:
    std::map<int32_t, tp::fnd::SharedHandle<tp::res::ResourcePack>> m_Files;
};

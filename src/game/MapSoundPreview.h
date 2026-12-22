#pragma once

#include <memory>
#include <optional>
#include <string>

#include "game/LuaProgram.h"
#include "libtp/fnd/SharedHandle.h"

namespace tp::res
{
class ResourcePack;
}

/**
 * @brief How a map sounds before its script runs. Ours, for a map that is only looked at: retail starts the script's "start", which among
 * much else calls SET_DEFAULT_BGM and Set_Env_Sound (measured: all maps with sounds of their own have these two). Only those are carried
 * out here, as if no flag of the game was set, which is how a map sounds at the beginning of the story. Goes when the scripts run.
 */
class MapSoundPreview final : private LuaRunner::Host
{
public:
    /** @param Map the script's name, in capitals or not */
    void Load(const std::string& Map);
    bool IsLoading(void) const noexcept;

    /** @brief Runs the two functions, once. */
    void Begin(void);
    void End(void) noexcept;

private:
    /** @brief The commands that have to do with sounds; every other one answers 0, and what waits for the player to come by is left out. */
    LuaProgram::Value Call(std::string_view Name, std::span<const LuaProgram::Value> Arguments) override;

    std::string m_Name;
    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Pack;
    std::optional<LuaProgram> m_Program;
};

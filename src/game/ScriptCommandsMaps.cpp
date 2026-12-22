#include "game/MiniMap.h"
#include "game/ScriptCommands.h"

/**
 * @file
 * @brief The commands for the small map. A level's script says at its start which of the AreaMaps it is on, and again on another floor.
 */

/** @brief 0x1406F8810 (read). Retail also remembers it for the large map (0x1403B8230). */
static void SetCurrentMap(ScriptCall& Call) { MiniMap::GetInstance().SetMap(Call.GetInt(0)); }

/** @brief The number says whether at once. 0x1406EE130 and 0x1406EE180 (read). */
static void SwitchMiniMapOn(ScriptCall& Call) { MiniMap::GetInstance().SetOn(true, Call.GetInt(0) != 0); }
static void SwitchMiniMapOff(ScriptCall& Call) { MiniMap::GetInstance().SetOn(false, Call.GetInt(0) != 0); }

static constexpr ScriptCommand kCommands[] = {
    { "_MiniMapActive", &SwitchMiniMapOn },
    { "_MiniMapDisactive", &SwitchMiniMapOff },
    { "_SetCurrentMap", &SetCurrentMap },
};

std::span<const ScriptCommand> GetMapCommands(void) noexcept
{
    return kCommands;
}

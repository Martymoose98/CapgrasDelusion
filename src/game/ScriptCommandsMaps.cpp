#include "game/Destinations.h"
#include "game/MiniMap.h"
#include "game/ScriptActors.h"
#include "game/ScriptCommands.h"

/**
 * @file
 * @brief The commands for the small map, and for where the player has to go. A level's script says at its start which of the AreaMaps it is on, and again on another floor.
 */

/** @brief 0x1406F8810 (read). Retail also remembers it for the large map (0x1403B8230). */
static void SetCurrentMap(ScriptCall& Call) { MiniMap::GetInstance().SetMap(Call.GetInt(0)); }

/** @brief The number says whether at once. 0x1406EE130 and 0x1406EE180 (read). */
static void SwitchMiniMapOn(ScriptCall& Call) { MiniMap::GetInstance().SetOn(true, Call.GetInt(0) != 0); }
static void SwitchMiniMapOff(ScriptCall& Call) { MiniMap::GetInstance().SetOn(false, Call.GetInt(0) != 0); }

/** @brief A place, and the number of a quest or Destinations::kStory. 0x1406FEFF0 (read). */
static void SetPlayerDestination(ScriptCall& Call)
{
    Destinations::GetInstance().Set(Call.GetInt(3), { Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });
}

/** @brief Somebody instead of a place. 0x1406FF0B0 (read). */
static void SetPlayerDestinationToActor(ScriptCall& Call)
{
    if (const CActor* const pWhom = ScriptActors::GetInstance().FindUnique(Call.GetInt(0)))
    {
        Destinations::GetInstance().Set(Call.GetInt(1), *pWhom);
    }
}

/** @brief 0x1406F33D0 (read). */
static void ResetPlayerDestination(ScriptCall& Call) { Destinations::GetInstance().Reset(Call.GetInt(0)); }

static constexpr ScriptCommand kCommands[] = {
    { "_MiniMapActive", &SwitchMiniMapOn },
    { "_MiniMapDisactive", &SwitchMiniMapOff },
    { "_ResetPlayerDestination", &ResetPlayerDestination },
    { "_SetCurrentMap", &SetCurrentMap },
    { "_SetPlayerDestination", &SetPlayerDestination },
    { "_SetPlayerDestinationToActor", &SetPlayerDestinationToActor },
};

std::span<const ScriptCommand> GetMapCommands(void) noexcept
{
    return kCommands;
}

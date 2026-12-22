#include "game/ScriptCommands.h"
#include "game/UIManager.h"

/**
 * @file
 * @brief The commands with which scripts take the menus away from the player and give them back.
 */

static void SetAllowed(int32_t Which, bool Value) noexcept
{
    if (Which >= 0 && Which < static_cast<int32_t>(UIManager::Switch::Count))
    {
        UIManager::GetInstance().SetAllowed(static_cast<UIManager::Switch>(Which), Value);
    }
}

/** @brief One of the seven switches. 0x1407070C0 and 0x140707100 (read). */
static void AllowMenu(ScriptCall& Call) { SetAllowed(Call.GetInt(0), true); }
static void ForbidMenu(ScriptCall& Call) { SetAllowed(Call.GetInt(0), false); }

/** @brief The first of them, which goes for all. 0x14070B960 and 0x14070B980 (read). */
static void AllowAllMenus(ScriptCall& /*Call*/) { UIManager::GetInstance().SetAllowed(UIManager::Switch::All, true); }
static void ForbidAllMenus(ScriptCall& /*Call*/) { UIManager::GetInstance().SetAllowed(UIManager::Switch::All, false); }

static constexpr ScriptCommand kCommands[] = {
    { "_SnowMenuActive", &AllowMenu },
    { "_SnowMenuDisactive", &ForbidMenu },
    { "_SystemMenuActive", &AllowAllMenus },
    { "_SystemMenuDisactive", &ForbidAllMenus },
};

std::span<const ScriptCommand> GetMenuCommands(void) noexcept
{
    return kCommands;
}

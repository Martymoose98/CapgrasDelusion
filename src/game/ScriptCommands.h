#pragma once

#include <span>

#include "game/ScriptManager.h"

/**
 * @brief The commands that are built, for the script of a map, in nine groups. Retail's table is at 0x1413069A0; it has 965 names. What is
 * missing here says so when a script calls it.
 */
std::span<const ScriptCommand> GetCameraCommands(void) noexcept;
std::span<const ScriptCommand> GetCompanionCommands(void) noexcept;
std::span<const ScriptCommand> GetEventCommands(void) noexcept;
std::span<const ScriptCommand> GetFightCommands(void) noexcept;
std::span<const ScriptCommand> GetFlowCommands(void) noexcept;
std::span<const ScriptCommand> GetGaugeCommands(void) noexcept;
std::span<const ScriptCommand> GetLookCommands(void) noexcept;
std::span<const ScriptCommand> GetMapCommands(void) noexcept;
std::span<const ScriptCommand> GetMenuCommands(void) noexcept;
std::span<const ScriptCommand> GetPeopleCommands(void) noexcept;
std::span<const ScriptCommand> GetProgressCommands(void) noexcept;
std::span<const ScriptCommand> GetSavingCommands(void) noexcept;
std::span<const ScriptCommand> GetShopCommands(void) noexcept;
std::span<const ScriptCommand> GetSoundCommands(void) noexcept;
std::span<const ScriptCommand> GetStateCommands(void) noexcept;
std::span<const ScriptCommand> GetPlayerCommands(void) noexcept;
std::span<const ScriptCommand> GetTalkCommands(void) noexcept;
std::span<const ScriptCommand> GetWorldCommands(void) noexcept;

/** @brief What only the two scripts above a map have. Their tables are at 0x141306570 and 0x141306710. */
std::span<const ScriptCommand> GetUpperCommands(void) noexcept;

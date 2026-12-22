#pragma once

#include <span>

#include "game/ScriptManager.h"

/**
 * @brief The commands that are built, for the script of a map. Retail's table is at 0x1413069A0; it has 965 names, and the shorter ones of
 * the two scripts above it are at 0x141306570 and 0x141306710. What is missing here says so when a script calls it.
 */
std::span<const ScriptCommand> GetPhaseCommands(void) noexcept;

/** @brief Those about sound and music, which are the same for all scripts. */
std::span<const ScriptCommand> GetSoundCommands(void) noexcept;

/** @brief Those about what is said and written: the radio so far. */
std::span<const ScriptCommand> GetTalkCommands(void) noexcept;

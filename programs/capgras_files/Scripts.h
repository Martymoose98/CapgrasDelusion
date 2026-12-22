#pragma once

#include "Game.h"

enum class ScriptCheck
{
    SetUp, // `load`, `start`, and ten seconds of what a script waits for: which commands are not built yet
    Trace, // the same, and a line for every command as it is called
    Walk,  // to every place of the map, always in a new game: which of them lead to another map
};

/**
 * @brief Runs the script of every map, or of one, without the map, with no flag of the story set and somebody standing at the first
 * entrance.
 * @param pName empty for all of them
 * @return whether every script could be loaded; for Walk, whether there is any way at all.
 */
bool CheckScripts(const Game& Installed, const char* pName, ScriptCheck What);

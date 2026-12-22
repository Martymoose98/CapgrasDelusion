#pragma once

#include "Game.h"

/**
 * @brief Runs the script of every map, or of one, without the map: `load`, then `start` to its end and a few seconds of what it waits for,
 * with no flag of the story set and somebody standing at the first entrance. Says what each did and which commands are not built yet.
 * @param pName empty for all of them
 * @param IsTraced prints every command with its arguments as it is called
 * @return whether every script could be loaded.
 */
bool CheckScripts(const Game& Installed, const char* pName, bool IsTraced);

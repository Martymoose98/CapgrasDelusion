#pragma once

#include "Game.h"

/**
 * @brief Opens every level, counts its records by kind and looks for every PACK they name. Prints a line a level and what is missing.
 * @return whether every level could be read.
 */
bool CheckLevels(const Game& Installed);

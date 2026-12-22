#pragma once

#include "common/Game.h"

/**
 * @brief Opens every file of the game as a PACK and prints what was counted, one summary per index. Ours.
 * @param Full unpacks every byte; otherwise only each PACK's header part, which holds everything but pixels, vertices and the like.
 * @return whether nothing failed.
 */
bool Verify(const Game& Installed, bool Full);

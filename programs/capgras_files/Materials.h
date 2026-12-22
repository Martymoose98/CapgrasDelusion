#pragma once

#include "Game.h"

/**
 * @brief Chooses the shaders for every material of the game in every pass, as the renderer does, and counts by pass what they ask for that
 * the material does not bring itself: that has to come from the renderer. Also the switches of the shaders that neither a material nor the
 * renderer sets, and the materials for whose switches there is no shader. It needs no graphics card.
 * @return whether every material and every shader could be read.
 */
bool CheckMaterials(const Game& Installed);

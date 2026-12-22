#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "enlighten/IndirectInputLighting.h"
#include "enlighten/Vec128.h"

namespace Enlighten
{

/**
 * @brief The light of the sky, for the solver: six square pictures, the faces of a cube, and behind them the same ever smaller, down to
 * one value for a face and one for the whole sky. The game's are 16 pixels wide.
 */
inline constexpr size_t kCubeFaces = 6;

/** @brief How many values that makes, with the one behind them that stays 0: 2,048 for the game's. Inside 0x1407397A0 (read). */
size_t GetEnvironmentValueCount(size_t Resolution) noexcept;

/** @brief In bytes. */
size_t GetEnvironmentBufferSize(size_t Resolution, PrecisionHint Precision) noexcept;

/** @brief Sets the buffer of a black sky up in Memory. 0x1407367E0 with 0x140735660 (read). */
InputLightingBuffer* CreateEnvironmentInputLightingBuffer(void* Memory, size_t Resolution, PrecisionHint Precision) noexcept;

/**
 * @brief Gives the sky new light. As with the light of a system, the fourth lane of a value says how much it has changed. 0x1407397A0
 * (read); the name is retail's.
 * @param BaseValues the largest pictures, one face after the other, row by row.
 * @return false when the buffer is of another size.
 */
bool SetEnvironmentLightValues(InputLightingBuffer& Environment, std::span<const Float4> BaseValues, size_t Resolution) noexcept;

} // namespace Enlighten

#pragma once

#include <cstddef>
#include <cstdint>

namespace Geo
{

/**
 * @brief Bob Jenkins' published "lookup3" hash over 32-bit words, with Seed going into all three parts of its state. 0x14076AF00 (read).
 * Tells whether the lights of a system have changed since the last time.
 */
uint32_t HashWords(const void* Words, size_t Count, uint32_t Seed) noexcept;

} // namespace Geo

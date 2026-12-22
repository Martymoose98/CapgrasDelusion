#pragma once

#include <compare>
#include <cstdint>

namespace Geo
{

/**
 * @brief What names a system, a probe set, a mesh. Two 64-bit halves, compared the first one first (0x14071F5B0 and the binary search in
 * 0x1407815D0, read). The class name is retail's (RTTI), the members are ours.
 *
 * The game's files fill it in this way (measured): a system or a mesh has its number and, above it, the hash of its level's PACK in the
 * first half; a probe set has a number of 31 bits in the second.
 */
struct GeoGuid
{
    uint64_t m_High = ~uint64_t{ 0 };
    uint64_t m_Low = ~uint64_t{ 0 };

    friend constexpr auto operator<=>(const GeoGuid&, const GeoGuid&) = default;
};

static_assert(sizeof(GeoGuid) == 16);

/** @brief No object: all bits set. 0x14130BA10 (read): what a new object has, and what the loaders refuse. */
inline constexpr GeoGuid kInvalidGuid = {};

/** @brief Stands for the sky in a list of systems. The first entry of all 154 lists of lit systems (measured). */
inline constexpr GeoGuid kEnvironmentGuid = { 0, 0xFFFFFFFE };

} // namespace Geo
